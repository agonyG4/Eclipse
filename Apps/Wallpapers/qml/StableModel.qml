import QtQuick

ListModel {
    // Returns true only if row identities/order changed, not for value edits.
    function synchronize(items, keyOf) {
        let structural = false
        for (let i = 0; i < items.length; ++i) {
            const item = items[i]
            const key = String(keyOf(item))
            const payload = JSON.stringify(item)
            if (i >= count || get(i).itemKey !== key) {
                let found = -1
                for (let j = i + 1; j < count; ++j) {
                    if (get(j).itemKey === key) { found = j; break }
                }
                if (found >= 0) move(found, i, 1)
                else insert(i, {itemKey: key, payload: payload})
                structural = true
            }
            if (get(i).payload !== payload)
                setProperty(i, "payload", payload)
        }
        if (count > items.length) {
            remove(items.length, count - items.length)
            structural = true
        }
        return structural
    }
}
