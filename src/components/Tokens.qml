pragma Singleton
import QtQuick

QtObject {
    readonly property var presets: ({
        nila: {
            canvas: "#0b0d14",
            surface: "#12151f",
            raised: "#1a1e2b",
            highlight: "#262c3f",
            text: "#e6e9f2",
            textSecondary: "#cdd3e4",
            textMuted: "#8c93aa",
            defaultAccent: "#8fa8ff"
        },
        diya: {
            canvas: "#0f0c09",
            surface: "#171310",
            raised: "#201a15",
            highlight: "#2e261f",
            text: "#efe8de",
            textSecondary: "#ddd3c5",
            textMuted: "#988d7d",
            defaultAccent: "#e3a84f"
        },
        kajal: {
            canvas: "#09090a",
            surface: "#111112",
            raised: "#19191b",
            highlight: "#28282c",
            text: "#ececec",
            textSecondary: "#d4d4d8",
            textMuted: "#8f8f94",
            defaultAccent: "#e8e4da"
        },
        hari: {
            canvas: "#0a0f0d",
            surface: "#101714",
            raised: "#17211c",
            highlight: "#23312a",
            text: "#e4ece7",
            textSecondary: "#ccd8d1",
            textMuted: "#86968d",
            defaultAccent: "#86cba3"
        }
    })

    readonly property bool useOmarchySurfaces: backend.themePreset === "omarchy" && theme.mode !== "light"
    readonly property var activePreset: presets[backend.themePreset] || presets.nila

    readonly property color canvas: useOmarchySurfaces ? theme.darkerBackground : activePreset.canvas
    readonly property color surface: useOmarchySurfaces ? theme.darkBackground : activePreset.surface
    readonly property color raised: useOmarchySurfaces ? theme.background : activePreset.raised
    readonly property color highlight: useOmarchySurfaces ? theme.selection : activePreset.highlight

    readonly property color text: useOmarchySurfaces ? theme.brightForeground : activePreset.text
    readonly property color textSecondary: useOmarchySurfaces ? theme.foreground : activePreset.textSecondary
    readonly property color textMuted: theme.ensureContrast(
        useOmarchySurfaces ? theme.darkForeground : activePreset.textMuted,
        surface,
        4.5
    )

    readonly property color border: theme.withAlpha(textSecondary, 0.12)
    readonly property color backdrop: theme.withAlpha(canvas, 0.80)

    readonly property color rawAccent: (backend.themePreset === "omarchy" || backend.accentFollowsOmarchy)
        ? theme.accent
        : activePreset.defaultAccent
    readonly property color accent: theme.ensureContrast(rawAccent, surface, 3.0)
    readonly property color onAccent: theme.foregroundFor(accent)

    readonly property color danger: theme.ensureContrast(theme.red, surface, 4.5)
    readonly property color rajas: theme.ensureContrast(theme.yellow, surface, 4.5)
    readonly property color sattva: theme.ensureContrast(theme.green, surface, 4.5)
    readonly property color tamas: theme.mixColors(theme.blue, surface, 0.5)

    readonly property int r: Math.min(theme.radius, 8)
    readonly property string monoFont: "monospace"
}
