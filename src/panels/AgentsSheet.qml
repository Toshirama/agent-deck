import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import "../kit"

// /agents and /hooks: the agent types Claude can start, and the hooks your
// settings run, read-only.
Sheet {
    id: sheet
    property var session: deck.current
    property string tab: "agents"
    title: tab === "agents" ? qsTr("Agents") : qsTr("Hooks")
    width: Math.min(Ui.s(760), parent ? parent.width - Ui.s(40) : Ui.s(760))
    property var hookList: []
    function openSheet(which) {
        tab = which
        hookList = settingsStore.hooks(session ? session.projectPath : "")
        open()
        list.forceActiveFocus()
    }
    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        Segmented {
            value: sheet.tab
            onPicked: v => sheet.tab = v
            options: [{ text: qsTr("Agents"), value: "agents" }, { text: qsTr("Hooks"), value: "hooks" }]
        }
        PickList {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(Ui.s(60), Math.min(Ui.s(380), contentHeight))
            rowHeight: Ui.s(44)
            entries: sheet.tab === "agents"
                ? deck.agentTypes.map(a => ({ title: a.name, value: a.name, detail: a.description || "" }))
                : sheet.hookList.map(h => ({ title: h.event + (h.matcher ? " · " + h.matcher : ""), value: h.event + h.command,
                                             tag: h.scope, detail: h.command }))
            Keys.onLeftPressed: sheet.tab = "agents"
            Keys.onRightPressed: sheet.tab = "hooks"
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: parent.count === 0
                text: sheet.tab === "agents" ? qsTr("Asking Claude Code…") : qsTr("No hooks configured.")
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("←→ agents/hooks · ↑↓ scroll · Esc close. Add agents in ~/.claude/agents or the project's .claude/agents; hooks in a settings file.")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
