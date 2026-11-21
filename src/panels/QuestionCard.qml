import QtQuick
import QtQuick.Layouts
import "../kit"

// AskUserQuestion: one block per question with its options. The chosen
// labels go back to the agent as the tool's answers.
Item {
    id: card
    required property int index
    required property var questions
    required property string status
    required property string result
    property var session
    property var host
    // Registers as the card Alt+1…9 answer while it waits.
    onPendingChanged: register()
    Component.onCompleted: register()
    function register() {
        if (host && pending) host.activeCard = card
        else if (host && host.activeCard === card) host.activeCard = null
    }
    // Answers per question: picked option labels, and "Other" with the
    // user's own words, as the terminal offers it.
    property var picked: ({})      // question -> [labels]
    property var otherOn: ({})     // question -> bool
    property var otherText: ({})   // question -> string
    property int rev: 0            // bumps when answers change, for bindings

    function answerFor(q) {
        rev
        const parts = (picked[q.question] || []).slice()
        const own = (otherText[q.question] || "").trim()
        if (otherOn[q.question] && own !== "")
            parts.push(own)
        return parts.join(", ")
    }
    readonly property bool complete: { rev; return questions.every(q => answerFor(q) !== "") }
    function answers() {
        const all = {}
        for (const q of questions) all[q.question] = answerFor(q)
        return all
    }
    function toggle(q, label) {
        const multi = q.multiSelect === true
        const list = multi ? (picked[q.question] || []).slice() : []
        const at = list.indexOf(label)
        if (at >= 0) list.splice(at, 1); else list.push(label)
        picked[q.question] = multi ? list : (at >= 0 && !multi ? [] : [label])
        if (!multi) otherOn[q.question] = false        // one answer only
        rev++
    }
    function toggleOther(q) {
        const on = !otherOn[q.question]
        otherOn[q.question] = on
        if (on && q.multiSelect !== true) picked[q.question] = []
        rev++
        return on
    }
    signal focusOther(string question)
    // Alt+n picks option n of the first question still open (n just past the
    // last option is "Other"); Alt+Enter answers.
    function key(n) {
        for (const q of questions) {
            if (q.multiSelect !== true && answerFor(q) !== "") continue
            if (n === q.options.length + 1) {
                if (toggleOther(q)) focusOther(q.question)
            } else if (q.options[n - 1]) {
                toggle(q, q.options[n - 1].label)
            }
            return
        }
    }
    function confirm() {
        if (complete) session.respond(index, "allow", answers())
    }

    // Keyboard cursor over a flat list: each question's options, then its
    // "Other…" row, and at the end the Answer button.
    property int cursor: 0
    function flat(qi, oi) {
        let n = 0
        for (let i = 0; i < qi; i++) n += questions[i].options.length + 1
        return n + oi
    }
    readonly property int answerIndex: flat(questions.length, 0)
    // Entry under a flat index: {qi, oi}, oi === options.length for "Other…",
    // qi === questions.length for the Answer button.
    function locate(c) {
        let n = 0
        for (let i = 0; i < questions.length; i++) {
            const size = questions[i].options.length + 1
            if (c < n + size) return { qi: i, oi: c - n }
            n += size
        }
        return { qi: questions.length, oi: 0 }
    }
    function move(d) { cursor = Math.max(0, Math.min(answerIndex, cursor + d)) }
    // Cursor to the next question still without an answer, else to Answer.
    function advance(from) {
        const n = questions.length
        for (let k = 1; k <= n; k++) {
            const i = (from + k) % n
            if (answerFor(questions[i]) === "") { cursor = flat(i, 0); return }
        }
        cursor = answerIndex
    }
    function activate() {
        const at = locate(cursor)
        if (at.qi >= questions.length) { confirm(); return }
        const q = questions[at.qi]
        if (at.oi >= q.options.length) {
            if (!otherOn[q.question]) toggleOther(q)
            focusOther(q.question)
        } else {
            toggle(q, q.options[at.oi].label)
            if (q.multiSelect !== true) advance(at.qi)
        }
    }
    // Space toggles an option without moving on (multi-select).
    function space() {
        const at = locate(cursor)
        if (at.qi >= questions.length) { confirm(); return }
        const q = questions[at.qi]
        if (at.oi < q.options.length) toggle(q, q.options[at.oi].label)
        else if (toggleOther(q)) focusOther(q.question)
    }

    readonly property bool pending: status === "pending"
    width: ListView.view ? ListView.view.width : 400
    height: frame.height

    Rectangle {
        id: frame
        x: Ui.s(16)
        width: card.width - Ui.s(32)
        height: layout.implicitHeight + Ui.s(28)
        radius: Ui.radius
        color: Ui.bg
        border.width: 1
        border.color: card.pending ? Ui.activeBorder : Ui.rule

        ColumnLayout {
            id: layout
            x: Ui.s(14); y: Ui.s(14)
            width: frame.width - Ui.s(28)
            spacing: Ui.s(12)

            Repeater {
                model: card.questions
                delegate: ColumnLayout {
                    id: q
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: Ui.s(4)
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.family: Ui.font
                        font.pixelSize: Ui.body
                        font.bold: true
                        color: Ui.fg
                        text: Ui.iconQuestion + "  " + q.modelData.question
                    }
                    Repeater {
                        model: q.modelData.options
                        delegate: ListRow {
                            id: option
                            required property var modelData
                            required property int index
                            cursor: card.pending && card.cursor === card.flat(q.index, option.index)
                            Layout.fillWidth: true
                            Layout.preferredHeight: optionText.implicitHeight + Ui.s(12)
                            enabled: card.pending
                            selected: { card.rev; return (card.picked[q.modelData.question] || []).indexOf(modelData.label) >= 0 }
                            onClicked: { card.cursor = card.flat(q.index, option.index); card.toggle(q.modelData, modelData.label) }
                            Column {
                                id: optionText
                                anchors.verticalCenter: parent.verticalCenter
                                x: Ui.s(8)
                                width: parent.width - Ui.s(16)
                                Text {
                                    textFormat: Text.PlainText
                                    width: parent.width
                                    text: option.modelData.label
                                    wrapMode: Text.Wrap
                                    font.family: Ui.font
                                    font.pixelSize: Ui.body
                                    font.bold: option.selected
                                    color: option.contentColor
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    width: parent.width
                                    visible: !!option.modelData.description
                                    text: option.modelData.description || ""
                                    wrapMode: Text.Wrap
                                    font.family: Ui.font
                                    font.pixelSize: Ui.bodySmall
                                    color: Ui.muted
                                }
                            }
                        }
                    }
                    ListRow {
                        id: otherRow
                        readonly property bool on: { card.rev; return !!card.otherOn[q.modelData.question] }
                        Layout.fillWidth: true
                        Layout.preferredHeight: Ui.s(30)
                        enabled: card.pending
                        selected: on
                        cursor: card.pending && card.cursor === card.flat(q.index, q.modelData.options.length)
                        onClicked: {
                            card.cursor = card.flat(q.index, q.modelData.options.length)
                            if (card.toggleOther(q.modelData)) otherField.forceActiveFocus()
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.verticalCenter: parent.verticalCenter
                            x: Ui.s(8)
                            text: Ui.iconPencil + "  " + qsTr("Other…") + "   Alt+" + (q.modelData.options.length + 1)
                            font.family: Ui.font
                            font.pixelSize: Ui.body
                            font.bold: otherRow.on
                            color: otherRow.contentColor
                        }
                    }
                    Field {
                        id: otherField
                        visible: otherRow.on && card.pending
                        Layout.fillWidth: true
                        hint: qsTr("Your own answer — Enter sends when every question has one")
                        text: card.otherText[q.modelData.question] || ""
                        onTextChanged: { card.otherText[q.modelData.question] = text; card.rev++ }
                        onAccepted: {
                            if (card.complete) card.confirm()
                            else { card.advance(q.index); if (card.host) card.host.focusInput() }
                        }
                        // Up and Down leave the field back to the list.
                        Keys.onUpPressed: { card.cursor = card.flat(q.index, q.modelData.options.length); card.move(-1); if (card.host) card.host.focusInput() }
                        Keys.onDownPressed: { card.cursor = card.flat(q.index, q.modelData.options.length); card.move(1); if (card.host) card.host.focusInput() }
                        Connections {
                            target: card
                            function onFocusOther(question) { if (question === q.modelData.question) otherField.forceActiveFocus() }
                        }
                    }
                }
            }
            RowLayout {
                visible: card.pending
                spacing: Ui.gap
                Btn {
                    text: qsTr("Answer")
                    primary: true
                    enabled: card.complete
                    cursor: card.cursor === card.answerIndex
                    onClicked: card.confirm()
                }
                Btn { text: qsTr("Skip"); onClicked: card.session.respond(card.index, "deny") }
            }
            Text {
                textFormat: Text.PlainText
                visible: card.pending
                text: qsTr("↑↓ choose · Enter confirm · Alt+1… direct")
                font.family: Ui.font
                font.pixelSize: Ui.caption
                color: Ui.muted
            }
            Text {
                textFormat: Text.PlainText
                visible: !card.pending
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: card.status === "allowed" ? card.result : qsTr("Skipped")
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.muted
            }
        }
    }
}
