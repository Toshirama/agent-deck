import QtQuick
import QtQuick.Controls

// A square check in the shell's control style: hairline box, accent fill
// with a check glyph when on.
CheckBox {
    id: root
    padding: 0
    spacing: Ui.gap
    implicitWidth: indicator.width + (text !== "" ? spacing + contentItem.implicitWidth : 0)
    implicitHeight: Math.max(indicator.height, Ui.s(20))
    indicator: Rectangle {
        width: Ui.s(16); height: Ui.s(16)
        anchors.verticalCenter: parent.verticalCenter
        radius: Math.min(Ui.radius, 3)
        color: root.checked ? Ui.accent : root.hovered ? Ui.hoverFill : Ui.normalFill
        border.width: root.checked ? 0 : 1
        border.color: root.hovered ? Ui.fg : Ui.normalBorder
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: root.checked
            text: Ui.iconCheck
            font.family: Ui.font
            font.pixelSize: Ui.bodySmall
            color: Ui.onAccent
        }
    }
    contentItem: Text {
        leftPadding: root.indicator.width + root.spacing
        text: root.text
        font.family: Ui.font
        font.pixelSize: Ui.body
        color: Ui.fg
        verticalAlignment: Text.AlignVCenter
    }
}
