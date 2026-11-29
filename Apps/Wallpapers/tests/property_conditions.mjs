import { readFileSync } from "node:fs";
import assert from "node:assert/strict";
import vm from "node:vm";

const qml = readFileSync(new URL("../qml/PropertiesPanel.qml", import.meta.url), "utf8");
const source = qml.slice(qml.indexOf("    function conditionMatches("), qml.indexOf("    function send("));
const context = vm.createContext({});
vm.runInContext(source, context);
const values = { weather: "1", enabled: true, mode: 2, inactive: false };
for (const [expression, expected] of [
    ["weather.value == 1", true],
    ["weather.value == 0", false],
    ["enabled.value && (mode.value == 2 || mode.value == 3)", true],
    ["!enabled.value", false],
    ["inactive.value && missing.value", false],
    ["missing.value", true],
    ["[1, 2, 3].includes(mode.value)", true],
    ["[3, 4].includes(mode.value)", false],
    ["unsupported()", true]
]) assert.equal(context.conditionMatches(expression, values), expected, expression);
const rows = context.visibleRows([
    {key: "weather", type: "combo", value: "1"},
    {key: "night", type: "group", condition: "weather.value == 1"},
    {key: "brightness", type: "slider", condition: "weather.value == 1"},
    {key: "day", type: "group", condition: "weather.value == 0"},
    {key: "sun", type: "slider", condition: "weather.value == 0"}
]);
assert.equal(Array.from(rows, r => r.key).join(","), "weather,night,brightness");
console.log("Wallpaper condition and Night visibility tests passed");
