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

    readonly property string barlowSemiBoldFamily: Kirigami.Theme.defaultFont.family
    readonly property string barlowMediumFamily: Kirigami.Theme.defaultFont.family

    // --- Time state ---
    // `now` is the minute-level clock used to drive digital display +
    // hour label. Bumped once per minute by minuteWatchdog. The
    // second-hand sweep does NOT read `now` — it reads Date.now()
    // directly every frame (avoids per-frame property churn).
    property date now: new Date()
    readonly property bool use24Hour: plasmoid.configuration.use24Hour
    readonly property int hourDisplay: use24Hour
        ? now.getHours()
        : ((now.getHours() + 11) % 12) + 1
    readonly property int minute: now.getMinutes()

    Timer {
        id: minuteWatchdog
        interval: 1000
        repeat: true
        running: true
        onTriggered: {
            const n = new Date();
            if (n.getMinutes() !== root.now.getMinutes() || n.getHours() !== root.now.getHours() || n.getDate() !== root.now.getDate()) {
                root.now = n;
            }
        }
    }

    fullRepresentation: Item {
        id: full
        Layout.preferredWidth:  full.width  > 0 ? full.width  : 300
        Layout.preferredHeight: full.height > 0 ? full.height : 300
        Layout.minimumWidth: 160
        Layout.minimumHeight: 160


        LiquidGlass {
            id: glass
            anchors.fill: parent
            radius: plasmoid.configuration.cornerRadius
            roundness: plasmoid.configuration.roundnessX10 / 10
            useLightInk: !colors.effectiveLight
            tint: colors.glassTint
            realtimeRefraction: plasmoid.configuration.realtimeRefraction
        }

        TickRing {
            id: ticks
            anchors.fill: parent
            cornerRadius: glass.radius
            roundness: glass.roundness
            outerInset: 0.05
            tickLength: 0.026
            cornerOuterExtension: 0.012
            tickWidthPx: 2.2
            baseOpacity: colors.isGlass ? 0.18 : 0.30
            tickColor: colors.foreground
        }

        // Advance the second hand while visible; smooth mode is an explicit opt-in.
        // Don't gate on application state — Plasma desktop widgets must
        // keep ticking even when no Qt window has keyboard focus.
        Timer {
            id: secondTimer
            interval: plasmoid.configuration.smoothSeconds
                ? 16 : Math.max(1, 1000 - (Date.now() % 1000))
            repeat: true
            running: full.visible
            onTriggered: {
                const ms = Date.now() % 60000;
                ticks.secondHandAngle = plasmoid.configuration.smoothSeconds
                    ? (ms / 60000) * 360 : Math.floor(ms / 1000) * 6;
                // Keep stepped updates aligned to the next wall-clock second.
                if (!plasmoid.configuration.smoothSeconds)
                    secondTimer.interval = Math.max(1, 1000 - (Date.now() % 1000));
            }
        }

        Connections {
            target: plasmoid.configuration
            function onSmoothSecondsChanged() {
                secondTimer.stop()
                secondTimer.interval = plasmoid.configuration.smoothSeconds
                    ? 16 : Math.max(1, 1000 - (Date.now() % 1000))
                secondTimer.start()
            }
        }

        DigitalTime {
            anchors.centerIn: parent
            fontFamily: barlowMediumFamily
            // Generous target size; the component auto-shrinks if the
            // content would overflow `availableWidth`.
            fontPixelSize: Math.min(full.width, full.height) * 0.60
            // Usable interior: widget width minus the same visual gap
            // on both sides that the ticks leave to the edge (5% inset
            // + 5% tick length + 5% pad = 15% each side).
            availableWidth: Math.max(40, full.width - 2 * Math.min(full.width, full.height) * 0.15)
            hour: root.hourDisplay
            use24Hour: root.use24Hour
            minute: root.minute
            digitOpacity: colors.isGlass ? 0.55 : 1.0
            textColor: colors.foreground
        }
    }
}
