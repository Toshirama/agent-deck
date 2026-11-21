import QtQuick
import QtQuick.Layouts
import "../kit"

// /mcp: the session's MCP servers with their state; reconnect one, or
// switch it off and on.
Sheet {
    id: sheet
    property var session: deck.current
    property var servers: []
    property bool loading: false
    title: qsTr("MCP servers")
    width: Math.min(Ui.s(680), parent ? parent.width - Ui.s(40) : Ui.s(680))
    function openSheet() {
        loading = true
        open()
        list.forceActiveFocus()
        if (session) session.requestMcpStatus()
    }
    readonly property var current: servers.length > 0 ? servers[Math.max(0, list.currentIndex)] : null
    Connections {
        target: sheet.session
        function onMcpStatusReceived(list) { sheet.servers = list; sheet.loading = false }
    }
    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)
        PickList {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(Ui.s(60), Math.min(Ui.s(300), contentHeight))
            entries: sheet.servers.map(s => ({ title: s.name, value: s.name,
                tag: s.status === "connected" ? "● " + qsTr("connected") : s.status === "disabled" ? "○ " + qsTr("off") : "◌ " + s.status,
                detail: (s.scope || s.source || "") + (s.config && s.config.command ? " · " + s.config.command : s.config && s.config.url ? " · " + s.config.url : "") }))
            Keys.onPressed: event => {
                if (!sheet.current) return
                if (event.key === Qt.Key_R) { sheet.session.mcpReconnect(sheet.current.name); sheet.loading = true; event.accepted = true }
                else if (event.key === Qt.Key_Space) { sheet.session.mcpToggle(sheet.current.name, sheet.current.status === "disabled"); sheet.loading = true; event.accepted = true }
            }
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: parent.count === 0
                text: sheet.loading ? qsTr("Asking the session…") : qsTr("No MCP servers in this session.")
                font.family: Ui.font
                font.pixelSize: Ui.body
                color: Ui.muted
            }
        }
        RowLayout {
            spacing: Ui.gap
            Btn { text: qsTr("Reconnect") + "  R"; bordered: true; enabled: !!sheet.current
                  onClicked: { sheet.session.mcpReconnect(sheet.current.name); sheet.loading = true } }
            Btn { text: (sheet.current && sheet.current.status === "disabled" ? qsTr("Switch on") : qsTr("Switch off")) + "  Space"
                  bordered: true; enabled: !!sheet.current
                  onClicked: { sheet.session.mcpToggle(sheet.current.name, sheet.current.status === "disabled"); sheet.loading = true } }
            Spinner { visible: sheet.loading }
        }
        Text {
            textFormat: Text.PlainText
            text: qsTr("↑↓ choose · R reconnect · Space on/off · Esc close")
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }
}
