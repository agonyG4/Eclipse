#include "core/AltTabController.hpp"
#include "core/AltTabWindowModel.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QIcon>
#include <QTimerEvent>
#include <QDebug>

#include <cstddef>
#include <cstdint>

namespace {
struct PolicyText { const char16_t *data; size_t size; };
extern "C" AltTabPolicyState *astrea_alttab_state_new();
extern "C" void astrea_alttab_state_free(AltTabPolicyState *);
extern "C" uint8_t astrea_alttab_state_phase(const AltTabPolicyState *);
extern "C" uint8_t astrea_alttab_state_transition(AltTabPolicyState *, uint8_t);
extern "C" void astrea_alttab_state_set_offset(AltTabPolicyState *, int64_t);
extern "C" int64_t astrea_alttab_state_offset(const AltTabPolicyState *);
extern "C" void astrea_alttab_state_reset(AltTabPolicyState *);
extern "C" int64_t astrea_alttab_accumulate_offset(int64_t, int32_t);
PolicyText view(const QString &s) {
    return {reinterpret_cast<const char16_t *>(s.utf16()), static_cast<size_t>(s.size())};
}
struct PolicyWindow { PolicyText id, workspace, name; int32_t focus; uint8_t excluded; };
extern "C" size_t astrea_alttab_order(const PolicyWindow *, size_t, size_t *);
extern "C" int32_t astrea_alttab_cycle(int32_t, int64_t, int32_t);
extern "C" int32_t astrea_alttab_initial(const int32_t *, int32_t, int64_t);
}

AltTabController::AltTabController(CompositorBackend *backend, AppIdentityResolver *identityResolver,
                                   QObject *parent)
    : QObject(parent), m_policyState(astrea_alttab_state_new()), m_backend(backend),
      m_identityResolver(identityResolver)
{
    if (m_backend) {
        connect(m_backend, &CompositorBackend::snapshotChanged, this, [this](const WindowSnapshot &snapshot) {
            if (state() == State::Open) {
                onSnapshotReady(0, snapshot);
            }
        });

        connect(m_backend, &CompositorBackend::snapshotReady, this, &AltTabController::onSnapshotReady);

        connect(m_backend, &CompositorBackend::stateChanged, this, &AltTabController::onBackendStateChanged);

        connect(m_backend, &CompositorBackend::activationFinished,
                this, &AltTabController::onActivationFinished);
    }

    connect(m_identityResolver, &AppIdentityResolver::identityResolved,
            this, &AltTabController::onIdentityResolved);

    connect(&m_model, &AltTabWindowModel::countChanged,
            this, &AltTabController::windowCountChanged);
}

AltTabController::~AltTabController() {
    astrea_alttab_state_free(m_policyState);
}

AltTabController::State AltTabController::state() const {
    switch (astrea_alttab_state_phase(m_policyState)) {
    case 1: return State::Opening;
    case 2: return State::Open;
    case 3: return State::Committing;
    case 4: return State::Closing;
    default: return State::Hidden;
    }
}

void AltTabController::onBackendStateChanged(BackendState state)
{
    if (state == BackendState::Ready && this->state() == State::Opening) {
        requestOpeningSnapshot();
        return;
    }

    if ((state == BackendState::Disconnected || state == BackendState::Unsupported
         || state == BackendState::Stopped) && this->state() != State::Hidden) {
        cancel();
    }
}

QString AltTabController::stateName() const {
    switch (state()) {
    case State::Hidden: return QStringLiteral("hidden");
    case State::Opening: return QStringLiteral("opening");
    case State::Open: return QStringLiteral("open");
    case State::Committing: return QStringLiteral("committing");
    case State::Closing: return QStringLiteral("closing");
    }
    return QStringLiteral("unknown");
}

void AltTabController::step(int direction) {
    switch (state()) {
    case State::Hidden:
    case State::Closing:
        cleanup();
        astrea_alttab_state_set_offset(m_policyState, direction);
        setState(State::Opening);
        m_openingGeneration++;
        m_timerGeneration = m_openingGeneration;
        m_snapshotTimeout.start(3000, this);
        if (m_backend) {
            if (m_backend->state() == BackendState::Ready) {
                requestOpeningSnapshot();
            } else {
                m_backend->start();
                if (m_backend->state() == BackendState::Ready)
                    requestOpeningSnapshot();
            }
        }
        break;

    case State::Opening:
        astrea_alttab_state_set_offset(
            m_policyState,
            astrea_alttab_accumulate_offset(astrea_alttab_state_offset(m_policyState), direction));
        break;

    case State::Open: {
        if (m_model.count() == 0)
            return;
        const int next = astrea_alttab_cycle(m_selectedIndex, direction, m_model.count());
        setSelectedIndex(next);
        break;
    }

    case State::Committing:
        break;
    }
}

void AltTabController::preview(int index) {
    if (state() != State::Open)
        return;
    if (index < 0 || index >= m_model.count())
        return;
    setSelectedIndex(index);
}

void AltTabController::commit() {
    switch (state()) {
    case State::Hidden:
    case State::Closing:
        break;

    case State::Opening:
        m_commitAfterLoad = true;
        break;

    case State::Open:
        doCommit();
        break;

    case State::Committing:
        break;
    }
}

void AltTabController::commitIndex(int index) {
    if (state() != State::Open)
        return;
    if (index < 0 || index >= m_model.count())
        return;
    m_selectedIndex = index;
    emit selectedIndexChanged();
    doCommit();
}

void AltTabController::cancel() {
    if (state() == State::Hidden)
        return;

    setState(State::Closing);
    cleanup();
    setState(State::Hidden);
    emit closed();
}

void AltTabController::show() {
    if (state() != State::Hidden && state() != State::Closing)
        return;
    cleanup();
    setState(State::Opening);
    m_openingGeneration++;
    m_timerGeneration = m_openingGeneration;
    m_snapshotTimeout.start(3000, this);
    if (m_backend) {
        if (m_backend->state() == BackendState::Ready) {
            requestOpeningSnapshot();
        } else {
            m_backend->start();
            if (m_backend->state() == BackendState::Ready)
                requestOpeningSnapshot();
        }
    }
}

void AltTabController::hide() {
    cancel();
}

void AltTabController::reloadWindows() {
    if (m_backend) {
        m_backend->requestSnapshot(m_openingGeneration);
    }
}

void AltTabController::setSelectedIndex(int index) {
    const int bounded = (index < 0 || m_model.count() == 0)
        ? -1
        : qBound(0, index, m_model.count() - 1);
    if (m_selectedIndex == bounded)
        return;
    m_selectedIndex = bounded;
    m_model.setSelectedIndex(bounded);
    emit selectedIndexChanged();
}

void AltTabController::setState(State s) {
    if (state() == s)
        return;
    const bool oldOpen = isOpen();
    if (!astrea_alttab_state_transition(m_policyState, static_cast<uint8_t>(s)))
        return;
    emit stateChanged();
    if (oldOpen != isOpen()) {
        emit openChanged();
    }
}

void AltTabController::requestOpeningSnapshot()
{
    if (!m_backend || state() != State::Opening
        || m_lastOpeningSnapshotRequestGeneration == m_openingGeneration) {
        return;
    }

    m_lastOpeningSnapshotRequestGeneration = m_openingGeneration;
    m_backend->requestSnapshot(m_openingGeneration);
}

void AltTabController::onSnapshotReady(RequestToken token, const WindowSnapshot &snapshot) {
    if (state() != State::Opening && state() != State::Open)
        return;
    if (state() == State::Opening && token != m_openingGeneration)
        return;

    QVector<QString> workspaces;
    workspaces.reserve(snapshot.windows.size());
    for (const auto &w : snapshot.windows)
        workspaces.append(w.workspaceId.value.trimmed());
    QVector<PolicyWindow> input;
    input.reserve(snapshot.windows.size());
    for (qsizetype i = 0; i < snapshot.windows.size(); ++i) {
        const auto &w = snapshot.windows.at(i);
        input.append({view(w.windowId.value), view(workspaces.at(i)), view(w.displayName),
                      w.focusHistoryId, static_cast<uint8_t>(w.skipSwitcher || w.isSpecial || w.isHidden)});
    }
    QVector<size_t> order(input.size());
    const size_t count = astrea_alttab_order(input.constData(), static_cast<size_t>(input.size()), order.data());
    QVector<WindowInfo> filtered;
    filtered.reserve(static_cast<qsizetype>(count));
    for (size_t i = 0; i < count; ++i)
        filtered.append(snapshot.windows.at(static_cast<qsizetype>(order.at(static_cast<qsizetype>(i)))));

    if (filtered.isEmpty()) {
        cancel();
        return;
    }

    m_snapshotTimeout.stop();

    m_model.setWindows(filtered);

    if (state() == State::Opening) {
        finishOpening();
    } else {
        m_selectedIndex = m_model.selectedIndex();
    }

    resolveIconsForWindows(filtered);
}

void AltTabController::finishOpening() {
    if (state() != State::Opening)
        return;

    const int count = m_model.count();
    if (count == 0) {
        cancel();
        return;
    }

    QVector<int32_t> focus;
    focus.reserve(count);
    for (int i = 0; i < count; ++i)
        focus.append(m_model.at(i).focusHistoryId);
    m_selectedIndex = astrea_alttab_initial(
        focus.constData(), count, astrea_alttab_state_offset(m_policyState));
    astrea_alttab_state_reset(m_policyState);
    m_model.setSelectedIndex(m_selectedIndex);
    emit selectedIndexChanged();

    if (!m_surfaceVisible) {
        m_surfaceVisible = true;
        emit surfaceVisibleChanged();
    }
    setState(State::Open);
    emit focusRequested();

    if (m_commitAfterLoad) {
        m_commitAfterLoad = false;
        QTimer::singleShot(0, this, &AltTabController::doCommit);
    }
}

void AltTabController::doCommit() {
    if (state() != State::Open)
        return;

    const int idx = m_selectedIndex;
    if (idx < 0 || idx >= m_model.count()) {
        cancel();
        return;
    }

    const WindowInfo target = m_model.at(idx);
    setState(State::Committing);

    m_model.clear();
    setSelectedIndex(-1);
    m_surfaceVisible = false;
    emit surfaceVisibleChanged();

    if (m_backend) {
        ActivationRequest request;
        request.windowId = target.windowId;
        request.token = ++m_activationRequestGen;
        m_backend->activateWindow(request);
    } else {
        onCommitComplete(true, {});
    }
}

void AltTabController::onActivationFinished(ActivationToken token, ActivationResult result) {
    if (token != m_activationRequestGen)
        return;
    m_lastActivationResult = result;
    onCommitComplete(result.success, result.error);
}

void AltTabController::onCommitComplete(bool success, const QString &error) {
    if (state() != State::Committing)
        return;
    setState(State::Hidden);
    emit closed();
    if (!success)
        qWarning("Activation failed for token %llu: %s",
                 static_cast<unsigned long long>(m_activationRequestGen), qPrintable(error));
}

void AltTabController::resolveIconsForWindows(const QVector<WindowInfo> &windows) {
    for (const auto &w : windows) {
        WindowIdentityInput input;
        input.address = w.windowId.value;
        input.pid = w.pid;
        input.className = w.className;
        input.initialClass = w.initialClass;
        input.title = w.title;
        input.windowIcon = w.windowIcon;
        input.initialTitle = w.initialTitle;
        input.workspaceId = w.workspaceId.value.trimmed().isEmpty() ? -1 : w.workspaceIdInt();
        input.openGeneration = w.backendGeneration != 0 ? w.backendGeneration : m_openingGeneration;
        input.metadataFingerprint = w.backendGeneration != 0
            ? (w.appId + QLatin1Char('|') + w.title) : w.metaKey();
        if (!w.windowIcon.isEmpty())
            input.metadataFingerprint += QLatin1Char('|') + QString::number(qHash(w.windowIcon));
        input.themeRevision = m_identityResolver->themeRevision();
        input.desktopIndexRevision = m_identityResolver->desktopIndexRevision();
        input.steamIndexRevision = m_identityResolver->steamIndexRevision();

        m_identityResolver->resolveAsync(input, input.openGeneration);
    }
}

void AltTabController::onIdentityResolved(const QString &address, const AppIdentity &identity) {
    if (state() != State::Open && state() != State::Opening)
        return;

    const int row = m_model.indexOf(address);
    if (row < 0)
        return;

    const WindowInfo current = m_model.at(row);
    const quint64 expectedGeneration = current.backendGeneration != 0
        ? current.backendGeneration : m_openingGeneration;
    if (identity.openGeneration != expectedGeneration)
        return;
    if (current.pid != identity.pid)
        return;
    QString expectedFingerprint = current.backendGeneration != 0
        ? (current.appId + QLatin1Char('|') + current.title) : current.metaKey();
    if (!current.windowIcon.isEmpty())
        expectedFingerprint += QLatin1Char('|') + QString::number(qHash(current.windowIcon));
    if (expectedFingerprint != identity.metadataFingerprint)
        return;
    if (identity.themeRevision != m_identityResolver->themeRevision())
        return;
    if (identity.desktopIndexRevision != m_identityResolver->desktopIndexRevision())
        return;
    if (identity.steamIndexRevision != m_identityResolver->steamIndexRevision())
        return;

    WindowInfo updated = current;
    updated.iconName = identity.iconName;
    updated.iconPath = identity.iconPath;
    updated.iconPending = identity.iconPending;
    updated.showFallbackText = identity.showFallbackText;
    if (!identity.displayName.isEmpty())
        updated.displayName = identity.displayName;

    m_model.updateWindow(updated);
}

void AltTabController::timerEvent(QTimerEvent *event) {
    if (event->timerId() == m_snapshotTimeout.timerId()) {
        m_snapshotTimeout.stop();
        if (state() == State::Opening && m_timerGeneration == m_openingGeneration) {
            cancel();
        }
    }
}

void AltTabController::cleanup() {
    m_snapshotTimeout.stop();
    astrea_alttab_state_reset(m_policyState);
    m_commitAfterLoad = false;
    m_model.clear();
    setSelectedIndex(-1);
    if (m_surfaceVisible) {
        m_surfaceVisible = false;
        emit surfaceVisibleChanged();
    }
}

QString AltTabController::buildStatusJson() const {
    QJsonObject obj;
    obj[QStringLiteral("running")] = true;
    obj[QStringLiteral("visible")] = m_surfaceVisible;
    obj[QStringLiteral("state")] = stateName();
    obj[QStringLiteral("windows")] = m_model.count();
    obj[QStringLiteral("windowCount")] = m_model.count();
    obj[QStringLiteral("selectedIndex")] = m_selectedIndex;
    obj[QStringLiteral("selectedAddress")] = (m_selectedIndex >= 0 && m_selectedIndex < m_model.count())
        ? m_model.at(m_selectedIndex).windowId.value : QString();
    obj[QStringLiteral("windowSource")] = m_backend ? m_backend->descriptor().name : QString();

    if (m_backend) {
        const BackendState bs = m_backend->state();
        obj[QStringLiteral("backendState")] = static_cast<int>(bs);
        const bool ready = (bs == BackendState::Ready);
        obj[QStringLiteral("windowSourceConnected")] = ready;

        QJsonObject backendObj;
        backendObj[QStringLiteral("state")] = static_cast<int>(bs);
        backendObj[QStringLiteral("stateName")] = [bs]() -> QString {
            switch (bs) {
                case BackendState::Stopped: return QStringLiteral("stopped");
                case BackendState::Starting: return QStringLiteral("starting");
                case BackendState::ConnectingEvents: return QStringLiteral("connectingEvents");
                case BackendState::LoadingInitialSnapshot: return QStringLiteral("loadingInitialSnapshot");
                case BackendState::Ready: return QStringLiteral("ready");
                case BackendState::Degraded: return QStringLiteral("degraded");
                case BackendState::Disconnected: return QStringLiteral("disconnected");
                case BackendState::Unsupported: return QStringLiteral("unsupported");
            }
            return QStringLiteral("unknown");
        }();
        obj[QStringLiteral("backend")] = backendObj;
    }

    obj[QStringLiteral("iconTheme")] = QIcon::themeName();
    obj[QStringLiteral("iconFallbackTheme")] = QIcon::fallbackThemeName();
    obj[QStringLiteral("lastActivationSuccess")] = m_lastActivationResult.success;
    if (!m_lastActivationResult.error.isEmpty())
        obj[QStringLiteral("lastActivationError")] = m_lastActivationResult.error;
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}
