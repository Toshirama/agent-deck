import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../kit"

// Saved sessions, grouped by project. Collapses to a slim rail that keeps
// the toggle button reachable instead of disappearing completely.
DeckPane {
    id: chats
    property bool collapsed: false
    readonly property int railWidth: Ui.s(40)
    property string currentSessionId: ""

    signal sessionActivated(var session)
    signal newSessionRequested()
    signal trashRequested(var session)
    function focusList() {
        if (collapsed)
            collapsed = false
        list.forceActiveFocus()
    }

    title: collapsed ? "" : qsTr("Chats")
    shortcut: "Ctrl+1"
    headerMargin: collapsed ? Ui.s(4) : Ui.rowPadX

    actions: [
        Btn {
            visible: !chats.collapsed
            icon: Ui.iconPlus
            compact: true
            tooltip: qsTr("New session") + "  Ctrl+N"
            onClicked: chats.newSessionRequested()
        },
        Btn {
            icon: chats.collapsed ? Ui.iconRight : Ui.iconLeft
            compact: true
            tooltip: (chats.collapsed ? qsTr("Expand") : qsTr("Collapse")) + "  Ctrl+B"
            onClicked: chats.collapsed = !chats.collapsed
        }
    ]

    ColumnLayout {
        anchors.fill: parent
        visible: !chats.collapsed
        spacing: 0

        Field {
            id: search
            Layout.fillWidth: true
            Layout.margins: Ui.gap
            hint: Ui.iconSearch + "  " + qsTr("Search")
            onTextChanged: sessions.filter = text
            Keys.onEscapePressed: { if (text !== "") text = ""; else list.forceActiveFocus() }
            Keys.onDownPressed: list.forceActiveFocus()
            Keys.onReturnPressed: { list.forceActiveFocus(); if (list.count > 0) chats.sessionActivated(sessions.get(list.currentIndex)) }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: Ui.s(4)
            Layout.rightMargin: Ui.s(4)
            clip: true
            model: sessions
            spacing: 1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}

            // ↑↓ move, Enter opens, / searches, N new, K forks, Del moves to trash.
            Keys.onReturnPressed: if (count > 0) chats.sessionActivated(sessions.get(currentIndex))
            Keys.onDeletePressed: if (count > 0) chats.trashRequested(sessions.get(currentIndex))
            Keys.onPressed: event => {
                if (event.text === "/") { search.forceActiveFocus(); event.accepted = true }
                else if (event.key === Qt.Key_N && !event.modifiers) { chats.newSessionRequested(); event.accepted = true }
                else if (event.key === Qt.Key_K && !event.modifiers && count > 0) { deck.fork(sessions.get(currentIndex)); event.accepted = true }
            }
            highlightFollowsCurrentItem: true
            section.property: "projectPath"
            section.criteria: ViewSection.FullString
            section.delegate: Item {
                required property string section
                width: ListView.view.width
                height: Ui.s(28)
                SectionHeader {
                    anchors.left: parent.left
                    anchors.leftMargin: Ui.s(8)
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Ui.s(4)
                    width: parent.width - Ui.s(16)
                    elide: Text.ElideMiddle
                    text: section === "" ? qsTr("Unknown project") : section.replace(/^\/home\/[^\/]+/, "~")
                }
            }

            delegate: ListRow {
                id: row
                required property int index
                required property string sessionId
                required property string title
                required property string age
                required property bool active
                required property string lastPrompt
                readonly property bool live: active || deck.runningIds.indexOf(sessionId) >= 0

                width: ListView.view.width
                height: Ui.s(32)
                selected: sessionId === chats.currentSessionId
                cursor: ListView.view.activeFocus && ListView.isCurrentItem
                onClicked: chats.sessionActivated(sessions.get(index))
                tooltip: lastPrompt.length > 300 ? lastPrompt.slice(0, 300) + "…" : lastPrompt

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Ui.s(8)
                    anchors.rightMargin: Ui.s(8)
                    spacing: Ui.gap
                    Rectangle {
                        Layout.preferredWidth: Ui.s(6)
                        Layout.preferredHeight: Ui.s(6)
                        radius: width / 2
                        color: row.live ? Ui.accent : "transparent"
                        border.width: 1
                        border.color: row.live ? Ui.accent : Ui.hoverBorder
                    }
                    Text {
                        Layout.fillWidth: true
                        text: row.title
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.family: Ui.font
                        font.pixelSize: Ui.body
                        font.bold: row.selected
                        color: row.contentColor
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: !row.hovered
                        text: row.age
                        font.family: Ui.font
                        font.pixelSize: Ui.caption
                        color: Ui.muted
                    }
                    Btn {
                        visible: row.hovered
                        icon: Ui.iconFork
                        compact: true
                        fontSize: Ui.caption
                        tooltip: qsTr("Fork this chat")
                        onClicked: deck.fork(sessions.get(row.index))
                    }
                    Btn {
                        visible: row.hovered
                        icon: Ui.iconTrash
                        compact: true
                        fontSize: Ui.caption
                        tooltip: qsTr("Move to trash")
                        onClicked: chats.trashRequested(sessions.get(row.index))
                    }
                }
            }

            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: list.count === 0
                text: sessions.scanning ? qsTr("Reading sessions…")
                    : sessions.filter !== "" ? qsTr("No matching chats.") : qsTr("No saved chats yet.")
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }
    }

    // On the rail, the active sessions stay visible as dots.
    Column {
        visible: chats.collapsed
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Ui.s(12)
        spacing: Ui.gap
        Repeater {
            model: sessions
            delegate: Rectangle {
                required property bool active
                required property string sessionId
                visible: active || deck.runningIds.indexOf(sessionId) >= 0
                width: Ui.s(8); height: width; radius: width / 2
                color: sessionId === chats.currentSessionId ? Ui.accent : Ui.fg
            }
        }
    }
}
