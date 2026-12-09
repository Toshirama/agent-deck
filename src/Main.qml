import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "panels"
import "kit"

ApplicationWindow {
    id: window
    width: 1500
    height: 920
    visible: true
    title: "agent-deck"
    color: Ui.bg
    font.family: Ui.font
    font.pixelSize: Ui.body
    // Anything that still reads the palette (Markdown links, selections,
    // placeholder text) gets the theme instead of Qt's defaults.
    palette.window: Ui.bg
    palette.windowText: Ui.fg
    palette.base: Ui.bg
    palette.text: Ui.fg
    palette.button: Ui.bg
    palette.buttonText: Ui.fg
    palette.highlight: Qt.alpha(Ui.accent, 0.45)
    palette.highlightedText: Ui.fg
    palette.link: Ui.accent
    palette.linkVisited: Ui.accent
    palette.placeholderText: Ui.muted
    palette.toolTipBase: Ui.bg
    palette.toolTipText: Ui.fg

    Settings {
        id: layoutSettings
        category: "layout"
        property var main
        property var center
        property var side
        property var top3       // top row: tasks · notes (top2 had shell tasks too)
        property bool chatsCollapsed: false
        property bool topCollapsed: false
    }

    // Panes are set apart by the shell's hairline rule; the handle is wider
    // than it looks so it is easy to grab, and lights up in the accent.
    component Divider: Item {
        implicitWidth: 5
        implicitHeight: 5
        Rectangle {
            anchors.centerIn: parent
            width: parent.width > parent.height ? parent.width : (parent.SplitHandle.hovered || parent.SplitHandle.pressed ? 2 : 1)
            height: parent.width > parent.height ? (parent.SplitHandle.hovered || parent.SplitHandle.pressed ? 2 : 1) : parent.height
            color: parent.SplitHandle.pressed || parent.SplitHandle.hovered ? Ui.accent : Ui.rule
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        StatusBar {
            id: statusBar
            onShortcutsRequested: shortcutsSheet.openSheet()
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
        }

        SplitView {
            id: mainSplit
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: statusBar.top
            orientation: Qt.Horizontal
            handle: Divider {}

            ChatsPanel {
                id: chatsPanel
                collapsed: layoutSettings.chatsCollapsed
                onCollapsedChanged: layoutSettings.chatsCollapsed = collapsed
                currentSessionId: deck.currentId
                onSessionActivated: session => { deck.open(session); chatView.focusInput() }
                onNewSessionRequested: newSession.open()
                onTrashRequested: session => confirm.ask(qsTr("Move chat to trash?"),
                    qsTr("“%1” goes to the desktop trash, with its sub-agent files. You can restore it from there.").arg(session.title),
                    qsTr("Move to trash"), () => deck.trash(session))
                SplitView.minimumWidth: collapsed ? railWidth : 180
                SplitView.maximumWidth: collapsed ? railWidth : 480
                SplitView.preferredWidth: collapsed ? railWidth : 260
            }

            SplitView {
                id: centerSplit
                orientation: Qt.Vertical
                handle: Divider {}
                SplitView.fillWidth: true
                SplitView.minimumWidth: 360

                // Tasks for the user on the left, the user's own notes on the
                // right. With no open task and no note, only the headers show.
                SplitView {
                    id: topSplit
                    orientation: Qt.Horizontal
                    handle: Divider {}
                    readonly property bool compact: tasksPanel.compact && notesPanel.empty
                    SplitView.preferredHeight: 200
                    readonly property int oneLine: Ui.headerHeight + 1 + Ui.s(34)
                    SplitView.minimumHeight: layoutSettings.topCollapsed ? Ui.headerHeight + 1 : oneLine
                    SplitView.maximumHeight: layoutSettings.topCollapsed ? Ui.headerHeight + 1
                                             : compact ? oneLine : Number.POSITIVE_INFINITY

                    TasksPanel {
                        id: tasksPanel
                        collapsed: layoutSettings.topCollapsed
                        onCollapseToggled: layoutSettings.topCollapsed = !layoutSettings.topCollapsed
                        onProjectRequested: projectSheet.openSheet()
                        SplitView.fillWidth: true
                        SplitView.minimumWidth: 220
                    }
                    NotesPanel {
                        id: notesPanel
                        SplitView.preferredWidth: 320
                        SplitView.minimumWidth: 200
                        onInsertRequested: text => chatView.insertText(text)
                        onProjectRequested: projectSheet.openSheet()
                    }
                }
                ChatView {
                    id: chatView
                    objectName: "chatView"
                    onCommandRequested: (name, args) => window.runCommand(name, args)
                    onModelClicked: modelSheet.openSheet()
                    SplitView.fillHeight: true
                    SplitView.minimumHeight: 200
                }
            }

            SplitView {
                id: sideSplit
                orientation: Qt.Vertical
                handle: Divider {}
                SplitView.preferredWidth: 480
                SplitView.minimumWidth: 300

                AgentGraphView {
                    id: agentsView
                    SplitView.preferredHeight: 380
                    SplitView.minimumHeight: 120
                }
                FilesPanel {
                    id: filesPanel
                    onUndoRequested: rewind.openFor(true)
                    SplitView.fillHeight: true
                    SplitView.minimumHeight: 120
                }
            }
        }
    }

    // SplitView remembers its sizes as opaque state; restore after the
    // children exist so the saved sizes win over the preferred defaults.
    Component.onCompleted: {
        // Development aid: AGENT_DECK_SHOW=new|help opens that sheet.
        if (devShow === "new") newSession.open()
        if (devShow === "help") shortcutsSheet.open()
        if (devShow === "project") projectSheet.openSheet()
        if (layoutSettings.main) mainSplit.restoreState(layoutSettings.main)
        if (layoutSettings.center) centerSplit.restoreState(layoutSettings.center)
        if (layoutSettings.side) sideSplit.restoreState(layoutSettings.side)
        if (layoutSettings.top3) topSplit.restoreState(layoutSettings.top3)
    }
    function saveLayout() {
        layoutSettings.main = mainSplit.saveState()
        layoutSettings.center = centerSplit.saveState()
        layoutSettings.side = sideSplit.saveState()
        layoutSettings.top3 = topSplit.saveState()
    }
    onClosing: saveLayout()
    // Ctrl+Q and session logout quit without a close event.
    Component.onDestruction: saveLayout()

    Shortcut {
        sequence: "Ctrl+B"
        context: Qt.ApplicationShortcut
        onActivated: chatsPanel.collapsed = !chatsPanel.collapsed
    }
    NewSessionDialog { id: newSession }

    Shortcut {
        sequence: "Ctrl+N"
        context: Qt.ApplicationShortcut
        onActivated: newSession.open()
    }
    Shortcut {
        sequence: "Ctrl+L"
        context: Qt.ApplicationShortcut
        onActivated: chatView.focusInput()
    }
    // Esc stops a running agent; Esc twice while it is idle opens Rewind,
    // as in the CLI.
    property double lastEscape: 0
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: !!deck.current && !window.modalOpen && !chatView.mentionsOpen
        onActivated: {
            if (deck.current.busy) {
                deck.current.interrupt()
                window.lastEscape = 0
            } else if (Date.now() - window.lastEscape < 600) {
                window.lastEscape = 0
                rewind.openFor(false)
            } else {
                window.lastEscape = Date.now()
            }
        }
    }
    CommandPalette {
        id: palette
        onCommandChosen: text => chatView.replaceText(text)
        actions: [
            { title: qsTr("New session"), key: "Ctrl+N", run: () => newSession.open() },
            { title: qsTr("Model, effort and fast mode"), key: "Ctrl+M", run: () => modelSheet.openSheet() },
            { title: qsTr("Switch permission mode"), key: "Shift+Tab", run: () => deck.current && deck.current.cycleMode() },
            { title: qsTr("Output style"), detail: "/output-style", run: () => styleSheet.openSheet() },
            { title: qsTr("Permission rules"), detail: "/permissions", run: () => permissionsSheet.openSheet() },
            { title: qsTr("MCP servers"), detail: "/mcp", run: () => mcpSheet.openSheet() },
            { title: qsTr("Agents"), detail: "/agents", run: () => agentsSheet.openSheet("agents") },
            { title: qsTr("Hooks"), detail: "/hooks", run: () => agentsSheet.openSheet("hooks") },
            { title: qsTr("Settings"), detail: "/config", run: () => configSheet.openSheet() },
            { title: qsTr("Rewind conversation or files"), key: "Esc Esc", run: () => rewind.openFor(false) },
            { title: qsTr("Undo file changes"), run: () => rewind.openFor(true) },
            { title: qsTr("Fork this chat"), run: () => deck.forkCurrent() },
            { title: qsTr("Search prompt history"), key: "Ctrl+R", run: () => chatView.openHistory() },
            { title: qsTr("Expand or collapse all tool calls"), key: "Ctrl+O", run: () => chatView.toggleTools() },
            { title: qsTr("Notification bell for this chat"), key: "Ctrl+Shift+B", run: () => { if (deck.current) deck.current.bell = !deck.current.bell } },
            { title: qsTr("Toggle chats panel"), key: "Ctrl+B", run: () => chatsPanel.collapsed = !chatsPanel.collapsed },
            { title: qsTr("New task"), key: "Ctrl+T", run: () => { layoutSettings.topCollapsed = false; tasksPanel.startAdding() } },
            { title: qsTr("Collapse or expand tasks & notes"), key: "Ctrl+Shift+T", run: () => layoutSettings.topCollapsed = !layoutSettings.topCollapsed },
            { title: qsTr("Log in to Claude"), detail: "/login · claude auth login", run: () => deck.login() },
            { title: qsTr("Shortcuts and commands"), key: "Ctrl+I", run: () => shortcutsSheet.openSheet() },
            { title: qsTr("Quit"), key: "Ctrl+Q", run: () => { window.saveLayout(); Qt.quit() } }
        ]
    }
    Shortcut { sequence: "Ctrl+K"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: palette.openPalette() }
    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: chatView.toggleTools() }
    // Ctrl+1…6 jump between panes, left to right, top to bottom.
    Shortcut { sequence: "Ctrl+1"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: chatsPanel.focusList() }
    Shortcut { sequence: "Ctrl+2"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: { layoutSettings.topCollapsed = false; tasksPanel.focusList() } }
    Shortcut { sequence: "Ctrl+3"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: { layoutSettings.topCollapsed = false; notesPanel.focusEditor() } }
    Shortcut { sequence: "Ctrl+T"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: { layoutSettings.topCollapsed = false; tasksPanel.startAdding() } }
    Shortcut { sequence: "Ctrl+Shift+T"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: layoutSettings.topCollapsed = !layoutSettings.topCollapsed }
    Shortcut { sequence: "Ctrl+I"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: shortcutsSheet.openSheet() }
    Shortcut { sequence: "Ctrl+4"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: chatView.focusInput() }
    Shortcut { sequence: "Ctrl+5"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: agentsView.focusList() }
    Shortcut { sequence: "Ctrl+6"; context: Qt.ApplicationShortcut; enabled: !window.modalOpen; onActivated: filesPanel.focusList() }
    // Alt+1…9 answer the card waiting in the chat; Alt+Enter confirms.
    Repeater {
        model: 9
        delegate: Item {
            required property int index
            Shortcut {
                sequence: "Alt+" + (index + 1)
                context: Qt.ApplicationShortcut
                enabled: !window.modalOpen && !!chatView.activeCard
                onActivated: chatView.answerCard(index + 1)
            }
        }
    }
    Shortcut { sequences: ["Alt+Return", "Alt+Enter"]; context: Qt.ApplicationShortcut; enabled: !window.modalOpen && !!chatView.activeCard; onActivated: chatView.confirmCard() }

    ModelSheet { id: modelSheet }
    StyleSheet { id: styleSheet }
    PermissionsSheet { id: permissionsSheet }
    McpSheet { id: mcpSheet }
    AgentsSheet { id: agentsSheet }
    ConfigSheet { id: configSheet }
    ProjectSheet { id: projectSheet }
    Shortcut {
        sequence: "Ctrl+Shift+B"
        context: Qt.ApplicationShortcut
        enabled: !!deck.current && !window.modalOpen
        onActivated: deck.current.bell = !deck.current.bell
    }
    Shortcut {
        sequence: "Ctrl+M"
        context: Qt.ApplicationShortcut
        enabled: !!deck.current && !window.modalOpen
        onActivated: modelSheet.openSheet()
    }
    function runCommand(name, args) {
        const s = deck.current
        if (name === "model" || name === "effort") modelSheet.openSheet()
        else if (name === "fast") s.setFastMode(args === "" ? !s.fastMode : args === "on")
        else if (name === "output-style") styleSheet.openSheet()
        else if (name === "permissions" || name === "allowed-tools") permissionsSheet.openSheet()
        else if (name === "mcp") mcpSheet.openSheet()
        else if (name === "agents" || name === "hooks") agentsSheet.openSheet(name)
        else if (name === "config" || name === "settings") configSheet.openSheet()
        else if (name === "help") shortcutsSheet.openSheet()
        else if (name === "resume") { chatsPanel.collapsed = false; chatsPanel.focusList() }
        else if (name === "rename" && args !== "") s.renameSession(args)
    }

    RewindSheet {
        id: rewind
        onRestored: text => { if (text !== "") chatView.replaceText(text) }
    }
    ConfirmSheet { id: confirm }
    Connections {
        target: settingsStore
        function onWriteFailed(message) { confirm.ask(qsTr("Settings not saved"), message, qsTr("OK"), () => {}) }
    }
    // A link in a reply only opens after you saw where it really goes.
    Connections {
        target: links
        function onConfirmRequested(url) {
            confirm.ask(qsTr("Open link?"), url, qsTr("Open"), () => links.open(url))
        }
        function onBlocked(url) {
            confirm.ask(qsTr("Link blocked"), qsTr("agent-deck only opens web links and files inside the project:") + "\n" + url,
                        qsTr("OK"), () => {})
        }
    }
    // Shift+Tab (mode switching) is handled app-wide in C++ (ModeKeys);
    // dialogs keep normal Tab focus while open.
    readonly property bool modalOpen: newSession.visible || shortcutsSheet.visible || rewind.visible || confirm.visible
                                      || modelSheet.visible || styleSheet.visible || permissionsSheet.visible
                                      || mcpSheet.visible || agentsSheet.visible || configSheet.visible || palette.visible
                                      || chatView.historyOpen
    Shortcut {
        sequence: "F1"
        context: Qt.ApplicationShortcut
        onActivated: shortcutsSheet.openSheet()
    }
    Shortcut {
        sequence: "Ctrl+Q"
        context: Qt.ApplicationShortcut
        onActivated: { window.saveLayout(); Qt.quit() }
    }

    ShortcutsSheet {
        id: shortcutsSheet
        onCommandChosen: text => chatView.replaceText(text)
        runners: ({
            palette: () => palette.openPalette(),
            model: () => modelSheet.openSheet(),
            newSession: () => newSession.open(),
            cycleMode: () => deck.current && deck.current.cycleMode(),
            chats: () => chatsPanel.collapsed = !chatsPanel.collapsed,
            top: () => layoutSettings.topCollapsed = !layoutSettings.topCollapsed,
            bell: () => { if (deck.current) deck.current.bell = !deck.current.bell },
            tools: () => chatView.toggleTools(),
            stop: () => deck.current && deck.current.interrupt(),
            rewind: () => rewind.openFor(false),
            undo: () => rewind.openFor(true),
            history: () => chatView.openHistory(),
            focus1: () => { chatsPanel.collapsed = false; chatsPanel.focusList() },
            newTask: () => { layoutSettings.topCollapsed = false; tasksPanel.startAdding() },
            focus2: () => { layoutSettings.topCollapsed = false; tasksPanel.focusList() },
            focus3: () => { layoutSettings.topCollapsed = false; notesPanel.focusEditor() },
            focus4: () => chatView.focusInput(),
            focus5: () => agentsView.focusList(),
            focus6: () => filesPanel.focusList(),
            quit: () => { window.saveLayout(); Qt.quit() },
            styles: () => styleSheet.openSheet(),
            permissions: () => permissionsSheet.openSheet(),
            mcp: () => mcpSheet.openSheet(),
            agents: () => agentsSheet.openSheet("agents"),
            hooks: () => agentsSheet.openSheet("hooks"),
            config: () => configSheet.openSheet(),
            login: () => deck.login(),
            resume: () => { chatsPanel.collapsed = false; chatsPanel.focusList() },
            fast: () => { if (deck.current) deck.current.setFastMode(!deck.current.fastMode) }
        })
    }
}
