import QtQuick
import QtQuick.Layouts
import "../kit"

// Ctrl+K: every action of the window and every slash command and skill of
// the CLI in one searchable list, like Omarchy's own menus. Enter runs an
// action; a command goes into the message box to send or complete.
Sheet {
    id: sheet
    title: qsTr("Commands")
    width: Math.min(Ui.s(720), parent ? parent.width - Ui.s(40) : Ui.s(720))
    property var actions: []          // [{ title, detail, key, run }]
    property var results: []
    signal commandChosen(string text)

    function openPalette() {
        field.text = ""
        refresh()
        open()
        field.forceActiveFocus()
    }
    function score(text, q) {
        if (q === "") return 1
        const t = text.toLowerCase()
        if (t.startsWith(q)) return 300
        if (t.includes(q)) return 200
        let at = 0
        for (const c of q) { at = t.indexOf(c, at); if (at < 0) return -1; at++ }
        return 100
    }
    function refresh() {
        const q = field.text.trim().toLowerCase().replace(/^\//, "")
        const items = actions.map(a => ({ title: a.title, detail: a.detail || "", tag: a.key || "", run: a.run }))
            .concat(deck.commands.filter(c => !c.name.startsWith("__")).map(c => ({
                title: "/" + c.name + (c.argumentHint ? " " + c.argumentHint : ""),
                detail: (c.description || "").replace(/\s+/g, " "), tag: "", command: "/" + c.name })))
        results = items.map(i => ({ item: i, s: Math.max(score(i.title, q), score(i.detail, q) - 50) }))
                       .filter(x => x.s >= 0).sort((a, b) => b.s - a.s).map(x => x.item).slice(0, 80)
        list.currentIndex = 0
    }
    function run(i) {
        const item = results[i]
        if (!item) return
        close()
        if (item.run) item.run()
        else commandChosen(item.command + " ")
    }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        Field {
            id: field
            Layout.fillWidth: true
            hint: Ui.iconSearch + "  " + qsTr("Type to search actions, commands and skills")
            onTextChanged: sheet.refresh()
            Keys.onDownPressed: { list.currentIndex = Math.min(list.currentIndex + 1, list.count - 1); list.positionViewAtIndex(list.currentIndex, ListView.Contain) }
            Keys.onUpPressed: { list.currentIndex = Math.max(list.currentIndex - 1, 0); list.positionViewAtIndex(list.currentIndex, ListView.Contain) }
            Keys.onReturnPressed: sheet.run(list.currentIndex)
            Keys.onEnterPressed: sheet.run(list.currentIndex)
        }
        PickList {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Ui.s(380)
            rowHeight: Ui.s(38)
            focus: false
            entries: sheet.results.map((r, i) => ({ title: r.title, detail: r.detail, tag: r.tag, value: i }))
            onPicked: (value, index) => sheet.run(index)
        }
        Text {
            textFormat: Text.PlainText
            text: qsTr("↑↓ choose · Enter run · Esc close")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
