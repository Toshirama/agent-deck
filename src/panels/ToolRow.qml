import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../kit"

// A tool call as one line; clicking shows its input and output.
Item {
    id: row
    required property string text
    required property string toolName
    required property string detail
    required property string result
    required property string status
    // Ctrl+O flips every row (the list's allExpanded); a click flips one.
    property bool flipped: false
    readonly property bool expanded: (ListView.view && ListView.view.allExpanded) !== flipped

    width: ListView.view ? ListView.view.width : 400
    height: column.implicitHeight

    ColumnLayout {
        id: column
        x: Ui.s(10)
        width: row.width - Ui.s(20)
        spacing: Ui.s(4)

        ListRow {
            id: header
            Layout.fillWidth: true
            Layout.preferredHeight: Ui.s(24)
            onClicked: row.flipped = !row.flipped

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Ui.s(6)
                anchors.rightMargin: Ui.s(6)
                spacing: Ui.gap
                // A spinner while the tool runs, then a still result icon.
                // Separate items, so the icon never inherits the spinner's
                // angle at the moment the tool finished.
                Item {
                    // A fixed slot, so the tool names line up whatever the icon.
                    Layout.preferredWidth: Ui.s(12)
                    Layout.preferredHeight: statusIcon.implicitHeight
                    Spinner {
                        anchors.centerIn: parent
                        visible: row.status === "running"
                        font.pixelSize: Ui.caption
                    }
                    Text {
                        textFormat: Text.PlainText
                        id: statusIcon
                        anchors.centerIn: parent
                        visible: row.status !== "running"
                        text: row.status === "error" ? Ui.iconClose
                            : row.status === "stopped" ? Ui.iconStop : Ui.iconCheck
                        font.family: Ui.font
                        font.pixelSize: Ui.caption
                        color: row.status === "error" ? Ui.urgent : Ui.muted
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    text: row.toolName.replace(/^mcp__(.+?)__/, "$1 › ")
                    font.family: Ui.font
                    font.pixelSize: Ui.bodySmall
                    font.bold: true
                    color: Ui.fg
                }
                Text {
                    Layout.fillWidth: true
                    text: row.text
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.family: Ui.font
                    font.pixelSize: Ui.bodySmall
                    color: Ui.muted
                }
                Text {
                    textFormat: Text.PlainText
                    text: row.expanded ? "" : Ui.iconRight
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    color: header.hovered ? Ui.fg : Ui.muted
                }
            }
        }

        Rectangle {
            visible: row.expanded
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Ui.s(320), details.implicitHeight + Ui.s(16))
            color: Ui.normalFill
            radius: Ui.radius
            border.width: 1
            border.color: Ui.rule
            ScrollView {
                anchors.fill: parent
                anchors.margins: Ui.s(8)
                ScrollBar.vertical: Bar {}
                TextEdit {
                    id: details
                    readOnly: true
                    selectByMouse: true
                    wrapMode: Text.WrapAnywhere
                    width: column.width - Ui.s(16)
                    font.family: Ui.font
                    font.pixelSize: Ui.bodySmall
                    color: Ui.fg
                    selectionColor: Qt.alpha(Ui.accent, 0.45)
                    text: row.detail + (row.result !== "" ? "\n\n── " + qsTr("Output") + " ──\n" + row.result : "")
                }
            }
        }
    }
}
