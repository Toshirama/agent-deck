import QtQuick
import QtQuick.Controls

// A one-line input: a faint fill and hairline border at rest, the accent
// border while typing, like the lock screen's field.
TextField {
    id: root
    property string hint: ""
    implicitHeight: Ui.controlHeight + Ui.s(2)
    leftPadding: Ui.padX
    rightPadding: Ui.padX
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    font.family: Ui.font
    font.pixelSize: Ui.body
    color: Ui.fg
    selectionColor: Qt.alpha(Ui.accent, 0.45)
    selectedTextColor: Ui.fg
    placeholderText: hint
    // In a stack of controls ↑/↓ move focus to the neighbours.
    property bool vertNav: false
    Keys.onUpPressed: event => { if (vertNav) { const n = nextItemInFocusChain(false); if (n) n.forceActiveFocus() } else event.accepted = false }
    Keys.onDownPressed: event => { if (vertNav) { const n = nextItemInFocusChain(true); if (n) n.forceActiveFocus() } else event.accepted = false }
    placeholderTextColor: Ui.muted
    background: Rectangle {
        radius: Ui.radius
        color: Ui.normalFill
        border.width: 1
        border.color: root.activeFocus ? Ui.activeBorder : root.hovered ? Ui.normalBorder : Ui.hoverBorder
        Behavior on border.color { ColorAnimation { duration: 120 } }
    }
}
