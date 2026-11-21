import QtQuick

// An on/off switch in the shell's control style.
Item {
    id: root
    property bool checked: false
    property string text: ""
    property string hint: ""
    signal toggled(bool checked)
    implicitHeight: Math.max(Ui.s(22), label.implicitHeight + (hintText.visible ? hintText.implicitHeight : 0))
    implicitWidth: track.width + Ui.gap + Math.max(label.implicitWidth, hintText.implicitWidth)
    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.4
    function flip() { checked = !checked; toggled(checked) }
    Keys.onSpacePressed: flip()
    Keys.onReturnPressed: flip()
    Keys.onUpPressed: { const n = nextItemInFocusChain(false); if (n) n.forceActiveFocus() }
    Keys.onDownPressed: { const n = nextItemInFocusChain(true); if (n) n.forceActiveFocus() }

    Rectangle {
        id: track
        width: Ui.s(32); height: Ui.s(18)
        anchors.top: parent.top
        radius: Math.min(height / 2, Math.max(2, Ui.radius))
        color: root.checked ? Ui.accent : Ui.normalFill
        border.width: root.checked ? 0 : 1
        border.color: root.activeFocus || mouse.containsMouse ? Ui.fg : Ui.normalBorder
        Rectangle {
            width: parent.height - Ui.s(6); height: width
            radius: Math.min(width / 2, Math.max(1, Ui.radius))
            y: Ui.s(3)
            x: root.checked ? parent.width - width - Ui.s(3) : Ui.s(3)
            color: root.checked ? Ui.onAccent : Ui.fg
            Behavior on x { NumberAnimation { duration: 120 } }
        }
    }
    Text {
        textFormat: Text.PlainText
        id: label
        anchors.left: track.right
        anchors.leftMargin: Ui.gap
        anchors.verticalCenter: track.verticalCenter
        text: root.text
        font.family: Ui.font
        font.pixelSize: Ui.body
        color: Ui.fg
    }
    Text {
        textFormat: Text.PlainText
        id: hintText
        visible: root.hint !== ""
        anchors.left: label.left
        anchors.top: track.bottom
        anchors.topMargin: Ui.s(2)
        width: Math.max(0, root.width - track.width - Ui.gap)
        wrapMode: Text.Wrap
        text: root.hint
        font.family: Ui.font
        font.pixelSize: Ui.caption
        color: Ui.muted
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.flip()
    }
}
