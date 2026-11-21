import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../kit"

// Files the session's agents changed. Selecting one moves the list up into a
// short strip and shows the file's diff below it; Back returns to the list.
DeckPane {
    id: pane
    readonly property bool showingDiff: changes.selected !== ""
    title: qsTr("Changed files")
    shortcut: "Ctrl+6"
    function focusList() {
        if (list.currentIndex < 0 && list.count > 0)
            list.currentIndex = 0   // so Enter works without moving first
        list.forceActiveFocus()
    }
    detail: changes.count > 0 ? qsTr("%n file(s)", "", changes.count) : ""

    signal undoRequested()
    actions: [
        Btn {
            visible: changes.count > 0 && !pane.showingDiff
            icon: Ui.iconUndo
            text: qsTr("Undo…")
            compact: true
            fontSize: Ui.bodySmall
            tooltip: qsTr("Restore files to before one of your messages")
            onClicked: pane.undoRequested()
        },
        Btn {
            visible: pane.showingDiff
            icon: Ui.iconBack
            text: qsTr("Back")
            compact: true
            fontSize: Ui.bodySmall
            tooltip: qsTr("Esc or Backspace")
            onClicked: { changes.select(""); list.forceActiveFocus() }
        }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: !pane.showingDiff
            Layout.preferredHeight: pane.showingDiff ? Math.min(contentHeight + Ui.s(8), 3 * Ui.s(38) + Ui.s(8)) : -1
            Layout.margins: Ui.s(4)
            Behavior on Layout.preferredHeight { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            clip: true
            model: changes
            spacing: 1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            // Keep the selected file in view when the list shrinks to a strip.
            Connections {
                target: changes
                function onSelectedChanged() {
                    const i = changes.indexOf(changes.selected)
                    if (i >= 0) Qt.callLater(() => list.positionViewAtIndex(i, ListView.Beginning))
                }
            }

            // ↑↓ move, Enter shows the diff (then ↑↓ PgUp PgDn scroll it), O opens
            // the file, U undoes changes, Esc or Backspace goes back.
            Keys.onReturnPressed: if (currentItem) { changes.select(currentItem.path); diff.forceActiveFocus() }
            Keys.onEscapePressed: changes.select("")
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Backspace && !event.modifiers) { changes.select(""); event.accepted = true }
                else if (event.key === Qt.Key_O && !event.modifiers && currentItem) { changes.openInEditor(currentItem.path); event.accepted = true }
                else if (event.key === Qt.Key_U && !event.modifiers) { pane.undoRequested(); event.accepted = true }
            }
            delegate: ListRow {
                id: row
                cursor: ListView.view.activeFocus && ListView.isCurrentItem
                required property int index
                required property string path
                required property string name
                required property string dir
                required property string agent
                required property int added
                required property int removed
                required property string status

                width: ListView.view.width
                height: Ui.s(38)
                selected: path === changes.selected
                opacity: status === "unchanged" ? 0.5 : 1
                // The diff takes the keys, so Esc / Backspace lead back here.
                onClicked: { ListView.view.currentIndex = index; changes.select(path); diff.forceActiveFocus() }
                onDoubleClicked: changes.openInEditor(path)
                tooltip: path + "\n" + qsTr("Last changed by %1").arg(agent) + "\n" + qsTr("Double-click to open")

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Ui.s(8)
                    anchors.rightMargin: Ui.s(8)
                    spacing: Ui.gap
                    Text {
                        textFormat: Text.PlainText
                        text: row.status === "new" ? "A" : row.status === "deleted" ? "D" : "M"
                        font.family: Ui.font
                        font.pixelSize: Ui.bodySmall
                        font.bold: true
                        color: row.status === "new" ? Ui.ok : row.status === "deleted" ? Ui.urgent : Ui.warn
                        Layout.preferredWidth: Ui.s(12)
                    }
                    Column {
                        Layout.fillWidth: true
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width
                            text: row.name
                            elide: Text.ElideMiddle
                            font.family: Ui.font
                            font.pixelSize: Ui.body
                            font.bold: row.selected
                            color: row.contentColor
                        }
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width
                            text: row.dir
                            elide: Text.ElideMiddle
                            font.family: Ui.font
                            font.pixelSize: Ui.caption
                            color: Ui.muted
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: row.added > 0
                        text: "+" + row.added
                        font.family: Ui.font
                        font.pixelSize: Ui.bodySmall
                        color: Ui.ok
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: row.removed > 0
                        text: "−" + row.removed
                        font.family: Ui.font
                        font.pixelSize: Ui.bodySmall
                        color: Ui.urgent
                    }
                }
            }

            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                width: parent.width - Ui.s(32)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: list.count === 0
                text: deck.current ? qsTr("No files changed in this session yet.") : qsTr("Open a chat to see the files it changed.")
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }

        Rule {
            visible: pane.showingDiff
            Layout.fillWidth: true
        }

        ListView {
            id: diff
            visible: pane.showingDiff
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: pane.showingDiff ? changes.diffLines : []
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.AutoFlickIfNeeded
            contentWidth: Math.max(width, widest + Ui.s(64))
            property real widest: 0
            ScrollBar.vertical: Bar {}
            ScrollBar.horizontal: Bar {}
            onModelChanged: { widest = 0; positionViewAtBeginning() }
            Keys.onUpPressed: contentY = Math.max(0, contentY - Ui.s(18))
            Keys.onDownPressed: contentY = Math.min(Math.max(0, contentHeight - height), contentY + Ui.s(18))
            Keys.onPressed: event => {
                if (event.key === Qt.Key_PageDown) { contentY = Math.min(Math.max(0, contentHeight - height), contentY + height * 0.9); event.accepted = true }
                else if (event.key === Qt.Key_PageUp) { contentY = Math.max(0, contentY - height * 0.9); event.accepted = true }
                else if (event.key === Qt.Key_Left) { contentX = Math.max(0, contentX - Ui.s(60)); event.accepted = true }
                else if (event.key === Qt.Key_Right) { contentX = Math.min(Math.max(0, contentWidth - width), contentX + Ui.s(60)); event.accepted = true }
                else if (event.key === Qt.Key_Escape || (event.key === Qt.Key_Backspace && !event.modifiers)) {
                    changes.select(""); list.forceActiveFocus(); event.accepted = true
                }
            }

            delegate: Rectangle {
                required property var modelData
                readonly property string kind: modelData.kind
                width: ListView.view.contentWidth
                height: line.implicitHeight + 2
                color: kind === "add" ? Qt.alpha(Ui.ok, 0.12)
                     : kind === "remove" ? Qt.alpha(Ui.urgent, 0.12)
                     : kind === "hunk" ? Ui.normalFill : "transparent"
                Text {
                    textFormat: Text.PlainText
                    width: Ui.s(44)
                    horizontalAlignment: Text.AlignRight
                    text: modelData.number || ""
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    color: Ui.muted
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    id: line
                    x: Ui.s(52)
                    text: modelData.text
                    textFormat: Text.PlainText
                    font.family: Ui.font
                    font.pixelSize: Ui.bodySmall
                    color: kind === "hunk" || kind === "info" ? Ui.muted
                         : kind === "add" ? Ui.ok
                         : kind === "remove" ? Ui.urgent : Ui.fg
                    Component.onCompleted: if (implicitWidth > diff.widest) diff.widest = implicitWidth
                }
            }
        }
    }
}
