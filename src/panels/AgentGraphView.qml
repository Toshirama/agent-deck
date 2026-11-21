import QtQuick
import QtQuick.Controls
import "../kit"

// The current session's agents in lanes: the main agent across the top and,
// hanging from it, one lane per kind of work (explore, plan, build, other).
// In a lane the agents still working come first and the busiest of them on
// top; finished ones fold to one-line chips at the bottom. Each card lists
// the background shell tasks its agent started. A dot travels along the
// trunks whenever a message moves between two agents.
DeckPane {
    id: pane
    title: qsTr("Agents")
    shortcut: "Ctrl+5"

    property var session: deck.current
    property var expanded: ({})       // "nodeId" or "t:taskId" → open
    property var cards: ({})          // nodeId → its visible card, for routes
    property int tick: 0
    // Keyboard cursor: an agent card, or one of its task lines.
    property string curNode: ""
    property string curTask: ""
    readonly property bool navigating: flick.activeFocus

    readonly property var lanes: agents.lanes
    readonly property int agentCount: {
        let n = 1
        for (const l of lanes) n += l.count
        return n
    }
    readonly property real gutter: Ui.s(12)
    readonly property real laneGap: Ui.s(6)
    readonly property real minLane: Ui.s(150)
    readonly property real laneW: lanes.length === 0 ? 0
        : Math.max(minLane, (flick.width - Ui.rowPadX * 2 - laneGap * (lanes.length - 1)) / lanes.length)

    detail: agentCount > 1 ? qsTr("%n agent(s)", "", agentCount) : ""

    function focusList() {
        if (curNode === "") curNode = "main"
        flick.forceActiveFocus()
    }
    function isOpen(key) { return !!expanded[key] }
    function toggle(key) {
        const e = Object.assign({}, expanded)
        if (e[key]) delete e[key]
        else e[key] = true
        expanded = e
    }
    function tokens(n) {
        return n >= 1e6 ? (n / 1e6).toLocaleString(Qt.locale(), 'f', 2) + "M"
             : n >= 1000 ? (n / 1000).toLocaleString(Qt.locale(), 'f', n >= 1e5 ? 0 : 1) + "k" : String(Math.round(n))
    }

    Timer { interval: 1000; repeat: true; running: !!pane.session && pane.session.runningTasks > 0; onTriggered: pane.tick++ }

    // ---- message routes -------------------------------------------------

    readonly property real corner: Math.max(4, Math.min(8, Ui.radius + 4))
    // A polyline through `points` with rounded inner corners, as SVG.
    function rounded(points) {
        let d = `M ${points[0].x} ${points[0].y}`
        for (let i = 1; i < points.length - 1; ++i) {
            const p = points[i - 1], c = points[i], n = points[i + 1]
            const lenIn = Math.hypot(c.x - p.x, c.y - p.y), lenOut = Math.hypot(n.x - c.x, n.y - c.y)
            const r = Math.min(corner, lenIn / 2, lenOut / 2)
            if (r <= 0) { d += ` L ${c.x} ${c.y}`; continue }
            const ax = c.x - (c.x - p.x) / lenIn * r, ay = c.y - (c.y - p.y) / lenIn * r
            const bx = c.x + (n.x - c.x) / lenOut * r, by = c.y + (n.y - c.y) / lenOut * r
            d += ` L ${ax} ${ay} Q ${c.x} ${c.y} ${bx} ${by}`
        }
        const last = points[points.length - 1]
        return d + ` L ${last.x} ${last.y}`
    }
    // Where a lane card meets its trunk: the trunk point and the card's edge.
    function ends(card) {
        const p = card.mapToItem(canvas, 0, card.height / 2)
        return { trunk: { x: p.x - gutter / 2, y: p.y }, edge: { x: p.x, y: p.y } }
    }
    function route(fromId, toId) {
        const a = cards[fromId], b = cards[toId]
        if (!a || !b || a === b)
            return ""
        const top = mainSlot.height                  // the main card's bottom edge
        const bus = top + (lanesRow.y - top) / 2     // between main card and lane headers
        if (a.isMain || b.isMain) {
            const e = ends(a.isMain ? b : a)
            const pts = [{ x: e.trunk.x, y: top }, e.trunk, e.edge]
            return rounded(a.isMain ? pts : pts.reverse())
        }
        const ea = ends(a), eb = ends(b)
        if (Math.abs(ea.trunk.x - eb.trunk.x) < 1)
            return rounded([ea.edge, ea.trunk, eb.trunk, eb.edge])
        return rounded([ea.edge, ea.trunk, { x: ea.trunk.x, y: bus }, { x: eb.trunk.x, y: bus }, eb.trunk, eb.edge])
    }

    Connections {
        target: agents
        function onPulse(from, to) {
            const svg = pane.route(from, to)
            if (svg !== "")
                dotComponent.createObject(canvas, { svg: svg })
        }
    }

    // ---- keyboard -------------------------------------------------------

    // The lane columns, left to right.
    function laneItems() {
        const list = []
        for (const c of lanesRow.children)
            if (c.laneKey !== undefined) list.push(c)
        return list.sort((a, b) => a.x - b.x)
    }
    // The cursor stops of a lane (-1 = the main agent), top to bottom.
    function stops(lane) {
        const cardsIn = []
        if (lane < 0) {
            for (const c of mainSlot.children) if (c.visible && c.nodeId !== undefined) cardsIn.push(c)
        } else {
            const item = laneItems()[lane]
            if (item) for (const c of item.column.children) if (c.visible && c.nodeId !== undefined) cardsIn.push(c)
        }
        cardsIn.sort((a, b) => a.y - b.y)
        const list = []
        for (const c of cardsIn) {
            list.push({ node: c.nodeId, task: "", card: c })
            if (c.chip)
                continue
            for (const t of c.runningTasks) list.push({ node: c.nodeId, task: t.id, card: c, running: true })
            if (c.finishedTasks.length > 0) {
                list.push({ node: c.nodeId, task: c.finishedKey, card: c, fold: true })
                if (c.finishedOpen)
                    for (const t of c.finishedTasks) list.push({ node: c.nodeId, task: t.id, card: c })
            }
        }
        return list
    }
    property int lastLane: 0
    function where() {
        for (let lane = -1; lane < laneItems().length; ++lane) {
            const s = stops(lane)
            for (let i = 0; i < s.length; ++i)
                if (s[i].node === curNode && s[i].task === curTask) return { lane: lane, i: i, stops: s }
        }
        return { lane: -1, i: 0, stops: stops(-1) }
    }
    function go(stop) {
        if (!stop) return
        curNode = stop.node
        curTask = stop.task
        const p = stop.card.mapToItem(flick.contentItem, 0, 0)
        if (p.y < flick.contentY) flick.contentY = Math.max(0, p.y - Ui.s(8))
        else if (p.y + stop.card.height > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, p.y + stop.card.height - flick.height + Ui.s(8))
        if (p.x < flick.contentX) flick.contentX = Math.max(0, p.x - gutter)
        else if (p.x + stop.card.width > flick.contentX + flick.width)
            flick.contentX = Math.min(flick.contentWidth - flick.width, p.x + stop.card.width - flick.width + Ui.s(8))
    }
    function move(dLane, dRow) {
        const w = where()
        const lanesN = laneItems().length
        if (dRow !== 0) {
            const i = w.i + dRow
            if (i >= 0 && i < w.stops.length) return go(w.stops[i])
            if (i < 0 && w.lane >= 0) { lastLane = w.lane; const s = stops(-1); return go(s[s.length - 1]) }
            if (i >= w.stops.length && w.lane < 0 && lanesN > 0) return go(stops(Math.min(lastLane, lanesN - 1))[0])
            return
        }
        if (w.lane < 0 || lanesN === 0) return
        const lane = Math.max(0, Math.min(lanesN - 1, w.lane + dLane))
        if (lane === w.lane) return
        lastLane = lane
        const s = stops(lane)
        go(s[Math.min(w.i, s.length - 1)])
    }

    // ---- view -----------------------------------------------------------

    Flickable {
        id: flick
        anchors.fill: parent
        activeFocusOnTab: true
        clip: true
        contentWidth: Math.max(width, canvas.width + Ui.rowPadX * 2)
        contentHeight: canvas.height + Ui.rowPadX * 2 + Ui.s(12)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: Bar {}
        ScrollBar.horizontal: Bar {}

        Keys.onUpPressed: pane.move(0, -1)
        Keys.onDownPressed: pane.move(0, 1)
        Keys.onLeftPressed: pane.move(-1, 0)
        Keys.onRightPressed: pane.move(1, 0)
        Keys.onReturnPressed: {
            if (pane.curTask.startsWith("finished:")) pane.toggle("f:" + pane.curNode)
            else if (pane.curTask !== "") pane.toggle("t:" + pane.curTask)
            else if (pane.cards[pane.curNode] && pane.cards[pane.curNode].compact) pane.toggle(pane.curNode)
        }
        Keys.onPressed: event => {
            if (event.key === Qt.Key_S && !event.modifiers && pane.curTask !== "" && pane.session) {
                const w = pane.where()
                const stop = w.stops[w.i]
                if (stop && stop.running) pane.session.stopTask(pane.curTask)
                event.accepted = true
            }
        }

        Item {
            id: canvas
            x: Ui.rowPadX
            y: Ui.rowPadX
            width: Math.max(flick.width - Ui.rowPadX * 2, lanesRow.width)
            height: lanesRow.visible ? lanesRow.y + lanesRow.height : mainSlot.height

            // The main agent, across the top; it stays in view when the
            // lanes scroll sideways.
            Column {
                id: mainSlot
                x: Math.max(0, Math.min(flick.contentX, canvas.width - width))
                width: flick.width - Ui.rowPadX * 2
                Repeater {
                    model: agents
                    delegate: AgentCard { deckView: pane; laneKey: ""; width: mainSlot.width }
                }
            }

            Row {
                id: lanesRow
                visible: pane.lanes.length > 0
                y: mainSlot.height + Ui.s(14)
                spacing: pane.laneGap
                Repeater {
                    model: pane.lanes
                    delegate: Item {
                        id: laneItem
                        required property var modelData
                        readonly property string laneKey: modelData.key
                        readonly property alias column: laneColumn
                        width: pane.laneW
                        height: laneColumn.height

                        // Where the trunk ends: the middle of the lane's last card.
                        readonly property real trunkEnd: {
                            laneColumn.height
                            let end = header.height
                            for (const c of laneColumn.children)
                                if (c.visible && c.nodeId !== undefined) end = Math.max(end, c.y + c.height / 2)
                            return end
                        }
                        // The trunk, from the main card down the lane's left side.
                        Rectangle {
                            x: pane.gutter / 2 - width / 2
                            y: -(lanesRow.y - mainSlot.height)
                            width: 1.5
                            height: laneItem.trunkEnd - y
                            color: laneItem.modelData.running > 0 ? Ui.accent : Ui.normalBorder
                        }

                        Column {
                            id: laneColumn
                            width: parent.width
                            spacing: Ui.s(6)
                            Rectangle {
                                id: header
                                x: pane.gutter
                                width: parent.width - pane.gutter
                                height: headerText.implicitHeight + Ui.s(4)
                                color: Ui.bg
                                SectionHeader {
                                    id: headerText
                                    width: parent.width
                                    wrapMode: Text.Wrap
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: laneItem.modelData.title.toUpperCase() + " · " + laneItem.modelData.count
                                        + (laneItem.modelData.running > 0 ? " " + qsTr("(%1 running)").arg(laneItem.modelData.running) : "")
                                }
                            }
                            Repeater {
                                model: agents
                                delegate: AgentCard {
                                    deckView: pane
                                    laneKey: laneItem.laneKey
                                    x: pane.gutter
                                    width: laneColumn.width - pane.gutter
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Text {
        textFormat: Text.PlainText
        anchors.centerIn: parent
        visible: !deck.current
        text: qsTr("Open a chat to see its agents.")
        font.family: Ui.font
        font.pixelSize: Ui.body
        color: Ui.muted
    }

    Component {
        id: dotComponent
        Rectangle {
            id: dot
            property string svg
            width: Ui.s(9); height: width; radius: width / 2
            color: Ui.accent
            border.color: Ui.bg
            border.width: 2
            z: 10
            PathAnimation {
                running: true
                target: dot
                duration: 900
                easing.type: Easing.InOutQuad
                anchorPoint: Qt.point(dot.width / 2, dot.height / 2)
                path: Path { PathSvg { path: dot.svg } }
                onFinished: dot.destroy()
            }
        }
    }
}
