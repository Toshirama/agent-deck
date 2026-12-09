import QtQuick
import QtQuick.Layouts
import "../kit"

// Which project this chat's tasks and notes belong to: pick a recent one,
// type a folder, or keep them to this chat only.
Sheet {
    id: sheet
    title: tasks.projectRoot !== "" ? qsTr("Tasks & notes for %1").arg(tasks.projectRoot.split("/").filter(Boolean).pop()) : qsTr("Tasks & notes: this chat only")
    width: Math.min(Ui.s(560), parent ? parent.width - Ui.s(40) : Ui.s(560))
    property var projects: []
    readonly property string sid: deck.current ? deck.current.sessionId : ""
    function openSheet() {
        projects = binding.recentProjects()
        folder.visible = false
        open()
    }
    function pick(path) {
        const root = binding.resolveRoot(path)
        if (sid === "" || root === "") return
        notes.save()
        binding.attach(sid, root)
        close()
    }
    function detach() {
        if (sid === "") return
        notes.save()
        binding.detach(sid)
        close()
    }

    ColumnLayout {
        width: sheet.availableWidth
        spacing: Ui.s(10)

        SectionHeader { text: qsTr("Recent projects") }
        Text {
            visible: sheet.projects.length === 0
            textFormat: Text.PlainText
            text: qsTr("No projects yet.")
            font.family: Ui.font
            font.pixelSize: Ui.bodySmall
            color: Ui.muted
        }
        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Ui.s(220), contentHeight)
            clip: true
            spacing: 1
            model: sheet.projects
            delegate: ListRow {
                required property string modelData
                width: ListView.view.width
                height: Ui.s(44)
                selected: modelData === tasks.projectRoot
                onClicked: sheet.pick(modelData)
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Ui.s(10)
                    width: parent.width - Ui.s(20)
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        elide: Text.ElideRight
                        text: modelData.split("/").filter(Boolean).pop() || modelData
                        font.family: Ui.font
                        font.pixelSize: Ui.body
                        color: parent.parent.contentColor
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        elide: Text.ElideMiddle
                        text: modelData
                        font.family: Ui.font
                        font.pixelSize: Ui.caption
                        color: Ui.muted
                    }
                }
            }
        }

        Field {
            id: folder
            visible: false
            Layout.fillWidth: true
            hint: Ui.iconFolder + "  " + qsTr("Project folder")
            onAccepted: sheet.pick(deck.expandPath(text.trim()))
        }
        RowLayout {
            spacing: Ui.gap
            Btn {
                text: qsTr("Choose folder…")
                bordered: true
                onClicked: { folder.visible = true; folder.forceActiveFocus() }
            }
            Btn {
                text: qsTr("Detach (this chat only)")
                enabled: tasks.projectRoot !== ""
                onClicked: sheet.detach()
            }
        }
    }
}
