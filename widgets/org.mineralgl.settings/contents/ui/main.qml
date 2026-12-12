// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.plasma5support as Plasma5Support

PlasmoidItem {
    id: root
    readonly property string actionLabel: qsTr("Open Mineral Glass Settings")
    readonly property string command: "kcmshell6 --caption 'Mineral Glass' " +
        (Qt.platform.pluginName === "xcb" ? "kwin-x11" : "kwin") +
        "/effects/configs/kwin_liquidglass_config"

    function openSettings() {
        if (runner.connectedSources.length === 0)
            runner.connectSource(command)
    }

    Plasmoid.hasConfigurationInterface: false
    Plasmoid.status: PlasmaCore.Types.ActiveStatus
    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: root.actionLabel
            icon.name: "configure"
            onTriggered: root.openSettings()
        }
    ]

    component SettingsButton: PlasmaComponents.ToolButton {
        id: button
        readonly property real highlightSize: Math.min(width, height)

        icon.name: Plasmoid.icon
        text: root.actionLabel
        display: Controls.AbstractButton.IconOnly
        onClicked: root.openSettings()

        // Keep the themed highlight square even when the tray cell is tall.
        background {
            width: button.highlightSize
            height: button.highlightSize
            x: (button.width - button.highlightSize) / 2
            y: (button.height - button.highlightSize) / 2
        }
    }
    preferredRepresentation: compactRepresentation
    compactRepresentation: SettingsButton {}
    fullRepresentation: SettingsButton {}

    toolTipMainText: Plasmoid.title
    toolTipSubText: actionLabel

    Connections {
        target: Plasmoid
        function onActivated() { root.openSettings() }
    }

    Plasma5Support.DataSource {
        id: runner
        engine: "executable"
        onNewData: (sourceName, data) => disconnectSource(sourceName)
    }
}
