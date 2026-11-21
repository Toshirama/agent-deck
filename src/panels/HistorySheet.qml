import QtQuick
import QtQuick.Layouts
import "../kit"

// Ctrl+R: search every prompt you sent, in the terminal or here, newest
// first. Type to filter, Up/Down to choose, Enter to put it in the box.
Sheet {
    id: sheet
    title: qsTr("Prompt history")
    width: Math.min(Ui.s(720), parent ? parent.width - Ui.s(40) : Ui.s(720))
    property var results: []
    property int current: 0
    signal picked(string text)

    function openFor(query) {
        field.text = query
        refresh()
        open()
        field.forceActiveFocus()
    }
    function refresh() {
        results = promptHistory.search(field.text, 60)
        current = 0
    }
    function pick() {
        if (results.length === 0)
            return
        picked(results[current])
        close()
    }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        Field {
            id: field
            Layout.fillWidth: true
            hint: Ui.iconSearch + "  " + qsTr("Search prompts")
            onTextChanged: sheet.refresh()
            Keys.onDownPressed: { sheet.current = Math.min(sheet.current + 1, sheet.results.length - 1); list.positionViewAtIndex(sheet.current, ListView.Contain) }
            Keys.onUpPressed: { sheet.current = Math.max(sheet.current - 1, 0); list.positionViewAtIndex(sheet.current, ListView.Contain) }
            Keys.onReturnPressed: sheet.pick()
            Keys.onEnterPressed: sheet.pick()
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Ui.s(360)
            clip: true
            spacing: 1
            model: sheet.results
            delegate: ListRow {
                required property string modelData
                required property int index
                width: ListView.view.width
                height: Ui.s(28)
                selected: index === sheet.current
                onClicked: { sheet.current = index; sheet.pick() }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    x: Ui.s(8)
                    width: parent.width - Ui.s(16)
                    elide: Text.ElideRight
                    text: modelData.replace(/\s+/g, " ")
                    font.family: Ui.font
                    font.pixelSize: Ui.body
                    color: parent.contentColor
                }
            }
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: sheet.results.length === 0
                text: qsTr("No matching prompts.")
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }
    }
}
