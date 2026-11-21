import QtQuick
import "../kit"

// Thinking, as the terminal shows it: a dim line, with the model's own
// progress note when it wrote one, else just how much it thought.
Item {
    id: row
    required property string text
    required property string detail
    required property string status
    property bool expanded: false
    readonly property string tokens: detail !== "" ? " (~" + detail + " " + qsTr("tokens") + ")" : ""

    width: ListView.view ? ListView.view.width : 400
    height: line.implicitHeight

    Text {
        id: line
        x: Ui.s(16)
        width: row.width - Ui.s(32)
        wrapMode: row.expanded ? Text.Wrap : Text.NoWrap
        elide: row.expanded ? Text.ElideNone : Text.ElideRight
        textFormat: Text.PlainText
        font.family: Ui.font
        font.pixelSize: Ui.bodySmall
        font.italic: true
        color: Ui.muted
        text: "∴ " + (row.status === "running" ? qsTr("thinking…") : qsTr("thought")) + row.tokens
              + (row.text !== "" ? "  " + row.text : "")
    }
    MouseArea {
        anchors.fill: parent
        enabled: row.text.length > 80
        cursorShape: Qt.PointingHandCursor
        onClicked: row.expanded = !row.expanded
    }
}
