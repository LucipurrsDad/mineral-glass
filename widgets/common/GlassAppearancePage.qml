// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.FormLayout {
    id: page
    property alias cfg_cornerRadius: radius.value
    property alias cfg_roundnessX10: roundness.value
    property alias cfg_realtimeRefraction: live.checked
    property bool showShape: true
    property alias styleExtras: extras.data

    QQC2.Label {
        text: qsTr("Adjust the glass in System Settings → Desktop Effects → mineralGL.")
        wrapMode: Text.WordWrap
        Layout.maximumWidth: 360
    }
    QQC2.SpinBox {
        id: radius
        visible: page.showShape
        Kirigami.FormData.label: qsTr("Corner radius:")
        from: 0
        to: 200
    }
    QQC2.SpinBox {
        id: roundness
        visible: page.showShape
        Kirigami.FormData.label: qsTr("Corner shape:")
        from: 20
        to: 100
    }
    QQC2.CheckBox {
        id: live
        text: qsTr("Follow animated wallpaper continuously")
    }
    Kirigami.FormLayout { id: extras }
}
