import QtQuick

// A row in a list, painted like the launcher's: a faint tint under the
// pointer, and the launcher's selected tint with accent text for the
// current item. Content goes inside; `contentColor` tells it what to use.
Rectangle {
    id: root
    property bool selected: false
    // The keyboard cursor of a focused list: outlined in the active border.
    property bool cursor: false
    property string tooltip: ""
    readonly property bool hovered: mouse.containsMouse
    readonly property color contentColor: selected ? Ui.accent : Ui.fg
    signal clicked()
    signal doubleClicked()

    radius: Ui.radius
    color: selected ? Ui.hoverFill : (mouse.containsMouse || cursor) ? Ui.normalFill : "transparent"
    border.width: cursor ? 1 : selected ? 1 : 0
    border.color: cursor ? Ui.activeBorder : Ui.hoverBorder
    Behavior on color { ColorAnimation { duration: 120 } }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
        onDoubleClicked: root.doubleClicked()
    }
    Tip { text: root.tooltip; shown: mouse.containsMouse; delay: 700 }
}
