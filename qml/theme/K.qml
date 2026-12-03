pragma Singleton
import QtQuick
import Katsodi.App

// Design tokens of the native client: the 2026-11 redesign ("Quiet chrome.
// Content leads.", Figma "Katsodi · Obsidian"). Neutral surfaces, one
// accent (the palette's primary), colour from the artwork on screen.
// Every token is derived from the active Katsodi palette (Theme.c), so all
// themes (Obsidian, Ember, Aurora, Violet, Paper, System) take the design.
QtObject {
    readonly property bool still: Prefs.reduceMotion
    // Motion: short and soft; zero when motion is reduced or resources low.
    readonly property int fast: still ? 0 : 140
    readonly property int base: still ? 0 : 240
    readonly property int slow: still ? 0 : 460
    readonly property int easing: Easing.OutCubic
    readonly property int spring: Easing.OutBack

    // Shape: radius 6 / 10 / 14 / 20 / 24 / full.
    readonly property int rTiny: 6
    readonly property int rSmall: 10
    readonly property int rCard: 14
    readonly property int rPanel: 20
    readonly property int rModal: 24
    readonly property int rail: 72
    // Controls: 32 / 40 / 48.
    readonly property int hSmall: 32
    readonly property int hControl: 40
    readonly property int hLarge: 48
    // The page's side gutter and the gap between sections.
    readonly property int gutter: 32
    readonly property int section: 40

    // Time in rooms as people say it: "45 мин", then "1,5 ч" (one decimal under ten hours), "12 ч".
    function duration(minutes) {
        const m = Math.max(0, Math.round(minutes))
        if (m < 60)
            return I18n.s.durationMinutes.replace("{n}", m)
        const h = m / 60
        const n = h < 10 ? Number(h).toLocaleString(Qt.locale(I18n.locale), "f", 1).replace(/[.,]0$/, "") : Math.round(h)
        return I18n.s.durationHours.replace("{n}", n)
    }
    function mix(a, b, t) { return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1) }

    // --- Surfaces -------------------------------------------------------------
    /** The rail, the title bar's pills, the floating bars (with the window's blur behind). */
    readonly property color railFill: Theme.dark ? Qt.alpha(Theme.c.surface, 0.8) : Qt.rgba(1, 1, 1, 0.78)
    /** Big panels: the track list, the chat column, the settings content. */
    readonly property color panel: Theme.dark ? Qt.alpha(mix(Theme.c.surface, Theme.c.surfaceElevated, 0.25), 0.74) : Qt.rgba(1, 1, 1, 0.7)
    /** Inputs, setting groups, chips, menus. */
    readonly property color raised: Theme.dark ? Theme.c.surfaceElevated : Qt.rgba(1, 1, 1, 0.86)
    readonly property color hover: Theme.dark ? Theme.c.surfaceHover : mix(Theme.c.surface, Theme.c.surfaceHover, 0.7)
    /** The selected chip or nav item, a pressed control. */
    readonly property color selected: Theme.dark ? Qt.lighter(Theme.c.surfaceHover, 1.22) : Theme.c.surfaceHover
    /** The settings navigation pane. */
    readonly property color sunken: Theme.dark ? Qt.darker(Theme.c.background, 1.45) : mix(Theme.c.background, Theme.c.surfaceElevated, 0.6)
    // The bright neutral button (media actions: Play all, Join) and the play disc.
    readonly property color light: Theme.dark ? mix(Theme.c.foreground, Qt.rgba(0.902, 0.918, 0.933, 1), 0.6) : Theme.c.foreground
    readonly property color lightInk: Theme.dark ? Theme.c.background : Theme.c.surface
    // Lines: a 1 px hairline around panels and cards; stronger for inputs.
    readonly property color hairline: Theme.dark ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(0, 0, 0, 0.07)
    readonly property color line: Theme.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.14)
    readonly property color live: "#ff5464"
    readonly property color closeHover: "#e5484d"
    readonly property color scrim: Qt.rgba(0, 0, 0, Theme.dark ? 0.55 : 0.35)

    // --- Text -------------------------------------------------------------------
    readonly property color text: Theme.c.foreground
    readonly property color muted: Theme.c.mutedForeground
    readonly property color faint: mix(Theme.c.mutedForeground, Theme.c.background, Theme.dark ? 0.38 : 0.3)

    // --- The former names (used across the screens), mapped onto the design.
    readonly property color glass: panel
    readonly property color glassStrong: railFill
    readonly property color glassHover: hover
    readonly property color stroke: hairline
    readonly property color strokeStrong: line
    readonly property color highlight: Theme.dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(1, 1, 1, 0.9)
}
