import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// A music room's player over the whole window, as music players have it:
// the cover's colours flowing behind (kawarp), who is in the voice call on
// the left, the cover with what plays and the transport in the middle, and
// the lyrics on the right, line by line with the music when they are timed
// (LRCLIB). Esc or the arrow closes it.
Popup {
    id: view
    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: K.fast } }
    Overlay.modal: Item {}
    /** Open with the lyrics in view. */
    property bool lyricsFirst: false
    readonly property bool shared: Room.syncKind !== ""
    readonly property bool narrow: width < 1100
    readonly property var synced: Room.lyrics.synced || []
    readonly property bool hasLyrics: Room.lyrics.state === "ready"
    // The line being sung: the last one whose time has come.
    readonly property int line: {
        const t = Player.position + 0.25
        let found = -1
        for (let i = 0; i < synced.length; ++i) {
            if (synced[i].time <= t) found = i
            else break
        }
        return found
    }

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), r = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }

    background: Rectangle {
        color: "#0b0b0f"
        Kawarp {
            anchors.fill: parent
            source: Room.media.cover || ""
            zoom: 1.2
        }
        // Light text stays readable over any cover.
        Rectangle { anchors.fill: parent; color: Qt.alpha("#000000", 0.22) }
    }

    contentItem: Item {
        Keys.onSpacePressed: Player.togglePlay()

        IconButton {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 18
            flat: true
            iconName: "down"
            tip: I18n.s.tuneClose
            onClicked: view.close()
        }

        // Who is in the voice call (left), as a call's people list.
        Column {
            anchors.left: parent.left
            anchors.leftMargin: 28
            anchors.verticalCenter: parent.verticalCenter
            visible: !view.narrow && Voice.peers.length > 0
            spacing: 8
            Repeater {
                model: Voice.peers
                delegate: Rectangle {
                    required property var modelData
                    implicitWidth: peerRow.implicitWidth + 18
                    implicitHeight: 34
                    radius: 17
                    color: Qt.alpha("#ffffff", 0.12)
                    border.width: modelData.speaking ? 2 : 0
                    border.color: "#7CF29A"
                    Row {
                        id: peerRow
                        anchors.verticalCenter: parent.verticalCenter
                        x: 6
                        spacing: 8
                        Rectangle {
                            width: 24; height: 24; radius: 12
                            color: Qt.alpha("#ffffff", 0.2)
                            Text { anchors.centerIn: parent; text: modelData.initial; color: "white"
                                   font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.Bold }
                        }
                        Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.name; color: "white"
                               font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
                        Icon { anchors.verticalCenter: parent.verticalCenter; visible: !modelData.microphone
                               name: "micOff"; size: 13; color: Qt.alpha("#ffffff", 0.7) }
                    }
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: view.narrow || !lyricsPane.visible ? 32 : 240
            anchors.rightMargin: 48
            anchors.topMargin: 64
            anchors.bottomMargin: 48
            spacing: 56

            // Without lyrics the player stands in the middle.
            Item { Layout.fillWidth: true; visible: !lyricsPane.visible }
            // The cover, what plays and the transport.
            ColumnLayout {
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredWidth: Math.min(440, view.width * 0.34)
                Layout.maximumWidth: 440
                spacing: 18
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Math.min(parent.width, view.height - 380, 420)
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: 16
                    color: Qt.alpha("#ffffff", 0.08)
                    clip: true
                    layer.enabled: true
                    Icon { anchors.centerIn: parent; name: "music"; size: 64; color: "white"; visible: big.status !== Image.Ready }
                    Image {
                        id: big
                        anchors.fill: parent
                        source: Room.media.cover || ""
                        sourceSize: Qt.size(900, 900)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        mipmap: true
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 440
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: Room.media.title || (Room.source ? Links.host(Room.source) : I18n.s.musicRoomNothing)
                        color: "white"
                        font.family: Theme.fontFamily
                        font.pixelSize: 24
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: Room.media.author || ""
                        visible: text !== ""
                        color: Qt.alpha("#ffffff", 0.72)
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        elide: Text.ElideRight
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 440
                    Layout.alignment: Qt.AlignHCenter
                    visible: view.shared
                    spacing: 4
                    Scrub {
                        Layout.fillWidth: true
                        fill: "white"
                        enabled: Room.canControl && Player.duration > 0
                        value: Player.duration > 0 ? Player.position / Player.duration : 0
                        onMoved: (v) => Player.seek(v * Player.duration)
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: view.clock(Player.position); color: Qt.alpha("#ffffff", 0.7); font.family: Theme.fontFamily; font.pixelSize: 12; font.features: { "tnum": 1 } }
                        Item { Layout.fillWidth: true }
                        Text { text: view.clock(Player.duration); color: Qt.alpha("#ffffff", 0.7); font.family: Theme.fontFamily; font.pixelSize: 12; font.features: { "tnum": 1 } }
                    }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 18
                    IconButton {
                        flat: true; diameter: 52; iconScale: 0.5
                        iconName: "previous"
                        tip: I18n.s.musicRoomPrevious
                        enabled: Room.canControl && (Room.history.length > 0 || (view.shared && Player.position > 3))
                        onClicked: Player.position > 3 && view.shared ? Player.seek(0) : Room.previous()
                    }
                    PlayButton {
                        diameter: 72
                        playing: view.shared && Player.playing
                        enabled: view.shared ? Player.state === "ready" : (Room.canControl && Room.queue.length > 0)
                        Accessible.name: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                        onClicked: view.shared ? Player.togglePlay() : Room.playFromQueue(Room.queue[0].id)
                    }
                    IconButton {
                        flat: true; diameter: 52; iconScale: 0.5
                        iconName: "next"
                        tip: I18n.s.musicRoomNext
                        enabled: Room.canControl && Room.queue.length > 0 && !Room.queueing
                        onClicked: Room.playFromQueue(Room.queue[0].id)
                    }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 300
                    Layout.maximumWidth: 300
                    spacing: 12
                    Icon { name: Player.volume === 0 ? "volumeOff" : "volume"; size: 18; color: "white" }
                    Scrub {
                        Layout.fillWidth: true
                        fill: "white"
                        value: Player.volume / 100
                        onMoved: (v) => Player.volume = Math.round(v * 100)
                    }
                }
            }

            // Lyrics: the sung line bright and large, the others dimmer.
            Item {
                id: lyricsPane
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: Room.lyrics.state === "ready" || Room.lyrics.state === "loading"
                Text {
                    anchors.centerIn: parent
                    visible: Room.lyrics.state === "loading"
                    text: I18n.s.lyricsLoading
                    color: Qt.alpha("#ffffff", 0.6)
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                }
                ListView {
                    id: lyricLines
                    anchors.fill: parent
                    visible: view.synced.length > 0
                    clip: true
                    model: view.synced
                    spacing: 14
                    interactive: true
                    boundsBehavior: Flickable.StopAtBounds
                    preferredHighlightBegin: height * 0.36
                    preferredHighlightEnd: height * 0.36 + 60
                    highlightRangeMode: ListView.ApplyRange
                    highlightMoveDuration: K.still ? 0 : 420
                    currentIndex: Math.max(0, view.line)
                    delegate: Text {
                        required property var modelData
                        required property int index
                        width: lyricLines.width
                        text: modelData.text || "♪"
                        wrapMode: Text.WordWrap
                        color: "white"
                        opacity: index === view.line ? 1 : index < view.line ? 0.38 : 0.55
                        font.family: Theme.fontFamily
                        font.pixelSize: index === view.line ? 30 : 26
                        font.weight: Font.Bold
                        Behavior on opacity { NumberAnimation { duration: K.base } }
                        Behavior on font.pixelSize { NumberAnimation { duration: K.base } }
                        // A line jumps there (hosts move the shared timeline).
                        TapHandler { enabled: Room.canControl; onTapped: Player.seek(modelData.time) }
                    }
                }
                // Untimed lyrics: the whole text to read.
                Flickable {
                    anchors.fill: parent
                    visible: view.synced.length === 0 && Room.lyrics.state === "ready"
                    clip: true
                    contentHeight: plain.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    Text {
                        id: plain
                        width: parent.width
                        text: Room.lyrics.instrumental ? I18n.s.lyricsInstrumental : (Room.lyrics.plain || "")
                        color: "white"
                        opacity: 0.85
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        font.family: Theme.fontFamily
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                        lineHeight: 1.35
                    }
                }
            }
            Item { Layout.fillWidth: true; visible: !lyricsPane.visible }
        }

        // Where the lyrics come from, or that there are none.
        Text {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 18
            text: Room.lyrics.state === "ready" ? I18n.s.lyricsSource
                  : Room.lyrics.state === "none" ? I18n.s.lyricsNone : ""
            color: Qt.alpha("#ffffff", 0.5)
            font.family: Theme.fontFamily
            font.pixelSize: 11
        }
    }
}
