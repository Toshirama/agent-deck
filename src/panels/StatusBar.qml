import QtQuick
import QtQuick.Layouts
import "../kit"

// One line of facts about the current session, set like the Omarchy bar:
// the theme background, small text, segments apart.
Rectangle {
    id: bar
    property var session: deck.current
    signal shortcutsRequested()
    implicitHeight: Ui.s(26)
    color: Ui.bg

    function tokens(n) {
        return n >= 1000 ? (n / 1000).toLocaleString(Qt.locale(), 'f', n >= 100000 ? 0 : 1) + "k" : String(n)
    }
    function percent(v) { return Math.round(v * 100) + " %" }

    component Segment: Text {
        font.family: Ui.font
        font.pixelSize: Ui.bodySmall
        color: Ui.muted
        Layout.alignment: Qt.AlignVCenter
    }

    Rule { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Ui.rowPadX
        anchors.rightMargin: Ui.rowPadX
        spacing: Ui.s(18)

        Segment {
            Layout.fillWidth: true
            elide: Text.ElideMiddle
            text: bar.session ? Ui.iconFolder + "  " + bar.session.projectPath.replace(/^\/home\/[^\/]+/, "~") : ""
        }
        Segment {
            visible: !!bar.session && bar.session.gitBranch !== ""
            text: bar.session ? "\ue725 " + bar.session.gitBranch + (bar.session.worktreePath !== "" ? " (" + qsTr("worktree") + ")" : "") : ""
            color: bar.session && bar.session.worktreePath !== "" ? Ui.warn : Ui.muted
        }
        Segment {
            visible: !!bar.session && bar.session.runningTasks > 0
            text: bar.session ? qsTr("%n task(s) running", "", bar.session.runningTasks) : ""
            color: Ui.accent
        }
        Segment {
            visible: !!bar.session && bar.session.contextTokens > 0
            text: bar.session ? qsTr("Context %1").arg(bar.tokens(bar.session.contextTokens)) : ""
        }
        Segment {
            visible: !!bar.session && bar.session.fiveHourUsage >= 0
            text: bar.session ? qsTr("5 h %1").arg(bar.percent(bar.session.fiveHourUsage)) : ""
            color: bar.session && bar.session.fiveHourUsage > 0.8 ? Ui.urgent : Ui.muted
        }
        Segment {
            visible: !!bar.session && bar.session.weekUsage >= 0
            text: bar.session ? qsTr("7 d %1").arg(bar.percent(bar.session.weekUsage)) : ""
            color: bar.session && bar.session.weekUsage > 0.8 ? Ui.urgent : Ui.muted
        }
        // Signed out, or the sign-in ends soon: say so, and sign in on click.
        Btn {
            visible: deck.loginNeeded
            Layout.alignment: Qt.AlignVCenter
            compact: true
            fontSize: Ui.bodySmall
            foreground: Ui.urgent
            icon: Ui.iconWarning
            text: !deck.loggedIn ? qsTr("Signed out — log in")
                 : qsTr("Sign-in ends %1 — log in").arg(deck.loginExpires.toLocaleDateString(Qt.locale(), Locale.ShortFormat))
            tooltip: deck.account !== "" ? deck.account : ""
            onClicked: deck.login()
        }
        Segment {
            visible: deck.cliVersion !== ""
            text: "Claude Code " + deck.cliVersion
        }
        Btn {
            Layout.alignment: Qt.AlignVCenter
            compact: true
            fontSize: Ui.bodySmall
            icon: "\uf02d"
            tooltip: qsTr("Shortcuts and commands") + "  Ctrl+I"
            onClicked: bar.shortcutsRequested()
        }
    }
}
