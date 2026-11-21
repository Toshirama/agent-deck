pragma Singleton
import QtQuick

// The Omarchy shell's design tokens, mirrored for this app so it reads as
// part of the desktop: one background, the system monospace font and its
// size scale, foreground-alpha state fills, 1px borders, Hyprland's corner
// rounding, and Nerd Font glyphs for icons. Values come from the theme's
// colors.toml and shell.toml through the C++ Theme.
QtObject {
    // Palette
    readonly property color bg: theme.colors.background
    readonly property color fg: theme.colors.foreground
    readonly property color muted: theme.colors.muted
    readonly property color accent: theme.accent
    readonly property color onAccent: theme.accentForeground
    readonly property color urgent: theme.colors.red
    readonly property color ok: theme.colors.green
    readonly property color warn: theme.colors.yellow
    readonly property color activeBorder: theme.activeBorder

    // State tokens, as the shell computes them: the foreground at an alpha.
    readonly property color normalFill: Qt.alpha(fg, theme.normalFill)
    readonly property color hoverFill: Qt.alpha(fg, theme.hoverFill)
    readonly property color selectedFill: Qt.alpha(fg, theme.selectedFill)
    readonly property color pressedFill: Qt.alpha(fg, theme.pressedFill)
    readonly property color normalBorder: Qt.alpha(fg, theme.normalBorder)
    readonly property color hoverBorder: Qt.alpha(fg, theme.hoverBorder)
    readonly property color rule: Qt.alpha(fg, 0.12)
    readonly property color sectionText: Qt.darker(fg, 1.4)

    // Shape
    readonly property int radius: theme.radius

    // Typography
    readonly property string font: theme.fontFamily
    readonly property int caption: theme.caption
    readonly property int bodySmall: theme.bodySmall
    readonly property int body: theme.body
    readonly property int subtitle: theme.subtitle
    readonly property int title: theme.title
    readonly property int heading: theme.heading

    // Spacing, scaled like the shell's.
    function s(n) { return Math.round(n * theme.spacing) }
    readonly property int gap: s(8)
    readonly property int padX: s(10)
    readonly property int padY: s(6)
    readonly property int rowPadX: s(12)
    readonly property int controlHeight: s(28)
    readonly property int rowHeight: s(28)
    readonly property int panelPadding: s(18)
    readonly property int headerHeight: s(34)

    // Motion, from the shell's easing.
    readonly property var easeOut: [0.22, 1, 0.36, 1, 1, 1]

    // Nerd Font glyphs (Font Awesome range, in every Nerd Font).
    readonly property string iconPlus: ""
    readonly property string iconLeft: ""
    readonly property string iconRight: ""
    readonly property string iconClose: ""
    readonly property string iconCheck: ""
    readonly property string iconTrash: ""
    readonly property string iconSearch: ""
    readonly property string iconStop: ""
    readonly property string iconMic: "󰍬"
    readonly property string iconSend: ""
    readonly property string iconFolder: ""
    readonly property string iconBack: ""
    readonly property string iconSpinner: ""
    readonly property string iconQuestion: ""
    readonly property string iconWarning: ""
    readonly property string iconHistory: ""
    readonly property string iconFile: ""
    readonly property string iconForward: "\uf04e"
    readonly property string iconPause: "\uf04c"
    readonly property string iconPencil: "\uf040"
    readonly property string iconHand: "\uf256"
    readonly property string iconInsert: "\uf0ea"
    readonly property string iconInfo: "\uf05a"
    readonly property string iconFork: "\uf126"
    readonly property string iconUndo: "\uf0e2"

    // How each permission mode reads in the mode line, after the CLI's own
    // footer ("accept edits on", "plan mode on").
    function modeLabel(mode) {
        return mode === "auto" ? qsTr("auto mode on")
             : mode === "acceptEdits" ? qsTr("accept edits on")
             : mode === "plan" ? qsTr("plan mode on")
             : mode === "bypassPermissions" ? qsTr("bypass permissions on")
             : mode === "dontAsk" ? qsTr("don't ask mode on")
             : qsTr("asks before each tool")
    }
    function modeIcon(mode) {
        return mode === "plan" ? iconPause : mode === "default" || mode === "" ? iconHand : iconForward + iconForward
    }
    function modeColor(mode) {
        return mode === "auto" ? accent
             : mode === "acceptEdits" ? theme.colors.magenta
             : mode === "plan" ? theme.colors.cyan
             : mode === "bypassPermissions" ? urgent
             : muted
    }
}
