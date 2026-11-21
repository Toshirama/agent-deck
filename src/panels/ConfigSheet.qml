import QtQuick
import QtQuick.Layouts
import "../kit"

// /config: Claude Code's own settings for all sessions (terminal included),
// written to ~/.claude/settings.json.
Sheet {
    id: sheet
    title: qsTr("Settings")
    width: Math.min(Ui.s(640), parent ? parent.width - Ui.s(40) : Ui.s(640))
    property int rev: 0
    function get(key) { rev; return settingsStore.userSetting(key) }
    function set(key, value) { settingsStore.setUserSetting(key, value); rev++ }
    function openSheet() { rev++; open(); first.forceActiveFocus() }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)

        SectionHeader { text: qsTr("Default model") }
        Segmented {
            id: first
            focus: true
            value: sheet.get("model") || ""
            onPicked: v => sheet.set("model", v === "" ? null : v)
            options: [{ text: qsTr("Default"), value: "" }, { text: "Opus", value: "opus" }, { text: "Sonnet", value: "sonnet" },
                      { text: "Fable", value: "fable" }, { text: "Haiku", value: "haiku" }]
        }
        SectionHeader { text: qsTr("Default effort") }
        Segmented {
            value: sheet.get("effortLevel") || ""
            onPicked: v => sheet.set("effortLevel", v === "" ? null : v)
            options: [{ text: qsTr("Auto"), value: "" }, { text: "low", value: "low" }, { text: "medium", value: "medium" },
                      { text: "high", value: "high" }, { text: "xhigh", value: "xhigh" }, { text: "max", value: "max" }]
        }
        SectionHeader { text: qsTr("Default permission mode (terminal sessions)") }
        Segmented {
            value: sheet.get("permissions.defaultMode") || "default"
            onPicked: v => sheet.set("permissions.defaultMode", v === "default" ? null : v)
            options: [{ text: qsTr("Ask"), value: "default" }, { text: qsTr("Accept edits"), value: "acceptEdits" },
                      { text: qsTr("Plan"), value: "plan" }, { text: qsTr("Auto"), value: "auto" }]
        }
        SectionHeader { text: qsTr("Output style") }
        Segmented {
            value: sheet.get("outputStyle") || "default"
            onPicked: v => sheet.set("outputStyle", v === "default" ? null : v)
            options: (deck.outputStyles.length ? deck.outputStyles : ["default"]).map(s => ({ text: s, value: s }))
        }
        Toggle {
            Layout.fillWidth: true
            text: qsTr("Always think")
            hint: qsTr("Extended thinking on by default (alwaysThinkingEnabled).")
            checked: sheet.get("alwaysThinkingEnabled") === true
            onToggled: on => sheet.set("alwaysThinkingEnabled", on ? true : null)
        }
        Toggle {
            Layout.fillWidth: true
            text: qsTr("Fast mode by default")
            checked: sheet.get("fastMode") === true
            onToggled: on => sheet.set("fastMode", on ? true : null)
        }
        Toggle {
            Layout.fillWidth: true
            text: qsTr("Credit Claude in commits")
            hint: qsTr("Adds the Co-Authored-By line (includeCoAuthoredBy).")
            checked: sheet.get("includeCoAuthoredBy") !== false
            onToggled: on => sheet.set("includeCoAuthoredBy", on ? null : false)
        }
        RowLayout {
            spacing: Ui.gap
            Text { text: qsTr("Keep chats for"); font.family: Ui.font; font.pixelSize: Ui.body; color: Ui.fg }
            Field {
                Layout.preferredWidth: Ui.s(70)
                vertNav: true
                text: String(sheet.get("cleanupPeriodDays") || 30)
                validator: IntValidator { bottom: 1; top: 3650 }
                onEditingFinished: sheet.set("cleanupPeriodDays", parseInt(text) === 30 ? null : parseInt(text))
            }
            Text { text: qsTr("days"); font.family: Ui.font; font.pixelSize: Ui.body; color: Ui.muted }
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Saved to ~/.claude/settings.json; new sessions here and in the terminal use them. ↑↓ or Tab move, ←→ or Space change.")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
