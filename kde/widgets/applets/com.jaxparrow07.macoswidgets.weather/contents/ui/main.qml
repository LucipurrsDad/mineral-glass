import org.mineralgl
import org.kde.kirigami as Kirigami
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import "components"
import "widget"

PlasmoidItem {
    id: root

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground


    PlasmaCore.Action {
        id: refreshAction
        text: i18n("Refresh")
        icon.name: "view-refresh"
        onTriggered: weatherData.forceRefresh()
    }

    Plasmoid.contextualActions: [refreshAction]
    preferredRepresentation: fullRepresentation

    WidgetColors {
        id: colors
        weatherGradientCategory: weatherData.gradientCategory
    }

    readonly property string sfLightFamily: Kirigami.Theme.defaultFont.family
    readonly property string sfRegularFamily: Kirigami.Theme.defaultFont.family

    WeatherData {
        id: weatherData
        location: plasmoid.configuration.location
        configLatitude: plasmoid.configuration.latitude
        configLongitude: plasmoid.configuration.longitude
        temperatureUnit: plasmoid.configuration.temperatureUnit
    }

    fullRepresentation: Item {
        id: full

        Layout.preferredWidth:  full.width  > 0 ? full.width  : 300
        Layout.preferredHeight: full.height > 0 ? full.height : 300
        Layout.minimumWidth: 160
        Layout.minimumHeight: 160

        readonly property real _minSide: Math.min(width, height)
        readonly property bool isWide: width >= height * 2
        readonly property bool isSmall: !isWide && _minSide < 350
        readonly property bool isBig: !isSmall && !isWide

        readonly property real labelSize: Math.max(10, Math.round(Math.min(full.height, 350) * 0.065))
        readonly property real bigLabelSize: Math.max(10, Math.round(Math.min(Math.min(full.height, full.width / 2), 350) * 0.065))


        LiquidGlass {
            id: glass
            anchors.fill: parent
            radius: plasmoid.configuration.cornerRadius
            roundness: plasmoid.configuration.roundnessX10 / 10
            useLightInk: !colors.effectiveLight
            tint: colors.glassTint
            realtimeRefraction: plasmoid.configuration.realtimeRefraction
        }

        // ── Small Layout ─────────────────────────────────────────────
        Item {
            id: smallLayout
            visible: full.isSmall
            anchors.fill: parent
            anchors.margins: Math.round(full.height * 0.09)

            Row {
                id: smallCity
                anchors.top: parent.top
                anchors.left: parent.left
                spacing: Math.round(full.labelSize * 0.25)

                Text {
                    text: weatherData.cityName || weatherData.location
                    color: colors.weatherForeground
                    font.family: sfRegularFamily
                    font.pixelSize: Math.round(full.labelSize * 1.1)
                    font.weight: Font.Medium
                }

                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.round(full.labelSize * 0.85)
                    height: width
                    source: Qt.resolvedUrl("icons/location.png")
                    smooth: true
                    mipmap: true
                }
            }

            Text {
                id: smallTemp
                anchors.top: smallCity.bottom
                anchors.left: parent.left
                text: weatherData.currentTemp + "°"
                color: colors.weatherForeground
                font.family: sfLightFamily
                font.pixelSize: full.labelSize * 4
                font.weight: Font.Thin
            }

            WeatherIcon {
                id: smallIcon
                anchors.top: parent.top
                anchors.right: parent.right
                iconName: weatherData.iconNameForCode(weatherData.weatherCode, weatherData.isNight)
                iconSet: colors.weatherIconSet
                iconSize: full.labelSize * 3
            }

            Column {
                id: smallHighLow
                anchors.top: smallIcon.bottom
                anchors.topMargin: Math.round(full.labelSize * 0.3)
                anchors.right: parent.right
                spacing: Math.round(full.labelSize * 0.15)

                Row {
                    spacing: Math.round(full.labelSize * 0.15)
                    Text {
                        text: "↑"
                        color: colors.weatherForeground
                        font.family: sfRegularFamily
                        font.pixelSize: full.labelSize
                    }
                    Text {
                        text: weatherData.highTemp + "°"
                        color: colors.weatherForeground
                        font.family: sfRegularFamily
                        font.pixelSize: full.labelSize
                        font.weight: Font.Normal
                    }
                }
                Row {
                    spacing: Math.round(full.labelSize * 0.15)
                    Text {
                        text: "↓"
                        color: colors.weatherForeground
                        opacity: 0.70
                        font.family: sfRegularFamily
                        font.pixelSize: full.labelSize
                    }
                    Text {
                        text: weatherData.lowTemp + "°"
                        color: colors.weatherForeground
                        opacity: 0.70
                        font.family: sfRegularFamily
                        font.pixelSize: full.labelSize
                        font.weight: Font.Normal
                    }
                }
            }

            Column {
                anchors.left: parent.left
                anchors.bottom: parent.bottom

                readonly property real _infoSize: Math.round(full.labelSize * 0.88)

                spacing: 0

                Text {
                    text: i18n("Precipitation")
                    color: colors.weatherForeground
                    font.family: sfRegularFamily
                    font.pixelSize: parent._infoSize
                    font.weight: Font.Medium
                }
                Text {
                    text: weatherData.precipitationSummary
                    color: colors.weatherForeground
                    opacity: 0.55
                    font.family: sfRegularFamily
                    font.pixelSize: parent._infoSize
                    font.weight: Font.Normal
                    visible: weatherData.precipitationSummary !== ""
                }

                Item { width: 1; height: Math.round(full.labelSize * 0.35) }

                Text {
                    text: i18n("Wind")
                    color: colors.weatherForeground
                    font.family: sfRegularFamily
                    font.pixelSize: parent._infoSize
                    font.weight: Font.Medium
                }
                Text {
                    text: weatherData.windSpeed + " " + weatherData.windUnit + " " + weatherData.windDirection
                    color: colors.weatherForeground
                    opacity: 0.55
                    font.family: sfRegularFamily
                    font.pixelSize: parent._infoSize
                    font.weight: Font.Normal
                }
            }
        }

        // ── Big Square Layout ────────────────────────────────────────
        Item {
            id: bigLayout
            visible: full.isBig
            anchors.fill: parent
            anchors.margins: Math.round(full.height * 0.06)

            readonly property real topSectionH: height * 0.30
            readonly property real hourlyH: height * 0.22
            readonly property real _sepSpacing: Math.round(height * 0.02)

            Item {
                id: bigTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: bigLayout.topSectionH

                Column {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    spacing: 0

                    Text {
                        text: weatherData.cityName || weatherData.location
                        color: colors.weatherForeground
                        font.family: sfRegularFamily
                        font.pixelSize: Math.round(full.bigLabelSize * 1.15)
                        font.weight: Font.Medium
                    }

                    Text {
                        text: weatherData.currentTemp + "°"
                        color: colors.weatherForeground
                        font.family: sfLightFamily
                        font.pixelSize: Math.round(full.bigLabelSize * 3.5)
                        font.weight: Font.Thin
                    }
                }

                Column {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    spacing: Math.round(full.bigLabelSize * 0.3)

                    WeatherIcon {
                        anchors.right: parent.right
                        iconName: weatherData.iconNameForCode(weatherData.weatherCode, weatherData.isNight)
                        iconSet: colors.weatherIconSet
                        iconSize: full.bigLabelSize * 3
                    }

                    Text {
                        anchors.right: parent.right
                        text: weatherData.condition
                        color: colors.weatherForeground
                        font.family: sfRegularFamily
                        font.pixelSize: full.bigLabelSize
                        font.weight: Font.Medium
                    }

                    Text {
                        anchors.right: parent.right
                        text: "H:" + weatherData.highTemp + "°  L:" + weatherData.lowTemp + "°"
                        color: colors.weatherForeground
                        opacity: 0.70
                        font.family: sfRegularFamily
                        font.pixelSize: full.bigLabelSize
                        font.weight: Font.Medium
                    }
                }
            }

            Rectangle {
                id: sep1
                anchors.top: bigTop.bottom
                anchors.topMargin: bigLayout._sepSpacing
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: colors.weatherSeparator
            }

            HourlyForecast {
                id: bigHourly
                anchors.top: sep1.bottom
                anchors.topMargin: bigLayout._sepSpacing
                anchors.left: parent.left
                anchors.right: parent.right
                height: bigLayout.hourlyH
                slots: weatherData.hourlySlots
                iconSet: colors.weatherIconSet
                textColor: colors.weatherForeground
                secondaryTextColor: colors.weatherForeground
                secondaryOpacity: 0.70
                fontFamily: sfRegularFamily
                baseFontSize: full.bigLabelSize
            }

            Rectangle {
                id: sep2
                anchors.top: bigHourly.bottom
                anchors.topMargin: bigLayout._sepSpacing
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: colors.weatherSeparator
            }

            DailyForecast {
                anchors.top: sep2.bottom
                anchors.topMargin: bigLayout._sepSpacing
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                days: weatherData.dailyForecast
                overallLow: weatherData.overallLow
                overallHigh: weatherData.overallHigh
                iconSet: colors.weatherIconSet
                textColor: colors.weatherForeground
                secondaryColor: colors.weatherForeground
                secondaryOpacity: 0.70
                rangeBarBg: colors.weatherRangeBarBg
                rangeBarFill: colors.weatherRangeBarFill
                fontFamily: sfRegularFamily
                fontSize: full.bigLabelSize
                iconNameForCode: function(code, night) { return weatherData.iconNameForCode(code, night) }
            }
        }

        // ── Wide Layout ──────────────────────────────────────────────
        Column {
            id: wideLayout
            visible: full.isWide
            anchors.fill: parent
            anchors.margins: Math.round(full.height * 0.09)
            spacing: 0

            Item {
                id: wideTop
                width: parent.width
                Layout.fillWidth: true
                height: parent.height * 0.50

                Column {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    spacing: 0

                    Text {
                        text: weatherData.cityName || weatherData.location
                        color: colors.weatherForeground
                        font.family: sfRegularFamily
                        font.pixelSize: Math.round(full.labelSize * 1.15)
                        font.weight: Font.Medium
                    }

                    Text {
                        text: weatherData.currentTemp + "°"
                        color: colors.weatherForeground
                        font.family: sfLightFamily
                        font.pixelSize: Math.round(full.labelSize * 3.5)
                        font.weight: Font.Thin
                    }
                }

                Column {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    spacing: Math.round(full.labelSize * 0.3)

                    WeatherIcon {
                        anchors.right: parent.right
                        iconName: weatherData.iconNameForCode(weatherData.weatherCode, weatherData.isNight)
                        iconSet: colors.weatherIconSet
                        iconSize: full.labelSize * 3
                    }

                    Text {
                        anchors.right: parent.right
                        text: weatherData.condition
                        color: colors.weatherForeground
                        font.family: sfRegularFamily
                        font.pixelSize: full.labelSize
                        font.weight: Font.Medium
                    }

                    Text {
                        anchors.right: parent.right
                        text: "H:" + weatherData.highTemp + "°  L:" + weatherData.lowTemp + "°"
                        color: colors.weatherForeground
                        opacity: 0.70
                        font.family: sfRegularFamily
                        font.pixelSize: full.labelSize
                        font.weight: Font.Medium
                    }
                }
            }

            HourlyForecast {
                width: parent.width
                height: parent.height - wideTop.height
                slots: weatherData.hourlySlots
                iconSet: colors.weatherIconSet
                textColor: colors.weatherForeground
                secondaryTextColor: colors.weatherForeground
                secondaryOpacity: 0.70
                fontFamily: sfRegularFamily
                baseFontSize: full.labelSize
            }
        }

        MacSpinner {
            anchors.centerIn: parent
            width: Math.round(full._minSide * 0.14)
            height: width
            running: weatherData.isLoading && weatherData.currentTemp === "--"
            visible: running
            z: 5
        }

        MouseArea {
            anchors.fill: parent
            z: 10
            acceptedButtons: Qt.LeftButton
            propagateComposedEvents: true
            onClicked: {
                weatherData.forceRefresh()
                mouse.accepted = false
            }
        }
    }
}
