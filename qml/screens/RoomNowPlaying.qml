import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import Katsodi.App
import Katsodi.Ui

// A music room's track over the whole window, after the "desktop lyrics
// player" design (Figma, 1918 x 1144): the cover's colours flowing behind
// (kawarp), the cover with title, artist, add, progress, transport and
// volume on the left, the lyrics large on the right (timed lines from
// LRCLIB follow the music; the sung one lights up). Everything is laid out
// on the design's grid and scaled to the window.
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
    /** Open with the lyrics in view (kept for callers; the lyrics always show). */
    property bool lyricsFirst: false
    signal mixRequested()

    // The design's frame and its scale in this window.
    readonly property real s: Math.min(width / 1918, height / 1144)
    readonly property real ox: (width - 1918 * s) / 2
    readonly property real oy: (height - 1144 * s) / 2

    readonly property bool shared: Room.syncKind !== ""
    readonly property var synced: Room.lyrics.synced || []
    readonly property bool lyricsShown: Room.lyrics.state === "ready" || Room.lyrics.state === "loading"
    // The line being sung: the last one whose time has come.
    readonly property int line: {
        const t = Player.position - view.lyricsShift + 0.25
        let found = -1
        for (let i = 0; i < synced.length; ++i) {
            if (synced[i].time <= t) found = i
            else break
        }
        return found
    }

    // The lyrics tools (as in Liner): the word-by-word light, kept for the
    // run, and each track's offset in seconds (+ shows the words later).
    property bool words: true
    property var shifts: ({})
    readonly property string lyricsKey: (Room.media.title || "") + "|" + (Room.media.author || "")
    readonly property real lyricsShift: shifts[lyricsKey] || 0
    function nudge(delta) {
        const next = Object.assign({}, shifts)
        next[lyricsKey] = Math.max(-30, Math.min(30, Math.round((lyricsShift + delta) * 10) / 10))
        shifts = next
    }
    // The sung line with its words lit up to [fraction] of the way through
    // it (by letters, so long words take longer); the text is escaped.
    function litWords(text, fraction) {
        const words = text.split(" ")
        const total = Math.max(1, text.length)
        let seen = 0
        const out = []
        for (const word of words) {
            const safe = word.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
            out.push(seen / total < fraction ? safe : "<font color='#52ffffff'>" + safe + "</font>")
            seen += word.length + 1
        }
        return out.join(" ")
    }

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), r = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }

    background: Rectangle {
        color: "#0b0a0a"
        Kawarp {
            anchors.fill: parent
            source: Room.media.cover || ""
            zoom: 1.25
            saturation: 1.3
        }
        // The design keeps the edges dark and the middle soft.
        Rectangle { anchors.fill: parent; color: Qt.alpha("#000000", 0.28) }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.alpha("#000000", 0.45) }
                GradientStop { position: 0.35; color: "transparent" }
                GradientStop { position: 0.75; color: "transparent" }
                GradientStop { position: 1; color: Qt.alpha("#000000", 0.4) }
            }
        }
    }

    // A slim bar of the design (rail and fill), 9 px tall, radius 5.
    component Bar: Item {
        id: bar
        property real value: 0
        property color rail: Qt.rgba(1, 1, 1, 0.22)
        property bool interactive: false
        signal moved(real value)
        implicitHeight: 9 * view.s
        Rectangle { anchors.fill: parent; radius: 5 * view.s; color: bar.rail }
        Rectangle {
            width: Math.max(height, parent.width * Math.max(0, Math.min(1, bar.value)))
            height: parent.height
            radius: 5 * view.s
            color: "white"
        }
        MouseArea {
            anchors.fill: parent
            anchors.margins: -10 * view.s
            enabled: bar.interactive
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            function at(x) { return Math.max(0, Math.min(1, (x - 10 * view.s) / bar.width)) }
            onPressed: (mouse) => bar.moved(at(mouse.x))
            onPositionChanged: (mouse) => { if (pressed) bar.moved(at(mouse.x)) }
        }
    }
    // A transport icon of the design (its own SVG).
    component Glyph: AbstractButton {
        id: glyph
        property string file
        property real w
        property real h
        property string tip
        implicitWidth: w * view.s
        implicitHeight: h * view.s
        hoverEnabled: true
        opacity: enabled ? (hovered ? 1 : 0.92) : 0.35
        scale: pressed ? 0.92 : 1
        Behavior on scale { NumberAnimation { duration: K.fast } }
        ToolTip.visible: hovered && tip !== ""
        ToolTip.delay: 500
        ToolTip.text: tip
        Accessible.name: tip
        background: null
        contentItem: Image {
            source: "qrc:/katsodi/player/" + glyph.file + ".svg"
            sourceSize: Qt.size(Math.ceil(glyph.width * 2), Math.ceil(glyph.height * 2))
            fillMode: Image.PreserveAspectFit
            smooth: true
        }
    }

    // A lyrics tool: a white icon on the cover's colours, a glow on hover.
    component Tool: AbstractButton {
        id: tool
        property string iconName
        property string tip
        implicitWidth: 34
        implicitHeight: 34
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: tip
        Accessible.role: Accessible.Button
        ToolTip.visible: hovered && tip !== ""
        ToolTip.delay: 450
        ToolTip.text: tip
        scale: pressed ? 0.9 : 1
        Behavior on scale { NumberAnimation { duration: K.fast } }
        background: Rectangle {
            radius: width / 2
            color: tool.hovered ? Qt.rgba(1, 1, 1, 0.16) : "transparent"
            border.width: tool.visualFocus ? 2 : 0
            border.color: Theme.c.focusRing
            Behavior on color { ColorAnimation { duration: K.fast } }
        }
        contentItem: Item {
            Icon { anchors.centerIn: parent; name: tool.iconName; size: 17; color: "white" }
        }
    }

    contentItem: Item {
        Keys.onSpacePressed: Player.togglePlay()

        // Collapse (the design's top-left chevron).
        IconButton {
            x: 14
            y: 12
            flat: true
            iconName: "down"
            tip: I18n.s.tuneClose
            onClicked: view.close()
        }

        // The lyrics tools (Liner's bar): lines or word by word, find again,
        // the offset (− 0.0 s +) and "wrong lyrics" to LRCLIB.
        Rectangle {
            visible: (Room.media.title || "") !== "" && !!Room.lyrics.state
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.rightMargin: 14
            anchors.topMargin: 12
            width: tools.implicitWidth + 12
            height: 44
            radius: height / 2
            color: Qt.rgba(0, 0, 0, 0.3)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.1)
            Row {
                id: tools
                anchors.centerIn: parent
                spacing: 2
                AbstractButton {
                    id: mode
                    visible: view.synced.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    checkable: true
                    checked: view.words
                    onToggled: view.words = checked
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: I18n.s.lyricsModeWords
                    implicitWidth: modeLabel.implicitWidth + 24
                    implicitHeight: 32
                    background: Rectangle {
                        radius: height / 2
                        color: mode.checked ? Qt.rgba(1, 1, 1, 0.92) : mode.hovered ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.08)
                        border.width: mode.visualFocus ? 2 : 0
                        border.color: Theme.c.focusRing
                        Behavior on color { ColorAnimation { duration: K.fast } }
                    }
                    contentItem: Text {
                        id: modeLabel
                        textFormat: Text.PlainText
                        text: view.words ? I18n.s.lyricsModeWords : I18n.s.lyricsModeLines
                        color: mode.checked ? "#111111" : "white"
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Tool {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "undo"
                    tip: I18n.s.lyricsReload
                    enabled: Room.lyrics.state !== "loading"
                    opacity: enabled ? 1 : 0.4
                    onClicked: Room.reloadLyrics()
                }
                Tool {
                    visible: view.synced.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "minimize"
                    tip: I18n.s.lyricsEarlier
                    onClicked: view.nudge(-0.5)
                }
                Text {
                    visible: view.synced.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    width: 52
                    horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.PlainText
                    text: (view.lyricsShift > 0 ? "+" : "") + view.lyricsShift.toFixed(1) + " s"
                    color: view.lyricsShift === 0 ? Qt.rgba(1, 1, 1, 0.55) : "white"
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    font.features: { "tnum": 1 }
                    Accessible.role: Accessible.StaticText
                    Accessible.name: I18n.s.lyricsOffset + " " + text
                }
                Tool {
                    visible: view.synced.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "plus"
                    tip: I18n.s.lyricsLater
                    onClicked: view.nudge(0.5)
                }
                Tool {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "info"
                    tip: I18n.s.lyricsReport
                    onClicked: Qt.openUrlExternally("https://lrclib.net/search/"
                        + encodeURIComponent(((Room.media.author || "") + " " + (Room.media.title || "")).trim()))
                }
            }
        }

        // Now playing (design: x 165, y 82, 615 wide).
        Item {
            id: now
            x: view.ox + 165 * view.s + (view.lyricsShown ? 0 : (996 - 165) * view.s / 2)
            y: view.oy + 82 * view.s
            width: 615 * view.s
            height: 985 * view.s
            Behavior on x { NumberAnimation { duration: K.slow; easing.type: K.easing } }

            // Artwork: 615 square, radius 18.
            Rectangle {
                id: artwork
                width: 615 * view.s
                height: width
                radius: 18 * view.s
                color: Qt.rgba(1, 1, 1, 0.08)
                clip: true
                layer.enabled: true
                Icon { anchors.centerIn: parent; name: "music"; size: 96 * view.s; color: "white"; visible: cover.status !== Image.Ready }
                Image {
                    id: cover
                    anchors.fill: parent
                    source: Room.media.cover || ""
                    sourceSize: Qt.size(1230, 1230)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    mipmap: true
                }
            }
            // Title (Bold 32) and artist (SemiBold 22, 70%).
            Text {
                textFormat: Text.PlainText
                y: 650 * view.s
                width: 530 * view.s
                text: Room.media.title || (Room.source ? Links.host(Room.source) : I18n.s.musicRoomNothing)
                color: "white"
                font.family: Theme.fontFamily
                font.pixelSize: 32 * view.s
                font.weight: Font.Bold
                font.letterSpacing: -0.6 * view.s
                elide: Text.ElideRight
            }
            Text {
                textFormat: Text.PlainText
                y: 694 * view.s
                width: 530 * view.s
                text: Room.ownMusic ? [I18n.s.playingForMe, Room.media.author || ""].filter((t) => t !== "").join(" · ")
                                    : (Room.media.author || "")
                color: Qt.rgba(1, 1, 1, 0.7)
                font.family: Theme.fontFamily
                font.pixelSize: 22 * view.s
                font.weight: Font.DemiBold
                font.letterSpacing: -0.6 * view.s
                elide: Text.ElideRight
            }
            // Add (60 square, radius 17, white 22 %): keep the track on its own service.
            AbstractButton {
                x: 555 * view.s
                y: 656 * view.s
                width: 60 * view.s
                height: 60 * view.s
                hoverEnabled: true
                enabled: Room.source !== ""
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: I18n.s.playerKeepTrack.replace("{provider}", Room.media.provider || Links.host(Room.source))
                Accessible.name: ToolTip.text
                onClicked: Links.openExternal(Room.source)
                background: Rectangle { radius: 17 * view.s; color: Qt.rgba(1, 1, 1, parent.hovered ? 0.3 : 0.22) }
                contentItem: Item {
                    Image {
                        anchors.centerIn: parent
                        width: 23.2 * view.s
                        height: 23.2 * view.s
                        source: "qrc:/katsodi/player/plus.svg"
                        sourceSize: Qt.size(Math.ceil(width * 2), Math.ceil(height * 2))
                    }
                }
            }
            // Progress (rail 615 x 9 at y 768) and times (SemiBold 18, 70%).
            Bar {
                y: 768 * view.s
                width: 615 * view.s
                value: Player.duration > 0 ? Player.position / Player.duration : 0
                interactive: view.shared && Room.playerControl && Player.duration > 0
                onMoved: (v) => Player.seek(v * Player.duration)
            }
            Text {
                textFormat: Text.PlainText
                y: 798 * view.s
                text: view.clock(Player.position)
                color: Qt.rgba(1, 1, 1, 0.7)
                font.family: Theme.fontFamily
                font.pixelSize: 18 * view.s
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
            }
            Text {
                textFormat: Text.PlainText
                y: 798 * view.s
                anchors.right: parent.right
                text: view.clock(Player.duration)
                color: Qt.rgba(1, 1, 1, 0.7)
                font.family: Theme.fontFamily
                font.pixelSize: 18 * view.s
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
            }
            // Transport, on the design's positions.
            Glyph {
                x: 124 * view.s; y: 874 * view.s; w: 33; h: 25
                file: "shuffle"
                tip: I18n.s.musicRoomMix
                onClicked: view.mixRequested()
            }
            Glyph {
                x: 206 * view.s; y: 871 * view.s; w: 30; h: 32
                file: "previous"
                tip: I18n.s.musicRoomPrevious
                enabled: Room.playerControl && ((!Room.ownMusic && Room.history.length > 0) || (view.shared && Player.position > 3))
                onClicked: Player.position > 3 && view.shared ? Player.seek(0) : Room.previous()
            }
            // Play / pause: two bars 15 x 38 (radius 4) or a triangle.
            AbstractButton {
                x: 280 * view.s
                y: 862 * view.s
                width: 56 * view.s
                height: 50 * view.s
                hoverEnabled: true
                enabled: view.shared ? Player.state === "ready" : (Room.playerControl && Room.queue.length > 0)
                opacity: enabled ? 1 : 0.4
                scale: pressed ? 0.92 : 1
                Behavior on scale { NumberAnimation { duration: K.fast } }
                Accessible.name: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                onClicked: view.shared ? Player.togglePlay() : Room.playNext()
                background: null
                contentItem: Item {
                    Rectangle { visible: view.shared && Player.playing; x: 9 * view.s; y: 6 * view.s; width: 15 * view.s; height: 38 * view.s
                                radius: 4 * view.s; color: Qt.rgba(1, 1, 1, 0.97) }
                    Rectangle { visible: view.shared && Player.playing; x: 31 * view.s; y: 6 * view.s; width: 15 * view.s; height: 38 * view.s
                                radius: 4 * view.s; color: Qt.rgba(1, 1, 1, 0.97) }
                    Icon { visible: !(view.shared && Player.playing); anchors.centerIn: parent; name: "play"; size: 44 * view.s; color: "white" }
                }
            }
            Glyph {
                x: 380 * view.s; y: 871 * view.s; w: 30; h: 32
                file: "next"
                tip: I18n.s.musicRoomNext
                enabled: Room.playerControl && Room.queue.length > 0 && !Room.queueing
                onClicked: Room.playNext()
            }
            Glyph {
                x: 459 * view.s; y: 871 * view.s; w: 34; h: 32
                file: "repeat"
                tip: Player.repeat ? I18n.s.tuneRepeatOne : I18n.s.tuneRepeatOff
                enabled: Room.playerControl
                opacity: !enabled ? 0.35 : Player.repeat ? 1 : 0.55
                onClicked: Player.repeat = !Player.repeat
            }
            // Volume (icon 28 x 25, rail 318 x 9, white 28 %).
            Glyph {
                x: 128 * view.s; y: 958 * view.s; w: 28; h: 25
                file: "volume"
                tip: I18n.s.playerVolume
                onClicked: Player.volume = Player.volume === 0 ? 80 : 0
            }
            Bar {
                x: 174 * view.s
                y: 966 * view.s
                width: 318 * view.s
                rail: Qt.rgba(1, 1, 1, 0.28)
                value: Player.volume / 100
                interactive: true
                onMoved: (v) => Player.volume = Math.round(v * 100)
            }
        }

        // Lyrics (design: x 996, y 91, 826 wide; Bold 52 / 67, white 30 %).
        Item {
            id: lyrics
            visible: view.lyricsShown
            x: view.ox + 996 * view.s
            y: view.oy + 91 * view.s
            width: 826 * view.s
            height: 960 * view.s

            Image {
                x: 4 * view.s
                y: 2 * view.s
                width: 24 * view.s
                height: 36 * view.s
                source: "qrc:/katsodi/player/note.svg"
                sourceSize: Qt.size(Math.ceil(width * 2), Math.ceil(height * 2))
                // Pulses while the song has no words yet.
                SequentialAnimation on opacity {
                    running: view.line < 0 && view.synced.length > 0 && Player.playing && !K.still
                    loops: Animation.Infinite
                    NumberAnimation { to: 0.45; duration: 700 }
                    NumberAnimation { to: 1; duration: 700 }
                }
            }
            Text {
                textFormat: Text.PlainText
                y: 105 * view.s
                visible: Room.lyrics.state === "loading"
                text: I18n.s.lyricsLoading
                color: Qt.rgba(1, 1, 1, 0.3)
                font.family: Theme.fontFamily
                font.pixelSize: 52 * view.s
                font.weight: Font.Bold
            }
            // Timed lines: the sung one white, the others at 30 %; the list
            // keeps the sung line near the top third and fades out below.
            ListView {
                id: lines
                y: 105 * view.s
                width: parent.width
                height: parent.height - y
                visible: view.synced.length > 0
                clip: true
                model: view.synced
                spacing: 58 * view.s
                boundsBehavior: Flickable.StopAtBounds
                preferredHighlightBegin: height * 0.18
                preferredHighlightEnd: height * 0.18 + 140 * view.s
                highlightRangeMode: ListView.ApplyRange
                highlightMoveDuration: K.still ? 0 : 520
                currentIndex: Math.max(0, view.line)
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: fadeMask
                    maskThresholdMin: 0
                    maskSpreadAtMin: 1
                }
                delegate: Text {
                    required property var modelData
                    required property int index
                    // Word by word: the sung line lights up as it goes.
                    readonly property bool lit: view.words && index === view.line
                    readonly property real fraction: {
                        if (!lit) return 0
                        const next = index + 1 < view.synced.length ? view.synced[index + 1].time : modelData.time + 5
                        const t = Player.position - view.lyricsShift + 0.25
                        return Math.max(0, Math.min(1, (t - modelData.time) / Math.max(0.1, next - modelData.time)))
                    }
                    textFormat: lit ? Text.StyledText : Text.PlainText
                    width: lines.width
                    text: lit ? view.litWords(modelData.text || "♪", fraction) : (modelData.text || "♪")
                    wrapMode: Text.WordWrap
                    color: "white"
                    opacity: index === view.line ? 1 : 0.3
                    font.family: Theme.fontFamily
                    font.pixelSize: 52 * view.s
                    font.weight: Font.Bold
                    font.letterSpacing: -0.7 * view.s
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 67 * view.s
                    Behavior on opacity { NumberAnimation { duration: K.base } }
                    // A line jumps there (hosts move the shared timeline).
                    TapHandler { enabled: Room.playerControl; onTapped: Player.seek(Math.max(0, modelData.time + view.lyricsShift)) }
                    HoverHandler { cursorShape: Room.playerControl ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
            }
            // The fade at the bottom (the design's last line goes from 20 % to 3 %).
            Item {
                id: fadeMask
                visible: false
                width: lines.width
                height: lines.height
                layer.enabled: true
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: "white" }
                        GradientStop { position: 0.72; color: "white" }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }
            }
            // Untimed lyrics: the whole text, in the same type.
            Flickable {
                y: 105 * view.s
                width: parent.width
                height: parent.height - y
                visible: view.synced.length === 0 && Room.lyrics.state === "ready"
                clip: true
                contentHeight: plain.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                Text {
                    id: plain
                    width: parent.width
                    text: Room.lyrics.instrumental ? I18n.s.lyricsInstrumental : (Room.lyrics.plain || "")
                    color: Qt.rgba(1, 1, 1, 0.6)
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    font.family: Theme.fontFamily
                    font.pixelSize: 40 * view.s
                    font.weight: Font.Bold
                    font.letterSpacing: -0.7 * view.s
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 56 * view.s
                }
            }
        }

        // Where the lyrics come from, or that there are none.
        Text {
            textFormat: Text.PlainText
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 18
            text: Room.lyrics.state === "ready" ? I18n.s.lyricsSource
                  : Room.lyrics.state === "none" ? I18n.s.lyricsNone : ""
            color: Qt.rgba(1, 1, 1, 0.45)
            font.family: Theme.fontFamily
            font.pixelSize: 11
        }
    }
}
