import QtQuick
import Astrea.Shared as Shared

// The drag gesture of one reorderable Start menu item, wired to a shared
// StartReorder. Place it inside the item (it fills it) and translate the
// item by `translation` while `active`.
Shared.ShellReorderDrag {
    id: drag

    required property StartReorder reorder
    required property int itemIndex
    required property string itemId

    enabled: reorder.enabled
    // A scrolling view must not steal a running reorder.
    grabPermissions: PointerHandler.CanTakeOverFromAnything

    onStarted: scenePosition => reorder.begin(itemIndex, scenePosition)
    onMoved: (translation, scenePosition) => reorder.move(scenePosition)
    onDropped: (translation, scenePosition) => reorder.finish(itemId, scenePosition)
    onCanceled: reorder.cancel()
}
