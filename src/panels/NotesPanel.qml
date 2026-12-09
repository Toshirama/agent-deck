import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../kit"

// The user's notes on what comes next, kept per session and saved as you
// type. "Add to message" copies them into the chat box for the agent.
DeckPane {
    id: pane
    readonly property bool empty: notes.text.trim() === "" && !editor.activeFocus
    signal insertRequested(string text)

    signal projectRequested()
    readonly property string root: notes.projectRoot
    onChipClicked: projectRequested()
    chip: "\u2022 " + (root === "" ? qsTr("this chat only") : root.split("/").filter(Boolean).pop() || root)
    title: qsTr("Next steps")
    shortcut: "Ctrl+3"
    detail: notes.sessionId === "" ? "" : notes.saved ? qsTr("saved") : qsTr("saving…")

    actions: [
        Btn {
            visible: notes.text.trim() !== ""
            icon: Ui.iconInsert
            text: qsTr("Add to message")
            compact: true
            fontSize: Ui.bodySmall
            tooltip: qsTr("Copy these notes into the message box")
            onClicked: pane.insertRequested(qsTr("My notes on the next steps:") + "\n" + notes.text.trim())
        }
    ]

    function focusEditor() {
        editor.forceActiveFocus()
        editor.cursorPosition = editor.length
    }

    ScrollView {
        anchors.fill: parent
        anchors.margins: Ui.s(4)
        ScrollBar.vertical: Bar {}
        TextArea {
            id: editor
            enabled: notes.sessionId !== ""
            text: notes.text
            onTextChanged: if (text !== notes.text) notes.text = text
            wrapMode: TextArea.Wrap
            font.family: Ui.font
            font.pixelSize: Ui.body
            color: Ui.fg
            selectionColor: Qt.alpha(Ui.accent, 0.45)
            leftPadding: Ui.s(8); rightPadding: Ui.s(8)
            topPadding: Ui.s(6); bottomPadding: Ui.s(6)
            placeholderText: notes.sessionId === "" ? qsTr("Open a chat to keep notes for it.")
                                                  : qsTr("Notes for the next steps…")
            placeholderTextColor: Ui.muted
            background: Rectangle {
                radius: Ui.radius
                color: editor.activeFocus ? Ui.normalFill : "transparent"
                border.width: editor.activeFocus ? 1 : 0
                border.color: Ui.activeBorder
            }
            Keys.onEscapePressed: { notes.save(); editor.focus = false }
        }
    }
}
