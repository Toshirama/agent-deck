import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../kit"

// Things the user has to do, put there by the agents (or by the user).
// Checking one off tells the agent on its next turn. With nothing open the
// panel shrinks to its header, so the chat gets the room.
DeckPane {
    id: pane
    property bool adding: false
    property bool showDone: false
    property bool collapsed: false
    signal collapseToggled()
    readonly property bool compact: tasks.openCount === 0 && !adding && !showDone

    signal projectRequested()
    readonly property string root: tasks.projectRoot
    onChipClicked: projectRequested()
    chip: "\u2022 " + (root === "" ? qsTr("this chat only") : root.split("/").filter(Boolean).pop() || root)
    title: qsTr("Tasks for you")
    shortcut: "Ctrl+2"
    function focusList() { list.forceActiveFocus() }
    // Ctrl+T / the + button: open the new-task field.
    function startAdding() {
        if (tasks.project === "")
            return
        pane.adding = true
        field.forceActiveFocus()
    }
    detail: tasks.openCount > 0 ? qsTr("%n open", "", tasks.openCount) : ""

    actions: [
        Btn {
            visible: tasks.count > tasks.openCount
            text: pane.showDone ? qsTr("Hide done") : qsTr("Show done (%1)").arg(tasks.count - tasks.openCount)
            compact: true
            fontSize: Ui.bodySmall
            onClicked: pane.showDone = !pane.showDone
        },
        Btn {
            enabled: tasks.project !== ""
            icon: Ui.iconPlus
            compact: true
            tooltip: qsTr("Add a task (Ctrl+T)")
            onClicked: pane.startAdding()
        },
        Btn {
            icon: pane.collapsed ? "\uf078" : "\uf077"
            compact: true
            tooltip: (pane.collapsed ? qsTr("Expand") : qsTr("Collapse")) + "  Ctrl+Shift+T"
            onClicked: pane.collapseToggled()
        }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Field {
            id: field
            visible: pane.adding
            Layout.fillWidth: true
            Layout.margins: Ui.gap
            hint: qsTr("New task — Enter adds, Esc cancels")
            onAccepted: { tasks.add(text); text = ""; pane.adding = false; list.forceActiveFocus() }
            Keys.onEscapePressed: { text = ""; pane.adding = false; list.forceActiveFocus() }
            onActiveFocusChanged: if (!activeFocus && text === "") pane.adding = false
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Ui.s(4)
            clip: true
            model: tasks
            spacing: 1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}

            // ↑↓ move, Space ticks off, Del removes, A adds.
            Keys.onSpacePressed: if (currentItem) tasks.setDone(currentItem.taskId, !currentItem.done)
            Keys.onDeletePressed: if (currentItem) tasks.remove(currentItem.taskId)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_A && !event.modifiers) { pane.adding = true; field.forceActiveFocus(); event.accepted = true }
            }
            delegate: ListRow {
                id: row
                cursor: ListView.view.activeFocus && ListView.isCurrentItem
                required property string taskId
                required property string title
                required property string detail
                required property bool done
                required property string source
                visible: !done || pane.showDone
                width: ListView.view.width
                height: visible ? Math.max(Ui.s(34), content.implicitHeight + Ui.s(12)) : 0
                onClicked: tasks.setDone(taskId, !done)

                RowLayout {
                    id: content
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: Ui.s(8)
                    anchors.rightMargin: Ui.s(6)
                    spacing: Ui.gap

                    Check {
                        checked: row.done
                        onToggled: tasks.setDone(row.taskId, checked)
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            Layout.fillWidth: true
                            text: row.title
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font.family: Ui.font
                            font.pixelSize: Ui.body
                            font.strikeout: row.done
                            color: row.done ? Ui.muted : Ui.fg
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: row.detail !== ""
                            text: row.detail
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font.family: Ui.font
                            font.pixelSize: Ui.bodySmall
                            color: Ui.muted
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: row.source === "agent" && !row.hovered
                        text: qsTr("from Claude")
                        font.family: Ui.font
                        font.pixelSize: Ui.caption
                        color: Ui.muted
                    }
                    Btn {
                        visible: row.hovered
                        icon: Ui.iconTrash
                        compact: true
                        fontSize: Ui.bodySmall
                        tooltip: qsTr("Remove")
                        onClicked: tasks.remove(row.taskId)
                    }
                }
            }

            Text {
                textFormat: Text.PlainText
                anchors.top: parent.top
                anchors.topMargin: Ui.s(6)
                anchors.horizontalCenter: parent.horizontalCenter
                visible: tasks.openCount === 0 && !pane.showDone
                text: qsTr("Nothing to do right now.")
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }
    }
}
