import QtQuick
import QtQuick.Layouts
import "../kit"

// Starts a session in any folder: pick a recent project or type a path.
Sheet {
    id: dialog
    title: qsTr("New session")
    width: Math.min(Ui.s(560), parent ? parent.width - Ui.s(40) : Ui.s(560))
    property string path: ""
    property string model: ""
    property string mode: "auto"
    property string effort: ""
    property bool fast: false
    property bool worktree: false
    property string worktreeName: ""

    onAboutToShow: {
        const projects = deck.recentProjects()
        if (path === "" && projects.length > 0)
            path = projects[0]
        pathField.text = path.replace(/^\/home\/[^\/]+/, "~")
        pathField.forceActiveFocus()
    }
    function accept() {
        const p = pathField.text.trim()
        if (p === "")
            return
        deck.newSession(p, model, mode, worktree ? (worktreeName.trim() !== "" ? worktreeName.trim() : "-") : "")
        if (deck.current) {
            if (effort !== "") deck.current.setEffort(effort)
            if (fast) deck.current.setFastMode(true)
        }
        path = deck.expandPath(p)
        close()
    }

    ColumnLayout {
        width: dialog.availableWidth
        spacing: Ui.s(12)

        Field {
            id: pathField
            Layout.fillWidth: true
            hint: Ui.iconFolder + "  " + qsTr("Project folder")
            onAccepted: dialog.accept()
            KeyNavigation.tab: recent
            // ↓ enters the recent projects.
            Keys.onDownPressed: if (recent.count > 0) { recent.currentIndex = 0; recent.forceActiveFocus() }
        }

        SectionHeader { text: qsTr("Recent projects") }
        ListView {
            id: recent
            // Re-read when the session scan finishes after the sheet opened.
            model: dialog.visible && sessions.count >= 0 ? deck.recentProjects() : []
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Ui.s(180), contentHeight)
            clip: true
            spacing: 1
            activeFocusOnTab: true
            currentIndex: 0
            KeyNavigation.tab: modelList
            // ↑↓ walk the list and fill the path; Enter starts; ↑ from the
            // first row returns to the path field, ↓ from the last goes on.
            function fill() { if (count > 0) pathField.text = String(model[currentIndex]).replace(/^\/home\/[^\/]+/, "~") }
            Keys.onUpPressed: {
                if (currentIndex <= 0) pathField.forceActiveFocus()
                else { currentIndex--; fill(); positionViewAtIndex(currentIndex, ListView.Contain) }
            }
            Keys.onDownPressed: {
                if (currentIndex >= count - 1) modelList.forceActiveFocus()
                else { currentIndex++; fill(); positionViewAtIndex(currentIndex, ListView.Contain) }
            }
            Keys.onReturnPressed: { fill(); dialog.accept() }
            Keys.onEnterPressed: { fill(); dialog.accept() }
            delegate: ListRow {
                id: projectRow
                required property string modelData
                required property int index
                readonly property string shown: modelData.replace(/^\/home\/[^\/]+/, "~")
                width: ListView.view.width
                height: Ui.rowHeight
                selected: pathField.text === shown
                cursor: ListView.view.activeFocus && ListView.isCurrentItem
                onClicked: { ListView.view.currentIndex = index; pathField.text = shown }
                onDoubleClicked: { pathField.text = shown; dialog.accept() }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    x: Ui.s(8)
                    width: parent.width - Ui.s(16)
                    elide: Text.ElideMiddle
                    text: projectRow.shown
                    font.family: Ui.font
                    font.pixelSize: Ui.body
                    color: projectRow.contentColor
                }
            }
        }

        SectionHeader { text: qsTr("Model") }
        PickList {
            id: modelList
            edgeNav: true
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Ui.s(200), contentHeight)
            rowHeight: Ui.s(36)
            focus: false
            entries: (deck.models.length ? deck.models : [{ value: "default", displayName: qsTr("Default") }])
                     .map(m => ({ title: m.displayName || m.value, detail: m.description || "", value: m.value }))
            chosen: dialog.model === "" ? "default" : dialog.model
            onCurrentIndexChanged: if (count > 0) dialog.model = entries[currentIndex].value === "default" ? "" : entries[currentIndex].value
            onPicked: dialog.accept()
            readonly property var info: deck.models.length > currentIndex && currentIndex >= 0 ? deck.models[currentIndex] : ({})
        }
        RowLayout {
            spacing: Ui.s(16)
            visible: !!modelList.info.supportsEffort || !!modelList.info.supportsFastMode
            Segmented {
                visible: !!modelList.info.supportsEffort
                value: dialog.effort
                onPicked: v => dialog.effort = v
                options: [{ text: qsTr("Auto"), value: "" }].concat((modelList.info.supportedEffortLevels || []).map(l => ({ text: l, value: l })))
            }
            Toggle {
                visible: !!modelList.info.supportsFastMode
                text: qsTr("Fast")
                checked: dialog.fast
                onToggled: on => dialog.fast = on
            }
        }

        RowLayout {
            spacing: Ui.gap
            Toggle {
                id: wtToggle
                text: qsTr("In a new git worktree")
                checked: dialog.worktree
                onToggled: on => dialog.worktree = on
            }
            Field {
                visible: dialog.worktree
                Layout.preferredWidth: Ui.s(220)
                hint: qsTr("name (optional)")
                vertNav: true
                text: dialog.worktreeName
                onTextChanged: dialog.worktreeName = text
            }
        }

        SectionHeader { text: qsTr("Permissions") }
        Segmented {
            value: dialog.mode
            onPicked: v => dialog.mode = v
            options: [
                { text: qsTr("Ask"), value: "default" },
                { text: qsTr("Auto"), value: "auto" },
                { text: qsTr("Accept edits"), value: "acceptEdits" },
                { text: qsTr("Plan"), value: "plan" }
            ]
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Ui.s(6)
            spacing: Ui.gap
            Item { Layout.fillWidth: true }
            Btn { text: qsTr("Cancel"); tooltip: "Esc"; onClicked: dialog.close() }
            Btn { text: qsTr("Start"); primary: true; enabled: pathField.text.trim() !== ""; onClicked: dialog.accept() }
        }
    }
}
