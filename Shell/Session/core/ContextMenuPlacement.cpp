#include "ContextMenuPlacement.hpp"
#include <cstdint>

namespace Astrea::Shell {
namespace {
struct PolicyRect { int32_t left, top, right, bottom, width, height, centerX; };
struct PolicyRequest {
    PolicyRect output, source, parent;
    int32_t width, height, x, y, preferredTop, margin;
    uint8_t kind, rtl;
};
struct PolicyResult { int32_t x, y; uint8_t flipX, flipY; };
extern "C" PolicyResult astrea_context_menu_place(PolicyRequest);
PolicyRect view(const QRect &r)
{
    return {r.left(), r.top(), r.right(), r.bottom(), r.width(), r.height(), r.center().x()};
}
}
ContextMenuPlacement::Result ContextMenuPlacement::place(const Request &request)
{
    const auto result = astrea_context_menu_place({
        view(request.output.normalized()), view(request.sourceRect), view(request.parentRect),
        request.menuSize.width(), request.menuSize.height(), request.anchor.x(), request.anchor.y(),
        request.preferredTop, request.edgeMargin, static_cast<uint8_t>(request.kind),
        static_cast<uint8_t>(request.direction == Qt::RightToLeft)});
    return {QPoint(result.x, result.y), result.flipX != 0, result.flipY != 0};
}
} // namespace Astrea::Shell
