import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The open room while you are elsewhere in the app (the redesign's NowBar):
// on the left the room's picture, its name and what is on now with the
// provider, and a Live pill; play / pause in the middle (hosts); on the right
// who is in the call, the voice state, microphone and sound, Back to room and
// a way out. One 56 px floating bar; it slides up when a room is open on
// another screen.
Glass {
    id: bar
    property bool shown: false
    signal returnRequested()
    strong: true
    radius: 18
    implicitHeight: 56
    opacity: shown ? 1 : 0
    visible: opacity > 0
    transform: Translate { y: bar.shown ? 0 : 24; Behavior on y { NumberAnimation { duration: K.base; easing.type: K.easing } } }
    Behavior on opacity { NumberAnimation { duration: K.base } }

    readonly property bool demo: Room.demoStatus === "live" || Room.demoStatus === "paused"
    readonly property bool browser: demo && Demo.browserDemo
    readonly property bool live: demo ? Room.demoStatus === "live" : Room.playback === "playing"
    readonly property var room: Rooms.room(Room.roomId)
    /** The picture: what plays (its cover or thumbnail), else the room's fandom poster. */
    readonly property string picture: !demo && Room.media.cover ? Room.media.cover
                                      : room.fandomId && Window.window && Window.window.posterUrl ? Window.window.posterUrl(Fandoms.artOf(room.fandomId)) : ""
    readonly property string what: browser ? I18n.s.nowBrowser.replace("{site}", Room.demoUrl ? Links.host(Room.demoUrl) : "…")
                                   : demo ? I18n.s.nowScreen.replace("{name}", Room.demoUserName || "…")
                                   : Room.media.title ? Room.media.title + (Room.media.provider ? " · " + Room.media.provider : Room.source ? " · " + Links.host(Room.source) : "")
                                   : Room.source ? Links.host(Room.source) : I18n.s.nowNothing

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 12

        // --- Left: the room and what is on (takes the same width as the right side,
        // so play / pause sits in the middle).
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 12
            Item {
                implicitWidth: 40; implicitHeight: 40
                Rectangle {
                    id: thumb
                    anchors.fill: parent
                    radius: 8
                    color: K.selected
                    layer.enabled: true
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: thumbMask
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1
                    }
                    Image {
                        id: thumbArt
                        anchors.fill: parent
                        source: bar.picture
                        sourceSize: Qt.size(96, 96)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                    Icon {
                        anchors.centerIn: parent
                        visible: thumbArt.status !== Image.Ready
                        name: bar.browser ? "globe" : bar.demo ? "monitor" : Room.format === "music" ? "music" : "video"
                        size: 18
                        color: K.muted
                    }
                }
                Rectangle { id: thumbMask; anchors.fill: parent; radius: 8; visible: false; layer.enabled: true }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: Room.name || I18n.s.loading
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: bar.what
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
            // Live (red) while the shared timeline or the demo runs; Paused otherwise.
            Rectangle {
                visible: bar.demo || Room.playback === "playing" || Room.playback === "paused"
                implicitHeight: 22
                implicitWidth: liveRow.implicitWidth + 16
                radius: 6
                color: bar.live ? Qt.alpha(K.live, 0.14) : K.raised
                Row {
                    id: liveRow
                    anchors.centerIn: parent
                    spacing: 5
                    Rectangle {
                        visible: bar.live
                        anchors.verticalCenter: parent.verticalCenter
                        width: 6; height: 6; radius: 3
                        color: K.live
                    }
                    Text {
                        textFormat: Text.PlainText
                        anchors.verticalCenter: parent.verticalCenter
                        text: bar.live ? I18n.s.roomLive : I18n.s.playbackPaused
                        color: bar.live ? K.live : K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
            }
        }

        // --- Middle: play / pause (the room's hosts steer the shared timeline).
        IconButton {
            visible: !bar.demo && Room.syncKind !== "" && Player.state === "ready" && Player.available
            diameter: 40
            flat: true
            iconScale: 0.55
            iconName: Player.playing ? "pause" : "play"
            tip: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
            onClicked: Player.togglePlay()
        }

        // --- Right: the call, voice, back and out.
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 6
            Item { Layout.fillWidth: true }
            Row {
                visible: Voice.peers.length > 0
                spacing: -6
                Repeater {
                    model: Voice.peers.slice(0, 4)
                    delegate: Rectangle {
                        required property var modelData
                        width: 28; height: 28; radius: 14
                        color: K.selected
                        border.width: 2
                        border.color: modelData.speaking ? Theme.c.success : Theme.c.surface
                        Text {
                            textFormat: Text.PlainText
                            anchors.centerIn: parent
                            text: modelData.initial
                            color: K.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                    }
                }
            }
            Text {
                textFormat: Text.PlainText
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                visible: Voice.state !== "" && Voice.state !== "idle"
                text: Voice.state === "connected" ? (Voice.microphone ? I18n.s.voiceConnected : I18n.s.voiceMuted)
                      : Voice.state === "joining" ? I18n.s.voiceJoining
                      : Voice.state === "reconnecting" ? I18n.s.voiceReconnecting : ""
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
            IconButton {
                visible: Voice.state === "connected"
                diameter: 36
                flat: true
                iconName: Voice.microphone ? "mic" : "micOff"
                active: !Voice.microphone
                tip: Voice.microphone ? I18n.s.voiceMute : I18n.s.voiceUnmute
                enabled: !Voice.deafened
                onClicked: Voice.toggleMicrophone()
            }
            IconButton {
                visible: Voice.state === "connected"
                diameter: 36
                flat: true
                iconName: Voice.deafened ? "headphonesOff" : "headphones"
                active: Voice.deafened
                tip: Voice.deafened ? I18n.s.voiceUndeafen : I18n.s.voiceDeafen
                onClicked: Voice.toggleDeafen()
            }
            KButton {
                Layout.leftMargin: 8
                Layout.preferredWidth: Math.max(implicitWidth, 112)
                kind: "primary"
                text: I18n.s.nowReturn
                onClicked: bar.returnRequested()
            }
            IconButton {
                diameter: 36
                flat: true
                iconName: "close"
                tip: I18n.s.nowLeave
                onClicked: {
                    Voice.leave()
                    Room.close()
                }
            }
        }
    }
}
