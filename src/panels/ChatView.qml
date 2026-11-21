import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.qmlmodels
import "../kit"

// The current session's conversation with its input box. Tool calls are
// one-liners that expand on click; permission and question cards answer the
// agent directly.
DeckPane {
    id: view
    property var session: deck.current

    title: session ? session.title : qsTr("Chat")
    shortcut: "Ctrl+4"
    signal modelClicked()
    actions: [
        Btn {
            visible: !!view.session && view.session.worktreePath !== ""
            icon: "\ue725"
            text: view.session ? (view.session.worktreeBranch || view.session.worktreePath.split("/").pop()) : ""
            compact: true
            fontSize: Ui.bodySmall
            foreground: Ui.warn
            bordered: true
            tooltip: view.session ? qsTr("Working in a git worktree:") + "\n" + view.session.worktreePath : ""
        },
        Btn {
            visible: !!view.session
            icon: view.session && view.session.bell ? "\uf0f3" : "\uf1f6"
            compact: true
            fontSize: Ui.bodySmall
            foreground: view.session && view.session.bell ? Ui.accent : Ui.muted
            tooltip: view.session && view.session.bell ? qsTr("Notifications on: you get one when a turn ends while agent-deck is in the background") + "  Ctrl+Shift+B"
                                                      : qsTr("Notify me when this chat finishes or stops") + "  Ctrl+Shift+B"
            onClicked: view.session.bell = !view.session.bell
        },
        Btn {
            visible: !!view.session
            text: view.session ? (view.session.modelChoice !== "" ? view.session.modelChoice : (view.session.model !== "" ? view.session.model.replace(/^claude-/, "") : qsTr("default")))
                                 + (view.session.effort !== "" ? " · " + view.session.effort : "")
                                 + (view.session.fastMode ? " · " + qsTr("fast") : "") : ""
            icon: "\uf2db"
            compact: true
            fontSize: Ui.bodySmall
            tooltip: qsTr("Model, effort and fast mode") + "  Ctrl+M"
            onClicked: view.modelClicked()
        }
    ]
    detail: session && session.outputStyle !== "" ? session.outputStyle : ""

    readonly property bool hasAttachments: !!session && session.attachments.length > 0
    // Commands the terminal answers with a menu open the matching sheet;
    // with arguments ("/model sonnet") they go to the CLI as typed.
    signal commandRequested(string name, string args)
    readonly property var menuCommands: ["model", "effort", "fast", "output-style", "permissions", "allowed-tools",
                                         "mcp", "agents", "hooks", "config", "settings", "help", "resume", "rename"]
    function sendInput() {
        if (!session || (input.text.trim() === "" && !hasAttachments))
            return
        const typed = input.text.trim()
        const m = typed.match(/^\/([a-z-]+)(?:\s+([\s\S]*))?$/)
        if (m && menuCommands.indexOf(m[1]) >= 0 && !hasAttachments
                && (!m[2] || m[1] === "fast" || m[1] === "rename" || m[1] === "help" || m[1] === "resume")) {
            commandRequested(m[1], (m[2] || "").trim())
            input.text = ""
            historyIndex = -1
            return
        }
        session.send(input.text)
        input.text = ""
        historyIndex = -1
        list.follow = true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            visible: !!view.session && view.session.runningElsewhere
            Layout.fillWidth: true
            Layout.preferredHeight: warning.implicitHeight + Ui.s(12)
            color: Qt.alpha(Ui.warn, 0.10)
            Text {
                textFormat: Text.PlainText
                id: warning
                anchors.fill: parent
                anchors.margins: Ui.s(6)
                anchors.leftMargin: Ui.rowPadX
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.warn
                text: Ui.iconWarning + "  " + qsTr("This chat was active moments ago, maybe in a terminal. Close it there before sending, or both will write to the same session.")
            }
        }

        ListView {
            id: list
            property bool follow: true
            property bool allExpanded: false
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: view.session ? view.session.chat : null
            spacing: Ui.s(10)
            topMargin: Ui.s(14)
            bottomMargin: Ui.s(14)
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            onMovementEnded: follow = atYEnd
            onContentHeightChanged: if (follow) Qt.callLater(positionViewAtEnd)
            onCountChanged: if (follow) Qt.callLater(positionViewAtEnd)
            onModelChanged: { follow = true; Qt.callLater(positionViewAtEnd) }

            delegate: DelegateChooser {
                role: "kind"

                DelegateChoice { roleValue: 0  // user
                    Item {
                        id: userRow
                        required property string text
                        required property var images
                        required property string status
                        opacity: status === "queued" ? 0.6 : 1
                        width: ListView.view.width
                        height: bubble.height
                        Rectangle {
                            id: bubble
                            anchors.right: parent.right
                            anchors.rightMargin: Ui.s(16)
                            width: Math.min(parent.width * 0.8, Math.max(userText.visible ? userText.implicitWidth : 0,
                                                                          thumbs.implicitWidth) + Ui.padX * 2 + 2)
                            height: content.implicitHeight + Ui.s(16)
                            border.color: userRow.status === "queued" ? Ui.normalBorder : Ui.hoverBorder
                            radius: Ui.radius
                            color: Ui.hoverFill
                            border.width: 1
                            Column {
                                id: content
                                x: Ui.padX + 1; y: Ui.s(8)
                                spacing: Ui.s(6)
                                Flow {
                                    id: thumbs
                                    visible: userRow.images.length > 0
                                    width: Math.min(view.width * 0.8 - Ui.padX * 2 - 2, implicitWidth)
                                    spacing: Ui.s(6)
                                    Repeater {
                                        model: userRow.images
                                        delegate: Image {
                                            required property string modelData
                                            source: modelData
                                            fillMode: Image.PreserveAspectFit
                                            height: Ui.s(120)
                                            width: Math.min(Ui.s(240), sourceSize.height > 0 ? height * sourceSize.width / sourceSize.height : height)
                                            asynchronous: true
                                            smooth: true
                                            mipmap: true
                                        }
                                    }
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    visible: userRow.status === "queued"
                                    text: Ui.iconHistory + "  " + qsTr("queued")
                                    font.family: Ui.font
                                    font.pixelSize: Ui.caption
                                    color: Ui.muted
                                }
                                TextEdit {
                                    id: userText
                                    visible: userRow.text !== ""
                                    width: Math.min(view.width * 0.8 - Ui.padX * 2 - 2, implicitWidth)
                                    text: userRow.text
                                    wrapMode: Text.Wrap
                                    readOnly: true
                                    selectByMouse: true
                                    color: Ui.fg
                                    selectionColor: Qt.alpha(Ui.accent, 0.45)
                                    font.family: Ui.font
                                    font.pixelSize: Ui.body
                                }
                            }
                        }
                    }
                }

                DelegateChoice { roleValue: 1  // assistant
                    AssistantText {}
                }

                DelegateChoice { roleValue: 2  // tool
                    ToolRow {}
                }

                DelegateChoice { roleValue: 3  // permission
                    PermissionCard { session: view.session; host: view }
                }

                DelegateChoice { roleValue: 4  // question
                    QuestionCard { session: view.session; host: view }
                }

                DelegateChoice { roleValue: 8  // thinking
                    ThinkingRow {}
                }

                DelegateChoice { roleValue: 7  // choice
                    ChoiceRow { session: view.session; host: view }
                }

                DelegateChoice { roleValue: 5  // notice
                    Item {
                        id: notice
                        required property string text
                        width: ListView.view.width
                        height: noticeLabel.implicitHeight
                        Text {
                            id: noticeLabel
                            x: Ui.s(16)
                            width: parent.width - Ui.s(32)
                            horizontalAlignment: Text.AlignHCenter
                            text: "— " + notice.text + " —"
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                            font.family: Ui.font
                            font.pixelSize: Ui.caption
                            color: Ui.muted
                        }
                    }
                }

                DelegateChoice { roleValue: 6  // error
                    Item {
                        id: failure
                        required property string text
                        width: ListView.view.width
                        height: errorLabel.implicitHeight
                        Text {
                            textFormat: Text.PlainText
                            id: errorLabel
                            x: Ui.s(16)
                            width: parent.width - Ui.s(32)
                            wrapMode: Text.Wrap
                            text: Ui.iconWarning + "  " + failure.text
                            font.family: Ui.font
                            font.pixelSize: Ui.body
                            color: Ui.urgent
                        }
                    }
                }
            }

            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                width: parent.width - Ui.s(48)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: !view.session
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
                text: deck.claudeFound ? qsTr("Pick a chat on the left, or start a new session with Ctrl+N.")
                                       : qsTr("The claude command was not found. Install Claude Code first.")
            }
        }

        // Activity line: what the agent is doing right now.
        RowLayout {
            visible: !!view.session && view.session.busy
            Layout.fillWidth: true
            Layout.leftMargin: Ui.s(16)
            Layout.bottomMargin: Ui.s(6)
            spacing: Ui.gap
            Spinner {}
            // Switches every few seconds between one of the CLI spinner's
            // playful words and what the agent is really doing.
            Text {
                textFormat: Text.PlainText
                id: activityText
                property bool playful: false
                property string verb: ""
                readonly property bool mixes: !!view.session && view.session.activityPlayful && spinnerVerbs.length > 0
                function pickVerb() {
                    let next = verb
                    while (spinnerVerbs.length > 1 && next === verb)
                        next = spinnerVerbs[Math.floor(Math.random() * spinnerVerbs.length)]
                    verb = next
                }
                text: playful && mixes ? verb + "…" : view.session ? view.session.activity : ""
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.muted
                Behavior on text {
                    SequentialAnimation {
                        NumberAnimation { target: activityText; property: "opacity"; to: 0; duration: 120 }
                        PropertyAction {}
                        NumberAnimation { target: activityText; property: "opacity"; to: 1; duration: 180 }
                    }
                }
                onMixesChanged: if (mixes) { pickVerb(); playful = true }
                Timer {
                    running: activityText.mixes && activityText.visible
                    interval: activityText.playful ? 3500 : 2500
                    repeat: true
                    onTriggered: {
                        if (!activityText.playful)
                            activityText.pickVerb()
                        activityText.playful = !activityText.playful
                    }
                }
            }
        }

        Rule { Layout.fillWidth: true }

        // @-mention completion: files of the project matching what follows
        // the @. Up/Down pick, Tab or Enter insert, Esc closes.
        Rectangle {
            id: mentions
            property var results: []
            property int current: 0
            property int start: -1
            visible: results.length > 0 && input.activeFocus
            Layout.fillWidth: true
            Layout.leftMargin: Ui.gap
            Layout.rightMargin: Ui.gap
            Layout.topMargin: Ui.gap
            Layout.preferredHeight: mentionList.contentHeight + Ui.s(8)
            radius: Ui.radius
            color: Ui.bg
            border.width: 1
            border.color: Ui.activeBorder
            ListView {
                id: mentionList
                anchors.fill: parent
                anchors.margins: Ui.s(4)
                interactive: false
                model: mentions.results
                delegate: ListRow {
                    required property string modelData
                    required property int index
                    width: ListView.view.width
                    height: Ui.s(24)
                    selected: index === mentions.current
                    onClicked: { mentions.current = index; view.acceptMention() }
                    Text {
                        textFormat: Text.PlainText
                        anchors.verticalCenter: parent.verticalCenter
                        x: Ui.s(8)
                        width: parent.width - Ui.s(16)
                        elide: Text.ElideMiddle
                        text: Ui.iconFile + "  " + modelData
                        font.family: Ui.font
                        font.pixelSize: Ui.bodySmall
                        color: parent.contentColor
                    }
                }
            }
        }

        // Images pasted for the next message, removable before sending.
        Flow {
            visible: view.hasAttachments
            Layout.fillWidth: true
            Layout.leftMargin: Ui.gap
            Layout.rightMargin: Ui.gap
            Layout.topMargin: Ui.gap
            spacing: Ui.gap
            Repeater {
                model: view.session ? view.session.attachments : []
                delegate: Rectangle {
                    id: chip
                    required property string modelData
                    required property int index
                    width: preview.width + 2
                    height: preview.height + 2
                    radius: Ui.radius
                    color: Ui.normalFill
                    border.width: 1
                    border.color: Ui.hoverBorder
                    Image {
                        id: preview
                        x: 1; y: 1
                        source: chip.modelData
                        height: Ui.s(64)
                        width: Math.min(Ui.s(160), sourceSize.height > 0 ? height * sourceSize.width / sourceSize.height : height)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                    }
                    Btn {
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: Ui.s(2)
                        icon: Ui.iconClose
                        compact: true
                        fontSize: Ui.caption
                        color: Qt.alpha(Ui.bg, 0.85)
                        tooltip: qsTr("Remove image")
                        onClicked: view.session.removeAttachment(chip.index)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Ui.gap
            spacing: Ui.gap

            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(Ui.s(160), Math.max(Ui.controlHeight + Ui.s(10), input.implicitHeight))
                ScrollBar.vertical: Bar {}
                TextArea {
                    id: input
                    enabled: !!view.session
                    wrapMode: TextArea.Wrap
                    font.family: Ui.font
                    font.pixelSize: Ui.body
                    color: Ui.fg
                    selectionColor: Qt.alpha(Ui.accent, 0.45)
                    leftPadding: Ui.padX; rightPadding: Ui.padX
                    topPadding: Ui.s(9); bottomPadding: Ui.s(9)
                    placeholderText: !view.session ? qsTr("No session open")
                                   : view.session.suggestion !== "" ? view.session.suggestion + "   " + qsTr("(Tab to use)")
                                   : qsTr("Message Claude — @ for files, ! for shell, ↑ for history")
                    placeholderTextColor: Ui.muted
                    background: Rectangle {
                        radius: Ui.radius
                        color: view.shellMode ? Qt.alpha(Ui.warn, 0.06) : Ui.normalFill
                        border.width: 1
                        border.color: view.shellMode ? Ui.warn : input.activeFocus ? Ui.activeBorder : Ui.hoverBorder
                        Behavior on border.color { ColorAnimation { duration: 120 } }
                    }
                    // Qt calls these before Keys.onPressed, so the completion
                    // popup gets its Return here.
                    Keys.onReturnPressed: event => {
                        if (view.cardKey(event))
                            return
                        if (mentions.visible)
                            view.acceptMention()
                        else if (event.modifiers & Qt.ShiftModifier)
                            event.accepted = false
                        else
                            view.sendInput()
                    }
                    Keys.onEnterPressed: event => { if (view.cardKey(event)) return; if (mentions.visible) view.acceptMention(); else view.sendInput() }
                    onTextChanged: view.updateMentions()
                    onCursorPositionChanged: view.updateMentions()
                    Keys.onPressed: event => view.inputKey(event)
                }
            }
            Btn {
                visible: !!view.session && view.session.busy
                icon: Ui.iconStop
                text: qsTr("Stop")
                danger: true
                bordered: true
                tooltip: "Esc"
                onClicked: view.session.interrupt()
            }
            // Omarchy's dictation (Alt+Space): the box gets the focus first,
            // so what you say lands here and nowhere else.
            Btn {
                visible: dictation.available
                icon: Ui.iconMic
                text: dictation.recording ? qsTr("Listening…") : dictation.transcribing ? qsTr("Writing…") : ""
                bordered: true
                selected: dictation.recording
                foreground: dictation.recording ? Ui.accent : Ui.fg
                tooltip: dictation.recording ? qsTr("Stop dictation (Alt+Space)") : qsTr("Dictate into the message box (Alt+Space)")
                onClicked: { input.forceActiveFocus(); dictation.toggle() }
            }
            Btn {
                icon: Ui.iconSend
                text: qsTr("Send")
                primary: true
                enabled: !!view.session && (input.text.trim() !== "" || view.hasAttachments)
                onClicked: view.sendInput()
            }
        }

        // The mode line, as under the CLI's prompt: what the agent may do
        // without asking, and how to change it.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Ui.rowPadX
            Layout.rightMargin: Ui.rowPadX
            Layout.bottomMargin: Ui.s(6)
            spacing: Ui.gap
            opacity: view.session ? 1 : 0.4
            readonly property string mode: view.session ? view.session.permissionMode : ""

            MouseArea {
                Layout.preferredWidth: modeText.implicitWidth
                Layout.preferredHeight: modeText.implicitHeight
                cursorShape: Qt.PointingHandCursor
                hoverEnabled: true
                onClicked: if (view.session) view.session.cycleMode()
                Text {
                    textFormat: Text.PlainText
                    id: modeText
                    text: Ui.modeIcon(parent.parent.mode) + "  " + Ui.modeLabel(parent.parent.mode)
                    font.family: Ui.font
                    font.pixelSize: Ui.bodySmall
                    font.bold: parent.parent.mode !== "default" && parent.parent.mode !== ""
                    color: Ui.modeColor(parent.parent.mode)
                }
                Tip { text: qsTr("Click or press Shift+Tab to switch"); shown: parent.containsMouse }
            }
            Text {
                textFormat: Text.PlainText
                text: qsTr("(shift+tab to cycle)")
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.muted
            }
            Item { Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                visible: view.shellMode || (!!view.session && view.session.hasShellContext)
                text: view.shellMode ? "!  " + qsTr("shell mode — runs in the project folder")
                                     : qsTr("shell output goes with your next message")
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                font.bold: view.shellMode
                color: Ui.warn
            }
        }
    }

    readonly property bool shellMode: input.text.startsWith("!")
    property var historyList: []
    property int historyIndex: -1
    property string historyDraft: ""

    function updateMentions() {
        const before = input.text.slice(0, input.cursorPosition)
        const m = before.match(/(^|\s)@([^\s@]*)$/)
        if (!m || !session) {
            mentions.results = []
            mentions.start = -1
            return
        }
        mentions.start = input.cursorPosition - m[2].length - 1
        mentions.results = fileIndex.match(session.projectPath, m[2], 8)
        mentions.current = 0
    }
    function acceptMention() {
        if (mentions.start < 0 || mentions.results.length === 0)
            return
        // Editing the text re-runs updateMentions, so keep what we need first.
        const path = mentions.results[mentions.current]
        const start = mentions.start
        const end = input.cursorPosition
        input.remove(start, end)
        input.insert(start, "@" + path + " ")
        input.cursorPosition = start + path.length + 2
        mentions.results = []
    }
    function recall(step) {
        if (!session)
            return false
        if (historyIndex < 0) {
            historyList = promptHistory.prompts(session.projectPath)
            historyDraft = input.text
        }
        const next = historyIndex + step
        if (next < -1 || next >= historyList.length)
            return true
        historyIndex = next
        input.text = next < 0 ? historyDraft : historyList[next]
        input.cursorPosition = input.length
        return true
    }
    // Arrow keys, Enter and Space drive the waiting card while the box is empty.
    function cardKey(event) {
        const c = activeCard
        if (!c || !c.pending || input.text !== "" || mentions.visible) return false
        if (event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.AltModifier)) return false
        switch (event.key) {
        case Qt.Key_Up: case Qt.Key_Left: c.move(-1); break
        case Qt.Key_Down: case Qt.Key_Right: c.move(1); break
        case Qt.Key_Return: case Qt.Key_Enter: c.activate(); break
        case Qt.Key_Space:
            if (!c.space) return false
            c.space(); break
        default: return false
        }
        event.accepted = true
        return true
    }
    function inputKey(event) {
        if (cardKey(event)) return
        const popup = mentions.visible
        if (popup && (event.key === Qt.Key_Down || event.key === Qt.Key_Up)) {
            mentions.current = (mentions.current + (event.key === Qt.Key_Down ? 1 : -1) + mentions.results.length) % mentions.results.length
            event.accepted = true
        } else if (popup && (event.key === Qt.Key_Tab || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
            acceptMention()
            event.accepted = true
        } else if (!popup && event.key === Qt.Key_Tab && !(event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier))
                   && input.text === "" && session && session.suggestion !== "") {
            // Tab takes the greyed suggestion into the box, as in the terminal.
            input.text = session.suggestion
            input.cursorPosition = input.length
            session.clearSuggestion()
            event.accepted = true
        } else if (popup && event.key === Qt.Key_Escape) {
            mentions.results = []
            event.accepted = true
        } else if ((event.matches(StandardKey.Paste) || (event.key === Qt.Key_Insert && (event.modifiers & Qt.ShiftModifier)))
                   && session && session.pasteImage()) {
            // Ctrl+V with an image in the clipboard attaches it, as in the CLI.
            event.accepted = true
        } else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
            scrollChat(event.key === Qt.Key_PageUp ? -1 : 1)
            event.accepted = true
        } else if (event.key === Qt.Key_End && (event.modifiers & Qt.ControlModifier)) {
            scrollToEnd()
            event.accepted = true
        } else if (event.key === Qt.Key_R && (event.modifiers & Qt.ControlModifier)) {
            historySearch.openFor(input.text)
            event.accepted = true
        } else if (event.key === Qt.Key_Up && !(event.modifiers & Qt.ShiftModifier)
                   && input.cursorRectangle.y < input.topPadding + input.cursorRectangle.height / 2) {
            // Up on the first line walks back through earlier prompts.
            event.accepted = recall(1)
        } else if (event.key === Qt.Key_Down && historyIndex >= 0
                   && input.cursorRectangle.y + input.cursorRectangle.height >= input.contentHeight - 2) {
            event.accepted = recall(-1)
        } else if (event.key !== Qt.Key_Up && event.key !== Qt.Key_Down && event.text !== "") {
            historyIndex = -1
        }
    }

    HistorySheet {
        id: historySearch
        onPicked: text => { input.text = text; input.cursorPosition = input.length; input.forceActiveFocus() }
    }

    // Files dropped on the chat: images attach, anything else is mentioned.
    DropArea {
        id: drop
        anchors.fill: parent
        enabled: !!view.session
        onEntered: drag => drag.accept(Qt.CopyAction)
        onDropped: drop => {
            const project = view.session.projectPath
            for (const url of drop.urls) {
                const path = decodeURIComponent(String(url).replace(/^file:\/\//, ""))
                if (view.session.attachFile(path))
                    continue
                const shown = path.startsWith(project + "/") ? path.slice(project.length + 1) : path
                input.insert(input.cursorPosition, (input.cursorPosition > 0 && !/\s$/.test(input.text.slice(0, input.cursorPosition)) ? " " : "")
                             + "@" + (shown.includes(" ") ? "\"" + shown + "\"" : shown) + " ")
            }
            input.forceActiveFocus()
            drop.accept(Qt.CopyAction)
        }
        Rectangle {
            anchors.fill: parent
            visible: drop.containsDrag
            color: Qt.alpha(Ui.accent, 0.08)
            border.width: 2
            border.color: Ui.accent
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                text: qsTr("Drop images to attach them, other files to mention them")
                font.family: Ui.font
                font.pixelSize: Ui.title
                color: Ui.accent
            }
        }
    }

    // The newest card waiting for an answer registers here, so Alt+1…9 and
    // Alt+Enter answer it from anywhere.
    property var activeCard: null
    function answerCard(n) { if (activeCard && activeCard.pending) activeCard.key(n) }
    function confirmCard() { if (activeCard && activeCard.pending) activeCard.confirm() }
    function toggleTools() { list.allExpanded = !list.allExpanded }
    function openHistory() { historySearch.openFor(input.text) }
    readonly property bool historyOpen: historySearch.visible
    function scrollChat(pages) {
        list.follow = false
        list.contentY = Math.max(list.originY - list.topMargin,
                                 Math.min(list.contentY + pages * list.height * 0.85,
                                          list.originY + list.contentHeight - list.height + list.bottomMargin))
        if (list.atYEnd) list.follow = true
    }
    function scrollToEnd() { list.follow = true; list.positionViewAtEnd() }

    function focusInput() { input.forceActiveFocus() }
    function inputText() { return input.text }
    readonly property bool mentionsOpen: mentions.visible
    function replaceText(text) {
        input.text = text
        input.cursorPosition = input.length
        input.forceActiveFocus()
    }
    function insertText(text) {
        input.text = input.text.trim() === "" ? text : input.text + "\n\n" + text
        input.cursorPosition = input.length
        input.forceActiveFocus()
    }
}
