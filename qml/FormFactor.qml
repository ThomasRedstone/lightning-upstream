pragma Singleton
import QtQuick

// Size-class singleton for the convergent shell.
//
// Ubuntu Touch runs one binary across phone, tablet and external display, so
// the layout has to reflow rather than fork. This is the single place that
// decides which size class the window is in; nothing else should compare a
// width against a magic number.
//
// The two existing ad-hoc thresholds in TimelinePane.qml (thread panel at
// 660, info panel at 700) predate this and still live there — they are pane
// -relative, not window-relative, so they are not the same measurement and
// were deliberately left alone.
//
// `windowWidth` is pushed from Main.qml. It is 0 until that binding runs,
// and every class below is false at 0, which lands on `columns === 3` — the
// existing desktop layout. Unbound therefore means "behave exactly as
// before", not "collapse to a phone".
QtObject {
    // Live window geometry, pushed by Main.qml.
    property real windowWidth: 0
    property real windowHeight: 0

    // Breakpoints, in logical pixels.
    //
    // 600 is where the shell stops fitting: the rail (68) plus the room
    // list's own minimum (240) plus the timeline's minimum (320) is 628, so
    // anything below that is already clipping something. 1000 is where a
    // third column (thread / room info, 340) becomes comfortable rather
    // than cramped.
    readonly property int compactMaxWidth: 600
    readonly property int mediumMaxWidth: 1000

    // Exactly one of these is true for any width > 0.
    readonly property bool compact: windowWidth > 0 && windowWidth < compactMaxWidth
    readonly property bool medium: windowWidth >= compactMaxWidth
                                   && windowWidth < mediumMaxWidth
    readonly property bool expanded: windowWidth >= mediumMaxWidth

    // How many shell columns the window can host. Defaults to 3 while
    // unbound so the desktop layout is the fail-safe.
    readonly property int columns: compact ? 1 : (medium ? 2 : 3)

    // Touch sizing. A finger needs a bigger target than a mouse pointer, and
    // the design's 34px controls are below every published guideline. Rather
    // than fork the controls, callers pass their design size through
    // `touch()` and get it back unchanged on a pointer-driven window.
    readonly property int minTouchTarget: 44
    function touch(px) {
        return compact ? Math.max(px, minTouchTarget) : px
    }
}
