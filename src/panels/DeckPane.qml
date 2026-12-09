import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import "../kit"

// One titled section of the window. Children go into the body below the
// header; `actions` go to the right of the title. Every pane shares the one
// theme background and is set off from its neighbours by hairline rules,
// as the shell's panels are.
Rectangle {
    id: pane
    property string title
    property string detail: ""        // dim text after the title
    property string chip: ""          // clickable dim text right after the title
    signal chipClicked()
    property alias actions: actionRow.data
    default property alias content: body.data
    property bool showHeader: true
    property int headerMargin: Ui.rowPadX
    property string shortcut: ""       // e.g. "Ctrl+2", shown dimly in the header
    // True while keyboard focus is anywhere inside this pane.
    readonly property bool hasFocus: {
        let item = Window.activeFocusItem
        while (item) {
            if (item === pane)
                return true
            item = item.parent
        }
        return false
    }
    signal focusRequested()

    color: Ui.bg
    clip: true

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            visible: pane.showHeader
            Layout.fillWidth: true
            Layout.preferredHeight: Ui.headerHeight
            Layout.leftMargin: pane.headerMargin
            Layout.rightMargin: Math.min(Ui.s(6), pane.headerMargin)
            spacing: Ui.s(6)

            Text {
                text: pane.title
                textFormat: Text.PlainText
                font.family: Ui.font
                font.pixelSize: Ui.body
                font.bold: true
                color: pane.hasFocus ? Ui.accent : Ui.fg
                elide: Text.ElideRight
                // The title keeps its width; the dim detail gives way first.
                Layout.fillWidth: false
                Layout.maximumWidth: Math.max(Ui.s(60), pane.width - actionRow.width - Ui.s(40))
            }
            Text {
                visible: pane.chip !== ""
                text: pane.chip
                textFormat: Text.PlainText
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: chipMouse.containsMouse ? Ui.accent : Ui.muted
                elide: Text.ElideRight
                Layout.maximumWidth: Ui.s(140)
                MouseArea {
                    id: chipMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: pane.chipClicked()
                }
            }
            Text {
                visible: pane.detail !== ""
                text: pane.detail
                textFormat: Text.PlainText
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.muted
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Item { visible: pane.detail === ""; Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                visible: pane.shortcut !== "" && pane.width > Ui.s(260)
                text: pane.shortcut
                font.family: Ui.font
                font.pixelSize: Ui.caption
                color: pane.hasFocus ? Ui.accent : Qt.alpha(Ui.muted, 0.6)
            }
            Row { id: actionRow; spacing: Ui.s(2) }
        }
        Rule {
            visible: pane.showHeader
            Layout.fillWidth: true
        }
        Item {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
