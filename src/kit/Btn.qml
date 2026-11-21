import QtQuick
import QtQuick.Controls

// The one button, painted like the Omarchy shell's: transparent at rest,
// a foreground tint and hairline border on hover, a stronger tint when
// selected, and a small give when pressed. `primary` fills it with the
// accent for the single main action of a view.
Rectangle {
    id: root
    property string text: ""
    property string icon: ""
    property string tooltip: ""
    property bool selected: false
    property bool bordered: false
    property bool primary: false
    property bool danger: false
    property bool compact: false
    // Keyboard cursor of a card: outlined in the active border.
    property bool cursor: false
    property int fontSize: Ui.body
    property color foreground: danger ? Ui.urgent : primary ? Ui.onAccent : Ui.fg
    signal clicked()

    readonly property bool hot: mouse.containsMouse || activeFocus || cursor
    implicitHeight: compact ? Ui.s(24) : Ui.controlHeight
    implicitWidth: row.implicitWidth + (compact && root.text === "" ? Ui.s(10) : Ui.padX * 2)
    radius: Ui.radius
    opacity: enabled ? 1 : 0.4
    activeFocusOnTab: true

    color: primary ? (mouse.pressed ? Qt.darker(Ui.accent, 1.15) : hot ? Qt.lighter(Ui.accent, 1.08) : Ui.accent)
         : mouse.pressed ? Ui.pressedFill
         : hot ? Ui.hoverFill
         : selected ? Ui.selectedFill
         : bordered ? Ui.normalFill : "transparent"
    border.width: cursor ? 2 : primary ? 0 : (hot || bordered) ? 1 : 0
    border.color: cursor ? Ui.activeBorder : hot ? Ui.hoverBorder : Ui.normalBorder
    Behavior on color { ColorAnimation { duration: 120 } }

    scale: mouse.pressed ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.Bezier; easing.bezierCurve: Ui.easeOut } }

    Keys.onReturnPressed: root.clicked()
    Keys.onEnterPressed: root.clicked()
    Keys.onSpacePressed: root.clicked()

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Ui.s(6)
        Text {
            textFormat: Text.PlainText
            visible: root.icon !== ""
            text: root.icon
            font.family: Ui.font
            font.pixelSize: root.fontSize
            color: root.foreground
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            visible: root.text !== ""
            text: root.text
            textFormat: Text.PlainText
            font.family: Ui.font
            font.pixelSize: root.fontSize
            font.bold: root.selected || root.primary
            color: root.selected && !root.primary ? Ui.accent : root.foreground
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        scale: 1 / root.scale
        hoverEnabled: true
        enabled: root.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    Tip { text: root.tooltip; shown: root.tooltip !== "" && mouse.containsMouse }
}
