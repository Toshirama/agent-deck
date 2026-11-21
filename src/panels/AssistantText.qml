import QtQuick
import "../kit"

// The assistant's reply, rendered as Markdown and selectable for copying.
Item {
    id: reply
    required property string text
    required property bool streaming

    width: ListView.view ? ListView.view.width : 400
    height: body.implicitHeight

    TextEdit {
        id: body
        x: Ui.s(16)
        width: reply.width - Ui.s(32)
        // Agent text: HTML and images are neutralised before rendering.
        text: reply.streaming ? reply.text : links.sanitize(reply.text)
        readOnly: true
        selectByMouse: true
        wrapMode: Text.Wrap
        // Markdown is re-laid out on every change, which is costly while a
        // long answer streams in, so plain text shows until the block ends.
        textFormat: reply.streaming ? TextEdit.PlainText : TextEdit.MarkdownText
        color: Ui.fg
        selectionColor: Qt.alpha(Ui.accent, 0.45)
        font.family: Ui.font
        font.pixelSize: Ui.body
        // Links go through the guard: web links show their real address and
        // ask first, files open only inside the project, the rest is blocked.
        onLinkActivated: link => links.activate(link, deck.current ? deck.current.projectPath : "")
        Tip { text: body.hoveredLink; shown: body.hoveredLink !== "" }
    }
}
