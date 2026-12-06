pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: demo
    width: 800
    height: 490
    minimumWidth: 440
    minimumHeight: 340
    visible: true
    title: "MineralGL — " + picker.currentText
    color: "#121521"
    property bool moving: true
    readonly property var keys: ["jade", "patina", "sapphire", "amber", "labradorite", "obsidian", "fluorite", "agate", "ruby"]
    readonly property var names: ["JadeGL — Milky Jade", "PatinaGL — Living Copper",
        "SapphireGL — Crystalline Sapphire", "AmberGL — Fossilized Resin",
        "LabradoriteGL — Spectral Flash", "ObsidianGL — Volcanic Glass",
        "FluoriteGL — Layered Crystal", "AgateGL — Banded Mineral", "RubyGL — Crystalline Ruby"]

    Item {
        id: backdrop
        anchors.fill: parent
        clip: true

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: "#0d1725" }
                GradientStop { position: .52; color: "#31384e" }
                GradientStop { position: 1; color: "#192830" }
            }
        }

        Item {
            id: lines
            width: parent.width
            NumberAnimation on y {
                from: 0
                to: 168
                duration: 5000
                loops: Animation.Infinite
                paused: !demo.moving
            }
            Repeater {
                model: Math.ceil(demo.height / 42) + 12
                delegate: Rectangle {
                    required property int index
                    x: -20
                    y: index * 42 - 330
                    width: lines.width + 40
                    height: index % 4 === 0 ? 4 : 2
                    color: ["#d8f1ff", "#7f98cd", "#f4bd85", "#76a8a7"][index % 4]
                    rotation: -8
                }
            }
        }
    }

    ShaderEffectSource {
        id: texture
        anchors.fill: backdrop
        sourceItem: backdrop
        visible: false
    }

    MineralMaterial {
        id: pane
        x: (demo.width - width) * .5
        y: (demo.height - height) * .55
        width: demo.width * .67
        height: demo.height * .52
        radius: 28
        backdrop: texture
        profile: picker.currentIndex

        Label {
            x: 24; y: 24
            text: picker.currentText
            color: pane.foreground
            font.pixelSize: 20
        }
    }

    RowLayout {
        anchors { top: parent.top; left: parent.left; right: parent.right; margins: 20 }
        ComboBox {
            id: picker
            model: demo.names
            currentIndex: {
                const key = Qt.application.arguments[Qt.application.arguments.length - 1];
                return Math.max(0, demo.keys.indexOf(key));
            }
            Accessible.name: "Mineral"
        }
        Item { Layout.fillWidth: true }
        Button {
            text: demo.moving ? "Pause lines" : "Resume lines"
            onClicked: demo.moving = !demo.moving
        }
    }
    Label {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 18 }
        color: "#eef4ff"
        text: pane.available ? "The same lines run through and around the pane."
            : "Refraction requires a GPU-backed Qt Quick renderer."
    }
    Shortcut { sequence: "Space"; onActivated: demo.moving = !demo.moving }
}
