#include "overview/OverviewController.hpp"
#include "core/ContextMenuController.hpp"

#include "apps/ApplicationIdentity.hpp"
#include "apps/appidentity/AppIdentityResolver.hpp"
#include "windowpreview/DockWindowPreviewService.hpp"

#include <QUrl>

#include <algorithm>
#include <ctime>
#include <QVariantMap>

OverviewController::OverviewController(TyphonOverviewClient *client,
                                       AppIdentityResolver *identityResolver, QObject *parent)
    : QObject(parent), m_client(client), m_identityResolver(identityResolver)
{
    if (m_client) {
        connect(m_client, &TyphonOverviewClient::stateChanged, this,
                &OverviewController::applyState);
        connect(m_client, &TyphonOverviewClient::menuRequested, this,
                &OverviewController::openMenu);
    }
}

namespace {

QString desktopName(quint32 number)
{
    return OverviewController::tr("Desktop %1").arg(number);
}

} // namespace

QString OverviewController::defaultDesktopName(quint32 workspace) const
{
    // Typhon opens a fullscreen Space by moving the desktops after it up by
    // one; like macOS, they keep their numbers and the Space is not counted.
    quint32 spacesBefore = 0;
    for (const TyphonOverviewSpace &space : m_state.spaces) {
        if (space.fullscreen && space.workspace < workspace)
            ++spacesBefore;
    }
    return desktopName(workspace > spacesBefore ? workspace - spacesBefore : workspace);
}

const TyphonOverviewSpace *OverviewController::space(quint32 workspace) const
{
    for (const TyphonOverviewSpace &space : m_state.spaces) {
        if (space.workspace == workspace)
            return &space;
    }
    return nullptr;
}

QString OverviewController::menuName() const
{
    const TyphonOverviewSpace *menuSpace = space(m_menuWorkspace);
    if (!menuSpace)
        return {};
    return menuSpace->name.isEmpty() ? defaultDesktopName(m_menuWorkspace) : menuSpace->name;
}

QRect OverviewController::menuCard() const
{
    const TyphonOverviewSpace *menuSpace = space(m_menuWorkspace);
    return menuSpace ? menuSpace->rect : QRect();
}

void OverviewController::openMenu(quint32 workspace, QPoint position)
{
    const TyphonOverviewSpace *menuSpace = space(workspace);
    if (!m_surfaceVisible || closing() || application() || !menuSpace || menuSpace->isNew
        || menuSpace->fullscreen)
        return;
    m_menuWorkspace = workspace;
    m_menuPosition = position;
    m_menuEditing = false;
    emit menuChanged();
    emit menuOpened();
}

void OverviewController::closeMenu()
{
    if (m_menuWorkspace == 0)
        return;
    m_menuWorkspace = 0;
    m_menuEditing = false;
    emit menuChanged();
}

bool OverviewController::presentContextMenu(Astrea::Shell::ContextMenuController *menu,
                                            const QString &outputKey)
{
    using namespace Astrea::Shell;
    if (!menu || !menuVisible() || menuEditing())
        return false;
    const auto workspace = m_menuWorkspace;
    ContextMenuModel::NodeSpec rename;
    rename.token = QStringLiteral("overview.rename");
    rename.label = tr("Rename Desktop…");
    ContextMenuAnchor anchor;
    anchor.point = m_menuPosition;
    const ContextMenuTarget target{ContextMenuTarget::Kind::OverviewWorkspace,
                                   QString::number(workspace), outputKey};
    const QPointer<OverviewController> self(this);
    return menu->present(target, anchor, {rename},
        [self, workspace](const QString &token) {
            if (!self || self->m_menuWorkspace != workspace || self->m_menuEditing
                || token != QStringLiteral("overview.rename"))
                return false;
            self->m_menuEditing = true;
            emit self->menuChanged();
            return true;
        },
        [self, workspace] {
            return self && self->surfaceVisible() && !self->closing()
                && self->m_menuWorkspace == workspace && self->space(workspace);
        }, {}, false);
}

bool OverviewController::renameMenuWorkspace(const QString &name)
{
    const quint32 workspace = m_menuWorkspace;
    if (workspace == 0)
        return false;
    // Typing the default name back keeps the default, so it follows the
    // desktop's number.
    const QString trimmed = name.trimmed();
    const QString stored = trimmed == defaultDesktopName(workspace) ? QString() : trimmed;
    return m_client && m_client->rename(workspace, stored);
}

QString OverviewController::style() const
{
    switch (m_state.style) {
    case TyphonOverviewState::Style::None:
        return QStringLiteral("none");
    case TyphonOverviewState::Style::Motion:
        return QStringLiteral("motion");
    case TyphonOverviewState::Style::Fade:
        break;
    }
    return QStringLiteral("fade");
}

quint64 OverviewController::monotonicNowNs()
{
    timespec now {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return quint64(now.tv_sec) * 1'000'000'000ull + quint64(now.tv_nsec);
}

namespace {

QVariantList sampleTrack(const TyphonOverviewTrack &track, qreal leadMs)
{
    const quint64 at = OverviewController::monotonicNowNs()
                       + quint64(std::max<qreal>(0.0, leadMs) * 1e6);
    const TyphonOverviewTrack::Sample sample = track.sample(at);
    return {sample.value, sample.settled};
}

} // namespace

QVariantList OverviewController::sampleOpen(qreal leadMs) const
{
    return sampleTrack(m_state.open, leadMs);
}

QVariantList OverviewController::sampleBar(qreal leadMs) const
{
    return sampleTrack(m_state.bar, leadMs);
}

bool OverviewController::closing() const
{
    return m_state.phase == TyphonOverviewState::Phase::Closing;
}

bool OverviewController::application() const
{
    return m_state.mode == TyphonOverviewState::Mode::Application;
}

void OverviewController::setWallpaperSource(const QString &source)
{
    QString next = source;
    if (!next.isEmpty() && QUrl(next).scheme().isEmpty())
        next = QUrl::fromLocalFile(next).toString();
    if (next == m_wallpaperSource)
        return;
    m_wallpaperSource = next;
    emit wallpaperSourceChanged();
}

void OverviewController::setToplevels(const Astrea::Typhon::Snapshot &snapshot)
{
    m_toplevels.clear();
    for (const auto &window : snapshot.windows)
        m_toplevels.insert(window.id, window);
    // Titles change while the overview is open; icons rarely do.
    for (auto it = m_windowInfo.begin(); it != m_windowInfo.end();) {
        if (!m_toplevels.contains(it.key()))
            it = m_windowInfo.erase(it);
        else
            ++it;
    }
    if (m_surfaceVisible)
        rebuildWindows();
}

void OverviewController::applyState(const TyphonOverviewState &state)
{
    m_state = state;
    m_spaces.clear();
    for (const TyphonOverviewSpace &space : state.spaces) {
        QVariantMap item;
        item.insert(QStringLiteral("workspace"), space.workspace);
        item.insert(QStringLiteral("x"), space.rect.x());
        item.insert(QStringLiteral("y"), space.rect.y());
        item.insert(QStringLiteral("width"), space.rect.width());
        item.insert(QStringLiteral("height"), space.rect.height());
        item.insert(QStringLiteral("active"), space.active);
        item.insert(QStringLiteral("highlighted"), space.highlighted);
        item.insert(QStringLiteral("lifted"), space.lifted);
        item.insert(QStringLiteral("isNew"), space.isNew);
        item.insert(QStringLiteral("fullscreen"), space.fullscreen);
        QString name;
        if (space.fullscreen)
            name = windowInfo(space.name).appName;
        else if (!space.isNew)
            name = space.name.isEmpty() ? defaultDesktopName(space.workspace) : space.name;
        item.insert(QStringLiteral("name"), name);
        m_spaces.append(item);
    }
    rebuildWindows();
    const bool visible = state.phase != TyphonOverviewState::Phase::Hidden;
    if (!visible)
        m_capturedWindows.clear();
    // Typhon stops listing windows once the overview closes; the card keeps
    // the last ones while it slides away.
    if (!visible || !closing())
        rebuildCardWindows();
    emit stateChanged();
    if (m_menuWorkspace != 0) {
        if (!visible || closing() || !space(m_menuWorkspace))
            closeMenu();
        else
            emit menuChanged();
    }
    if (visible != m_surfaceVisible) {
        m_surfaceVisible = visible;
        emit surfaceVisibleChanged();
    }
}

void OverviewController::rebuildWindows()
{
    m_windows.clear();
    for (const TyphonOverviewWindow &window : std::as_const(m_state.windows)) {
        const WindowInfo info = windowInfo(window.identifier);
        QVariantMap item;
        item.insert(QStringLiteral("identifier"), window.identifier);
        item.insert(QStringLiteral("x"), window.rect.x());
        item.insert(QStringLiteral("y"), window.rect.y());
        item.insert(QStringLiteral("width"), window.rect.width());
        item.insert(QStringLiteral("height"), window.rect.height());
        item.insert(QStringLiteral("highlighted"), window.highlighted);
        item.insert(QStringLiteral("title"),
                    info.title.isEmpty() ? info.appName : info.title);
        item.insert(QStringLiteral("appName"), info.appName);
        item.insert(QStringLiteral("iconName"), info.iconName);
        item.insert(QStringLiteral("iconPath"), info.iconPath);
        m_windows.append(item);
    }
}

void OverviewController::setPreviewService(DockWindowPreviewService *service)
{
    if (m_previewService == service)
        return;
    if (m_previewService)
        disconnect(m_previewService, nullptr, this, nullptr);
    m_previewService = service;
    if (m_previewService) {
        connect(m_previewService, &DockWindowPreviewService::imageChanged, this,
                [this](const QString &windowId) {
                    for (const TyphonOverviewWindow &window : std::as_const(m_state.windows)) {
                        if (window.identifier == windowId) {
                            rebuildCardWindows();
                            return;
                        }
                    }
                });
    }
}

void OverviewController::rebuildCardWindows()
{
    QVariantList windows;
    for (const TyphonOverviewWindow &window : std::as_const(m_state.windows)) {
        if (window.source.isEmpty())
            continue;
        if (m_previewService && !m_capturedWindows.contains(window.identifier)) {
            m_capturedWindows.insert(window.identifier);
            m_previewService->requestWindowPreview(window.identifier, true);
        }
        QVariantMap item;
        item.insert(QStringLiteral("identifier"), window.identifier);
        item.insert(QStringLiteral("x"), window.source.x());
        item.insert(QStringLiteral("y"), window.source.y());
        item.insert(QStringLiteral("width"), window.source.width());
        item.insert(QStringLiteral("height"), window.source.height());
        item.insert(QStringLiteral("image"),
                    m_previewService ? m_previewService->imageUrl(window.identifier)
                                     : QString());
        windows.append(item);
    }
    if (windows == m_cardWindows)
        return;
    m_cardWindows = windows;
    emit cardWindowsChanged();
}

OverviewController::WindowInfo OverviewController::windowInfo(const QString &identifier)
{
    const auto toplevel = m_toplevels.constFind(identifier);
    if (toplevel == m_toplevels.cend())
        return {};
    auto cached = m_windowInfo.find(identifier);
    if (cached == m_windowInfo.end()) {
        WindowInfo info;
        if (m_identityResolver) {
            WindowIdentityInput input;
            input.address = toplevel->id;
            input.pid = toplevel->pid;
            input.className = toplevel->appId;
            input.initialClass = toplevel->appId;
            input.title = toplevel->title;
            input.initialTitle = toplevel->title;
            input.windowIcon = toplevel->windowIcon;
            const AppIdentity identity = m_identityResolver->resolveSync(input);
            info.appName = identity.displayName;
            info.iconName = identity.iconName;
            info.iconPath = identity.iconPath;
        }
        if (info.appName.isEmpty())
            info.appName = toplevel->appId;
        cached = m_windowInfo.insert(identifier, info);
    }
    cached->title = toplevel->title;
    return *cached;
}

bool OverviewController::toggleWorkspaces()
{
    return m_client && m_client->toggle(TyphonOverviewState::Mode::Workspaces);
}

bool OverviewController::toggleApplication()
{
    return m_client && m_client->toggle(TyphonOverviewState::Mode::Application);
}
