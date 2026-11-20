import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import Katsodi.App
import Katsodi.Ui

// A music room's player, laid out like the Music section's full player: the
// cover blurred behind, the cover, title and artists, a progress bar with
// times, transport and volume; on the right (below on narrow windows) what
// plays next, every track on its own row with its cover and artists.
// The sound comes from the provider's official player, kept off screen
// (Player.setAudioSurface); everyone hears the same moment.
Rectangle {
    id: hero
    /** The source plays on the room's shared timeline. */
    readonly property bool shared: Room.syncKind !== ""
    readonly property string cover: Room.media.cover || ""
    readonly property bool narrow: width < 860
    radius: 22
    color: Theme.c.surfaceElevated
    clip: true

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), r = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }

    // Sound only: the provider's player runs off screen while this room is open.
    readonly property bool wantsSound: visible && Room.joined && !Room.closed
    onWantsSoundChanged: if (wantsSound) Player.setAudioSurface(hero.Window.window)
    Component.onCompleted: if (wantsSound) Qt.callLater(() => Player.setAudioSurface(hero.Window.window))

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
        saturation: 0.1
        brightness: -0.35
    }
    Rectangle { anchors.fill: parent; color: Qt.alpha(Theme.c.background, 0.5) }

    GridLayout {
        anchors.fill: parent
        anchors.margins: hero.narrow ? 18 : 26
        columns: hero.narrow ? 1 : 2
        columnSpacing: 32
        rowSpacing: 20

        // Left: what plays now and its controls.
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: hero.narrow ? -1 : Math.min(420, hero.width * 0.42)
            Layout.fillWidth: hero.narrow
            spacing: 16

            GridLayout {
                Layout.fillWidth: true
                // Narrow: cover beside the title; wide: the cover above it.
                columns: hero.narrow ? 2 : 1
                columnSpacing: 16
                rowSpacing: 16
                Rectangle {
                    id: art
                    Layout.preferredWidth: hero.narrow ? 120 : Math.min(260, hero.height * 0.4)
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: 14
                    color: Theme.c.selected
                    clip: true
                    layer.enabled: true
                    Icon { anchors.centerIn: parent; name: "music"; size: 44; color: Theme.c.accent; visible: artImage.status !== Image.Ready }
                    Image {
                        id: artImage
                        anchors.fill: parent
                        source: hero.cover
                        sourceSize: Qt.size(400, 400)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        mipmap: true
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: hero.narrow ? Qt.AlignBottom : Qt.AlignTop
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: ((Room.media.provider || Room.embedProvider || (Room.source ? Links.host(Room.source) : "")) +
                               (Room.source ? "  ·  " + (hero.shared ? I18n.s.musicRoomTogether : I18n.s.musicRoomOwn) : "")).toUpperCase()
                        color: Theme.c.accent
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.letterSpacing: 1.3
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: Room.media.title || (Room.source ? Links.host(Room.source) : I18n.s.musicRoomNothing)
                        color: K.text
                        font.family: Theme.displayFamily
                        font.pixelSize: hero.narrow ? 24 : 30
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
                }
            }

            // A playlist as the source: its tracks go to the queue, one by one.
            ColumnLayout {
                Layout.fillWidth: true
                visible: Room.sourceIsPlaylist && Room.joined
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: I18n.s.musicRoomPlaylistHint
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
                KButton {
                    kind: "accent"
                    iconName: "queue"
                    text: Room.queueing ? I18n.s.loading : I18n.s.musicRoomLoadTracks
                    enabled: !Room.queueing
                    onClicked: Room.queueSourceTracks()
                }
            }

            // The shared timeline: everyone hears the same moment.
            ColumnLayout {
                Layout.fillWidth: true
                visible: hero.shared
                spacing: 4
                Scrub {
                    Layout.fillWidth: true
                    // Hosts move the shared timeline; members follow it.
                    enabled: Room.canControl && Player.duration > 0
                    value: Player.duration > 0 ? Player.position / Player.duration : 0
                    onMoved: (v) => Player.seek(v * Player.duration)
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: hero.clock(Player.position); color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12; font.features: { "tnum": 1 } }
                    Item { Layout.fillWidth: true }
                    Text { text: Player.duration > 0 ? hero.clock(Player.duration) : ""; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12; font.features: { "tnum": 1 } }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                visible: hero.shared || (Room.canControl && Room.queue.length > 0)
                spacing: 14
                IconButton {
                    flat: true; diameter: 50; iconScale: 0.5
                    iconName: "previous"
                    tip: I18n.s.musicRoomRestart
                    enabled: hero.shared && Room.canControl && Player.state === "ready"
                    onClicked: Player.seek(0)
                }
                PlayButton {
                    diameter: 68
                    playing: hero.shared && Player.playing
                    enabled: hero.shared ? Player.state === "ready" : (Room.canControl && Room.queue.length > 0 && !Room.queueing)
                    Accessible.name: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                    // Nothing on the timeline yet: a host starts the first queued track.
                    onClicked: hero.shared ? Player.togglePlay() : Room.playFromQueue(Room.queue[0].id)
                }
                IconButton {
                    flat: true; diameter: 50; iconScale: 0.5
                    iconName: "next"
                    tip: I18n.s.musicRoomNext
                    enabled: Room.canControl && Room.queue.length > 0 && !Room.queueing
                    onClicked: Room.playFromQueue(Room.queue[0].id)
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 300
                visible: hero.shared
                spacing: 12
                Icon { name: Player.volume === 0 ? "volumeOff" : "volume"; size: 18; color: K.text }
                Scrub {
                    Layout.fillWidth: true
                    value: Player.volume / 100
                    onMoved: (v) => Player.volume = Math.round(v * 100)
                }
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: Player.state === "error" ? (I18n.s[Player.errorKey] || I18n.s.playerFailed)
                      : Room.syncKind === "spotify" ? I18n.s.musicRoomSpotifyNote
                      : !hero.shared && Room.source !== "" && !Room.sourceIsPlaylist ? I18n.s.playerOpenOutside : ""
                color: Player.state === "error" ? Theme.c.danger : K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            Item { Layout.fillHeight: true; visible: !hero.narrow }
        }

        // Right: up next, every track on its own row.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: hero.narrow ? 360 : 0
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: I18n.s.tuneUpNext + (Room.queue.length ? "  ·  " + Room.queue.length : "")
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 22
                    font.weight: Font.Bold
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: Room.joined && !Room.closed
                spacing: 8
                KTextField {
                    id: addField
                    Layout.fillWidth: true
                    iconName: "link"
                    placeholderText: I18n.s.musicRoomAdd
                    maximumLength: 2048
                    onAccepted: if (Room.addToQueue(text)) addField.clear()
                }
                KButton {
                    text: Room.queueing ? I18n.s.loading : I18n.s.queueAdd
                    enabled: !Room.queueing && addField.text.trim().length > 0
                    onClicked: if (Room.addToQueue(addField.text)) addField.clear()
                }
            }
            ListView {
                id: upNext
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: Room.queue
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    // Re-read when more details arrive.
                    readonly property var info: Room.tracksVersion >= 0 ? Room.track(modelData.id) : ({})
                    width: upNext.width - 8
                    height: 58
                    radius: 12
                    color: over.hovered ? K.glass : "transparent"
                    HoverHandler { id: over }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 6
                        spacing: 12
                        Text {
                            Layout.preferredWidth: 24
                            horizontalAlignment: Text.AlignRight
                            text: row.index + 1
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.features: { "tnum": 1 }
                        }
                        Rectangle {
                            implicitWidth: 42; implicitHeight: 42; radius: 8
                            color: Theme.c.selected
                            clip: true
                            Icon { anchors.centerIn: parent; name: "music"; size: 18; color: Theme.c.accent; visible: thumb.status !== Image.Ready }
                            Image {
                                id: thumb
                                anchors.fill: parent
                                source: row.info.cover || ""
                                sourceSize: Qt.size(84, 84)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                Layout.fillWidth: true
                                text: row.info.title || row.modelData.host || row.modelData.url
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: [row.info.author || (row.info.title ? "" : row.modelData.url),
                                       row.modelData.addedBy ? I18n.s.musicRoomAddedBy.replace("{name}", row.modelData.addedBy) : ""]
                                      .filter((part) => part !== "").join("  ·  ")
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                        Text {
                            visible: (row.info.duration || 0) > 0
                            text: hero.clock(row.info.duration || 0)
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.features: { "tnum": 1 }
                        }
                        IconButton {
                            visible: Room.canControl
                            opacity: over.hovered ? 1 : 0.55
                            diameter: 32
                            iconName: "play"
                            tip: I18n.s.queuePlayNow
                            enabled: !Room.queueing
                            onClicked: Room.playFromQueue(row.modelData.id)
                        }
                        IconButton {
                            visible: row.modelData.mine || Room.canControl
                            opacity: over.hovered ? 1 : 0.55
                            flat: true
                            diameter: 32
                            iconName: "trash"
                            tip: I18n.s.queueRemove
                            enabled: !Room.queueing
                            onClicked: Room.removeFromQueue(row.modelData.id)
                        }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    visible: upNext.count === 0
                    text: I18n.s.musicRoomEmpty
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
