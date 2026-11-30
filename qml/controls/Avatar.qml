import QtQuick
import Katsodi.App
import Katsodi.Ui

// A person's round picture: their avatar when they have one (fetched with
// the account's token; the circle is baked in by the image provider),
// otherwise their initials on the accent tint.
Item {
    id: avatar
    property int size: 40
    property string userId: ""
    property bool hasAvatar: false
    property string version: ""
    property string initials: "K"
    property bool ringed: false
    readonly property int ring: ringed ? Math.max(2, Math.round(size / 44)) : 0
    implicitWidth: size
    implicitHeight: size

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: avatar.ringed ? Theme.c.primary : Theme.c.selected
        Rectangle {
            anchors.fill: parent
            anchors.margins: avatar.ring
            radius: width / 2
            color: Theme.c.selected
            visible: avatar.ringed
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: picture.status !== Image.Ready
            text: avatar.initials || "K"
            color: Theme.c.accent
            font.family: Theme.displayFamily
            font.pixelSize: avatar.size * 0.38
            font.weight: Font.Bold
        }
    }
    Image {
        id: picture
        anchors.fill: parent
        anchors.margins: avatar.ring
        asynchronous: true
        cache: false
        smooth: true
        source: avatar.hasAvatar && avatar.userId
                ? "image://profile/" + avatar.userId + "/avatar" + (avatar.version ? "?v=" + avatar.version : "") : ""
        sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
    }
}
