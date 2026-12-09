import QtQuick
import QtQuick.Layouts
import "../kit"

// A tool waiting for permission, framed like the system's polkit prompt.
// Answering sends the decision to the agent.
Item {
    id: card
    required property int index
    required property string text
    required property string toolName
    required property string detail
    required property string status
    required property string result
    required property bool canAlways
    property var session
    property var host
    // Registers as the card Alt+1…9 answer while it waits.
    onPendingChanged: register()
    Component.onCompleted: register()
    function register() {
        if (host && pending) host.activeCard = card
        else if (host && host.activeCard === card) host.activeCard = null
    }
    function key(n) {
        if (isAttach) {
            if (n === 1) loadProject()
            else if (n === 2) session.respond(index, "deny")
        } else if (isPlan) {
            const d = ["plan:auto", "plan:acceptEdits", "plan:default", "deny"][n - 1]
            if (d) session.respond(index, d)
        } else if (n === 1) session.respond(index, "allow")
        else if (n === 2 && canAlways) session.respond(index, "always")
        else if (n === 2 || n === 3) session.respond(index, "deny")
    }
    // Notes are saved first, then the chat joins the project, then the agent
    // is told yes.
    function loadProject() {
        notes.save()
        binding.attach(session.sessionId, binding.resolveRoot(detail))
        session.respond(index, "allow")
    }
    function confirm() { key(1) }
    property int cursor: 0
    readonly property int optionCount: isPlan ? 4 : (canAlways && !isAttach ? 3 : 2)
    function move(d) { cursor = Math.max(0, Math.min(optionCount - 1, cursor + d)) }
    function activate() {
        key(cursor + 1)
    }

    readonly property bool pending: status === "pending"
    readonly property bool isPlan: toolName === "ExitPlanMode"
    readonly property bool isAttach: toolName === "mcp__agent-deck__project_attach"
    readonly property string attachRoot: isAttach ? binding.resolveRoot(detail) : ""
    width: ListView.view ? ListView.view.width : 400
    height: frame.height

    Rectangle {
        id: frame
        x: Ui.s(16)
        width: card.width - Ui.s(32)
        height: layout.implicitHeight + Ui.s(28)
        radius: Ui.radius
        color: Ui.bg
        border.width: 1
        border.color: card.pending ? Ui.activeBorder : Ui.rule

        ColumnLayout {
            id: layout
            x: Ui.s(14); y: Ui.s(14)
            width: frame.width - Ui.s(28)
            spacing: Ui.s(10)

            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.family: Ui.font
                font.pixelSize: Ui.body
                font.bold: true
                color: Ui.fg
                text: card.isAttach ? qsTr("Load tasks & notes for %1?").arg(card.attachRoot.split("/").filter(Boolean).pop() || card.attachRoot)
                    : card.isPlan ? Ui.iconPause + "  " + card.text
                    : qsTr("Allow %1?").arg(card.toolName.replace(/^mcp__(.+?)__/, "$1 › "))
                      + (card.text !== "" ? "  " + card.text : "")
            }
            Text {
                visible: card.isAttach
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.WrapAnywhere
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.muted
                text: card.attachRoot
            }
            Text {
                visible: card.isAttach && card.text !== ""
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.fg
                text: card.text
            }
            // A plan reads as the document it is.
            TextEdit {
                visible: card.isPlan
                Layout.fillWidth: true
                text: links.sanitize(card.detail)
                textFormat: TextEdit.MarkdownText
                wrapMode: Text.Wrap
                readOnly: true
                selectByMouse: true
                color: Ui.fg
                selectionColor: Qt.alpha(Ui.accent, 0.45)
                font.family: Ui.font
                font.pixelSize: Ui.body
            }
            Rectangle {
                visible: card.detail !== "" && !card.isPlan && !card.isAttach
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(Ui.s(200), detailText.implicitHeight + Ui.s(14))
                color: Ui.normalFill
                radius: Ui.radius
                clip: true
                Text {
                    textFormat: Text.PlainText
                    id: detailText
                    x: Ui.s(8); y: Ui.s(7)
                    width: parent.width - Ui.s(16)
                    wrapMode: Text.WrapAnywhere
                    font.family: Ui.font
                    font.pixelSize: Ui.bodySmall
                    color: Ui.fg
                    text: card.detail
                }
            }
            Flow {
                visible: card.pending && card.isPlan
                Layout.fillWidth: true
                spacing: Ui.gap
                Btn { text: qsTr("Yes, auto mode"); primary: true; cursor: card.cursor === 0; onClicked: { card.cursor = 0; card.session.respond(card.index, "plan:auto") } }
                Btn { text: qsTr("Yes, accept edits"); bordered: true; cursor: card.cursor === 1; onClicked: { card.cursor = 1; card.session.respond(card.index, "plan:acceptEdits") } }
                Btn { text: qsTr("Yes, ask each time"); bordered: true; cursor: card.cursor === 2; onClicked: { card.cursor = 2; card.session.respond(card.index, "plan:default") } }
                Btn { text: qsTr("Keep planning"); cursor: card.cursor === 3; onClicked: { card.cursor = 3; card.session.respond(card.index, "deny") } }
            }
            RowLayout {
                visible: card.pending && card.isAttach
                spacing: Ui.gap
                Btn { text: qsTr("Load"); primary: true; cursor: card.cursor === 0; onClicked: { card.cursor = 0; card.loadProject() } }
                Btn { text: qsTr("Not this"); bordered: true; cursor: card.cursor === 1; onClicked: { card.cursor = 1; card.session.respond(card.index, "deny") } }
            }
            RowLayout {
                visible: card.pending && !card.isPlan && !card.isAttach
                spacing: Ui.gap
                Btn { text: qsTr("Allow"); primary: true; cursor: card.cursor === 0; onClicked: { card.cursor = 0; card.session.respond(card.index, "allow") } }
                Btn { visible: card.canAlways; text: qsTr("Always allow"); bordered: true; cursor: card.cursor === 1; onClicked: { card.cursor = 1; card.session.respond(card.index, "always") } }
                Btn { text: qsTr("Deny"); danger: true; cursor: card.cursor === (card.canAlways ? 2 : 1); onClicked: { card.cursor = card.canAlways ? 2 : 1; card.session.respond(card.index, "deny") } }
            }
            Text {
                textFormat: Text.PlainText
                visible: card.pending
                text: qsTr("↑↓ choose · Enter confirm · Alt+1… direct")
                font.family: Ui.font
                font.pixelSize: Ui.caption
                color: Ui.muted
            }
            Text {
                textFormat: Text.PlainText
                visible: !card.pending
                text: (card.status === "allowed" ? Ui.iconCheck + "  " + (card.result !== "" ? card.result : qsTr("Allowed")) : Ui.iconClose + "  " + qsTr("Denied"))
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: card.status === "allowed" ? Ui.muted : Ui.urgent
            }
        }
    }
}
