import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// What Katsodi plays together, as logos: players that sync in a room,
// subscription services (each person with their own account) and the shared
// browser. A logo starts a room (music ones open the Music section).
ColumnLayout {
    id: strip
    signal picked(string service)
    spacing: 10

    readonly property var music: ["spotify", "soundcloud"]
    readonly property var all: ["youtube", "vk", "twitch", "kick", "vimeo", "rutube", "ok", "dailymotion", "googledrive",
                                "spotify", "soundcloud",
                                "netflix", "hbomax", "primevideo", "disneyplus", "crunchyroll", "browser"]

    Text {
        text: I18n.s.homeWorksWith.toUpperCase()
        color: K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 11
        font.weight: Font.Bold
        font.letterSpacing: 1.3
    }
    Flow {
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: strip.all
            delegate: AbstractButton {
                id: chip
                required property string modelData
                hoverEnabled: true
                implicitHeight: 48
                implicitWidth: logo.implicitWidth + 32
                Accessible.name: logo.names[modelData] || modelData
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: ["netflix", "hbomax", "primevideo", "disneyplus", "crunchyroll"].includes(modelData)
                              ? I18n.s.homeServiceOwn : modelData === "browser" ? I18n.s.homeServiceBrowser
                              : strip.music.includes(modelData) ? I18n.s.homeServiceMusic : I18n.s.homeServiceSync
                background: Rectangle {
                    radius: 14
                    color: chip.hovered ? K.glassHover : K.glass
                    border.width: chip.visualFocus ? 2 : 1
                    border.color: chip.visualFocus ? Theme.c.focusRing : K.stroke
                    scale: chip.pressed ? 0.97 : 1
                    Behavior on color { ColorAnimation { duration: K.fast } }
                }
                contentItem: Item {
                    ServiceLogo {
                        id: logo
                        anchors.centerIn: parent
                        service: chip.modelData
                        size: 22
                    }
                }
                onClicked: strip.picked(modelData)
            }
        }
    }
}
