#include "platform/wayland/HiddenSurfaceRelease.hpp"

#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTimer>

namespace AstreaHiddenSurface {

void releaseWhileHidden(QQuickWindow *window, std::chrono::milliseconds grace)
{
    static constexpr char kInstalled[] = "_astrea_release_while_hidden";
    if (!window || window->property(kInstalled).toBool())
        return;
    window->setProperty(kInstalled, true);
    window->setPersistentGraphics(false);
    window->setPersistentSceneGraph(false);

    auto *timer = new QTimer(window);
    timer->setSingleShot(true);
    timer->setInterval(grace);
    QObject::connect(timer, &QTimer::timeout, window, [window] {
        if (!window->isVisible() && window->handle())
            window->destroy();
    });
    QObject::connect(window, &QWindow::visibleChanged, timer, [timer](bool visible) {
        if (visible)
            timer->stop();
        else
            timer->start();
    });
    if (!window->isVisible())
        timer->start();
}

void useColorOnlyFramebuffer(QQuickWindow *window)
{
    if (!window || !qEnvironmentVariableIsSet("QSG_NO_DEPTH_BUFFER"))
        return;
    QSurfaceFormat format = window->requestedFormat();
    format.setDepthBufferSize(0);
    format.setStencilBufferSize(0);
    window->setFormat(format);
}

} // namespace AstreaHiddenSurface
