import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// What Katsodi plays together, as quiet monochrome logos in four small
// groups: players that sync in a room and music on the first row,
// subscription services (each person with their own account) and the shared
// browser on the second. Each row runs the full width: a group takes a share
// of it by its number of logos, and its logos spread evenly. A logo starts a
// room (music ones open the Music section); its tooltip says how it plays.
ColumnLayout {
    id: strip
    signal picked(string service)
    spacing: 14

    readonly property var rows: [
        [{ label: I18n.s.homeGroupSync, tip: I18n.s.homeServiceSync,
           items: ["youtube", "vk", "twitch", "kick", "vimeo", "rutube", "ok", "googledrive", "tiktok"] },
         { label: I18n.s.homeGroupMusic, tip: I18n.s.homeServiceMusic, items: ["spotify", "soundcloud"] }],
        [{ label: I18n.s.homeGroupOwn, tip: I18n.s.homeServiceOwn,
           items: ["netflix", "hbomax", "primevideo", "disneyplus", "crunchyroll"] },
         { label: I18n.s.homeGroupBrowser, tip: I18n.s.homeServiceBrowser, items: ["browser"] }]
    ]

    Repeater {
        model: strip.rows
        delegate: RowLayout {
            id: row
            required property var modelData
            Layout.fillWidth: true
            spacing: 32
            Repeater {
                model: row.modelData
                delegate: ColumnLayout {
                    id: group
                    required property var modelData
                    // A share of the row by the number of logos.
                    Layout.fillWidth: true
                    Layout.preferredWidth: modelData.items.length
                    Layout.minimumWidth: 0
                    spacing: 6
                    Text {
                        textFormat: Text.PlainText
                        Layout.leftMargin: 8
                        text: group.modelData.label
                        color: K.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Repeater {
                            model: group.modelData.items
                            delegate: AbstractButton {
                                id: chip
                                required property string modelData
                                required property int index
                                // Spread evenly over the group's width.
                                Layout.fillWidth: true
                                Layout.maximumWidth: implicitWidth + 40
                                Layout.alignment: Qt.AlignLeft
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
                                    x: 0
                                    width: logo.implicitWidth + 16
                                    height: parent.height
                                    radius: K.rSmall
                                    color: chip.hovered ? K.hover : "transparent"
                                    border.width: chip.visualFocus ? 2 : 0
                                    border.color: Theme.c.focusRing
                                    Behavior on color { ColorAnimation { duration: K.fast } }
                                }
                                contentItem: Item {
                                    ServiceLogo {
                                        id: logo
                                        x: 8
                                        anchors.verticalCenter: parent.verticalCenter
                                        service: chip.modelData
                                        size: 22
                                        tint: chip.hovered ? "transparent" : K.text
                                    }
                                }
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }
        }
    }
}
