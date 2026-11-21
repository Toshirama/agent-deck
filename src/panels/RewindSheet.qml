import QtQuick
import QtQuick.Layouts
import "../kit"

// Esc Esc (and "Undo…" in Changed files): go back to before one of your
// messages. Restore the conversation (the message comes back into the box to
// edit), the files the agents changed since, or both, or fork from there.
Sheet {
    id: sheet
    property var session: deck.current
    property bool codeFirst: false          // opened from Changed files
    property var points: []
    property int current: 0
    property string preview: ""
    signal restored(string text)

    title: codeFirst ? qsTr("Undo file changes") : qsTr("Rewind")
    width: Math.min(Ui.s(760), parent ? parent.width - Ui.s(40) : Ui.s(760))

    function openFor(code) {
        if (!session)
            return
        codeFirst = code
        points = session.checkpoints()
        current = 0
        open()
        list.forceActiveFocus()
        ask()
    }
    function uuid() { return points.length > 0 ? points[current].uuid : "" }
    function ask() {
        preview = points.length > 0 ? qsTr("Checking which files would change…") : ""
        if (points.length > 0)
            session.previewRewind(uuid())
    }
    function restore(conversation, code) {
        const id = uuid()
        if (id === "")
            return
        if (code)
            session.rewindFiles(id)
        if (conversation)
            restored(session.rewindConversation(id))
        close()
    }

    Connections {
        target: sheet.session
        function onRewindPreview(uuid, canRewind, files, insertions, deletions, error) {
            if (uuid !== sheet.uuid())
                return
            sheet.preview = error !== "" ? qsTr("Files can't be restored here: %1").arg(error)
                : !canRewind ? qsTr("Files can't be restored to this point.")
                : files.length === 0 ? qsTr("No file changes since this message.")
                : qsTr("Restoring files changes %n file(s)", "", files.length) + "  (+" + insertions + " −" + deletions + ")\n"
                  + files.map(f => "  " + f.replace(sheet.session.projectPath + "/", "")).slice(0, 6).join("\n")
                  + (files.length > 6 ? "\n  …" : "")
        }
    }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)

        SectionHeader { text: qsTr("Go back to before…") }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Ui.s(280), Math.max(Ui.s(40), contentHeight))
            clip: true
            spacing: 1
            model: sheet.points
            focus: true
            Keys.onDownPressed: { sheet.current = Math.min(sheet.current + 1, sheet.points.length - 1); positionViewAtIndex(sheet.current, ListView.Contain); sheet.ask() }
            Keys.onUpPressed: { sheet.current = Math.max(sheet.current - 1, 0); positionViewAtIndex(sheet.current, ListView.Contain); sheet.ask() }
            Keys.onReturnPressed: sheet.restore(!sheet.codeFirst, sheet.codeFirst)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_C) { sheet.restore(true, false); event.accepted = true }
                else if (event.key === Qt.Key_F) { sheet.restore(false, true); event.accepted = true }
                else if (event.key === Qt.Key_B) { sheet.restore(true, true); event.accepted = true }
                else if (event.key === Qt.Key_K) { deck.forkCurrent(sheet.uuid()); sheet.close(); event.accepted = true }
            }
            delegate: ListRow {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: Ui.s(28)
                selected: index === sheet.current
                onClicked: { sheet.current = index; sheet.ask() }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    x: Ui.s(8)
                    width: parent.width - Ui.s(16)
                    elide: Text.ElideRight
                    text: modelData.text.replace(/\s+/g, " ")
                    font.family: Ui.font
                    font.pixelSize: Ui.body
                    color: parent.contentColor
                }
            }
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: sheet.points.length === 0
                text: qsTr("No messages to go back to yet.")
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }

        Text {
            textFormat: Text.PlainText
            visible: sheet.preview !== ""
            Layout.fillWidth: true
            text: sheet.preview
            wrapMode: Text.Wrap
            font.family: Ui.font
            font.pixelSize: Ui.bodySmall
            color: Ui.muted
        }

        Flow {
            Layout.fillWidth: true
            spacing: Ui.gap
            enabled: sheet.points.length > 0
            Btn { text: qsTr("Conversation") + "  C"; primary: !sheet.codeFirst; bordered: true
                  tooltip: qsTr("Forget this message and everything after it; the message comes back into the box")
                  onClicked: sheet.restore(true, false) }
            Btn { text: qsTr("Files") + "  F"; primary: sheet.codeFirst; bordered: true
                  tooltip: qsTr("Put the files the agents changed since this message back as they were")
                  onClicked: sheet.restore(false, true) }
            Btn { text: qsTr("Both") + "  B"; bordered: true; onClicked: sheet.restore(true, true) }
            Btn { text: qsTr("Fork from here") + "  K"; bordered: true
                  tooltip: qsTr("A new chat that starts from before this message; this one stays as it is")
                  onClicked: { deck.forkCurrent(sheet.uuid()); sheet.close() } }
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: qsTr("↑↓ choose · Enter %1 · Esc close").arg(sheet.codeFirst ? qsTr("restores files") : qsTr("restores the conversation"))
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
