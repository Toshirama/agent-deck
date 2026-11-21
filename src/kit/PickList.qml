import QtQuick
import QtQuick.Controls

// A keyboard-first list for sheets: Up/Down move, Enter picks, the current
// row is the launcher's selected row. Each entry: { title, detail, value,
// tag }.
ListView {
    id: list
    property var entries: []
    property var chosen               // the value marked as in use
    property int rowHeight: Ui.s(40)
    // ↑ on the first row and ↓ on the last move focus to the neighbours.
    property bool edgeNav: false
    signal picked(var value, int index)
    model: entries
    clip: true
    spacing: 1
    focus: true
    currentIndex: 0
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: Bar {}
    implicitHeight: Math.min(Ui.s(320), contentHeight)
    Keys.onDownPressed: { if (edgeNav && currentIndex >= count - 1) { const n = nextItemInFocusChain(true); if (n) n.forceActiveFocus(); return } currentIndex = Math.min(currentIndex + 1, count - 1); positionViewAtIndex(currentIndex, ListView.Contain) }
    Keys.onUpPressed: { if (edgeNav && currentIndex <= 0) { const n = nextItemInFocusChain(false); if (n) n.forceActiveFocus(); return } currentIndex = Math.max(currentIndex - 1, 0); positionViewAtIndex(currentIndex, ListView.Contain) }
    Keys.onReturnPressed: if (count > 0) picked(entries[currentIndex].value, currentIndex)
    Keys.onEnterPressed: if (count > 0) picked(entries[currentIndex].value, currentIndex)
    function selectValue(v) {
        for (let i = 0; i < entries.length; ++i)
            if (entries[i].value === v) { currentIndex = i; positionViewAtIndex(i, ListView.Contain); return }
    }
    delegate: ListRow {
        id: row
        required property var modelData
        required property int index
        width: ListView.view.width
        height: modelData.detail ? list.rowHeight : Ui.s(28)
        selected: index === list.currentIndex
        onClicked: { list.currentIndex = index; list.forceActiveFocus() }
        onDoubleClicked: list.picked(modelData.value, index)
        Column {
            anchors.verticalCenter: parent.verticalCenter
            x: Ui.s(8)
            width: parent.width - Ui.s(16)
            Row {
                spacing: Ui.gap
                Text {
                    textFormat: Text.PlainText
                    text: (list.chosen !== undefined && row.modelData.value === list.chosen ? Ui.iconCheck + " " : "") + row.modelData.title
                    font.family: Ui.font
                    font.pixelSize: Ui.body
                    font.bold: row.selected
                    color: row.contentColor
                }
                Text {
                    textFormat: Text.PlainText
                    visible: !!row.modelData.tag
                    text: row.modelData.tag || ""
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    color: Ui.muted
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            Text {
                textFormat: Text.PlainText
                visible: !!row.modelData.detail
                width: parent.width
                elide: Text.ElideRight
                text: row.modelData.detail || ""
                font.family: Ui.font
                font.pixelSize: Ui.caption
                color: Ui.muted
            }
        }
    }
}
