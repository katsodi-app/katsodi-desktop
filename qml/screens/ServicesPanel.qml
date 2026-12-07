import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// What a video room plays: first the players a link opens (YouTube, VK,
// Twitch, Kick and others, all on the room's timeline), then the
// subscription services, watched together the way Rave does it: everyone signs in to their own account in the room's player (the
// sign-in stays on this computer) and the room keeps play, pause and the
// position shared. Nothing is restreamed; each person needs a subscription.
Item {
    id: panel
    signal opened()

    readonly property var services: [
        { id: "netflix", name: "Netflix", start: "https://www.netflix.com/browse" },
        { id: "hbomax", name: "HBO Max", start: "https://play.hbomax.com/" },
        { id: "primevideo", name: "Prime Video", start: "https://www.primevideo.com/" },
        { id: "disneyplus", name: "Disney+", start: "https://www.disneyplus.com/" },
        { id: "crunchyroll", name: "Crunchyroll", start: "https://www.crunchyroll.com/" }
    ]
    readonly property string current: Room.source ? Links.service(Room.source) : ""
    implicitHeight: content.implicitHeight

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 16

        // Players a link opens.
        Glass {
            Layout.fillWidth: true
            implicitHeight: links.implicitHeight + 36
            radius: 18
            LinkServices {
                id: links
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 18
                onPlayed: panel.opened()
            }
        }

        // Subscription services.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 3
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: I18n.s.servicesSubsTitle
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 17
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: I18n.s.servicesSubsAbout
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        // How it works, in three short steps.
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Repeater {
                model: [I18n.s.servicesStep1, I18n.s.servicesStep2, I18n.s.servicesStep3]
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    // Shares the row evenly, never wider than it (the text wraps).
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.minimumWidth: 0
                    implicitHeight: step.implicitHeight + 24
                    radius: 14
                    color: K.glass
                    border.width: 1
                    border.color: K.stroke
                    RowLayout {
                        id: step
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10
                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            implicitWidth: 26; implicitHeight: 26; radius: 13
                            color: Theme.c.selected
                            Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: index + 1; color: Theme.c.accent
                                   font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.Bold }
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.minimumWidth: 0
                            text: modelData
                            color: K.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: Math.max(2, Math.min(5, Math.floor((panel.width + 10) / 180)))
            columnSpacing: 10
            rowSpacing: 10
            Repeater {
                model: panel.services
                delegate: AbstractButton {
                    id: tile
                    required property var modelData
                    readonly property bool live: panel.current === modelData.id
                    // Linux: Widevine (from Google Chrome) or the service's own
                    // refusal can rule a service out on this computer.
                    readonly property string here: Platform.serviceState(modelData.id)
                    readonly property string reason: here === "needsChrome" ? I18n.format("linuxServiceNeedsChrome", "service", modelData.name)
                                                   : here === "unavailable" ? I18n.format("linuxServiceUnavailable", "service", modelData.name)
                                                   : ""
                    // Equal columns that fit the panel, whatever the logo's width.
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.minimumWidth: 0
                    implicitHeight: 118
                    clip: true
                    hoverEnabled: true
                    enabled: Room.canControl && !Room.queueing && here === "ok"
                    Accessible.name: modelData.name
                    Accessible.description: reason
                    ToolTip.visible: hovered && (!Room.canControl || reason !== "")
                    ToolTip.delay: 400
                    ToolTip.text: reason !== "" ? reason : I18n.s.servicesHostOnly
                    background: Rectangle {
                        radius: 18
                        color: tile.live ? Qt.alpha(Theme.c.primary, 0.12) : tile.hovered ? K.glassHover : K.glass
                        border.width: tile.live ? 2 : 1
                        border.color: tile.live ? Theme.c.primary : (tile.visualFocus ? Theme.c.focusRing : K.stroke)
                        Behavior on color { ColorAnimation { duration: K.fast } }
                    }
                    contentItem: ColumnLayout {
                        spacing: 8
                        opacity: Room.canControl && tile.here === "ok" ? 1 : 0.75
                        ServiceLogo {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 6
                            service: tile.modelData.id
                            size: Math.max(20, Math.min(34, tile.width / 7))
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.alignment: Qt.AlignHCenter
                            // The logo already names it: say what a click does.
                            visible: text !== ""
                            Layout.fillWidth: true
                            Layout.leftMargin: 8
                            Layout.rightMargin: 8
                            horizontalAlignment: Text.AlignHCenter
                            text: tile.live ? I18n.s.servicesNow : tile.reason !== "" ? tile.reason
                                  : Room.canControl ? I18n.s.servicesOpen : ""
                            color: tile.live ? Theme.c.accent : K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: tile.reason !== "" && !tile.live ? 11 : 12
                            font.weight: tile.reason !== "" && !tile.live ? Font.Normal : Font.DemiBold
                            wrapMode: Text.WordWrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                    }
                    onClicked: {
                        if (Room.playNow(modelData.start))
                            panel.opened()
                    }
                }
            }
        }

        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: Room.canControl ? I18n.s.servicesNoteHost : I18n.s.servicesNoteMember
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
    }
}
