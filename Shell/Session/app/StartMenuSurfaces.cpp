#include "app/AstreaShellApplication.hpp"

#include "Dock/core/DockController.hpp"
#include "platform/wayland/LayerShellHelper.hpp"
#include "platform/wayland/TransientQmlWindowSlot.hpp"
#include "runtime/ShellRuntime.hpp"
#include "startmenu/StartMenuController.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

// The Start menu draws on one full-output overlay surface with exclusive
// keyboard focus: the menu itself (or the full-screen Launchpad) plus a
// transparent catcher that closes it on a click anywhere else.
void AstreaShellApplication::syncStartMenuSurface()
{
    if (!m_runtime || !m_engine || !m_startMenuSlot)
        return;
    auto *controller = m_runtime->startMenuController();
    if (!controller->surfaceVisible()) {
        m_startMenuSlot->hide();
        m_startMenuSlot->destroyWhenSafe();
        return;
    }

    if (!prepareStartMenuSurface())
        controller->close();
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
    config.scope = QStringLiteral("astrea-start-menu");
    config.layer = AstreaLayerShellConfig::Layer::Overlay;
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
