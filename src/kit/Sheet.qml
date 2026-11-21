import QtQuick
import QtQuick.Controls

// A centred modal surface, drawn like the shell's popups: theme background,
// a 1px border in Hyprland's active border colour, and a dimmed backdrop.
Popup {
    id: root
    property string title: ""
    default property alias content: body.data
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: Ui.panelPadding
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle { color: Qt.alpha(Ui.bg, 0.5) }
    background: Rectangle {
        color: Ui.bg
        radius: Ui.radius
        border.width: 1
        border.color: Ui.activeBorder
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }

    contentItem: Column {
        spacing: Ui.s(14)
        Text {
            textFormat: Text.PlainText
            visible: root.title !== ""
            text: root.title
            font.family: Ui.font
            font.pixelSize: Ui.title
            font.bold: true
            color: Ui.fg
        }
        Item {
            id: body
            implicitWidth: childrenRect.width
            implicitHeight: childrenRect.height
        }
    }
}
