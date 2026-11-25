#include "app/AstreaShellApplication.hpp"

#include "Dock/core/DockController.hpp"
#include "Dock/platform/wayland/DockLayerShellSurface.hpp"
#include "platform/wayland/LayerShellHelper.hpp"
#include "platform/wayland/TransientQmlWindowSlot.hpp"
#include "runtime/ShellRuntime.hpp"
#include "startmenu/StartMenuController.hpp"

#include <QGuiApplication>
#include <QJSValue>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

namespace {

bool startMenuBelowDock(const DockController *dock, const QQuickWindow *dockWindow)
{
    const QString style = dock->startMenuStyle();
    const bool windowsMenu = style == QStringLiteral("windows10")
        || style == QStringLiteral("windows11");
    // Fullscreen can suppress top-layer surfaces, including the Dock.
    return windowsMenu && dockWindow && dockWindow->isVisible() && !dock->hasActiveFullscreenWindow();
}

} // namespace

// The Start menu and its outside-click catcher share an output-sized surface.
void AstreaShellApplication::syncStartMenuSurface()
{
    if (!m_runtime || !m_engine || !m_startMenuSlot)
        return;
    auto *controller = m_runtime->startMenuController();
    DockLayerShellSurface::setAboveStartMenu(
        m_dockWindow, controller->surfaceVisible()
            && startMenuBelowDock(m_runtime->dockController(), m_dockWindow));
    if (!controller->surfaceVisible()) {
        m_startMenuSlot->hide();
        m_startMenuSlot->destroyWhenSafe();
        return;
    }

    if (!prepareStartMenuSurface()) {
        DockLayerShellSurface::setAboveStartMenu(m_dockWindow, false);
        controller->close();
    }
}

void AstreaShellApplication::prewarmLaunchpad()
{
    if (m_runtime->dockController()->startMenuStyle() != QStringLiteral("launchpad")
        || m_runtime->startMenuController()->surfaceVisible() || m_startMenuSlot->created())
        return;

    // The hidden window uses the same icon requests as the visible Launchpad.
    // Keep it briefly so its delegates can queue their asynchronous loads.
    const QPointer<QQuickWindow> warmWindow(prepareStartMenuSurface());
    if (!warmWindow)
        return;
    connect(&m_application, &QGuiApplication::primaryScreenChanged, warmWindow,
            [this](QScreen *) {
        if (!m_runtime->startMenuController()->surfaceVisible())
            m_startMenuSlot->destroyNow();
    });
    QTimer::singleShot(std::chrono::seconds(3), this, [this, warmWindow] {
        if (warmWindow && !m_runtime->startMenuController()->surfaceVisible())
            m_startMenuSlot->destroyWhenSafe();
    });
}

QQuickWindow *AstreaShellApplication::prepareStartMenuSurface()
{
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen)
        return nullptr;
    AstreaLayerShellConfig config;
    const auto *dock = m_runtime->dockController();
    const QString style = dock->startMenuStyle();
    const bool belowDock = startMenuBelowDock(dock, m_dockWindow);
    config.scope = style == QStringLiteral("launchpad")
        ? QStringLiteral("astrea-launchpad-blur-%1").arg(dock->launchpadBlurPasses())
        : QStringLiteral("astrea-start-menu");
    config.layer = belowDock ? AstreaLayerShellConfig::Layer::Top
                            : AstreaLayerShellConfig::Layer::Overlay;
    const QString surfaceProfile = style + config.scope
        + (belowDock ? QStringLiteral(":top") : QStringLiteral(":overlay"));
    if (auto *existing = m_startMenuSlot->window(); existing && !existing->isVisible()
        && existing->property("surfaceProfile").toString() != surfaceProfile)
        m_startMenuSlot->destroyNow();
    config.keyboardInteractivity = AstreaLayerShellConfig::KeyboardInteractivity::Exclusive;
    config.anchorTop = true;
    config.anchorBottom = true;
    config.anchorLeft = true;
    config.anchorRight = true;
    config.exclusiveZone = -1;
    config.screen = screen;

    TransientQmlWindowSlot::CreateRequest request;
    request.sourceUrl = QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/StartMenu/qml/Main.qml"));
    request.screen = screen;
    request.size = screen->geometry().size();
    request.requireSurfaceReadyGate = true;
    request.initialProperties.insert(QStringLiteral("surfaceProfile"), surfaceProfile);
    if (m_dockWindow && m_dockWindow->screen() == screen) {
        QVariant anchor;
        if (QMetaObject::invokeMethod(m_dockWindow, "startMenuAnchor", Q_RETURN_ARG(QVariant, anchor))) {
            const auto geometry = anchor.metaType() == QMetaType::fromType<QJSValue>()
                ? anchor.value<QJSValue>().toVariant().toMap() : anchor.toMap();
            for (auto it = geometry.constBegin(); it != geometry.constEnd(); ++it)
                request.initialProperties.insert(it.key(), it.value());
        }
    }
    request.configure = [config](QQuickWindow *window, QString *error) {
        return AstreaLayerShellHelper::configure(window, config, error);
    };
    QString error;
    QQuickWindow *window = m_startMenuSlot->ensureCreated(m_engine.get(), request, &error);
    if (!window)
        qWarning("Astrea shell Start menu creation failed: %s", qPrintable(error));
    // No requestActivate(): the layer surface does not exist until the
    // surfaceReady gate opens, and LayerShellQt crashes on it then. The
    // exclusive keyboard interactivity gives the menu focus on map.
    return window;
}
