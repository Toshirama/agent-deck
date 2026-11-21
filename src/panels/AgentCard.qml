import QtQuick
import QtQuick.Layouts
import "../kit"

// One agent in the Agents deckView. Running agents (and finished ones with a
// shell task still going) show in full: type, model, what they do, their
// tokens with an effort bar against the busiest agent, and their shell
// tasks. Finished agents fold to a one-line chip; a click opens them again.
Rectangle {
    id: card
    required property string nodeId
    required property string agentType
    required property string description
    required property string model
    required property string task
    required property string status
    required property string lane
    required property string parentLabel
    required property bool compact
    required property var tasks
    required property real tokensIn
    required property real tokensOut

    required property var deckView      // the AgentGraphView
    property string laneKey: ""         // which lane this copy belongs in; "" = the main agent's slot

    readonly property bool isMain: nodeId === "main"
    // Running shell tasks show one by one; finished ones fold into one line.
    readonly property var runningTasks: tasks.filter(t => t.status === "running")
    readonly property var finishedTasks: tasks.filter(t => t.status !== "running")
    readonly property bool finishedOpen: deckView.isOpen("f:" + nodeId)
    readonly property string finishedKey: "finished:" + nodeId   // cursor stop of the fold line
    // The lane already says what kind of agent this is, so a card leads
    // with what it was asked to do.
    readonly property string title: isMain ? qsTr("Main agent") : description !== "" ? description : agentType
    readonly property real tokens: tokensIn + tokensOut
    readonly property bool active: status === "running" || !compact
    readonly property bool chip: compact && !deckView.isOpen(nodeId)
    readonly property bool cursorOn: deckView.navigating && deckView.curNode === nodeId && deckView.curTask === ""
    readonly property bool busiest: tokens > 0 && tokens === agents.maxTokens && deckView.agentCount > 1

    visible: isMain ? laneKey === "" : lane === laneKey
    height: (chip ? chipRow.implicitHeight : body.implicitHeight) + Ui.s(chip ? 8 : 12)
    radius: Ui.radius
    color: status === "running" ? Ui.normalFill : Ui.bg
    border.width: cursorOn ? 2 : 1
    border.color: status === "failed" ? Ui.urgent
                : (status === "running" || cursorOn) ? Ui.activeBorder : Ui.hoverBorder
    opacity: chip ? 0.75 : 1
    Behavior on opacity { NumberAnimation { duration: 300 } }

    function register() {
        if (visible) deckView.cards[nodeId] = card
        else if (deckView.cards[nodeId] === card) delete deckView.cards[nodeId]
    }
    Component.onCompleted: register()
    onVisibleChanged: register()
    Component.onDestruction: if (deckView.cards[nodeId] === card) delete deckView.cards[nodeId]

    // The tick from the lane's trunk into the card.
    Rectangle {
        visible: !card.isMain
        x: -deckView.gutter / 2
        y: card.height / 2 - height / 2
        width: deckView.gutter / 2
        height: 1.5
        color: card.active ? Ui.accent : Ui.normalBorder
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: card.compact ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            deckView.curNode = card.nodeId
            deckView.curTask = ""
            if (card.compact)
                deckView.toggle(card.nodeId)
        }
    }

    // Folded: ✓ description · tokens
    RowLayout {
        id: chipRow
        visible: card.chip
        x: Ui.s(8)
        width: parent.width - Ui.s(16)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Ui.s(5)
        Text {
            textFormat: Text.PlainText
            text: card.status === "failed" ? Ui.iconClose : Ui.iconCheck
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: card.status === "failed" ? Ui.urgent : Ui.muted
        }
        Text {
            Layout.fillWidth: true
            text: card.title
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.family: Ui.font
            font.pixelSize: Ui.caption
            font.bold: true
            color: card.status === "failed" ? Ui.urgent : Ui.fg
        }
        Text {
            textFormat: Text.PlainText
            visible: card.tokens > 0
            text: deckView.tokens(card.tokens)
            font.family: Ui.font
            font.pixelSize: Ui.caption
            color: Ui.muted
        }
    }

    Column {
        id: body
        visible: !card.chip
        x: Ui.padX
        y: Ui.s(6)
        width: parent.width - Ui.padX * 2
        spacing: Ui.s(4)

        RowLayout {
            width: parent.width
            spacing: Ui.s(6)
            Text {
                Layout.fillWidth: true
                Layout.maximumWidth: card.isMain ? implicitWidth : -1
                text: card.title
                textFormat: Text.PlainText
                wrapMode: card.isMain ? Text.NoWrap : Text.Wrap
                maximumLineCount: 2
                font.family: Ui.font
                font.pixelSize: Ui.body
                font.bold: true
                elide: Text.ElideRight
                color: card.status === "failed" ? Ui.urgent : Ui.fg
            }
            Rectangle {
                visible: card.isMain && card.model !== ""
                Layout.preferredWidth: modelLabel.implicitWidth + Ui.s(10)
                Layout.preferredHeight: modelLabel.implicitHeight + Ui.s(2)
                radius: Ui.radius
                color: card.isMain ? Ui.accent : Ui.selectedFill
                Text {
                    textFormat: Text.PlainText
                    id: modelLabel
                    anchors.centerIn: parent
                    text: card.model
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    font.bold: card.isMain
                    color: card.isMain ? Ui.onAccent : Ui.fg
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                visible: card.tokens > 0
                text: card.isMain ? deckView.tokens(card.tokensIn) + " " + qsTr("in") + " · " + deckView.tokens(card.tokensOut) + " " + qsTr("out")
                                  : deckView.tokens(card.tokens)
                font.family: Ui.font
                font.pixelSize: Ui.caption
                font.bold: card.busiest
                color: card.busiest ? Ui.accent : Ui.muted
            }
        }
        RowLayout {
            width: parent.width
            spacing: Ui.s(6)
            Rectangle {
                visible: !card.isMain && card.model !== ""
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: subModel.implicitWidth + Ui.s(8)
                Layout.preferredHeight: subModel.implicitHeight + Ui.s(2)
                radius: Ui.radius
                color: Ui.selectedFill
                Text {
                    textFormat: Text.PlainText
                    id: subModel
                    anchors.centerIn: parent
                    text: card.model
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    color: Ui.fg
                }
            }
            Text {
                Layout.fillWidth: true
                text: (card.parentLabel !== "" ? "↳ " + card.parentLabel + " · " : "")
                    + (card.lane === "other" ? card.agentType + " · " : "")
                    + (card.isMain || (card.status === "running" && card.task !== card.description) ? card.task : "")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: card.isMain ? 1 : 2
                elide: Text.ElideRight
                font.family: Ui.font
                font.pixelSize: Ui.bodySmall
                color: Ui.muted
            }
        }
        // Effort: this agent's tokens against the busiest agent's.
        Rectangle {
            visible: card.tokens > 0 && agents.maxTokens > 0
            width: parent.width
            height: Ui.s(3)
            radius: height / 2
            color: Ui.selectedFill
            Rectangle {
                height: parent.height
                radius: parent.radius
                width: parent.width * Math.min(1, card.tokens / Math.max(1, agents.maxTokens))
                color: card.status === "running" ? Ui.accent : Ui.normalBorder
                Behavior on width { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
            }
        }
        Repeater {
            model: card.runningTasks
            delegate: line
        }
        // ▸ ✓ 3 finished tasks — click (or Enter) to list them.
        ListRow {
            id: foldRow
            visible: card.finishedTasks.length > 0
            width: body.width
            height: Ui.s(24)
            selected: card.finishedOpen
            cursor: card.deckView.navigating && card.deckView.curTask === card.finishedKey
            onClicked: {
                card.deckView.curNode = card.nodeId
                card.deckView.curTask = card.finishedKey
                card.deckView.toggle("f:" + card.nodeId)
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Ui.s(6)
                anchors.rightMargin: Ui.s(6)
                spacing: Ui.s(6)
                Text {
                    textFormat: Text.PlainText
                    Layout.preferredWidth: Ui.s(12)
                    horizontalAlignment: Text.AlignHCenter
                    text: card.finishedOpen ? "▾" : "▸"
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    color: Ui.muted
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: Ui.iconCheck + "  " + qsTr("%n finished task(s)", "", card.finishedTasks.length)
                    font.family: Ui.font
                    font.pixelSize: Ui.caption
                    color: foldRow.contentColor
                }
            }
        }
        Repeater {
            model: card.finishedOpen ? card.finishedTasks : []
            delegate: line
        }
    }

    Component {
        id: line
        TaskLine {
            required property var modelData
            width: body.width
            task: modelData
            session: card.deckView.session
            tick: card.deckView.tick
            open: card.deckView.isOpen("t:" + modelData.id)
            cursor: card.deckView.navigating && card.deckView.curTask === modelData.id
            onToggled: {
                card.deckView.curNode = card.nodeId
                card.deckView.curTask = modelData.id
                card.deckView.toggle("t:" + modelData.id)
            }
        }
    }
}
