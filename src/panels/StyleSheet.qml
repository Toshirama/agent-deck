import QtQuick
import QtQuick.Layouts
import "../kit"

// /output-style: how Claude writes its answers in this session.
Sheet {
    id: sheet
    property var session: deck.current
    title: qsTr("Output style")
    width: Math.min(Ui.s(520), parent ? parent.width - Ui.s(40) : Ui.s(520))
    readonly property var descriptions: ({
        "default": qsTr("Claude Code's normal way of working"),
        "Proactive": qsTr("Takes initiative and suggests next steps"),
        "Concise": qsTr("Short answers, minimal explanation"),
        "Explanatory": qsTr("Explains choices and the codebase as it works"),
        "Learning": qsTr("Asks you to write parts yourself to learn")
    })
    function openSheet() {
        open()
        list.selectValue(session && session.outputStyle !== "" ? session.outputStyle : "default")
        list.forceActiveFocus()
    }
    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        PickList {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: contentHeight
            entries: (deck.outputStyles.length ? deck.outputStyles : ["default"]).map(s => ({ title: s, value: s, detail: sheet.descriptions[s] || "" }))
            chosen: sheet.session && sheet.session.outputStyle !== "" ? sheet.session.outputStyle : "default"
            onPicked: value => { if (sheet.session) sheet.session.setOutputStyle(value); sheet.close() }
        }
        Text {
            textFormat: Text.PlainText
            text: qsTr("↑↓ choose · Enter apply · Esc close")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
