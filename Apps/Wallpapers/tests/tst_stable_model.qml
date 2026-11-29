import QtQuick
import QtTest
import "../qml" as Wallpapers

TestCase {
    name: "WallpaperStableModel"
    when: windowShown
    width: 500
    height: 300

    Wallpapers.StableModel { id: model }
    GridView {
        id: grid
        anchors.fill: parent
        model: model
        cellWidth: 100
        cellHeight: 80
        delegate: Item {
            required property string payload
            width: 100
            height: 80
        }
    }

    function fixture(count, current) {
        return Array.from({length: count}, (_, i) => ({key:"engine:" + i, current:i === current}))
    }

    function test_preserves_scroll_for_current_flag() {
        model.clear()
        verify(model.synchronize(fixture(100, 0), item => item.key))
        grid.forceLayout()
        grid.positionViewAtIndex(60, GridView.Beginning)
        wait(0)
        const y = grid.contentY
        verify(y > 0)
        const delegate = grid.itemAtIndex(60)
        verify(delegate !== null)
        verify(!model.synchronize(fixture(100, 60), item => item.key))
        grid.forceLayout()
        wait(0)
        compare(grid.contentY, y)
        compare(grid.itemAtIndex(60), delegate)
        compare(JSON.parse(model.get(60).payload).current, true)
    }

    function test_reorder_insert_remove() {
        model.clear()
        verify(model.synchronize([{key:"a"},{key:"b"},{key:"c"}], item => item.key))
        verify(model.synchronize([{key:"c"},{key:"b"},{key:"d"}], item => item.key))
        compare(model.count, 3)
        compare(model.get(0).itemKey, "c")
        compare(model.get(1).itemKey, "b")
        compare(model.get(2).itemKey, "d")
        verify(!model.synchronize([{key:"c"},{key:"b"},{key:"d"}], item => item.key))
    }
}
