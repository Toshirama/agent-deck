import QtQuick
import QtQuick.Controls

// The shell's tooltip: theme background, a hairline foreground border,
// square corners, small text.
ToolTip {
    id: tip
    property bool shown: false
    visible: shown && text !== ""
    delay: 400
    padding: 0
    background: Rectangle {
        color: Qt.alpha(Ui.bg, 0.97)
        border.width: 1
        border.color: Ui.fg
    }
    contentItem: Text {
        text: tip.text
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Ui.fg
        font.family: Ui.font
        font.pixelSize: Ui.bodySmall
        leftPadding: Ui.padX + 1
        rightPadding: Ui.padX + 1
        topPadding: Ui.padY + 1
        bottomPadding: Ui.padY + 1
    }
}
