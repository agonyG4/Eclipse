#include "platform/wayland/HiddenSurfaceRelease.hpp"

#include <QQuickWindow>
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

} // namespace AstreaHiddenSurface
