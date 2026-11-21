import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Floating bar of the open room (Liner's player bar, the website's room
// dock): which room you are in, what is on in it right now (the track or
// video, a screen share, the shared browser's site), who is in the call,
// quick voice controls, a way back and a way out. It slides up when a room is open on another screen.
Glass {
    id: bar
    property bool shown: false
    signal returnRequested()
    strong: true
    radius: 24
    implicitHeight: 68
    opacity: shown ? 1 : 0
    visible: opacity > 0
    transform: Translate { y: bar.shown ? 0 : 24; Behavior on y { NumberAnimation { duration: K.base; easing.type: K.easing } } }
    Behavior on opacity { NumberAnimation { duration: K.base } }

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), r = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }
    readonly property var tones: ({ orbit: [Theme.c.accent, Theme.c.info], wave: [Theme.c.info, Theme.c.success],
                                   moon: [Theme.c.warning, Theme.c.accent], sun: [Theme.c.danger, Theme.c.warning] })

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 12

        // Room tile.
        Rectangle {
            id: roomTile
            implicitWidth: 44; implicitHeight: 44
            radius: 12
            readonly property var room: Rooms.room(Room.roomId)
            readonly property var tone: bar.tones[room.art] || bar.tones.orbit
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.alpha(roomTile.tone[0], 0.85) }
                GradientStop { position: 1; color: Qt.alpha(roomTile.tone[1], 0.55) }
            }
            Icon {
                anchors.centerIn: parent
                name: Room.format === "music" ? "music" : "video"
                size: 20
                color: Theme.c.primaryForeground
            }
        }
        ColumnLayout {
            // Fixed: its texts would otherwise make it take the free space.
            Layout.fillWidth: false
            Layout.preferredWidth: Math.min(240, bar.width * 0.22)
            spacing: 1
            Text {
                Layout.fillWidth: true
                text: Room.name || I18n.s.loading
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 14
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: Voice.state === "connected" ? I18n.s.voiceConnected + (Voice.microphone ? "" : " · " + I18n.s.voiceMuted)
                      : Voice.state === "joining" ? I18n.s.voiceJoining
                      : Voice.state === "reconnecting" ? I18n.s.voiceReconnecting
                      : I18n.s.nowInRoom
                color: Voice.state === "connected" ? Theme.c.success : K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }
        Rectangle { implicitWidth: 1; Layout.fillHeight: true; Layout.topMargin: 14; Layout.bottomMargin: 14; color: K.stroke }

        // What is on in the room now.
        RowLayout {
            id: now
            Layout.fillWidth: true
            spacing: 10
            readonly property bool demo: Room.demoStatus === "live" || Room.demoStatus === "paused"
            readonly property bool browser: demo && Demo.browserDemo
            Rectangle {
                implicitWidth: 40; implicitHeight: 40; radius: 9
                color: Theme.c.selected
                clip: true
                Icon {
                    anchors.centerIn: parent
                    visible: nowArt.status !== Image.Ready
                    name: now.browser ? "globe" : now.demo ? "monitor" : Room.format === "music" ? "music" : "video"
                    size: 18
                    color: Theme.c.accent
                }
                Image {
                    id: nowArt
                    anchors.fill: parent
                    visible: !now.demo
                    source: !now.demo ? (Room.media.cover || "") : ""
                    sourceSize: Qt.size(80, 80)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Text {
                    Layout.fillWidth: true
                    text: now.browser ? I18n.s.nowBrowser.replace("{site}", Room.demoUrl ? Links.host(Room.demoUrl) : "…")
                          : now.demo ? I18n.s.nowScreen.replace("{name}", Room.demoUserName || "…")
                          : Room.media.title ? Room.media.title + (Room.media.author ? "  ·  " + Room.media.author : "")
                          : Room.source ? Links.host(Room.source) : I18n.s.nowNothing
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                RowLayout {
                    spacing: 6
                    Rectangle {
                        width: 7; height: 7; radius: 4
                        visible: now.demo || Room.playback === "playing"
                        color: Theme.c.danger
                        SequentialAnimation on opacity {
                            running: parent.visible && !K.still
                            loops: Animation.Infinite
                            NumberAnimation { to: 0.3; duration: 900 }
                            NumberAnimation { to: 1; duration: 900 }
                        }
                    }
                    Text {
                        text: now.demo ? (Room.demoStatus === "paused" ? I18n.s.playbackPaused : I18n.s.roomLive)
                              : Room.playback === "playing" || Room.playback === "paused"
                                ? (Room.playback === "playing" ? I18n.s.roomLive : I18n.s.playbackPaused)
                                  + (Player.duration > 0 ? "  " + bar.clock(Player.position) + " / " + bar.clock(Player.duration) : "")
                              : I18n.s.playbackNone
                        color: now.demo || Room.playback === "playing" ? Theme.c.danger : K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.features: { "tnum": 1 }
                    }
                }
            }
            IconButton {
                visible: !now.demo && Room.syncKind !== "" && Player.state === "ready" && Player.available
                flat: true
                iconName: Player.playing ? "pause" : "play"
                tip: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                onClicked: Player.togglePlay()
            }
        }

        // Who is in the call.
        Row {
            visible: Voice.peers.length > 0
            spacing: -8
            Repeater {
                model: Voice.peers.slice(0, 4)
                delegate: Rectangle {
                    required property var modelData
                    width: 30; height: 30; radius: 15
                    color: Theme.c.selected
                    border.width: 2
                    border.color: modelData.speaking ? Theme.c.success : Theme.c.surfaceElevated
                    Text { anchors.centerIn: parent; text: modelData.initial; color: Theme.c.accent
                           font.family: Theme.displayFamily; font.pixelSize: 12; font.weight: Font.Bold }
                }
            }
        }
        IconButton {
            visible: Voice.state === "connected"
            iconName: Voice.microphone ? "mic" : "micOff"
            active: Voice.microphone
            tip: Voice.microphone ? I18n.s.voiceMute : I18n.s.voiceUnmute
            enabled: !Voice.deafened
            onClicked: Voice.toggleMicrophone()
        }
        IconButton {
            visible: Voice.state === "connected"
            iconName: Voice.deafened ? "headphonesOff" : "headphones"
            tip: Voice.deafened ? I18n.s.voiceUndeafen : I18n.s.voiceDeafen
            onClicked: Voice.toggleDeafen()
        }
        KButton {
            small: true
            kind: "primary"
            text: I18n.s.nowReturn
            onClicked: bar.returnRequested()
        }
        IconButton {
            iconName: "close"
            tip: I18n.s.nowLeave
            onClicked: {
                Voice.leave()
                Room.close()
            }
        }
    }
}
