import QtQuick
import QtQuick.Controls

// Single source of truth for the Open Deck Export design system: colors,
// spacing (8px grid), typography scale, and button metrics.
//
// Instantiated once in Main.qml and shared with ConverterWindow.qml so every
// color, spacing and typography value flows from one place.

QtObject {
    id: design

    // ---- Colors ----
    readonly property color bg: "#101114"
    readonly property color panel: "#191B20"
    readonly property color surface: "#24272E"
    readonly property color border: "#2B2E35"
    readonly property color textPrimary: "#FFFFFF"
    readonly property color textSecondary: "#9CA3AF"
    readonly property color accent: "#EF4444"
    readonly property color success: "#22C55E"
    readonly property color warning: "#F59E0B"
    readonly property color error: "#EF4444"

    // ---- Spacing (8px grid) ----
    readonly property int space8: 8
    readonly property int space16: 16
    readonly property int space24: 24
    readonly property int space32: 32
    readonly property int space48: 48

    // Component metrics
    readonly property int listItemHeight: 56
    readonly property int buttonHeight: 44
    readonly property int buttonRadius: 10

    // ---- Shell metrics (S2) ----
    readonly property int railWidth: 220
    readonly property int railMinWidth: 160
    readonly property int railMaxWidth: 340
    readonly property int surfaceRadius: 14
    readonly property int chipRadius: 8
    readonly property int borderWidth: 1

    // ---- Typography (pixelSize scale) ----
    readonly property int fontDisplay: 22
    readonly property int fontHeading: 15
    readonly property int fontBody: 13
    readonly property int fontCaption: 11
    readonly property int fontSmall: 10
}
