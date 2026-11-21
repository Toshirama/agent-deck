import QtQuick
import QtQuick.Layouts
import "../kit"

// One background shell task inside an agent's card: state, description,
// elapsed time and a stop button; click (or Enter on the cursor) shows its
// latest output underneath.
Column {
    id: line
    required property var task
    required property var session
    property bool open: false
    property bool cursor: false
    property int tick: 0          // bumped every second by the pane while tasks run
    readonly property bool running: task.status === "running"
    signal toggled()

    function elapsed() {
        tick
        const end = task.ended ? new Date(task.ended) : new Date()
        const s = Math.max(0, Math.round((end - new Date(task.started || end)) / 1000))
        return s < 60 ? s + "s" : Math.floor(s / 60) + "m " + (s % 60) + "s"
    }

    ListRow {
        id: row
        width: parent.width
        height: Ui.s(24)
        selected: line.open
        cursor: line.cursor
        onClicked: line.toggled()
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Ui.s(6)
            anchors.rightMargin: Ui.s(2)
            spacing: Ui.s(6)
            Item {
                Layout.preferredWidth: Ui.s(12)
                Layout.preferredHeight: Ui.s(14)
                Spinner { anchors.centerIn: parent; visible: line.running; font.pixelSize: Ui.caption }
                Text {
                    textFormat: Text.PlainText
                    anchors.centerIn: parent
                    visible: !line.running
                    text: line.task.status === "completed" ? Ui.iconCheck : line.task.status === "stopped" ? Ui.iconStop : Ui.iconClose
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    color: line.task.status === "completed" ? Ui.muted : Ui.urgent
                }
            }
            Text {
                Layout.fillWidth: true
                text: line.task.description || line.task.id
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.family: Ui.font
                font.pixelSize: Ui.caption
                color: row.contentColor
            }
            Text {
                textFormat: Text.PlainText
                text: line.elapsed()
                font.family: Ui.font
                font.pixelSize: Ui.caption
                color: Ui.muted
            }
            Btn {
                visible: line.running
                icon: Ui.iconStop
                compact: true
                danger: true
                fontSize: Ui.caption
                tooltip: qsTr("Stop this task")
                onClicked: line.session.stopTask(line.task.id)
            }
        }
    }
    Rectangle {
        visible: line.open
        width: parent.width
        height: Math.min(Ui.s(160), out.implicitHeight + Ui.s(12))
        color: Ui.bg
        radius: Ui.radius
        clip: true
        Text {
            textFormat: Text.PlainText
            id: out
            x: Ui.s(8); y: Ui.s(6)
            width: parent.width - Ui.s(16)
            wrapMode: Text.WrapAnywhere
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.fg
            // Re-read every second while it runs.
            text: { line.tick; return line.open ? (line.session.taskOutput(line.task.id, 30) || qsTr("No output yet.")) : "" }
        }
    }
}
