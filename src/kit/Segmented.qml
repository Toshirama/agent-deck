import QtQuick

// A row of mutually exclusive choices (model, permission mode), like the
// shell's button groups. Tab focuses it; ←/→ change the choice.
FocusScope {
    id: root
    property var options: []      // [{ text, value }]
    property var value
    signal picked(var value)
    activeFocusOnTab: true
    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    function step(d) {
        const at = options.findIndex(o => o.value === value)
        const next = options[Math.max(0, Math.min(options.length - 1, (at < 0 ? 0 : at) + d))]
        if (next && next.value !== value) { value = next.value; picked(next.value) }
    }
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    // ↑/↓ walk through the stacked controls of a sheet.
    Keys.onUpPressed: { const n = nextItemInFocusChain(false); if (n) n.forceActiveFocus() }
    Keys.onDownPressed: { const n = nextItemInFocusChain(true); if (n) n.forceActiveFocus() }
    Row {
        id: row
        spacing: Ui.s(4)
        Repeater {
            model: root.options
            delegate: Btn {
                required property var modelData
                text: modelData.text
                bordered: true
                activeFocusOnTab: false
                selected: root.value === modelData.value
                border.color: root.activeFocus && selected ? Ui.activeBorder : hot ? Ui.hoverBorder : Ui.normalBorder
                onClicked: { root.value = modelData.value; root.picked(modelData.value); root.forceActiveFocus() }
            }
        }
    }
}
