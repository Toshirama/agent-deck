import QtQuick

// Introduces a group of rows ("~/Work", "Recent projects"), like the
// shell's panel section headers: small, bold, a step dimmer.
Text {
    textFormat: Text.PlainText
    font.family: Ui.font
    font.pixelSize: Ui.caption
    font.bold: true
    color: Ui.sectionText
    elide: Text.ElideRight
    topPadding: Math.ceil(Ui.caption * 0.15)
}
