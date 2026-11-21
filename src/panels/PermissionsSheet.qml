import QtQuick
import QtQuick.Layouts
import "../kit"

// /permissions: the allow, ask and deny rules from your settings files,
// with where each one lives. Add a rule like "Bash(npm test:*)",
// "Edit(src/**)" or "WebFetch(domain:docs.qt.io)".
Sheet {
    id: sheet
    property var session: deck.current
    readonly property string project: session ? session.projectPath : ""
    property string kind: "allow"
    property string scope: "local"
    property var all: []
    readonly property var shown: all.filter(r => r.kind === kind)
    title: qsTr("Permission rules")
    width: Math.min(Ui.s(720), parent ? parent.width - Ui.s(40) : Ui.s(720))

    function reload() { all = settingsStore.rules(project) }
    function openSheet() { reload(); open(); list.forceActiveFocus() }
    readonly property var scopeNames: ({ local: qsTr("this project, only you"), project: qsTr("this project, shared"), user: qsTr("all projects") })

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        Segmented {
            value: sheet.kind
            onPicked: v => sheet.kind = v
            options: [{ text: qsTr("Allow"), value: "allow" }, { text: qsTr("Ask"), value: "ask" }, { text: qsTr("Deny"), value: "deny" }]
        }
        PickList {
            id: list
            edgeNav: true
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(Ui.s(60), Math.min(Ui.s(280), contentHeight))
            entries: sheet.shown.map(r => ({ title: r.rule, value: r.rule + "\n" + r.scope, tag: sheet.scopeNames[r.scope] }))
            Keys.onDeletePressed: if (count > 0) { const r = sheet.shown[currentIndex]; settingsStore.removeRule(sheet.project, r.rule, r.kind, r.scope); sheet.reload() }
            Keys.onLeftPressed: sheet.kind = sheet.kind === "deny" ? "ask" : "allow"
            Keys.onRightPressed: sheet.kind = sheet.kind === "allow" ? "ask" : "deny"
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: parent.count === 0
                text: qsTr("No %1 rules yet.").arg(sheet.kind)
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }
        SectionHeader { text: qsTr("Add a rule") }
        RowLayout {
            Layout.fillWidth: true
            spacing: Ui.gap
            Field {
                id: field
                vertNav: true
                Layout.fillWidth: true
                hint: qsTr("e.g. Bash(npm test:*) · Edit(src/**) · WebFetch(domain:example.com)")
                onAccepted: { if (settingsStore.addRule(sheet.project, text, sheet.kind, sheet.scope)) { text = ""; sheet.reload() } }
            }
            Btn { text: qsTr("Add"); primary: true; enabled: field.text.trim() !== ""; onClicked: field.accepted() }
        }
        Segmented {
            value: sheet.scope
            onPicked: v => sheet.scope = v
            options: [{ text: qsTr("Project (you)"), value: "local" }, { text: qsTr("Project (shared)"), value: "project" }, { text: qsTr("All projects"), value: "user" }]
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("↑↓ choose · ←→ allow/ask/deny · Del remove · Tab to the add field · Esc close. Rules apply to new tool calls right away.")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
