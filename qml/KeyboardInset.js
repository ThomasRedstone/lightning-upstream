.pragma library

// How much of the window's bottom the on-screen keyboard covers, in the
// window's logical pixels.
//
// Platforms disagree about keyboardRectangle: logical window coordinates,
// or device pixels (Lomiri's Maliit with a scaled Qt 6), and some
// compositors resize the window instead of overlaying it. The rectangle is
// read in whichever unit places it inside the window, and a window that has
// already shrunk from its resting height is not inset a second time.
//
//   rect         Qt.inputMethod.keyboardRectangle ({x, y, width, height})
//   window       current window height, logical
//   resting      window height last seen with the keyboard hidden (0: unknown)
//   screen       screen height, logical (0: unknown)
//   dpr          Screen.devicePixelRatio
function overlap(visible, rect, window, resting, screen, dpr) {
    if (!visible || !rect || !(rect.height > 0) || !(window > 0))
        return 0
    if (resting > 0 && window < resting - 1)
        return 0
    var scales = [1]
    if (dpr > 1)
        scales.push(dpr)
    var cover = -1
    for (var i = 0; i < scales.length && cover < 0; ++i) {
        var s = scales[i]
        var y = rect.y / s
        var h = rect.height / s
        if (y >= 0 && y + h <= window + 1)
            cover = Math.min(h, window - y)
        else if (screen > 0 && Math.abs(y + h - screen) <= 1)
            cover = h // screen coordinates; the window ends at the screen's bottom
    }
    if (cover < 0)
        return 0
    // Never more than most of the window: a wrong unit must not push the
    // whole UI off the top.
    return Math.max(0, Math.min(cover, window * 0.75))
}
