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

// Requests a colour-only framebuffer (no depth, no stencil) for a surface
// whose content never needs them: no non-rectangular clips, and the process
// runs with QSG_NO_DEPTH_BUFFER. Saves ~8 MiB per output-sized surface.
// Must run before the native window is created.
void useColorOnlyFramebuffer(QQuickWindow *window);

} // namespace AstreaHiddenSurface
