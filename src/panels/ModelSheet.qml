import QtQuick
import QtQuick.Layouts
import "../kit"

// /model, /effort, /fast (and Ctrl+M): the CLI's full model list with
// each model's effort levels and fast mode, applied to the open session
// at once (live if it is running).
Sheet {
    id: sheet
    property var session: deck.current
    readonly property var models: deck.models
    readonly property var entries: models.map(m => ({ title: m.displayName || m.value, detail: m.description || "",
                                                      value: m.value, tag: m.value !== (m.displayName || "").toLowerCase() ? m.value : "" }))
    property int current: 0
    readonly property var model: models.length > 0 ? models[Math.max(0, Math.min(current, models.length - 1))] : ({})
    readonly property var levels: model.supportsEffort ? model.supportedEffortLevels || [] : []
    title: qsTr("Model")
    width: Math.min(Ui.s(640), parent ? parent.width - Ui.s(40) : Ui.s(640))

    function openSheet() {
        open()
        list.selectValue(session && session.modelChoice !== "" ? session.modelChoice : "default")
        current = list.currentIndex
        list.forceActiveFocus()
    }
    function apply(value) {
        if (!session)
            return
        session.setModel(value === "default" ? "" : value)
        close()
    }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        Text {
            textFormat: Text.PlainText
            visible: deck.models.length === 0
            text: qsTr("Asking Claude Code for its models…")
            font.family: Ui.font
            font.pixelSize: Ui.body
            color: Ui.muted
        }
        PickList {
            id: list
            edgeNav: true
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Ui.s(330), contentHeight)
            entries: sheet.entries
            chosen: sheet.session && sheet.session.modelChoice !== "" ? sheet.session.modelChoice : "default"
            onCurrentIndexChanged: sheet.current = currentIndex
            onPicked: value => sheet.apply(value)
            Keys.onLeftPressed: effortRow.step(-1)
            Keys.onRightPressed: effortRow.step(1)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_F && sheet.model.supportsFastMode) { fast.flip(); event.accepted = true }
            }
        }
        SectionHeader { text: qsTr("Effort") + "  ←/→"; visible: sheet.levels.length > 0 }
        Segmented {
            id: effortRow
            visible: sheet.levels.length > 0
            value: sheet.session ? sheet.session.effort : ""
            options: [{ text: qsTr("Auto"), value: "" }].concat(sheet.levels.map(l => ({ text: l, value: l })))
            onPicked: v => { if (sheet.session) sheet.session.setEffort(v) }
        }
        Toggle {
            id: fast
            visible: !!sheet.model.supportsFastMode
            text: qsTr("Fast mode") + "  F"
            hint: qsTr("Faster output on this model at a higher usage rate.")
            checked: !!sheet.session && sheet.session.fastMode
            onToggled: on => { if (sheet.session) sheet.session.setFastMode(on) }
            Layout.fillWidth: true
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: qsTr("↑↓ choose · Enter switch model · ←→ effort · F fast mode · Esc close")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
