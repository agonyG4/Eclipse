#include "services/wallpaper/SettingsWallpaperController.hpp"

#include "launch/SessionInstance.hpp"
#include "platform/paper/PaperProtocol.hpp"

#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <unistd.h>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <utility>

namespace {

QUrl previewUrlForSource(const QString &rawSource)
{
    const auto source = rawSource.trimmed();
    if (source.isEmpty()) {
        return {};
    }
    if (source.startsWith(QStringLiteral(":/"))) {
        return {};
    }

    const QUrl url(source);
    if (url.scheme().compare(QStringLiteral("file"), Qt::CaseInsensitive) == 0) {
        const auto localPath = url.toLocalFile();
        return localPath.isEmpty() ? QUrl() : QUrl::fromLocalFile(localPath);
    }
    if (!url.scheme().isEmpty()) {
        return {};
    }
    if (source.startsWith(QLatin1Char('/'))) {
        return QUrl::fromLocalFile(source);
    }
    return {};
}

QUrl previewUrlForDescriptor(const QJsonObject &object)
{
    const auto previewSource = object.value(QStringLiteral("previewSource")).toString();
    if (!previewSource.trimmed().isEmpty()) {
        return previewUrlForSource(previewSource);
    }

    const auto resolvedSource = object.value(QStringLiteral("resolvedSource")).toString();
    const auto source = resolvedSource.isEmpty()
        ? object.value(QStringLiteral("source")).toString()
        : resolvedSource;
    return previewUrlForSource(source);
}

QString userFacingPaperError(const QString &errorCode, const QString &message)
{
    if (errorCode == QStringLiteral("control-protocol-error")
        && message.contains(QStringLiteral("Unknown Paper wallpaper action"),
                           Qt::CaseInsensitive)) {
        return QStringLiteral("The running Astrea Shell does not support wallpaper removal yet. "
                              "Restart the updated Astrea Shell and try again.");
    }
    return message;
}

bool isManagedWallpaperId(const QString &logicalId)
{
    const auto prefix = QStringLiteral("astrea://wallpaper/user/");
    if (!logicalId.startsWith(prefix) || logicalId.size() != prefix.size() + 64) {
        return false;
    }
    for (const auto character : logicalId.mid(prefix.size())) {
        const auto latin = character.toLatin1();
        if (!((latin >= '0' && latin <= '9') || (latin >= 'a' && latin <= 'f'))) {
            return false;
        }
    }
    return true;
}

QVariantMap projectWallpaper(const QJsonObject &object,
                             const QString &configuredId,
                             const QString &effectiveId)
{
    auto result = object.toVariantMap();
    const auto logicalId = object.value(QStringLiteral("logicalId")).toString();
    const auto isUserOrigin = object.value(QStringLiteral("origin")).toString().trimmed().compare(
                                  QStringLiteral("user"), Qt::CaseInsensitive)
        == 0;
    const auto managedUser = isUserOrigin && isManagedWallpaperId(logicalId);
    result.insert(QStringLiteral("previewUrl"), previewUrlForDescriptor(object));
    result.insert(QStringLiteral("isCurrent"), logicalId == effectiveId);
    result.insert(QStringLiteral("managedUser"), managedUser);
    result.insert(QStringLiteral("removable"),
                  managedUser && logicalId != configuredId && logicalId != effectiveId);
    return result;
}

} // namespace

AnimatedWallpaperController::AnimatedWallpaperController(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_busy) {
            m_reply = {};
            m_process.kill();
            fail(QStringLiteral("Animated wallpaper request timed out; refresh to check its state."));
        }
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
        auto bytes = m_process.readAllStandardOutput();
        if (!m_busy || !m_reply)
            return;
        m_output += bytes;
        if (m_output.size() > 4 * 1024 * 1024) {
            m_reply = {};
            m_process.kill();
            fail(QStringLiteral("Animated wallpaper response is too large."));
        }
    });
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        m_process.readAllStandardError(); // Drain without retaining unbounded diagnostics.
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (m_busy && error == QProcess::FailedToStart)
            fail(QStringLiteral("Could not start the Waywallen control client."));
    });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus status) {
        if (!m_busy || !m_reply)
            return;
        m_timer.stop();
        m_output += m_process.readAllStandardOutput();
        if (m_output.size() > 4 * 1024 * 1024) {
            fail(QStringLiteral("Animated wallpaper response is too large."));
            return;
        }
        const auto document = QJsonDocument::fromJson(m_output);
        m_output = QByteArray{};
        if (status != QProcess::NormalExit || code != 0 || !document.isObject()) {
            fail(QStringLiteral("Waywallen request failed (%1). Check that the daemon is running.").arg(code));
            return;
        }
        auto reply = std::exchange(m_reply, {});
        reply(document.object());
    });
}

QString AnimatedWallpaperController::executable()
{
    const auto configured = qEnvironmentVariable("ASTREA_WAYWALLEN_SWITCH");
    if (!configured.isEmpty()) {
        const QFileInfo file(configured);
        return file.isAbsolute() && file.isExecutable() && file.isFile() ? file.absoluteFilePath() : QString();
    }
    // Revalidate the cached mount against the same daemon process. A
    // restarted AppImage has a different mount; rediscover only on demand.
    if (!m_cachedExecutable.isEmpty()
        && QFileInfo(m_cachedDaemonProcExe).symLinkTarget() == m_cachedDaemonTarget
        && QFileInfo(QFileInfo(m_cachedDaemonProcExe).dir().absolutePath()).ownerId() == getuid()
        && QFileInfo(m_cachedExecutable).isExecutable())
        return m_cachedExecutable;
    m_cachedExecutable.clear();
    m_cachedDaemonProcExe.clear();
    m_cachedDaemonTarget.clear();
    const auto installed = QStandardPaths::findExecutable(QStringLiteral("waywallen-switch"));
    if (!installed.isEmpty())
        return installed;
    // AppImage mounts have transient names. Discover only the sibling of a
    // currently running same-UID daemon, not arbitrary /tmp executables.
    const QDir proc(QStringLiteral("/proc"));
    for (const auto &entry : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool numeric = false;
        entry.toUInt(&numeric);
        if (!numeric)
            continue;
        const QFileInfo process(proc.filePath(entry));
        if (process.ownerId() != getuid())
            continue;
        const QFileInfo exe(proc.filePath(entry + QStringLiteral("/exe")));
        const auto target = exe.symLinkTarget();
        if (QFileInfo(target).fileName() != QStringLiteral("waywallen"))
            continue;
        const QFileInfo client(QFileInfo(target).dir().filePath(QStringLiteral("waywallen-switch")));
        if (client.isFile() && client.isExecutable()) {
            m_cachedDaemonProcExe = exe.absoluteFilePath();
            m_cachedDaemonTarget = target;
            m_cachedExecutable = client.absoluteFilePath();
            return m_cachedExecutable;
        }
    }
    return {};
}

QString AnimatedWallpaperController::managedControl() const
{
    // Fixed per-user installation path, never an executable from metadata.
    const auto root = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const auto path = QDir(root).filePath(QStringLiteral("astrea/plugins/org.astrea.wallpaper-engine/bin/astrea-wallpaper-plugin"));
    const QFileInfo helper(path);
    return !root.isEmpty() && helper.isFile() && helper.isExecutable()
        && helper.ownerId() == getuid() && !helper.isSymLink() ? helper.absoluteFilePath() : QString();
}

bool AnimatedWallpaperController::managedProvider() const
{
    return !managedControl().isEmpty();
}

void AnimatedWallpaperController::runManaged(const QString &action)
{
    if (m_busy || m_process.state() != QProcess::NotRunning)
        return;
    const auto program = managedControl();
    if (program.isEmpty()) {
        fail(QStringLiteral("Managed wallpaper provider is not installed."));
        return;
    }
    m_busy = true;
    m_error.clear();
    m_output.clear();
    m_reply = [this, action](const QJsonObject &) {
        m_available = false;
        m_displays = QVariantList{};
        m_wallpapers = QVariantList{};
        if (action == QStringLiteral("stop"))
            m_appliedName.clear();
        finish();
    };
    emit changed();
    m_process.setProcessEnvironment(QProcessEnvironment::systemEnvironment());
    m_process.start(program, {QStringLiteral("--json"), action});
    m_timer.start(15000);
}

void AnimatedWallpaperController::startProvider()
{
    runManaged(QStringLiteral("start"));
}

void AnimatedWallpaperController::stopProvider()
{
    runManaged(QStringLiteral("stop"));
}

void AnimatedWallpaperController::run(const QStringList &arguments, Reply reply)
{
    const auto program = executable();
    if (program.isEmpty()) {
        fail(QStringLiteral("Waywallen is optional. Install and start its headless daemon to use animated wallpapers."));
        return;
    }
    m_output.clear();
    m_reply = std::move(reply);
    auto environment = QProcessEnvironment::systemEnvironment();
    // AppImage sibling libraries, if present, must remain usable without
    // launching its GUI. Never invoke a shell or interpolate arguments.
    const auto lib = QDir(QFileInfo(program).absolutePath()).absoluteFilePath(QStringLiteral("../lib"));
    if ((program.startsWith(QStringLiteral("/tmp/.mount_"))
         || program.contains(QStringLiteral("/astrea/plugins/org.astrea.wallpaper-engine/native/usr/bin/")))
        && QFileInfo(lib).isDir()) {
        const auto previous = environment.value(QStringLiteral("LD_LIBRARY_PATH"));
        environment.insert(QStringLiteral("LD_LIBRARY_PATH"), previous.isEmpty() ? lib : lib + QLatin1Char(':') + previous);
    }
    m_process.setProcessEnvironment(environment);
    m_process.start(program, QStringList{QStringLiteral("--json"), QStringLiteral("--timeout"), QStringLiteral("5")} + arguments);
    m_timer.start(6500);
}

void AnimatedWallpaperController::fail(const QString &message)
{
    m_error = message;
    m_timer.stop();
    m_reply = {};
    m_output = QByteArray{};
    m_busy = false;
    clearReleasedLibrary();
    emit changed();
}

void AnimatedWallpaperController::finish()
{
    m_timer.stop();
    m_reply = {};
    m_output = QByteArray{};
    m_busy = false;
    clearReleasedLibrary();
    emit changed();
}

void AnimatedWallpaperController::clearReleasedLibrary()
{
    if (!m_releaseLibraryPending || m_busy)
        return;
    m_releaseLibraryPending = false;
    m_wallpapers = QVariantList{};
    m_displays = QVariantList{};
    m_available = false;
}

void AnimatedWallpaperController::releaseLibrary()
{
    // A running apply/stop/refresh must finish normally; only its UI cache
    // is discarded. Never cancel an external side effect on page teardown.
    m_releaseLibraryPending = true;
    if (!m_busy) {
        clearReleasedLibrary();
        emit changed();
    }
}

void AnimatedWallpaperController::refresh(const QString &search)
{
    if (m_busy || m_process.state() != QProcess::NotRunning)
        return;
    m_releaseLibraryPending = false;
    m_busy = true;
    m_error.clear();
    m_available = false;
    m_displays.clear();
    m_wallpapers.clear();
    emit changed();
    run({QStringLiteral("display"), QStringLiteral("list")}, [this, search](const QJsonObject &response) {
        for (const auto &entry : response.value(QStringLiteral("displays")).toArray()) {
            const auto item = entry.toObject();
            if (item.value(QStringLiteral("selectable")).toBool()
                && item.value(QStringLiteral("name")).toString().startsWith(QStringLiteral("Typhon-native-")))
                m_displays.append(item.toVariantMap());
        }
        m_available = !m_displays.isEmpty();
        if (!m_available) {
            fail(QStringLiteral("No native Typhon wallpaper display is registered."));
            return;
        }
        QStringList arguments{QStringLiteral("wallpaper"), QStringLiteral("list"), QStringLiteral("--page-size"), QStringLiteral("100")};
        if (!search.trimmed().isEmpty())
            arguments << QStringLiteral("--search") << search.trimmed().left(256);
        run(arguments, [this](const QJsonObject &library) {
            for (const auto &entry : library.value(QStringLiteral("wallpapers")).toArray()) {
                const auto item = entry.toObject();
                const auto type = item.value(QStringLiteral("type")).toString();
                if (item.value(QStringLiteral("hidden")).toBool() || (type != QStringLiteral("scene") && type != QStringLiteral("video") && type != QStringLiteral("web")))
                    continue;
                auto map = item.toVariantMap();
                map.insert(QStringLiteral("previewUrl"), previewUrlForSource(item.value(QStringLiteral("preview")).toString()));
                m_wallpapers.append(map);
            }
            finish();
        });
    });
}

void AnimatedWallpaperController::apply(const QString &wallpaperId, const QString &displayId)
{
    if (m_busy || m_process.state() != QProcess::NotRunning)
        return;
    const auto containsId = [](const QVariantList &items, const QString &id) {
        for (const auto &item : items)
            if (item.toMap().value(QStringLiteral("id")).toString() == id)
                return true;
        return false;
    };
    if (!containsId(m_wallpapers, wallpaperId) || !containsId(m_displays, displayId)) {
        fail(QStringLiteral("Select a wallpaper and a native display from the current library."));
        return;
    }
    m_busy = true;
    m_error.clear();
    emit changed();
    run({QStringLiteral("wallpaper"), QStringLiteral("apply"), wallpaperId, QStringLiteral("--display"), displayId}, [this](const QJsonObject &response) {
        m_appliedName = response.value(QStringLiteral("name")).toString();
        if (response.value(QStringLiteral("deferred")).toBool())
            m_error = QStringLiteral("Wallpaper selected; resume the engine if playback is stopped.");
        finish();
    });
}

void AnimatedWallpaperController::stopAll()
{
    if (m_busy || !m_available || m_process.state() != QProcess::NotRunning)
        return;
    m_busy = true;
    m_error.clear();
    emit changed();
    run({QStringLiteral("stop")}, [this](const QJsonObject &) {
        m_appliedName.clear();
        finish();
    });
}

void AnimatedWallpaperController::resumeAll()
{
    if (m_busy || !m_available || m_process.state() != QProcess::NotRunning)
        return;
    m_busy = true;
    m_error.clear();
    emit changed();
    run({QStringLiteral("start")}, [this](const QJsonObject &) { finish(); });
}

SettingsWallpaperController::SettingsWallpaperController(QString endpoint, QObject *parent)
    : QObject(parent)
    , m_endpoint(endpoint.isEmpty() ? defaultEndpoint() : std::move(endpoint))
{
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, [this] {
        finishError(m_requestId,
                    QStringLiteral("paper-timeout"),
                    QStringLiteral("Paper wallpaper request timed out"));
    });
}

AnimatedWallpaperController *SettingsWallpaperController::animatedEngine()
{
    // The page is the only consumer. Do not allocate a process, timer or
    // catalog when Settings starts, or when the optional plugin is absent.
    if (!m_animatedEngineResolved) {
        m_animatedEngineResolved = true;
        const auto manifest = QStandardPaths::locate(
            QStandardPaths::GenericDataLocation,
            QStringLiteral("astrea/plugins/org.astrea.wallpaper-engine/manifest.json"));
        const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
        const bool running = !runtime.isEmpty()
            && QFileInfo::exists(QDir(runtime).filePath(QStringLiteral("waywallen/display.sock")));
        if (!manifest.isEmpty() || running || !qEnvironmentVariableIsEmpty("ASTREA_WAYWALLEN_SWITCH"))
            m_animatedEngine = new AnimatedWallpaperController(this);
    }
    return m_animatedEngine.data();
}

QString SettingsWallpaperController::defaultEndpoint()
{
    auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
        runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    return runtime.isEmpty() ? QString() : QDir(runtime).filePath(QStringLiteral("astrea-shell/") + astrea::sessionScopedName(QStringLiteral("wallpaper")) + QStringLiteral(".sock"));
}

bool SettingsWallpaperController::isSupportedFit(const QString &fit)
{
    const auto normalized = fit.trimmed().toLower();
    return normalized == QStringLiteral("cover") || normalized == QStringLiteral("contain")
        || normalized == QStringLiteral("stretch") || normalized == QStringLiteral("center")
        || normalized == QStringLiteral("tile");
}

QString SettingsWallpaperController::selectionFit() const
{
    if (isSupportedFit(m_configuredFit)) {
        return m_configuredFit.trimmed().toLower();
    }
    if (isSupportedFit(m_effectiveFit)) {
        return m_effectiveFit.trimmed().toLower();
    }
    return QStringLiteral("cover");
}

void SettingsWallpaperController::startRequest(const QString &action, const QJsonObject &argument)
{
    if (m_busy) {
        m_errorCode = QStringLiteral("paper-request-busy");
        m_errorMessage = QStringLiteral("A wallpaper request is already in progress");
        emit errorChanged();
        return;
    }
    const bool hadError = !m_errorCode.isEmpty() || !m_errorMessage.isEmpty();
    m_errorCode.clear();
    m_errorMessage.clear();
    if (hadError)
        emit errorChanged();
    ++m_requestId;
    const auto requestId = m_requestId;
    if (m_timeout)
        m_timeout->stop();
    if (m_socket) {
        m_socket->abort();
        m_socket->deleteLater();
        m_socket.clear();
    }
    m_readBuffer.clear();
    m_pendingAction = action;
    setBusy(true, action);

    if (m_endpoint.isEmpty()) {
        finishError(requestId,
                    QStringLiteral("paper-endpoint-unavailable"),
                    QStringLiteral("Paper runtime endpoint is unavailable"));
        return;
    }

    auto *socket = new QLocalSocket(this);
    m_socket = socket;
    connect(socket, &QLocalSocket::connected, this, [this, requestId, argument] {
        handleConnected(requestId, argument);
    });
    connect(socket, &QLocalSocket::readyRead, this, [this, requestId] {
        handleReadyRead(requestId);
    });
    connect(socket, &QLocalSocket::errorOccurred, this, [this, requestId](QLocalSocket::LocalSocketError) {
        if (requestId == m_requestId && m_busy) {
            finishError(requestId,
                        QStringLiteral("paper-transport-error"),
                        QStringLiteral("Could not connect to Paper wallpaper service"));
        }
    });
    connect(socket, &QLocalSocket::disconnected, this, [this, requestId] {
        if (requestId == m_requestId && m_busy && m_readBuffer.isEmpty()) {
            finishError(requestId,
                        QStringLiteral("paper-transport-error"),
                        QStringLiteral("Paper wallpaper service disconnected"));
        }
    });
    m_timeout->start(Astrea::PaperProtocol::kTransportDeadlineMs);
    socket->connectToServer(m_endpoint);
}

void SettingsWallpaperController::handleConnected(const quint64 requestId,
                                                   const QJsonObject &argument)
{
    if (requestId != m_requestId || !m_socket)
        return;
    const auto line = QStringLiteral("wallpaper ") + m_pendingAction + QLatin1Char(' ')
        + QString::fromUtf8(QJsonDocument(argument).toJson(QJsonDocument::Compact))
        + QLatin1Char('\n');
    const auto payload = line.toUtf8();
    if (payload.size() > 4096 || m_socket->write(payload) != payload.size()) {
        finishError(requestId,
                    QStringLiteral("paper-request-rejected"),
                    QStringLiteral("Paper wallpaper request was rejected"));
        return;
    }
    m_timeout->start(Astrea::PaperProtocol::kClientOperationDeadlineMs);
}

void SettingsWallpaperController::handleReadyRead(const quint64 requestId)
{
    if (requestId != m_requestId || !m_socket)
        return;
    m_readBuffer.append(m_socket->readAll());
    if (m_readBuffer.size() > 1024 * 1024) {
        finishError(requestId,
                    QStringLiteral("paper-response-too-large"),
                    QStringLiteral("Paper wallpaper response was too large"));
        return;
    }
    const auto newline = m_readBuffer.indexOf('\n');
    if (newline < 0)
        return;
    const auto payload = m_readBuffer.left(newline);
    finishResponse(requestId, payload);
}

void SettingsWallpaperController::finishResponse(const quint64 requestId, const QByteArray &payload)
{
    if (requestId != m_requestId)
        return;
    if (!applyResponse(payload)) {
        const auto code = m_errorCode.isEmpty() ? QStringLiteral("paper-response-invalid")
                                                 : m_errorCode;
        const auto message = m_errorMessage.isEmpty()
            ? QStringLiteral("Paper wallpaper service returned invalid data")
            : m_errorMessage;
        finishError(requestId, code, message);
        return;
    }
    if (m_timeout)
        m_timeout->stop();
    auto *socket = m_socket.data();
    m_socket.clear();
    setBusy(false);
    if (socket) {
        socket->disconnectFromServer();
        socket->deleteLater();
    }
}

void SettingsWallpaperController::finishError(const quint64 requestId,
                                               const QString &code,
                                               const QString &message)
{
    if (requestId != m_requestId)
        return;
    if (m_timeout)
        m_timeout->stop();
    m_errorCode = code;
    m_errorMessage = message;
    emit errorChanged();
    auto *socket = m_socket.data();
    m_socket.clear();
    setBusy(false);
    if (socket) {
        socket->abort();
        socket->deleteLater();
    }
}

bool SettingsWallpaperController::applyResponse(const QByteArray &payload)
{
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        m_errorCode = QStringLiteral("paper-response-invalid");
        m_errorMessage = QStringLiteral("Paper wallpaper service returned invalid data");
        return false;
    }
    const auto response = document.object();
    if (!response.value(QStringLiteral("completed")).toBool()) {
        m_errorCode = QStringLiteral("paper-response-incomplete");
        m_errorMessage = QStringLiteral("Paper wallpaper service did not complete the request");
        return false;
    }
    if (!response.value(QStringLiteral("ok")).toBool()
        && !response.value(QStringLiteral("snapshot")).isObject()) {
        const auto oldCode = m_errorCode;
        const auto oldMessage = m_errorMessage;
        m_errorCode = response.value(QStringLiteral("errorCode"))
                          .toString(QStringLiteral("paper-request-failed"));
        m_errorMessage = response.value(QStringLiteral("message"))
                             .toString(QStringLiteral("Paper wallpaper request failed"));
        m_errorMessage = userFacingPaperError(m_errorCode, m_errorMessage);
        if (oldCode != m_errorCode || oldMessage != m_errorMessage)
            emit errorChanged();
        return true;
    }
    const auto state = response.value(QStringLiteral("snapshot")).toObject();
    if (state.isEmpty()) {
        m_errorCode = QStringLiteral("paper-response-invalid");
        m_errorMessage = QStringLiteral("Paper wallpaper service returned no snapshot");
        return false;
    }
    const auto effective = state.value(QStringLiteral("effective")).toObject();
    const auto configured = state.value(QStringLiteral("configured"));
    const auto configuredObject = configured.isObject() ? configured.toObject() : QJsonObject{};
    const auto configuredFit = configuredObject.value(QStringLiteral("fit")).toString();
    const auto effectiveFit = effective.value(QStringLiteral("fit")).toString();
    if (!isSupportedFit(effectiveFit)
        || (configured.isObject() && !isSupportedFit(configuredFit))) {
        m_errorCode = QStringLiteral("invalid-fit");
        m_errorMessage = QStringLiteral("Paper wallpaper snapshot contains an unsupported fit");
        return false;
    }
    m_configuredId = configured.isObject()
        ? configuredObject.value(QStringLiteral("logicalId")).toString()
        : QString();
    m_configuredSource = configured.isObject()
        ? configuredObject.value(QStringLiteral("source")).toString()
        : QString();
    m_configuredFit = configured.isObject() ? configuredFit : QString();
    m_effectiveId = effective.value(QStringLiteral("logicalId")).toString();
    const auto resolvedEffectiveSource = effective.value(QStringLiteral("resolvedSource")).toString();
    m_effectiveSource = resolvedEffectiveSource.isEmpty()
        ? effective.value(QStringLiteral("source")).toString()
        : resolvedEffectiveSource;
    m_effectivePreviewUrl = previewUrlForDescriptor(effective);
    m_effectiveFit = effectiveFit;
    m_currentDisplayName = effective.value(QStringLiteral("displayName")).toString().trimmed();
    m_stateName = state.value(QStringLiteral("state")).toString();
    m_fallbackReason = state.value(QStringLiteral("fallback")).toString();
    m_generation = state.value(QStringLiteral("generation")).toVariant().toULongLong();

    if (response.value(QStringLiteral("wallpapers")).isArray()) {
        QVariantList wallpapers;
        for (const auto &entry : response.value(QStringLiteral("wallpapers")).toArray()) {
            if (entry.isObject()) {
                wallpapers.append(projectWallpaper(entry.toObject(), m_configuredId, m_effectiveId));
            }
        }
        m_wallpapers = std::move(wallpapers);

        m_dynamicWallpapers.clear();
        m_userWallpapers.clear();
        m_landscapeWallpapers.clear();
        for (const auto &wallpaper : m_wallpapers) {
            const auto descriptor = wallpaper.toMap();
            const auto origin = descriptor.value(QStringLiteral("origin")).toString().trimmed().toLower();
            const auto kind = descriptor.value(QStringLiteral("kind")).toString().trimmed().toLower();
            if (origin == QStringLiteral("user")) {
                m_userWallpapers.append(descriptor);
            } else if (kind == QStringLiteral("dynamic")) {
                m_dynamicWallpapers.append(descriptor);
            } else if (origin == QStringLiteral("system") && kind == QStringLiteral("image")) {
                m_landscapeWallpapers.append(descriptor);
            }
        }
    }

    if (m_currentDisplayName.isEmpty() && !m_effectiveId.isEmpty()) {
        for (const auto &wallpaper : m_wallpapers) {
            const auto descriptor = wallpaper.toMap();
            if (descriptor.value(QStringLiteral("logicalId")).toString() == m_effectiveId) {
                m_currentDisplayName = descriptor.value(QStringLiteral("displayName")).toString().trimmed();
                break;
            }
        }
    }

    const auto oldCode = m_errorCode;
    const auto oldMessage = m_errorMessage;
    if (response.value(QStringLiteral("ok")).toBool()) {
        m_errorCode = state.value(QStringLiteral("errorCode")).toString();
        m_errorMessage = state.value(QStringLiteral("lastError")).toString();
    } else {
        m_errorCode = response.value(QStringLiteral("errorCode"))
                          .toString(QStringLiteral("paper-request-failed"));
        m_errorMessage = response.value(QStringLiteral("message"))
                             .toString(QStringLiteral("Paper wallpaper request failed"));
        m_errorMessage = userFacingPaperError(m_errorCode, m_errorMessage);
    }
    emit snapshotChanged();
    if (oldCode != m_errorCode || oldMessage != m_errorMessage)
        emit errorChanged();
    return true;
}

void SettingsWallpaperController::refresh()
{
    startRequest(QStringLiteral("get"), {});
}

void SettingsWallpaperController::refreshLibrary()
{
    startRequest(QStringLiteral("list"), {});
}

void SettingsWallpaperController::setSource(const QString &source, const QString &fit)
{
    if (!isSupportedFit(fit)) {
        m_errorCode = QStringLiteral("invalid-fit");
        m_errorMessage = QStringLiteral("Wallpaper fit is not supported");
        emit errorChanged();
        setBusy(false);
        return;
    }
    startRequest(QStringLiteral("set"),
                 QJsonObject{{QStringLiteral("source"), source},
                             {QStringLiteral("fit"), fit},
                             {QStringLiteral("kind"), QStringLiteral("image")},
                             {QStringLiteral("scope"), QStringLiteral("global")} });
}

void SettingsWallpaperController::selectWallpaper(const QString &logicalId, const QString &fit)
{
    if (logicalId.trimmed().isEmpty()) {
        m_errorCode = QStringLiteral("invalid-descriptor");
        m_errorMessage = QStringLiteral("Wallpaper ID is required");
        emit errorChanged();
        setBusy(false);
        return;
    }
    if (!isSupportedFit(fit)) {
        m_errorCode = QStringLiteral("invalid-fit");
        m_errorMessage = QStringLiteral("Wallpaper fit is not supported");
        emit errorChanged();
        setBusy(false);
        return;
    }
    startRequest(QStringLiteral("set"),
                 QJsonObject{{QStringLiteral("id"), logicalId},
                             {QStringLiteral("fit"), fit},
                             {QStringLiteral("kind"), QStringLiteral("image")},
                             {QStringLiteral("scope"), QStringLiteral("global")} });
}

void SettingsWallpaperController::importWallpaper(const QString &path, const QString &fit)
{
    importAndSelectWallpaper(path, {}, fit);
}

void SettingsWallpaperController::importAndSelectWallpaper(const QString &path,
                                                           const QString &displayName,
                                                           const QString &fit)
{
    if (path.trimmed().isEmpty()) {
        m_errorCode = QStringLiteral("invalid-descriptor");
        m_errorMessage = QStringLiteral("Wallpaper import path is required");
        emit errorChanged();
        setBusy(false);
        return;
    }
    if (!isSupportedFit(fit)) {
        m_errorCode = QStringLiteral("invalid-fit");
        m_errorMessage = QStringLiteral("Wallpaper fit is not supported");
        emit errorChanged();
        setBusy(false);
        return;
    }
    startRequest(QStringLiteral("import"),
                 QJsonObject{{QStringLiteral("path"), path},
                             {QStringLiteral("fit"), fit},
                             {QStringLiteral("displayName"), displayName}});
}

void SettingsWallpaperController::addUserWallpaper(const QString &path,
                                                   const QString &displayName)
{
    if (path.trimmed().isEmpty()) {
        m_errorCode = QStringLiteral("invalid-descriptor");
        m_errorMessage = QStringLiteral("Wallpaper add path is required");
        emit errorChanged();
        setBusy(false);
        return;
    }
    startRequest(QStringLiteral("add"),
                 QJsonObject{{QStringLiteral("path"), path},
                             {QStringLiteral("displayName"), displayName}});
}

void SettingsWallpaperController::removeUserWallpaper(const QString &logicalId)
{
    const auto id = logicalId.trimmed();
    if (!isManagedWallpaperId(id)) {
        m_errorCode = QStringLiteral("invalid-descriptor");
        m_errorMessage = QStringLiteral("Managed wallpaper ID is required");
        emit errorChanged();
        setBusy(false);
        return;
    }
    startRequest(QStringLiteral("remove"), QJsonObject{{QStringLiteral("id"), id}});
}

void SettingsWallpaperController::reset()
{
    startRequest(QStringLiteral("reset"), {});
}

void SettingsWallpaperController::loadDefault()
{
    startRequest(QStringLiteral("default"), {});
}

void SettingsWallpaperController::setBusy(const bool busy, const QString &action)
{
    const auto changed = m_busy != busy || m_pendingAction != action;
    m_busy = busy;
    m_pendingAction = busy ? action : QString();
    if (changed)
        emit busyChanged();
}
