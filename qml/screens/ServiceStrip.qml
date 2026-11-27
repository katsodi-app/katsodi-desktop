import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// What Katsodi plays together, as quiet monochrome logos in four small
// groups: players that sync in a room, music, subscription services (each
// person with their own account) and the shared browser. A logo starts a
// room (music ones open the Music section); its tooltip says how it plays.
Flow {
    id: strip
    signal picked(string service)
    spacing: 20

    readonly property var groups: [
        { label: I18n.s.homeGroupSync, tip: I18n.s.homeServiceSync,
          items: ["youtube", "vk", "twitch", "kick", "vimeo", "rutube", "ok", "googledrive"] },
        { label: I18n.s.homeGroupMusic, tip: I18n.s.homeServiceMusic, items: ["spotify", "soundcloud"] },
        { label: I18n.s.homeGroupOwn, tip: I18n.s.homeServiceOwn,
          items: ["netflix", "hbomax", "primevideo", "disneyplus", "crunchyroll"] },
        { label: I18n.s.homeGroupBrowser, tip: I18n.s.homeServiceBrowser, items: ["browser"] }
    ]

    Repeater {
        model: strip.groups
        delegate: Column {
            id: group
            required property var modelData
            spacing: 6
            Text {
                leftPadding: 8
                text: group.modelData.label
                color: K.faint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
            Row {
                spacing: 2
                Repeater {
                    model: group.modelData.items
                    delegate: AbstractButton {
                        id: chip
                        required property string modelData
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        implicitHeight: K.hControl
                        implicitWidth: logo.implicitWidth + 16
                        Accessible.name: logo.names[modelData] || modelData
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: group.modelData.tip
                        onClicked: strip.picked(modelData)
                        transform: Translate { y: chip.down ? 1 : 0 }
                        background: Rectangle {
                            radius: K.rSmall
                            color: chip.hovered ? K.hover : "transparent"
                            border.width: chip.visualFocus ? 2 : 0
                            border.color: Theme.c.focusRing
                            Behavior on color { ColorAnimation { duration: K.fast } }
                        }
                        contentItem: Item {
                            ServiceLogo {
                                id: logo
                                anchors.centerIn: parent
                                service: chip.modelData
                                size: 22
                                tint: chip.hovered ? "transparent" : K.text
                            }
                        }
                    }
                }
            }
        }
    }
}
