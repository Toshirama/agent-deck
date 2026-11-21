import QtQuick

// The shell's busy affordance: a Nerd Font glyph turning in place.
Text {
    textFormat: Text.PlainText
    id: spinner
    property bool running: visible
    text: Ui.iconSpinner
    font.family: Ui.font
    font.pixelSize: Ui.body
    color: Ui.accent
    RotationAnimation on rotation {
        from: 0; to: 360
        duration: 900
        loops: Animation.Infinite
        running: spinner.running
    }
}
