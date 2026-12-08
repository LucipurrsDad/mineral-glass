pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.ksysguard.sensors as Sensors
import org.kde.kirigami as Kirigami
import org.mineralgl

PlasmoidItem {
    id: root
    readonly property var settings: Plasmoid.configuration
    readonly property color ink: colors.useMaterialPalette ? colors.foreground : Kirigami.Theme.textColor
    readonly property bool lightInk: ink.hslLightness > .5
    WidgetColors { id: colors }

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation

    Sensors.Sensor { id: cpu; sensorId: "cpu/all/usage"; updateRateLimit: 1000 }
    Sensors.Sensor { id: gpu; sensorId: "gpu/all/usage"; updateRateLimit: 1000 }
    Sensors.Sensor { id: ram; sensorId: "memory/physical/usedPercent"; updateRateLimit: 1000 }

    fullRepresentation: Item {
        id: pane
        Layout.minimumWidth: 195
        Layout.minimumHeight: 148
        Layout.preferredWidth: 208
        Layout.preferredHeight: 192
        implicitWidth: 208
        implicitHeight: 192

        LiquidGlass {
            anchors.fill: parent
            radius: root.settings.cornerRadius
            useLightInk: root.lightInk
            tint: useLightInk ? "black" : "white"
            realtimeRefraction: root.settings.liveWallpaper
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 6

            Text {
                Layout.fillWidth: true
                text: qsTr("System load")
                font.pixelSize: 15
                font.weight: Font.DemiBold
                color: root.ink
                elide: Text.ElideRight
            }

            Repeater {
                model: [
                    { label: qsTr("CPU"), sensor: cpu, accent: root.lightInk ? "#75d2ff" : "#125d82" },
                    { label: qsTr("GPU"), sensor: gpu, accent: root.lightInk ? "#bf9dff" : "#653d94" },
                    { label: qsTr("RAM"), sensor: ram, accent: root.lightInk ? "#91ebca" : "#1f6c58" }
                ]

                ColumnLayout {
                    id: meter
                    required property var modelData
                    readonly property var reading: modelData.sensor.value
                    readonly property bool available: typeof reading === "number" && Number.isFinite(reading)
                    readonly property real utilization: available ? Math.max(0, Math.min(100, reading)) : 0
                    readonly property string displayValue: available ? Math.round(utilization) + "%" : "—"
                    readonly property color accent: modelData.accent

                    objectName: "meter" + modelData.label
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            text: meter.modelData.label
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: root.ink
                        }

                        Text {
                            objectName: "value" + meter.modelData.label
                            text: meter.displayValue
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: meter.available ? meter.accent : root.ink
                        }
                    }

                    Rectangle {
                        id: track
                        Layout.fillWidth: true
                        Layout.preferredHeight: 9
                        radius: height / 2
                        color: "#96101a2b"
                        border.color: "#408caac6"

                        Rectangle {
                            x: 1
                            y: 1
                            width: (track.width - 2) * meter.utilization / 100
                            height: track.height - 2
                            radius: Math.min(width / 2, height / 2)
                            gradient: Gradient {
                                GradientStop { position: 0; color: Qt.lighter(meter.accent, 1.22) }
                                GradientStop { position: 1; color: Qt.darker(meter.accent, 1.25) }
                            }
                            Behavior on width { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                        }
                    }
                }
            }
        }
    }
}
