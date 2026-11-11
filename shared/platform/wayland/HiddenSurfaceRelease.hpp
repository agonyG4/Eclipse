#pragma once

#include <chrono>

class QQuickWindow;

namespace AstreaHiddenSurface {

// For long-lived surfaces that are hidden most of the time (tooltips,
// previews). On the NVIDIA EGL stack a hidden QQuickWindow keeps its whole
// swapchain and GL context: an output-sized one holds ~30 MiB of VRAM while
// invisible. This drops the scene graph on hide and, once the window has
// stayed hidden for `grace`, destroys the native surface. The QObject, its
// QML items, input mask and LayerShellQt settings stay, so show() recreates
// the same layer surface; showing again within `grace` costs nothing.
void releaseWhileHidden(QQuickWindow *window, std::chrono::milliseconds grace);

} // namespace AstreaHiddenSurface
