import QtQuick
import QtQuick.Layouts
import "../kit"

// A short line from agent-deck itself with a few answers, e.g. "Context
// cleared. Clear the chat view as well?" after /clear.
Item {
    id: row
    readonly property bool pending: status === "pending" && options.length > 0
    property var host
    onPendingChanged: register()
    Component.onCompleted: register()
    function register() {
        if (host && pending) host.activeCard = row
        else if (host && host.activeCard === row) host.activeCard = null
    }
    function key(n) { const o = options[n - 1]; if (o) session.choose(index, o.action) }
    function confirm() { key(1) }
    property int cursor: 0
    function move(d) { cursor = Math.max(0, Math.min(options.length - 1, cursor + d)) }
    function activate() { key(cursor + 1) }
    required property int index
    required property string text
    required property string status
    required property var options
    property var session

    width: ListView.view ? ListView.view.width : 400
    height: layout.implicitHeight

    ColumnLayout {
        id: layout
        x: Ui.s(16)
        width: row.width - Ui.s(32)
        spacing: Ui.s(6)
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: Ui.iconInfo + "  " + row.text
            wrapMode: Text.Wrap
            font.family: Ui.font
            font.pixelSize: Ui.bodySmall
            color: Ui.muted
        }
        Text {
            textFormat: Text.PlainText
            visible: row.pending
            text: qsTr("↑↓ choose · Enter confirm · Alt+1… direct")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
        Row {
            visible: row.status === "pending" && row.options.length > 0
            spacing: Ui.gap
            Repeater {
                model: row.options
                delegate: Btn {
                    required property var modelData
                    required property int index
                    text: modelData.label + "  Alt+" + (index + 1)
                    bordered: true
                    compact: true
                    cursor: row.cursor === index
                    fontSize: Ui.bodySmall
                    onClicked: { row.cursor = index; row.session.choose(row.index, modelData.action) }
                }
            }
        }
    }
}
