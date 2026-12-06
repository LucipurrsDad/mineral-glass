import QtQuick
import QtQuick.Window

Item {
    id: material

    // Keep this order aligned with the shader and the web profile list.
    enum Profile { Jade, Patina, Sapphire, Amber, Labradorite, Obsidian, Fluorite, Agate, Ruby }
    property int profile: MineralMaterial.Jade
    property Item backdrop: null
    property point backdropOrigin: Qt.point(x, y)
    property size backdropSize: Qt.size(backdrop ? backdrop.width : 0,
                                       backdrop ? backdrop.height : 0)
    property real radius: 22
    property real refraction: 1
    property real viewAngle: 0
    property real inclusionDensity: 1
    property real inclusionSize: 1
    property real inclusionDepth: .72
    property real grainSize: 1
    property real grainSizeRandomness: profile === MineralMaterial.Ruby ? .25 : 0
    property real iridescence: profile === MineralMaterial.Ruby ? .35 : 0
    property real inclusions: profile === MineralMaterial.Ruby ? .44 : 0
    property real transparency: 0

    readonly property bool available: backdrop !== null && backdropSize.width > 0 && backdropSize.height > 0
        && GraphicsInfo.api !== GraphicsInfo.Unknown && GraphicsInfo.api !== GraphicsInfo.Software
    readonly property bool light: profile === MineralMaterial.Jade || profile === MineralMaterial.Fluorite
        || profile === MineralMaterial.Agate
    readonly property color foreground: light ? "#0b1220" : "#ffffff"

    Rectangle {
        anchors.fill: parent
        visible: !material.available
        radius: material.radius
        color: material.light ? "#dce5e2" : "#252931"
    }

    ShaderEffect {
        anchors.fill: parent
        visible: material.available
        fragmentShader: "mineral.frag.qsb"
        property Item backdrop: material.backdrop
        property point backdropOrigin: material.backdropOrigin
        property size backdropSize: material.backdropSize
        property size paneSize: Qt.size(width, height)
        property real radius: Math.max(0, Math.min(material.radius, width / 2, height / 2))
        property int profile: material.profile
        property real refraction: material.refraction
        property real viewAngle: material.viewAngle
        property vector4d amberSettings: Qt.vector4d(material.inclusionDensity, material.inclusionSize,
                                                      material.inclusionDepth, 0)
        property vector4d gemstone: Qt.vector4d(material.grainSize, material.grainSizeRandomness,
                                                 material.iridescence, material.inclusions)
        property real transparency: material.transparency
    }
}
