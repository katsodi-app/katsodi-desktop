import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import Katsodi.App
import Katsodi.Ui

// The top of a music room, styled like the app's music section: the cover
// blurred behind, the cover itself, what plays (the provider's oEmbed, as on
// the website), a big play button and the shared timeline. Playlists
// (Spotify, SoundCloud sets, YouTube playlists) play in their own widget
// below, which each listener controls.
Rectangle {
    id: hero
    /** The source plays on the room's shared timeline (not an embed). */
    readonly property bool shared: Room.syncKind !== ""
    readonly property string cover: Room.media.cover || ""
    implicitHeight: Math.max(220, content.implicitHeight + 44)
    radius: 22
    color: Theme.c.surfaceElevated
    clip: true

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
    }

    // Backdrop: the cover, blurred and darkened (as in the full player).
    Image {
        id: backdrop
        anchors.fill: parent
        source: hero.cover
        sourceSize: Qt.size(320, 320)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        visible: false
    }
    MultiEffect {
        anchors.fill: parent
        source: backdrop
        visible: backdrop.status === Image.Ready
        blurEnabled: true
        blur: 1
        blurMax: 64
        saturation: 0.15
        brightness: -0.3
    }
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Qt.alpha(Theme.c.background, 0.35) }
            GradientStop { position: 1; color: Qt.alpha(Theme.c.background, 0.75) }
        }
    }

    RowLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 22
        spacing: 22

        // The cover (or a music mark while there is none).
        Rectangle {
            Layout.preferredWidth: Math.min(176, hero.width * 0.28)
            Layout.preferredHeight: Layout.preferredWidth
            Layout.alignment: Qt.AlignVCenter
            radius: 14
            color: Theme.c.selected
            clip: true
            Icon { anchors.centerIn: parent; name: "music"; size: 44; color: Theme.c.accent; visible: art.status !== Image.Ready }
            Image {
                id: art
                anchors.fill: parent
                source: hero.cover
                sourceSize: Qt.size(352, 352)
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                mipmap: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 8
            Text {
                text: ((Room.media.provider || Room.embedProvider || (Room.source ? Links.host(Room.source) : "")) + "  ·  "
                       + (hero.shared ? I18n.s.musicRoomTogether : I18n.s.musicRoomOwn)).toUpperCase()
                color: Theme.c.accent
                font.family: Theme.fontFamily
                font.pixelSize: 11
                font.weight: Font.Bold
                font.letterSpacing: 1.3
            }
            Text {
                Layout.fillWidth: true
                text: Room.media.title || (Room.source ? Links.host(Room.source) : I18n.s.stageNoSource)
                color: K.text
                font.family: Theme.displayFamily
                font.pixelSize: hero.width < 640 ? 26 : 34
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: Room.media.author || ""
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 15
                elide: Text.ElideRight
            }

            // The shared timeline: everyone hears the same moment.
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6
                visible: hero.shared && Player.available
                spacing: 14
                PlayButton {
                    diameter: 54
                    playing: Player.playing
                    enabled: Player.state === "ready"
                    Accessible.name: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                    onClicked: Player.togglePlay()
                }
                Text {
                    text: hero.clock(Player.position)
                          + (Player.duration > 0 ? " / " + hero.clock(Player.duration) : "")
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.features: { "tnum": 1 }
                }
                Scrub {
                    id: scrub
                    Layout.fillWidth: true
                    implicitHeight: 14
                    fill: Theme.c.primary
                    // Hosts move the shared timeline; members follow it.
                    enabled: Room.canControl && Player.duration > 0
                    value: Player.duration > 0 ? Player.position / Player.duration : 0
                    onMoved: (v) => Player.seek(v * Player.duration)
                }
            }
            Text {
                Layout.fillWidth: true
                visible: !hero.shared && Room.embedUrl !== ""
                text: I18n.s.playerEmbedOwn.replace("{provider}", Room.embedProvider)
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        IconButton {
            Layout.alignment: Qt.AlignTop
            visible: Room.source !== ""
            iconName: "link"
            tip: I18n.s.stageOpenSource
            onClicked: Links.openExternal(Room.source)
        }
    }
}
