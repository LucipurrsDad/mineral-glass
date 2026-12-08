// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

Kirigami.FormLayout {
    property alias cfg_cornerRadius: corners.value
    property alias cfg_liveWallpaper: live.checked

    QQC2.Label {
        text: qsTr("Adjust the glass in System Settings → Desktop Effects → mineralGL.")
        wrapMode: Text.WordWrap
    }
    QQC2.SpinBox {
        id: corners
        Kirigami.FormData.label: qsTr("Corner radius:")
        from: 0
        to: 100
    }
    QQC2.CheckBox {
        id: live
        text: qsTr("Follow animated wallpaper continuously")
    }
}
