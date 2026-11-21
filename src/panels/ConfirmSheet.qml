import QtQuick
import QtQuick.Layouts
import "../kit"

// A yes/no question for actions that are hard to take back.
Sheet {
    id: sheet
    property string message: ""
    property string confirmText: qsTr("Delete")
    property var action: null
    width: Math.min(Ui.s(480), parent ? parent.width - Ui.s(40) : Ui.s(480))

    function ask(title, message, confirmText, action) {
        sheet.title = title
        sheet.message = message
        sheet.confirmText = confirmText
        sheet.action = action
        open()
        yes.forceActiveFocus()
    }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(14)
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: sheet.message
            wrapMode: Text.Wrap
            font.family: Ui.font
            font.pixelSize: Ui.body
            color: Ui.fg
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Ui.gap
            Item { Layout.fillWidth: true }
            Btn {
                id: no
                text: qsTr("Cancel")
                tooltip: "Esc"
                cursor: activeFocus
                onClicked: sheet.close()
                Keys.onRightPressed: yes.forceActiveFocus()
            }
            Btn {
                id: yes
                text: sheet.confirmText
                primary: true
                tooltip: "Enter"
                onClicked: { const a = sheet.action; sheet.close(); if (a) a() }
                cursor: activeFocus
                Keys.onReturnPressed: clicked()
                Keys.onLeftPressed: no.forceActiveFocus()
            }
        }
    }
}
