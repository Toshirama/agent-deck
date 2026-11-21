import QtQuick
import QtQuick.Controls

// A thin scrollbar that stays out of the way until it is needed.
ScrollBar {
    id: root
    padding: 2
    minimumSize: 0.08
    contentItem: Rectangle {
        implicitWidth: root.orientation === Qt.Vertical ? 4 : 30
        implicitHeight: root.orientation === Qt.Vertical ? 30 : 4
        radius: 2
        color: root.pressed ? Ui.fg : root.hovered ? Ui.normalBorder : Ui.hoverBorder
        opacity: root.policy === ScrollBar.AlwaysOn || root.active || root.hovered ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }
}
