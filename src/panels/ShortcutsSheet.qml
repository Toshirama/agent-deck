import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../kit"

// Ctrl+I / F1 / the book button: every shortcut and slash command of the
// window in one searchable list, set like Omarchy's keybindings menu. Enter
// or a click runs the entry, as the menu dispatches a binding; entries that
// only make sense in place focus their pane instead.
Sheet {
    id: sheet
    title: qsTr("Shortcuts and commands")
    width: Math.min(Ui.s(820), parent ? parent.width - Ui.s(40) : Ui.s(820))
    // Functions Main provides, by name (see `r` in the entries below).
    property var runners: ({})
    property var rows: []          // filtered, flat: headers and entries
    property int cursor: -1        // index into rows, always an entry
    signal commandChosen(string text)

    readonly property string sWindow: qsTr("Window")
    readonly property string sMessage: qsTr("Message box")
    readonly property string sLists: qsTr("Lists")
    readonly property string sSheets: qsTr("Sheets")
    readonly property string sSlash: qsTr("Slash commands")

    // r: runner name; cmd: text for the message box; pane: runner that focuses
    // the pane an info row belongs to. Neither: pure information.
    readonly property var entries: [
        { section: sWindow, keys: "Ctrl+K", text: qsTr("Command palette: all actions, slash commands and skills"), r: "palette" },
        { section: sWindow, keys: "Ctrl+1 … Ctrl+6", text: qsTr("Focus Chats · Tasks · Notes · Chat · Agents · Changed files"), pane: "focus1" },
        { section: sWindow, keys: "Ctrl+N", text: qsTr("New session"), r: "newSession" },
        { section: sWindow, keys: "Ctrl+M", text: qsTr("Model, effort and fast mode"), r: "model" },
        { section: sWindow, keys: "Shift+Tab", text: qsTr("Cycle permission mode: ask → accept edits → plan → auto"), r: "cycleMode" },
        { section: sWindow, keys: "Ctrl+B", text: qsTr("Collapse / expand the chats panel"), r: "chats" },
        { section: sWindow, keys: "Ctrl+T", text: qsTr("New task"), r: "newTask" },
        { section: sWindow, keys: "Ctrl+Shift+T", text: qsTr("Collapse / expand tasks & notes"), r: "top" },
        { section: sWindow, keys: "Ctrl+Shift+B", text: qsTr("Notification bell for the open chat"), r: "bell" },
        { section: sWindow, keys: "Ctrl+O", text: qsTr("Expand / collapse all tool calls"), r: "tools" },
        { section: sWindow, keys: "Esc", text: qsTr("Stop the agent"), r: "stop" },
        { section: sWindow, keys: "Esc Esc", text: qsTr("Rewind: conversation, files, both, or fork from a message"), r: "rewind" },
        { section: sWindow, keys: "Alt+1 … Alt+9", text: qsTr("Answer the waiting permission, plan, question or choice card directly"), pane: "focus4" },
        { section: sWindow, keys: "↑ / ↓ + Enter", text: qsTr("Choose and confirm an option on a waiting card"), pane: "focus4" },
        { section: sWindow, keys: "Alt+Enter", text: qsTr("Confirm that card directly"), pane: "focus4" },
        { section: sWindow, keys: "Ctrl+I, F1", text: qsTr("Shortcuts and commands sheet (also the book button)") },
        { section: sWindow, keys: "Ctrl+Q", text: qsTr("Quit"), r: "quit" },

        { section: sMessage, keys: "Enter / Shift+Enter", text: qsTr("Send / new line"), pane: "focus4" },
        { section: sMessage, keys: "Ctrl+L, Ctrl+4", text: qsTr("Focus the message box"), r: "focus4" },
        { section: sMessage, keys: "↑ / ↓", text: qsTr("Earlier / later prompts (history shared with the terminal)"), pane: "focus4" },
        { section: sMessage, keys: "Ctrl+R", text: qsTr("Search all prompts"), r: "history" },
        { section: sMessage, keys: "@", text: qsTr("Complete a project file (↑↓ choose, Tab/Enter insert, Esc close)"), pane: "focus4" },
        { section: sMessage, keys: "!command", text: qsTr("Run a shell command in the project; its output goes with the next message"), pane: "focus4" },
        { section: sMessage, keys: "Ctrl+V / Shift+Insert", text: qsTr("Paste text, or attach the clipboard's image"), pane: "focus4" },
        { section: sMessage, keys: "PgUp / PgDn", text: qsTr("Scroll the chat"), pane: "focus4" },
        { section: sMessage, keys: "Ctrl+End", text: qsTr("Jump to the newest message"), pane: "focus4" },
        { section: sMessage, keys: "Drag & drop", text: qsTr("Images attach, other files are inserted as @path") },

        { section: sLists, keys: qsTr("Chats"), text: qsTr("↑↓ move · Enter open · / search (Esc back, ↓ into list) · N new · K fork · Del move to trash"), pane: "focus1" },
        { section: sLists, keys: qsTr("Tasks for you"), text: qsTr("↑↓ · Space done/undone · A add (Enter adds, Esc cancels) · Del remove"), pane: "focus2" },
        { section: sLists, keys: qsTr("Next steps"), text: qsTr("Type freely · Esc leaves the editor (saved as you type)"), pane: "focus3" },
        { section: sLists, keys: qsTr("Agents"), text: qsTr("↑↓ agents and their shell tasks · ←→ lanes · Enter open a finished agent or a task's output · S stop task"), pane: "focus5" },
        { section: sLists, keys: qsTr("Changed files"), text: qsTr("↑↓ · Enter diff (then ↑↓ PgUp PgDn ←→ scroll, Esc or Backspace back) · O open in editor · U undo changes"), pane: "focus6" },

        { section: sSheets, keys: qsTr("Rewind / Undo"), text: qsTr("↑↓ message · Enter default action · C conversation · F files · B both · K fork from here"), r: "rewind" },
        { section: sSheets, keys: qsTr("Model (Ctrl+M)"), text: qsTr("↑↓ model · Enter switch · ←→ effort · F fast mode"), r: "model" },
        { section: sSheets, keys: qsTr("Prompt history (Ctrl+R)"), text: qsTr("type to filter · ↑↓ · Enter put into the box"), r: "history" },
        { section: sSheets, keys: qsTr("Permission rules"), text: qsTr("↑↓ · ←→ allow/ask/deny · Del remove · Tab to add field · Enter add"), r: "permissions" },
        { section: sSheets, keys: qsTr("MCP servers"), text: qsTr("↑↓ · R reconnect · Space on/off"), r: "mcp" },
        { section: sSheets, keys: qsTr("Agents & hooks"), text: qsTr("←→ switch tab · ↑↓ scroll"), r: "agents" },
        { section: sSheets, keys: qsTr("Output style"), text: qsTr("↑↓ · Enter apply"), r: "styles" },
        { section: sSheets, keys: qsTr("Settings"), text: qsTr("↑↓ / Tab move · ←→ / Space change"), r: "config" },
        { section: sSheets, keys: qsTr("New session"), text: qsTr("path field · ↓ into recent projects / models · ↑↓ · Enter start"), r: "newSession" },
        { section: sSheets, keys: qsTr("Any sheet"), text: qsTr("Esc closes") },

        { section: sSlash, keys: "/model, /effort", text: qsTr("Model sheet"), r: "model" },
        { section: sSlash, keys: "/model x, /effort x", text: qsTr("Sent to the CLI, switch directly"), cmd: "/model " },
        { section: sSlash, keys: "/fast [on/off]", text: qsTr("Toggles fast mode"), r: "fast" },
        { section: sSlash, keys: "/output-style", text: qsTr("Style sheet"), r: "styles" },
        { section: sSlash, keys: "/permissions, /allowed-tools", text: qsTr("Permission-rules sheet"), r: "permissions" },
        { section: sSlash, keys: "/mcp", text: qsTr("MCP sheet"), r: "mcp" },
        { section: sSlash, keys: "/agents", text: qsTr("Agents sheet"), r: "agents" },
        { section: sSlash, keys: "/hooks", text: qsTr("Hooks sheet"), r: "hooks" },
        { section: sSlash, keys: "/config, /settings", text: qsTr("Settings sheet"), r: "config" },
        { section: sSlash, keys: "/help", text: qsTr("This sheet") },
        { section: sSlash, keys: "/resume", text: qsTr("Focuses the chats list"), r: "resume" },
        { section: sSlash, keys: "/rename title", text: qsTr("Renames the chat"), cmd: "/rename " },
        { section: sSlash, keys: "/clear", text: qsTr("Clears Claude's context, then asks: clear view or keep view"), cmd: "/clear " },
        { section: sSlash, keys: "/login, /logout", text: qsTr("Sign in or out in a terminal (claude auth login / logout)"), r: "login" },
        { section: sSlash, keys: "/doctor", text: qsTr("Offers to run it in a terminal"), cmd: "/doctor " },
        { section: sSlash, keys: "/reload-plugins", text: qsTr("Reloads plugins, skills and agents"), cmd: "/reload-plugins " },
        { section: sSlash, keys: "/color, /focus, /send-to-project, /vim, /terminal-setup", text: qsTr("Explains why they're terminal-only"), cmd: "/color " },
        { section: sSlash, keys: "/context, /usage, /compact, /loop, /simplify, …", text: qsTr("Every other command and skill goes to the CLI as in the terminal"), cmd: "/compact " }
    ]

    function openSheet() {
        field.text = ""
        refresh()
        open()
        field.forceActiveFocus()
    }
    function refresh() {
        const q = field.text.trim().toLowerCase()
        const out = []
        let last = ""
        for (const e of entries) {
            if (q !== "" && !(e.keys + " " + e.text + " " + e.section).toLowerCase().includes(q)) continue
            if (e.section !== last) { out.push({ header: e.section }); last = e.section }
            out.push(e)
        }
        rows = out
        cursor = out.length > 1 ? 1 : -1
        list.positionViewAtBeginning()
    }
    function move(d) {
        let i = cursor + d
        while (i >= 0 && i < rows.length && rows[i].header) i += d
        if (i < 0 || i >= rows.length) return
        cursor = i
        list.positionViewAtIndex(i, ListView.Contain)
        if (i === 1) list.positionViewAtBeginning()
    }
    function runRow(i) {
        const e = rows[i]
        if (!e || e.header) return
        close()
        Qt.callLater(() => {
            if (e.r && runners[e.r]) runners[e.r]()
            else if (e.cmd) commandChosen(e.cmd)
            else if (e.pane && runners[e.pane]) runners[e.pane]()
        })
    }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        Field {
            id: field
            Layout.fillWidth: true
            hint: Ui.iconSearch + "  " + qsTr("Type to search shortcuts and commands")
            onTextChanged: sheet.refresh()
            Keys.onDownPressed: sheet.move(1)
            Keys.onUpPressed: sheet.move(-1)
            Keys.onReturnPressed: sheet.runRow(sheet.cursor)
            Keys.onEnterPressed: sheet.runRow(sheet.cursor)
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Ui.s(460)
            clip: true
            spacing: 1
            model: sheet.rows
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            delegate: Item {
                id: item
                required property var modelData
                required property int index
                readonly property bool isHeader: !!modelData.header
                readonly property bool info: !isHeader && !modelData.r && !modelData.cmd
                width: ListView.view.width
                height: isHeader ? Ui.s(30) : Ui.s(32)

                SectionHeader {
                    visible: item.isHeader
                    anchors.left: parent.left
                    anchors.leftMargin: Ui.s(8)
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Ui.s(4)
                    text: item.isHeader ? item.modelData.header : ""
                }
                ListRow {
                    visible: !item.isHeader
                    anchors.fill: parent
                    anchors.rightMargin: Ui.s(10)
                    selected: item.index === sheet.cursor
                    onClicked: sheet.runRow(item.index)
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Ui.s(8)
                        anchors.rightMargin: Ui.s(8)
                        spacing: Ui.s(14)
                        Text {
                            Layout.preferredWidth: Ui.s(190)
                            text: item.isHeader ? "" : item.modelData.keys
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.family: Ui.font
                            font.pixelSize: Ui.body
                            font.bold: true
                            color: Ui.accent
                        }
                        Text {
                            Layout.fillWidth: true
                            text: item.isHeader ? "" : item.modelData.text
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.family: Ui.font
                            font.pixelSize: Ui.body
                            color: item.info ? Ui.muted : Ui.fg
                        }
                    }
                }
            }
        }
        Text {
            textFormat: Text.PlainText
            text: qsTr("↑↓ choose · Enter run · Esc close")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
