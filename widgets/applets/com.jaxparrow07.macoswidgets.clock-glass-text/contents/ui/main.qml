import org.mineralgl
import org.kde.kirigami as Kirigami
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.kcmutils as KCMUtils
import "components"
import "widget"

PlasmoidItem {
    id: root

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground


    PlasmaCore.Action {
        id: timeAction
        text: i18n("Adjust Date and Time…")
        icon.name: "preferences-system-time"
        onTriggered: KCMUtils.KCMLauncher.openSystemSettings("kcm_clock")
    }

    Plasmoid.contextualActions: [timeAction]
    preferredRepresentation: fullRepresentation

    WidgetColors {
        id: colors
    }

    readonly property string dayFontName: Kirigami.Theme.defaultFont.family
    readonly property string glyphFontName: {
        const choice = plasmoid.configuration.glyphFont
        if (choice === 2) return "monospace"
        if (choice === 3) return "serif"
        return dayFontName
    }

    // --- Time state (minute resolution; bumped once per minute) ---
    property date now: new Date()
    readonly property int hour12: ((now.getHours() + 11) % 12) + 1
    readonly property int minute: now.getMinutes()
    // "Date Day", e.g. "17 Wednesday" (no comma — the soft font's comma glyph
    // renders like a raised apostrophe, so a plain space separates them).
    readonly property string dayName: Qt.formatDate(now, "d  dddd")

    Timer {
        id: minuteWatchdog
        interval: 1000
        repeat: true
        running: true
        onTriggered: {
            const n = new Date();
            if (n.getMinutes() !== root.now.getMinutes()
                || n.getHours() !== root.now.getHours()
                || n.getDate() !== root.now.getDate()) {
                root.now = n;
            }
        }
    }

    fullRepresentation: Item {
        id: full
        Layout.preferredWidth:  full.width  > 0 ? full.width  : 300
        Layout.preferredHeight: full.height > 0 ? full.height : 180
        Layout.minimumWidth: 180
        Layout.minimumHeight: 110

        // Shared typographic metrics for both the mask and the overlay.
        readonly property real _bigFont: Math.min(full.width * 0.42, full.height * 0.62)
        readonly property real _avail: Math.max(40, full.width * 0.86)

        // 1. Off-screen MASK: white glyphs on transparent. Not drawn directly;
        //    captured by TextGlass as the glass silhouette. Centered exactly
        //    like the overlay below.
        GlassClockText {
            id: glyphMask
            visible: false
            anchors.centerIn: parent
            width: full.width
            height: full.height
            fontFamily: root.glyphFontName
            dayFontFamily: root.dayFontName
            fontPixelSize: full._bigFont
            availableWidth: full._avail
            hour12: root.hour12
            minute: root.minute
            dayText: root.dayName
            glyphColor: "#ffffff"
            glyphOpacity: 1.0
        }

        // 2. The liquid glass, shaped by the mask's alpha. The SDF chain is
        //    fully live, so the digits' glass shape updates automatically.
        TextGlass {
            id: glass
            anchors.fill: parent
            maskSource: glyphMask
            // Glass material is pure refraction; appearance/tint is driven by
            // the optional text overlay (textTint/textColor), not a glass tint.
            useLightInk: !colors.effectiveLight
            tint: colors.glassTint
            realtimeRefraction: plasmoid.configuration.realtimeRefraction
        }

        // 3. Optional tinted text on top, aligned to the glass glyphs.
        //    textTintPct: 0 = fully transparent (refraction-only glass), 100 =
        //    solid colored text. Color from the config picker. Hidden entirely
        //    at 0% so the glass digits read as pure refraction.
        GlassClockText {
            id: overlay
            visible: colors.isGlass && plasmoid.configuration.textTintPct > 0
            anchors.centerIn: parent
            width: full.width
            height: full.height
            fontFamily: root.glyphFontName
            dayFontFamily: root.dayFontName
            fontPixelSize: full._bigFont
            availableWidth: full._avail
            hour12: root.hour12
            minute: root.minute
            dayText: root.dayName
            glyphColor: plasmoid.configuration.textColor
            glyphOpacity: plasmoid.configuration.textTintPct / 100
        }
    }
}
