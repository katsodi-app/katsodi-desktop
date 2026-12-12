import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Katsodi.App
import Katsodi.Ui

// A shared room. The room stays open when you go to another screen (the
// floating bar brings you back), like the website's room dock; leaving
// is explicit. Layout as on streaming sites: the stage (picture, room bar,
// queue) and a full-height conversation column that can be hidden.
Item {
    id: screen
    ConfirmDialog { id: confirmDialog }
    RoomNowPlaying { id: roomNowPlaying; onMixRequested: { roomNowPlaying.close(); musicHero.captureDialog("mix") } }
    property string roomId
    signal back()
    signal navigate(string name, string id)
    /** The stage fills the whole window (Main hides its own chrome). */
    property bool stageFull: false
    /** Full screen: the side column with chat and voice (at most 20% wide). */
    property bool fullChat: true
    /** Chat text size, adjustable in full screen (0.8 to 1.6). */
    property real chatScale: 1.0
    /** Wide windows: the conversation column is hidden (theater view). */
    property bool chatCollapsed: false
    /** The conversation column shows "chat" or "members". */
    property string sideTab: "chat"
    /** The message being answered: { id, author, text } (or null). */
    property var replyTo: null
    /** The composer that is on screen (to focus it for a reply). */
    property Item composerField: null

    /** A message's text to the clipboard, with a short note. */
    function copyText(text) {
        clipboard.text = text
        clipboard.selectAll()
        clipboard.copy()
        clipboard.text = ""
        copiedNote.restart()
    }
    // A hidden editor is the plain way to reach the clipboard from QML.
    TextEdit { id: clipboard; visible: false }
    Timer { id: copiedNote; interval: 1600 }
    /** Two letters for a name without a picture. */
    function initialsOf(name) {
        const parts = String(name || "").trim().split(/\s+/).filter((p) => p)
        return (parts.length > 1 ? parts[0][0] + parts[1][0] : (parts[0] || "K").slice(0, 2)).toUpperCase()
    }
    /** A chat author's colour: stable per name, as on streaming sites. */
    readonly property var nameColors: ["#E0645C", "#E59A3C", "#4CB782", "#4AA3DF", "#A47AF0", "#E36BB0", "#3FB8AF", "#C9A227"]
    function nameColor(name) {
        let h = 0
        for (let i = 0; i < name.length; ++i)
            h = (h * 31 + name.charCodeAt(i)) >>> 0
        return nameColors[h % nameColors.length]
    }
    /** Text from other people shown as styled text: every markup character
     * escaped, emoji drawn as Apple images of the given size. */
    function escaped(text, size) {
        return Emoji.styled(String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/\n/g, "<br>"),
                            size || 16)
    }
    /** Escaped text with ||spoilers|| hidden behind a link until revealed. */
    function spoilered(text, revealed, size) {
        return escaped(text, size).replace(/\|\|([\s\S]+?)\|\|/g, (whole, inner) => revealed
            ? '<i>' + inner + '</i>'
            : '<a href="spoiler">' + "▒".repeat(Math.min(24, Math.max(6, Math.round(inner.length / 3)))) + " " + I18n.s.chatSpoilerShow + '</a>')
    }
    signal immersive(bool on)
    onStageFullChanged: immersive(stageFull)
    Connections {
        target: Player
        function onFullscreenRequested(on) { if (screen.stageMode === "player") screen.stageFull = on }
    }
    Component.onDestruction: if (stageFull) immersive(false)
    Shortcut { sequence: "Esc"; enabled: screen.stageFull; onActivated: screen.stageFull = false }
    readonly property bool narrow: width < 980
    readonly property int side: width < 760 ? 20 : 40
    // "player", "demo" (screen sharing) or "browser" (the shared browser).
    property string stageMode: Room.demoStatus === "live" || Room.demoStatus === "paused"
                               ? (Demo.browserDemo ? "browser" : "demo") : "player"
    Connections {
        target: Room
        function onStateChanged() {
            const running = Room.demoStatus === "live" || Room.demoStatus === "paused"
            if (running && screen.lastDemo === "")
                screen.stageMode = Demo.browserDemo ? "browser" : "demo"
            else if (Room.demoStatus === "" && screen.lastDemo !== "") {
                screen.stageMode = "player"
                screen.stageFull = false
            }
            screen.lastDemo = Room.demoStatus
        }
    }
    // A viewer learns a demo is a shared browser a moment after it starts.
    Connections {
        target: Demo
        function onChanged() {
            if (Demo.browserDemo && screen.stageMode === "demo")
                screen.stageMode = "browser"
        }
    }
    property string lastDemo: Room.demoStatus
    /** A link the room's player cannot show: to screen sharing or the shared browser, filled in. */
    function showElsewhere(mode, url) {
        if (mode === "browser")
            demoPanel.prefillBrowser(url)
        else
            demoPanel.prefillLink(url)
        stageMode = mode
    }
    onStageModeChanged: if (stageMode === "search") Qt.callLater(() => { if (searchLoader.item) searchLoader.item.focusField() })

    Component.onCompleted: if (roomId && Room.roomId !== roomId.toLowerCase()) Room.open(roomId)
    onRoomIdChanged: { replyTo = null; if (roomId && Room.roomId !== roomId.toLowerCase()) Room.open(roomId) }

    // Development capture mode (Main.captureStep): show a stage pane or a demo dialog.
    function captureDemo(name, id) {
        if (name === "stage" && id === "full")
            stageFull = true
        else if (name === "stage")
            stageMode = id
        else if (name === "panel" && id === "player")
            roomNowPlaying.open()
        else if (name === "panel" && (id === "mix" || id === "add"))
            musicHero.captureDialog(id)
        else if (name === "panel")
            sideTab = id
        else if (id === "confirm")
            confirmDialog.ask(I18n.s.modConfirmTitle, I18n.s.modConfirmLeave, true, null)
        else
            demoPanel.captureDialog(id)
    }

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60
        return (h ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }
    // Layout, after streaming sites: the stage is the page's main column
    // (picture with its control bar, then a bar about the room, then the
    // queue; it scrolls), and the conversation is a full-height column on
    // the right that can be hidden (theater view). Narrow windows put the
    // conversation under the room bar. Full screen keeps only the stage and,
    // if wanted, the conversation (at most 20% wide).
    readonly property bool sideShown: stageFull ? fullChat : (!narrow && !chatCollapsed)
    // Music rooms give the player more room (the chat is a side note there).
    // A width the person chose (dragging the column's edge) wins, within
    // 280 and 640 and never more than 45% of the window.
    property int chatWidthWanted: Prefs.chatWidth
    readonly property int sideWidth: stageFull ? Math.round(width * 0.2)
                                     : chatWidthWanted > 0 ? Math.max(280, Math.min(640, Math.round(width * 0.45), chatWidthWanted))
                                     : Room.format === "music" ? (width >= 1500 ? 320 : 296)
                                     : width >= 1500 ? 380 : 340
    // The main column fills the height (no page scroll) for the music player,
    // the services, a screen share, the shared browser and full screen.
    readonly property bool fixedMain: stageFull || (!narrow && (Room.format === "music" || stageMode !== "player"))
    readonly property bool videoRoom: Room.name !== "" && Room.format !== "music"
    readonly property bool hasPicture: (Room.syncKind !== "" || Room.embedUrl !== "") && Player.available

    // A music room takes its cover's colour, as music apps do: the window
    // draws the cover behind everything (Main's cover field) and the room's
    // own surfaces turn to neutral glass over it.
    readonly property bool musicLook: Room.format === "music" && musicHero.visible
    readonly property color tone: musicLook ? musicHero.tone : "transparent"
    readonly property string cover: musicLook ? musicHero.albumCover : ""
    // The adaptive background (Main) in a video room: the video's thumbnail,
    // or the room's fandom poster.
    readonly property string ambientArt: musicLook ? ""
        : Room.media.cover || (Room.fandomId && Window.window && Window.window.posterUrl
                               ? Window.window.posterUrl(Fandoms.artOf(Room.fandomId)) : "")

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: screen.stageFull ? 8 : screen.side
        anchors.rightMargin: screen.stageFull ? 8 : screen.side
        anchors.topMargin: screen.stageFull ? 8 : 20
        anchors.bottomMargin: screen.stageFull ? 8 : 20
        spacing: screen.stageFull ? 8 : 20

        Item {
            id: mainArea
            Layout.fillWidth: true
            Layout.fillHeight: true

            Scroller {
                id: page
                anchors.fill: parent
                contentHeight: screen.fixedMain ? height : column.implicitHeight + 8
                interactive: !screen.fixedMain

                ColumnLayout {
                    id: column
                    width: page.width
                    height: screen.fixedMain ? page.height : implicitHeight
                    spacing: 14

                    // Top bar: back, the room's views, and (when the room bar is
                    // not shown) its name.
                    RowLayout {
                        id: topBar
                        Layout.fillWidth: true
                        // Never wider than the column: a row that does not fit would
                        // widen every pane under it (they slid under the chat).
                        Layout.minimumWidth: 0
                        // The window's own buttons sit above the right edge when the chat is hidden.
                        Layout.rightMargin: screen.sideShown || screen.narrow ? 0 : 130
                        visible: !screen.stageFull
                        spacing: 12
                        IconButton { iconName: "back"; flat: true; tip: I18n.s.back; onClicked: screen.back() }
                        // The name and tags; they give way (elide) before the tabs do.
                        ColumnLayout {
                            id: titleColumn
                            Layout.fillWidth: true
                            Layout.minimumWidth: 80
                            Layout.preferredWidth: implicitWidth
                            spacing: 0
                            Text {
                                textFormat: Text.StyledText
                                Layout.fillWidth: true
                                text: Emoji.rich(Room.name || (Room.loading ? I18n.s.loading : ""), 30)
                                Accessible.name: Room.name
                                color: K.text
                                font.family: Theme.displayFamily
                                font.pixelSize: 30
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                                Accessible.role: Accessible.Heading
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                visible: Room.name !== ""
                                text: [Room.format === "music" ? I18n.s.roomMusic : I18n.s.roomVideo,
                                       Room.visibility === "private" ? I18n.s.roomPrivate : I18n.s.roomPublic,
                                       Room.fandomId ? Fandoms.nameOf(Room.fandomId) : I18n.s.roomOther].join("  ·  ")
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                        Segmented {
                            id: tabs
                            visible: screen.videoRoom && Room.joined && !Room.closed
                            // Labels give way to icons when the row would not fit (the
                            // name keeps at least 140 px).
                            compact: fullWidth + topBar.implicitWidth - implicitWidth - titleColumn.implicitWidth + 140
                                     > column.width - topBar.Layout.rightMargin
                            readonly property bool live: Room.demoStatus !== ""
                            model: [{ value: "player", label: I18n.s.stagePlayer, icon: "play" },
                                    { value: "services", label: I18n.s.stageServices, icon: "app" }]
                                   .concat(Demo.available
                                       ? [{ value: "demo", label: I18n.s.stageScreen, icon: "monitor", live: live && !Demo.browserDemo },
                                          { value: "browser", label: I18n.s.browserStart, icon: "globe", live: live && Demo.browserDemo }]
                                       : [])
                                   .concat([{ value: "search", label: I18n.s.stageSearch, icon: "search" }])
                            current: screen.stageMode
                            onSelected: (value) => screen.stageMode = value
                            Accessible.name: I18n.s.stageSwitch
                        }
                        // The conversation is hidden: it comes back from here.
                        KButton {
                            visible: Room.name !== "" && !screen.narrow && !screen.sideShown
                            small: true
                            kind: "ghost"
                            iconName: "chat"
                            text: I18n.s.roomChat
                            onClicked: screen.chatCollapsed = false
                        }
                        IconButton {
                            flat: true
                            visible: Room.name !== ""
                            iconName: "bookmark"
                            active: Library.version >= 0 && Library.isSaved(Room.roomId)
                            tip: active ? I18n.s.roomUnsave : I18n.s.roomSave
                            onClicked: Library.toggleSaved(Room.roomId)
                        }
                        KButton {
                            visible: Room.name !== "" && !Room.joined && Account.signedIn && !Room.closed
                            kind: screen.musicLook ? "primary" : "accent"
                            text: Room.joining ? I18n.s.loading : I18n.s.roomJoin
                            enabled: !Room.joining
                            onClicked: Room.join()
                        }
                        KButton {
                            visible: Room.name !== "" && !Account.signedIn
                            kind: "ghost"
                            text: I18n.s.signIn
                            onClicked: screen.navigate("signin", "")
                        }
                    }

                    Glass {
                        Layout.fillWidth: true
                        visible: Room.errorKey !== "" || Room.actionErrorKey !== ""
                        implicitHeight: notice.implicitHeight + 24
                        RowLayout {
                            id: notice
                            anchors.fill: parent
                            anchors.margins: 12
                            anchors.leftMargin: 18
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: I18n.s[Room.errorKey || Room.actionErrorKey] || I18n.s.errorServer
                                color: Room.errorKey === "roomClosed" ? K.muted : Theme.c.danger
                                font.family: Theme.fontFamily
                                wrapMode: Text.WordWrap
                            }
                            KButton {
                                visible: Room.errorKey !== "" && Room.errorKey !== "roomClosed"
                                kind: "ghost"; small: true
                                text: I18n.s.retry
                                onClicked: Room.retry()
                            }
                        }
                    }

                    // What the services, screen sharing and the shared browser are for.
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !screen.stageFull && screen.videoRoom && Room.joined && !Room.closed
                                 && screen.stageMode !== "player" && screen.stageMode !== "search"
                        spacing: 10
                        Icon {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 1
                            size: 16
                            name: screen.stageMode === "browser" ? "globe" : screen.stageMode === "demo" ? "monitor" : "star"
                            color: Theme.c.accent
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: screen.stageMode === "browser" ? I18n.s.stageAboutBrowser
                                  : screen.stageMode === "demo" ? I18n.s.stageAboutScreen : I18n.s.stageAboutServices
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            lineHeight: 1.15
                            wrapMode: Text.WordWrap
                        }
                    }

                    // Subscription services: each person with their own account, one timeline.
                    Loader {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        active: screen.stageMode === "services" && screen.videoRoom && Room.joined && !Room.closed
                        visible: active
                        sourceComponent: Flickable {
                            clip: true
                            contentWidth: width
                            contentHeight: servicesPanel.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ServicesPanel {
                                id: servicesPanel
                                width: parent.width
                                onOpened: screen.stageMode = "player"
                            }
                        }
                    }

                    // Search: videos to put in the queue (every member may).
                    Loader {
                        id: searchLoader
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: screen.narrow ? Math.round(screen.height * 0.7) : -1
                        active: screen.stageMode === "search" && screen.videoRoom && Room.joined && !Room.closed
                        visible: active
                        sourceComponent: RoomSearchPanel {}
                    }

                    // A music room: the Music section's player and the track list.
                    MusicRoomHero {
                        id: musicHero
                        Layout.fillWidth: true
                        Layout.fillHeight: !screen.narrow
                        Layout.preferredHeight: screen.narrow ? 760 : -1
                        Layout.minimumHeight: 420
                        visible: Room.name !== "" && Room.format === "music" && !screen.stageFull
                        onNowPlayingRequested: (lyrics) => { roomNowPlaying.lyricsFirst = lyrics; roomNowPlaying.open() }
                    }

                    // The picture with its control bar. Not created in music rooms:
                    // a hidden stage would still report its (empty) surface and take
                    // the player back from the sound-only mode.
                    Loader {
                        id: stageLoader
                        Layout.fillWidth: true
                        Layout.fillHeight: screen.stageFull
                        active: Room.format !== "music"
                        visible: active && screen.videoRoom && screen.hasPicture && screen.stageMode === "player"
                        Layout.preferredHeight: item ? item.implicitHeight : 0
                        sourceComponent: PlayerStage {
                            visible: screen.hasPicture && screen.stageMode === "player"
                            maxVideoHeight: screen.narrow ? Math.round(screen.height * 0.6) : Math.max(220, page.height - 190)
                            full: screen.stageFull
                            viewport: screen.fixedMain ? null : page
                            chatHidden: !screen.sideShown
                            onFullToggled: screen.stageFull = !screen.stageFull
                            onChatToggled: {
                                if (screen.stageFull) screen.fullChat = !screen.fullChat
                                else if (screen.narrow) page.contentY = Math.max(0, chatSlot.y - 12)
                                else screen.chatCollapsed = !screen.chatCollapsed
                            }
                        }
                    }
                    // No picture: say why, with the link at hand, and the players a
                    // link opens (a host pastes one there).
                    Glass {
                        Layout.fillWidth: true
                        visible: screen.videoRoom && screen.stageMode === "player" && !screen.hasPicture && !screen.stageFull
                        implicitHeight: Math.max(Math.round(width * 9 / 32), why.implicitHeight + 48) + 40
                        radius: 16
                        ColumnLayout {
                            id: why
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 48, 760)
                            spacing: 12
                            Icon { Layout.alignment: Qt.AlignHCenter; name: "video"; size: 32; color: Theme.c.accent }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: !Room.source ? I18n.s.stageNoSource
                                      : Room.syncKind === "" ? I18n.s.playerOpenOutside : I18n.s.playerUnavailable
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                wrapMode: Text.WordWrap
                            }
                            KButton {
                                Layout.alignment: Qt.AlignHCenter
                                visible: Room.source !== ""
                                kind: "ghost"; small: true
                                iconName: "link"
                                text: I18n.s.stageOpenSource
                                onClicked: Links.openExternal(Room.source)
                            }
                            Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 1; color: K.stroke }
                            LinkServices {
                                Layout.fillWidth: true
                                Layout.topMargin: 6
                                compact: true
                            }
                        }
                    }

                    // The room bar (the redesign): the fandom's picture, the room's name,
                    // what plays and its provider, the tags as one quiet line; Live with the
                    // people and the shared time; the room's actions on the right.
                    RowLayout {
                        id: infoBar
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.topMargin: 4
                        visible: screen.videoRoom && screen.stageMode === "player" && !screen.stageFull
                        spacing: 14
                        Item {
                            Layout.alignment: Qt.AlignTop
                            implicitWidth: 48; implicitHeight: 48
                            Poster {
                                anchors.fill: parent
                                visible: Room.fandomId !== ""
                                radius: 24
                                art: Room.fandomId ? Fandoms.artOf(Room.fandomId) : ""
                                initials: ""
                            }
                            Rectangle {
                                anchors.fill: parent
                                visible: Room.fandomId === ""
                                radius: 24
                                color: K.selected
                                Icon { anchors.centerIn: parent; size: 22; name: Room.format === "music" ? "music" : "video"; color: K.muted }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            // What plays (the room's name and tags are in the header above).
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: Room.syncKind === "service" && Player.pageTitle ? Player.pageTitle
                                      : Room.media.title ? Room.media.title
                                      : Room.source ? Links.host(Room.source) : I18n.s.stageNoSource
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 16
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                visible: text !== ""
                                // Who made it and where; not repeated when the line above is the address.
                                text: Room.media.title || (Room.syncKind === "service" && Player.pageTitle)
                                      ? [Room.media.author || "", Room.media.provider || (Room.source ? Links.host(Room.source) : "")]
                                        .filter((t) => t).join(" · ")
                                      : ""
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }
                        }
                        // Live (or paused), the people and the shared time.
                        ColumnLayout {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 2
                            spacing: 8
                            Rectangle {
                                readonly property bool live: Room.playback === "playing"
                                visible: Room.source !== ""
                                implicitHeight: 22
                                implicitWidth: liveLine.implicitWidth + 16
                                radius: 6
                                color: live ? Qt.alpha(K.live, 0.14) : K.raised
                                Row {
                                    id: liveLine
                                    anchors.centerIn: parent
                                    spacing: 5
                                    Rectangle {
                                        visible: parent.parent.live
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 6; height: 6; radius: 3
                                        color: K.live
                                    }
                                    Text {
                                        textFormat: Text.PlainText
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: parent.parent.live ? I18n.s.roomLive : Room.playback === "paused" ? I18n.s.playbackPaused : I18n.s.playbackNone
                                        color: parent.parent.live ? K.live : K.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                    }
                                }
                            }
                            Text {
                                textFormat: Text.StyledText
                                id: timeline
                                property real base: Room.playbackPosition
                                property real ticks: 0
                                text: Emoji.rich(I18n.s.roomPeople.replace("{n}", Room.members.length)
                                                 + (Room.bots.length ? " · 🤖 " + Room.bots.length : "")
                                                 + (Room.playback === "playing" ? " · " + screen.clock(base + ticks)
                                                    : Room.playback === "paused" ? " · " + screen.clock(base) : ""), 14)
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.features: { "tnum": 1 }
                                onBaseChanged: ticks = 0
                                // One tick per second, only while playing and visible.
                                Timer {
                                    interval: 1000
                                    repeat: true
                                    running: Room.playback === "playing" && screen.visible
                                    onTriggered: timeline.ticks += 1
                                }
                            }
                        }
                        RowLayout {
                            Layout.alignment: Qt.AlignTop
                            spacing: 8
                            // A service page: one step back, and (host) "watch this together".
                            IconButton {
                                visible: Room.syncKind === "service"
                                iconName: "back"
                                tip: I18n.s.back
                                onClicked: Player.back()
                            }
                            KButton {
                                visible: Room.syncKind === "service" && Room.canControl && Player.pageUrl !== ""
                                         && Player.pageUrl !== Room.source && Links.service(Player.pageUrl) !== ""
                                kind: "accent"
                                iconName: "rooms"
                                text: I18n.s.servicesTogether
                                enabled: !Room.queueing
                                onClicked: Room.playNow(Player.pageUrl)
                            }
                            IconButton {
                                visible: Room.source !== "" && Room.syncKind !== "service"
                                flat: true
                                iconName: "link"
                                tip: I18n.s.stageOpenSource
                                onClicked: Links.openExternal(Room.source)
                            }
                            KButton {
                                visible: Room.name !== "" && !Room.joined && Account.signedIn && !Room.closed
                                kind: "primary"
                                Layout.preferredWidth: Math.max(implicitWidth, 150)
                                text: Room.joining ? I18n.s.loading : I18n.s.roomJoin
                                enabled: !Room.joining
                                onClicked: Room.join()
                            }
                            // Joined: your place in the room, as a quiet status.
                            Rectangle {
                                visible: Room.joined
                                implicitHeight: K.hControl
                                implicitWidth: joinedText.implicitWidth + 32
                                radius: K.rSmall
                                color: K.raised
                                border.width: 1
                                border.color: K.hairline
                                Text {
                                    textFormat: Text.PlainText
                                    id: joinedText
                                    anchors.centerIn: parent
                                    text: I18n.s.roomJoinedShort + " · " + (Room.role === "owner" ? I18n.s.roleOwner
                                                                           : Room.role === "moderator" ? I18n.s.roleModerator : I18n.s.roleMember)
                                    color: K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                    }

                    // About the room (its description), in a quiet panel.
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        visible: infoBar.visible && Room.description !== ""
                        implicitHeight: aboutColumn.implicitHeight + 32
                        radius: K.rCard
                        color: K.panel
                        border.width: 1
                        border.color: K.hairline
                        ColumnLayout {
                            id: aboutColumn
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 6
                            Text {
                                textFormat: Text.PlainText
                                text: I18n.s.roomAbout
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.Bold
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: Room.description
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                                maximumLineCount: 4
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // Narrow windows: the conversation under the room bar.
                    Item {
                        id: chatSlot
                        Layout.fillWidth: true
                        Layout.preferredHeight: 560
                        visible: screen.narrow && !screen.stageFull && Room.name !== ""
                        Loader {
                            anchors.fill: parent
                            active: chatSlot.visible
                            sourceComponent: chatPanel
                        }
                    }

                    // The queue: what plays next.
                    Glass {
                        Layout.fillWidth: true
                        visible: screen.videoRoom && screen.stageMode === "player" && !screen.stageFull
                        implicitHeight: queueColumn.implicitHeight + 36
                        radius: K.rPanel
                        ColumnLayout {
                            id: queueColumn
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 18
                            spacing: 12
                            SectionTitle {
                                Layout.fillWidth: true
                                iconName: "queue"
                                title: I18n.s.queueTitle + (Room.queue.length ? " · " + Room.queue.length : "")
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                visible: Room.joined && !Room.closed
                                spacing: 8
                                KTextField {
                                    id: queueField
                                    Layout.fillWidth: true
                                    iconName: "link"
                                    placeholderText: I18n.s.queuePlaceholder
                                    maximumLength: 2048
                                    // The link is checked as it is typed (shared provider registry).
                                    onTextChanged: Room.checkLink(text)
                                    onAccepted: if (linkPreview.allowsAdd && Room.addToQueue(text)) queueField.clear()
                                }
                                KButton {
                                    text: Room.queueing ? I18n.s.loading : I18n.s.queueAdd
                                    enabled: Room.canAddQueue && !Room.queueing && queueField.text.trim().length > 0 && linkPreview.allowsAdd
                                    onClicked: if (Room.addToQueue(queueField.text)) queueField.clear()
                                }
                            }
                            // "Add to room" preview: loading, the provider's player facts, or a next step.
                            LinkCheckView {
                                id: linkPreview
                                check: Room.linkCheck
                                // A failed check does not block: the server validates the link again.
                                readonly property bool allowsAdd: phase !== "done" || check.canAdd === true
                                Layout.fillWidth: true
                                visible: phase !== "" && Room.joined && !Room.closed
                                offerElsewhere: Demo.available
                                onRetry: Room.checkLink(queueField.text)
                                onUseScreen: (url) => screen.showElsewhere("demo", url)
                                onUseBrowser: (url) => screen.showElsewhere("browser", url)
                            }
                            Text {
                                textFormat: Text.PlainText
                                visible: Room.queue.length === 0
                                text: I18n.s.queueEmpty
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                            Repeater {
                                model: Room.queue
                                delegate: Rectangle {
                                    required property var modelData
                                    required property int index
                                    id: queueRow
                                    // The details under the row: what the server knows about the link.
                                    readonly property bool open: (Room.queueInfo.itemId || "") === modelData.id
                                    Layout.fillWidth: true
                                    implicitHeight: 52 + (open ? queueDetails.implicitHeight + 14 : 0)
                                    radius: 12
                                    color: open ? K.glass : rowHover.hovered ? K.glassHover : "transparent"
                                    HoverHandler { id: rowHover }
                                    LinkCheckView {
                                        id: queueDetails
                                        visible: queueRow.open
                                        x: 44
                                        y: 52
                                        width: parent.width - 56
                                        check: queueRow.open ? Room.queueInfo : ({})
                                        offerElsewhere: Demo.available
                                        onRetry: Room.inspectQueued(queueRow.modelData.id, queueRow.modelData.url)
                                        onUseScreen: (url) => screen.showElsewhere("demo", url)
                                        onUseBrowser: (url) => screen.showElsewhere("browser", url)
                                    }
                                    RowLayout {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        height: 52
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 8
                                        spacing: 12
                                        Text {
                                            textFormat: Text.PlainText
                                            text: index + 1
                                            color: K.muted
                                            font.family: Theme.displayFamily
                                            font.pixelSize: 16
                                            Layout.preferredWidth: 22
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 0
                                            Text {
                                                textFormat: Text.PlainText
                                                Layout.fillWidth: true
                                                text: modelData.host || modelData.url
                                                color: K.text
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 13
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                textFormat: Text.PlainText
                                                Layout.fillWidth: true
                                                text: modelData.url + (modelData.addedBy ? "  ·  " + modelData.addedBy : "")
                                                color: K.muted
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 11
                                                elide: Text.ElideMiddle
                                            }
                                        }
                                        IconButton {
                                            opacity: rowHover.hovered || queueRow.open ? 1 : 0.6
                                            flat: !queueRow.open
                                            active: queueRow.open
                                            diameter: 32
                                            iconName: "info"
                                            tip: queueRow.open ? I18n.s.queueInfoHide : I18n.s.queueInfo
                                            onClicked: Room.inspectQueued(queueRow.open ? "" : queueRow.modelData.id, queueRow.modelData.url)
                                        }
                                        IconButton {
                                            visible: Room.canControl
                                            opacity: rowHover.hovered ? 1 : 0.6
                                            diameter: 32
                                            iconName: "play"
                                            tip: I18n.s.queuePlayNow
                                            enabled: !Room.queueing
                                            onClicked: Room.playFromQueue(modelData.id)
                                        }
                                        IconButton {
                                            visible: modelData.mine || Room.canControl
                                            opacity: rowHover.hovered ? 1 : 0.6
                                            flat: true
                                            diameter: 32
                                            iconName: "trash"
                                            tip: I18n.s.queueRemove
                                            enabled: !Room.queueing
                                            onClicked: Room.removeFromQueue(modelData.id)
                                        }
                                    }
                                }
                            }
                        }
                    }

                    DemoPanel {
                        id: demoPanel
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: screen.narrow ? Math.round(screen.height * 0.7) : -1
                        mode: screen.stageMode === "browser" ? "browser" : "demo"
                        full: screen.stageFull
                        headerInset: showChat.visible ? showChat.width + 12 : 0
                        visible: (screen.stageMode === "demo" || screen.stageMode === "browser")
                                 && screen.videoRoom && Room.joined && !Room.closed && Demo.available
                        onSwitchTo: (mode) => screen.stageMode = mode
                        onFullToggled: screen.stageFull = !screen.stageFull
                    }

                    Item { Layout.fillHeight: true; visible: Room.name === "" && screen.fixedMain }
                }
            }

            // The conversation is hidden: a tab brings it back.
            KButton {
                id: showChat
                visible: Room.name !== "" && screen.stageFull && !screen.sideShown
                z: 5
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: screen.stageFull ? 10 : 2
                anchors.rightMargin: 10
                small: true
                corner: 10
                kind: "ghost"
                iconName: "chat"
                text: I18n.s.roomChat
                onClicked: screen.stageFull ? screen.fullChat = true : screen.chatCollapsed = false
            }
        }

        // Wide windows: the conversation, full height on the right.
        Item {
            id: sideColumn
            Layout.fillHeight: true
            Layout.preferredWidth: screen.sideWidth
            Layout.maximumWidth: screen.sideWidth
            // Below the window's own buttons.
            Layout.topMargin: screen.stageFull ? 0 : 12
            visible: screen.sideShown && !screen.narrow && Room.name !== ""
            Loader {
                anchors.fill: parent
                active: sideColumn.visible
                sourceComponent: chatPanel
            }
            // The column's width: drag its edge (double-click: automatic again).
            // Kept for the next room; full screen keeps its own fifth.
            Item {
                visible: !screen.stageFull
                x: -14
                width: 10
                height: parent.height
                z: 3
                Accessible.role: Accessible.Separator
                Accessible.name: I18n.s.chatResize
                Rectangle {
                    anchors.centerIn: parent
                    width: 4
                    height: 44
                    radius: 2
                    color: resizeArea.pressed ? Theme.c.accent : K.faint
                    opacity: resizeArea.pressed ? 0.9 : resizeArea.containsMouse ? 0.7 : 0
                    Behavior on opacity { NumberAnimation { duration: K.fast } }
                }
                MouseArea {
                    id: resizeArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.SizeHorCursor
                    property real startX: 0
                    property int startWidth: 0
                    onPressed: (mouse) => { startX = mapToGlobal(mouse.x, 0).x; startWidth = screen.sideWidth }
                    onPositionChanged: (mouse) => {
                        if (pressed)
                            screen.chatWidthWanted = startWidth - Math.round(mapToGlobal(mouse.x, 0).x - startX)
                    }
                    onReleased: Prefs.chatWidth = screen.sideWidth
                    onDoubleClicked: { screen.chatWidthWanted = 0; Prefs.chatWidth = 0 }
                }
                ToolTip.visible: resizeArea.containsMouse && !resizeArea.pressed
                ToolTip.delay: 600
                ToolTip.text: I18n.s.chatResize
            }
        }
    }

    // The conversation: a header (hide, title, members), voice in one line,
    // then the messages as compact lines and the composer.
    Component {
        id: chatPanel
        Rectangle {
            radius: K.rPanel
            // Over a music room's cover: glass, so the cover's colour runs on through it.
            color: screen.musicLook ? Qt.alpha(Theme.c.surfaceElevated, Theme.dark ? 0.34 : 0.5) : Theme.c.surfaceElevated
            border.width: 1
            border.color: screen.musicLook ? Qt.alpha(K.text, 0.08) : K.stroke
            Behavior on color { ColorAnimation { duration: K.slow } }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 0
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 10
                    Layout.topMargin: 8
                    Layout.bottomMargin: 6
                    spacing: 2
                    IconButton {
                        visible: !screen.narrow
                        flat: true; diameter: 34; iconScale: 0.55
                        iconName: "theater"
                        tip: I18n.s.chatHide
                        onClicked: screen.stageFull ? screen.fullChat = false : screen.chatCollapsed = true
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        text: screen.sideTab === "members" ? I18n.s.roomMembers.toUpperCase() : I18n.s.roomChatTitle
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        font.letterSpacing: 0.6
                        elide: Text.ElideRight
                    }
                    // Text size, − and +.
                    IconButton {
                        flat: true; diameter: 28; iconScale: 0.5
                        iconName: "minimize"
                        tip: I18n.s.chatSmaller
                        enabled: screen.chatScale > 0.8
                        onClicked: screen.chatScale = Math.max(0.8, Math.round((screen.chatScale - 0.1) * 10) / 10)
                    }
                    IconButton {
                        flat: true; diameter: 28; iconScale: 0.5
                        iconName: "plus"
                        tip: I18n.s.chatLarger
                        enabled: screen.chatScale < 1.6
                        onClicked: screen.chatScale = Math.min(1.6, Math.round((screen.chatScale + 0.1) * 10) / 10)
                    }
                    // People: faces and a count (bots apart); opens the list with roles and
                    // the hide-bots switch, or goes back to the chat.
                    AbstractButton {
                        id: membersButton
                        Layout.leftMargin: 6
                        implicitHeight: 32
                        implicitWidth: membersRow.implicitWidth + 20
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: screen.sideTab === "members" ? I18n.s.roomChat : I18n.s.membersOpen
                        ToolTip.visible: hovered
                        ToolTip.delay: 450
                        ToolTip.text: Accessible.name
                        onClicked: screen.sideTab = screen.sideTab === "members" ? "chat" : "members"
                        background: Rectangle {
                            radius: 16
                            color: screen.sideTab === "members" ? Qt.alpha(Theme.c.accent, 0.2)
                                   : membersButton.hovered ? K.hover : K.raised
                            border.width: membersButton.visualFocus ? 2 : 1
                            border.color: membersButton.visualFocus ? Theme.c.focusRing
                                          : screen.sideTab === "members" ? Qt.alpha(Theme.c.accent, 0.5) : K.hairline
                        }
                        contentItem: Item {
                            Row {
                                id: membersRow
                                anchors.centerIn: parent
                                spacing: 6
                                Icon {
                                    visible: screen.sideTab === "members"
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: "chat"; size: 15; color: K.text
                                }
                                // Up to three faces, overlapping.
                                Row {
                                    visible: screen.sideTab !== "members" && Room.members.length > 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: -7
                                    Repeater {
                                        model: Room.members.slice(0, 3)
                                        delegate: Rectangle {
                                            required property var modelData
                                            width: 24; height: 24; radius: 12
                                            color: K.raised
                                            Avatar {
                                                anchors.centerIn: parent
                                                size: 20
                                                userId: parent.modelData.id
                                                hasAvatar: !!parent.modelData.hasAvatar
                                                version: parent.modelData.avatarVersion || ""
                                                initials: parent.modelData.initials || ""
                                            }
                                        }
                                    }
                                }
                                Icon {
                                    visible: screen.sideTab !== "members" && Room.members.length === 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: "rooms"; size: 15; color: K.text
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: screen.sideTab === "members" ? I18n.s.roomChat : Room.members.length
                                    color: K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Bold
                                }
                                Icon { visible: screen.sideTab !== "members" && Room.bots.length > 0; anchors.verticalCenter: parent.verticalCenter; name: "robot"; size: 14; color: K.muted }
                                Text {
                                    textFormat: Text.PlainText
                                    visible: screen.sideTab !== "members" && Room.bots.length > 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: Room.bots.length
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                    }
                }
                VoiceStrip {
                    Layout.fillWidth: true
                    Layout.leftMargin: 10
                    Layout.rightMargin: 10
                    Layout.bottomMargin: 4
                    // In a music room the colour comes from the cover alone (as Play all).
                    joinKind: screen.musicLook ? "primary" : "accent"
                    onSignInRequested: screen.navigate("signin", "")
                }

                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.margins: 10
                    Layout.topMargin: 6
                    currentIndex: screen.sideTab === "chat" ? 0 : 1
                            ColumnLayout {
                                spacing: 10
                                // Bot messages hidden (this person's choice): said once, undone in a click.
                                Rectangle {
                                    Layout.fillWidth: true
                                    visible: Prefs.hideBotMessages && Room.bots.length > 0
                                    implicitHeight: botsHiddenRow.implicitHeight + 12
                                    radius: 10
                                    color: K.glass
                                    RowLayout {
                                        id: botsHiddenRow
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 6
                                        spacing: 8
                                        Icon { name: "robot"; size: 14; color: K.muted }
                                        Text {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            text: I18n.s.membersBotsHidden
                                            color: K.muted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                        KButton {
                                            small: true
                                            kind: "ghost"
                                            text: I18n.s.membersShowBots
                                            onClicked: Prefs.hideBotMessages = false
                                        }
                                    }
                                }
                                ListView {
                                    id: chat
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    model: Room.chat
                                    spacing: 0
                                    reuseItems: true
                                    boundsBehavior: Flickable.StopAtBounds
                                    property bool pinned: true
                                    onMovementEnded: pinned = atYEnd
                                    onCountChanged: if (pinned) Qt.callLater(positionViewAtEnd)
                                    ScrollBar.vertical: ScrollBar {}
                                    add: Transition {
                                        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base }
                                    }
                                    delegate: Item {
                                        id: message
                                        required property string author
                                        required property string body
                                        required property string kind
                                        required property string messageId
                                        required property string stickerId
                                        required property int imageWidth
                                        required property int imageHeight
                                        required property var time
                                        required property bool grouped
                                        required property bool own
                                        required property bool bot
                                        required property string senderId
                                        required property string replyTo
                                        required property string replyAuthor
                                        required property string replyKind
                                        required property string replyText
                                        required property bool hasAvatar
                                        required property string avatarVersion
                                        property bool revealed: false
                                        // Bot messages hidden by this person (only for them).
                                        readonly property bool hidden: Prefs.hideBotMessages && message.bot
                                        readonly property int gutter: Math.round(36 * screen.chatScale)
                                        readonly property bool canReply: Room.repliesAvailable && Room.joined && !Room.closed && message.messageId !== ""
                                        width: chat.width - 8
                                        visible: !hidden
                                        // A new author starts a little apart; their next lines follow closely.
                                        height: hidden ? 0 : bubble.implicitHeight + (message.grouped ? 4 : 14)
                                        readonly property string who: '<font color="' + (message.own ? Theme.c.accent : screen.nameColor(message.author))
                                                                      + '"><b>' + screen.escaped(message.author, Math.round(15 * screen.chatScale)) + '</b></font>'
                                                                      + (message.bot ? ' <font color="' + K.muted + '">' + Emoji.styled("🤖", Math.round(15 * screen.chatScale)) + ' · ' + I18n.s.chatBotMark + '</font>'
                                                                         : message.own ? ' <font color="' + K.muted + '">· ' + I18n.s.chatYouMark + '</font>' : "")
                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.leftMargin: -4
                                            radius: 6
                                            color: lineHover.hovered ? K.glass : "transparent"
                                            HoverHandler { id: lineHover }
                                        }
                                        // The author's picture, once per run of messages.
                                        Avatar {
                                            visible: !message.grouped
                                            anchors.top: bubble.top
                                            anchors.topMargin: 1
                                            size: Math.round(28 * screen.chatScale)
                                            userId: message.senderId
                                            hasAvatar: message.hasAvatar
                                            version: message.avatarVersion
                                            initials: screen.initialsOf(message.author)
                                        }
                                        // Reply and copy, on hover (as on the website).
                                        Row {
                                            z: 2
                                            anchors.right: parent.right
                                            anchors.top: bubble.top
                                            anchors.topMargin: -4
                                            spacing: 2
                                            visible: (lineHover.hovered || replyButton.hovered || copyButton.hovered) && (message.canReply || message.kind === "text")
                                            IconButton {
                                                id: replyButton
                                                visible: message.canReply
                                                diameter: 26; iconScale: 0.55
                                                iconName: "reply"
                                                tip: I18n.s.chatReply
                                                onClicked: {
                                                    screen.replyTo = { id: message.messageId, author: message.author,
                                                                       text: message.kind === "text" ? message.body.slice(0, 140)
                                                                             : message.kind === "image" ? I18n.s.imageMessage : I18n.s.stickerSent }
                                                    screen.sideTab = "chat"
                                                    Qt.callLater(() => { const c = screen.composerField; if (c) c.forceActiveFocus() })
                                                }
                                            }
                                            IconButton {
                                                id: copyButton
                                                visible: message.kind === "text"
                                                diameter: 26; iconScale: 0.55
                                                iconName: "copy"
                                                tip: I18n.s.chatCopy
                                                onClicked: screen.copyText(message.body)
                                            }
                                        }
                                        Column {
                                            id: bubble
                                            x: message.gutter
                                            width: parent.width - message.gutter
                                            anchors.bottom: parent.bottom
                                            anchors.bottomMargin: 2
                                            spacing: 3
                                            // The header: time and name (once per run of messages).
                                            Text {
                                                visible: !message.grouped
                                                width: parent.width
                                                textFormat: Text.StyledText
                                                text: '<font color="' + K.faint + '">' + Qt.formatTime(message.time, "HH:mm") + '</font>&nbsp;&nbsp;' + message.who
                                                color: K.text
                                                font.family: Theme.fontFamily
                                                font.pixelSize: Math.round(12.5 * screen.chatScale)
                                                elide: Text.ElideRight
                                            }
                                            // The message this one answers: who and what, or that it is gone.
                                            Rectangle {
                                                visible: message.replyTo !== ""
                                                width: Math.min(parent.width, quoteText.implicitWidth + 18)
                                                height: visible ? quoteText.implicitHeight + 8 : 0
                                                radius: 6
                                                color: K.glass
                                                Rectangle { width: 3; height: parent.height; radius: 1.5; color: Theme.c.accent; opacity: 0.7 }
                                                Text {
                                                    id: quoteText
                                                    x: 10
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    width: Math.min(implicitWidth, parent.parent.width - 18)
                                                    textFormat: Text.PlainText
                                                    text: message.replyAuthor === "" ? I18n.s.chatReplyGone
                                                          : message.replyAuthor + ": " + (message.replyKind === "text" ? message.replyText
                                                                                       : message.replyKind === "image" ? I18n.s.imageMessage : I18n.s.stickerSent)
                                                    color: K.muted
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: Math.round(12 * screen.chatScale)
                                                    elide: Text.ElideRight
                                                    maximumLineCount: 1
                                                }
                                            }
                                            // The text, escaped (no markup from other users is interpreted).
                                            Text {
                                                visible: message.kind === "text"
                                                width: parent.width
                                                textFormat: Text.StyledText
                                                text: screen.spoilered(message.body, message.revealed, Math.round(17 * screen.chatScale))
                                                color: K.text
                                                linkColor: K.muted
                                                onLinkActivated: (link) => { if (link === "spoiler") message.revealed = true }
                                                HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                                                font.family: Theme.fontFamily
                                                font.pixelSize: Math.round(13.5 * screen.chatScale)
                                                lineHeight: 1.12
                                                wrapMode: Text.Wrap
                                            }
                                            // A sticker: the website's artwork.
                                            Image {
                                                visible: message.kind === "sticker"
                                                width: visible ? Math.round(96 * screen.chatScale) : 0
                                                height: width
                                                source: visible && Room.stickers().indexOf(message.stickerId) >= 0
                                                        ? "qrc:/katsodi/stickers/" + message.stickerId + ".png" : ""
                                                sourceSize: Qt.size(192, 192)
                                                smooth: true
                                                mipmap: true
                                                Accessible.name: I18n.s.stickerSent
                                            }
                                            // A picture: fitted in 280 x 240, opens full size on click.
                                            Rectangle {
                                                id: picture
                                                visible: message.kind === "image"
                                                readonly property real ratio: message.imageWidth > 0 && message.imageHeight > 0
                                                                              ? message.imageWidth / message.imageHeight : 4 / 3
                                                readonly property real maxW: Math.min(parent.width, 280 * screen.chatScale)
                                                readonly property real maxH: 240 * screen.chatScale
                                                width: visible ? Math.min(maxW, maxH * ratio) : 0
                                                height: visible ? width / ratio : 0
                                                radius: 12
                                                color: K.glass
                                                clip: true
                                                Image {
                                                    id: shot
                                                    anchors.fill: parent
                                                    asynchronous: true
                                                    cache: false
                                                    fillMode: Image.PreserveAspectCrop
                                                    source: picture.visible ? "image://chat/" + message.messageId : ""
                                                    sourceSize: Qt.size(Math.ceil(picture.width * Screen.devicePixelRatio),
                                                                        Math.ceil(picture.height * Screen.devicePixelRatio))
                                                }
                                                Text {
                                                    textFormat: Text.PlainText
                                                    anchors.centerIn: parent
                                                    visible: shot.status !== Image.Ready
                                                    text: shot.status === Image.Error ? I18n.s.chatImageGone : I18n.s.loading
                                                    color: K.muted
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 12
                                                }
                                                MouseArea {
                                                    anchors.fill: parent
                                                    enabled: shot.status === Image.Ready
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: viewer.show(message.messageId, picture.ratio)
                                                }
                                                Accessible.name: I18n.s.imageMessage
                                            }
                                        }
                                    }
                                    Text {
                                        textFormat: Text.PlainText
                                        anchors.centerIn: parent
                                        width: parent.width - 32
                                        visible: chat.count === 0 && !Room.loading && Room.joined
                                        text: I18n.s.roomNoMessages
                                        color: K.muted
                                        font.family: Theme.fontFamily
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                    }
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    visible: !Room.joined
                                    text: Account.signedIn ? I18n.s.roomJoin + " — " + I18n.s.roomChat : I18n.s.roomSignInToJoin
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                }
                                // The composer (the redesign): a box with the text on top and,
                                // under it, a picture, a sticker and Send; the keys under the box.
                                Rectangle {
                                    id: composerRow
                                    Layout.fillWidth: true
                                    visible: Room.joined && !Room.closed
                                    implicitHeight: composerColumn.implicitHeight + 12
                                    radius: 14
                                    color: K.raised
                                    border.width: composer.activeFocus ? 2 : 1
                                    border.color: composer.activeFocus ? Theme.c.focusRing : K.hairline
                                    ColumnLayout {
                                        id: composerColumn
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 6
                                        spacing: 0
                                        // Answering a message: whose and what, with a way out.
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Layout.leftMargin: 6
                                            Layout.topMargin: 2
                                            visible: screen.replyTo !== null
                                            spacing: 8
                                            Rectangle { implicitWidth: 3; Layout.fillHeight: true; radius: 1.5; color: Theme.c.accent }
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 0
                                                Text {
                                                    textFormat: Text.PlainText
                                                    Layout.fillWidth: true
                                                    text: screen.replyTo ? I18n.s.chatReplyingTo.replace("{name}", screen.replyTo.author) : ""
                                                    color: Theme.c.accent
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 12
                                                    font.weight: Font.DemiBold
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    textFormat: Text.PlainText
                                                    Layout.fillWidth: true
                                                    text: screen.replyTo ? screen.replyTo.text : ""
                                                    color: K.muted
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 12
                                                    elide: Text.ElideRight
                                                }
                                            }
                                            IconButton {
                                                flat: true
                                                diameter: 26; iconScale: 0.55
                                                iconName: "close"
                                                tip: I18n.s.chatReplyCancel
                                                onClicked: screen.replyTo = null
                                            }
                                        }
                                        ScrollView {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: Math.min(120, Math.max(38, composer.implicitHeight))
                                            TextArea {
                                                id: composer
                                                Component.onCompleted: screen.composerField = composer
                                                Component.onDestruction: if (screen.composerField === composer) screen.composerField = null
                                                Keys.onEscapePressed: (event) => { event.accepted = screen.replyTo !== null; screen.replyTo = null }
                                                placeholderText: I18n.s.roomComposer
                                                placeholderTextColor: K.faint
                                                color: K.text
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 14
                                                wrapMode: TextArea.Wrap
                                                leftPadding: 6
                                                rightPadding: 6
                                                topPadding: 8
                                                bottomPadding: 4
                                                Accessible.name: I18n.s.roomComposer
                                                background: null
                                                // Ctrl+V with a picture on the clipboard sends it; text pastes as usual.
                                                Keys.onPressed: (event) => {
                                                    if (event.matches(StandardKey.Paste) && !Room.sending)
                                                        event.accepted = Room.sendClipboardImage()
                                                }
                                                // Enter sends; Shift+Enter adds a line; IME composition untouched.
                                                Keys.onReturnPressed: (event) => {
                                                    if (event.modifiers & Qt.ShiftModifier || composer.inputMethodComposing) {
                                                        event.accepted = false
                                                        return
                                                    }
                                                    Room.send(composer.text, screen.replyTo ? screen.replyTo.id : "")
                                                }
                                            }
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            IconButton {
                                                diameter: 32
                                                flat: true
                                                iconScale: 0.56
                                                iconName: "plus"
                                                tip: I18n.s.chatAttachImage
                                                enabled: !Room.sending
                                                onClicked: imagePicker.open()
                                                FileDialog {
                                                    id: imagePicker
                                                    title: I18n.s.chatAttachImage
                                                    nameFilters: [I18n.s.chatImageFiles + " (*.png *.jpg *.jpeg *.webp *.gif *.bmp)"]
                                                    onAccepted: Room.sendImageFile(selectedFile)
                                                }
                                            }
                                            IconButton {
                                                diameter: 32
                                                flat: true
                                                iconScale: 0.56
                                                iconName: "sticker"
                                                tip: I18n.s.chatSticker
                                                enabled: !Room.sending
                                                onClicked: stickerPicker.open()
                                                Popup {
                                                    id: stickerPicker
                                                    // While open, the room's player (a separate window over the app) steps aside.
                                                    onVisibleChanged: { const w = parent && parent.Window ? parent.Window.window : null; if (w && w.cover) w.cover(visible) }
                                                    parent: composerRow
                                                    y: -height - 8
                                                    padding: 10
                                                    background: Glass { solid: true; radius: 18 }
                                                    contentItem: Grid {
                                                        columns: 4
                                                        spacing: 6
                                                        Repeater {
                                                            model: Room.stickers()
                                                            delegate: AbstractButton {
                                                                required property string modelData
                                                                width: 72; height: 72
                                                                hoverEnabled: true
                                                                Accessible.name: modelData
                                                                background: Rectangle { radius: 14; color: parent.hovered ? K.hover : "transparent" }
                                                                contentItem: Image {
                                                                    source: "qrc:/katsodi/stickers/" + parent.modelData + ".png"
                                                                    sourceSize: Qt.size(144, 144)
                                                                    smooth: true
                                                                    mipmap: true
                                                                }
                                                                onClicked: { stickerPicker.close(); Room.sendSticker(modelData) }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                            Item { Layout.fillWidth: true }
                                            IconButton {
                                                diameter: 32
                                                flat: !active
                                                iconScale: 0.56
                                                iconName: "chevron"
                                                active: composer.text.trim().length > 0
                                                tip: Room.sending ? I18n.s.roomSending : I18n.s.roomSend
                                                enabled: !Room.sending && composer.text.trim().length > 0 && composer.text.trim().length <= 2000
                                                onClicked: Room.send(composer.text, screen.replyTo ? screen.replyTo.id : "")
                                            }
                                        }
                                    }
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    Layout.topMargin: -4
                                    visible: composerRow.visible
                                    text: copiedNote.running ? I18n.s.chatCopied : I18n.s.chatKeysHint
                                    color: copiedNote.running ? Theme.c.success : K.faint
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                                Connections {
                                    target: Room
                                    // Sent: the line shows at once (pending until the server confirms).
                                    function onSent() { composer.clear(); screen.replyTo = null; chat.pinned = true }
                                    // Refused by the server: the text comes back, unless something new was typed.
                                    function onSendFailed(text) { if (composer.text.trim() === "") composer.text = text }
                                    function onMediaSent() { chat.pinned = true }
                                }
                                Popup {
                                    id: viewer
                                    // While open, the room's player (a separate window over the app) steps aside.
                                    onVisibleChanged: { const w = parent && parent.Window ? parent.Window.window : null; if (w && w.cover) w.cover(visible) }
                                    property string imageId
                                    property real ratio: 1
                                    function show(id, r) { imageId = id; ratio = r; open() }
                                    parent: Overlay.overlay
                                    modal: true
                                    focus: true
                                    padding: 0
                                    readonly property real fitW: Math.min(parent.width - 96, (parent.height - 96) * ratio)
                                    width: fitW
                                    height: fitW / ratio
                                    x: Math.round((parent.width - width) / 2)
                                    y: Math.round((parent.height - height) / 2)
                                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                                    Overlay.modal: Rectangle { color: Qt.alpha("#000000", 0.82) }
                                    background: Item {}
                                    contentItem: Image {
                                        asynchronous: true
                                        fillMode: Image.PreserveAspectFit
                                        source: viewer.visible && viewer.imageId ? "image://chat/" + viewer.imageId : ""
                                        MouseArea { anchors.fill: parent; onClicked: viewer.close() }
                                    }
                                }
                            }

                            ListView {
                                clip: true
                                // People, then the room's bots (marked as bots).
                                model: Room.members.concat(Room.bots.map((b) => Object.assign({ role: "bot" }, b)))
                                spacing: 8
                                // Bot messages can be hidden from this chat (only for this person).
                                header: ColumnLayout {
                                    width: ListView.view.width
                                    spacing: 0
                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 10
                                        implicitHeight: hideBotsRow.implicitHeight + 16
                                        radius: 12
                                        color: K.glass
                                        RowLayout {
                                            id: hideBotsRow
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 8
                                            spacing: 10
                                            Icon { name: "robot"; size: 18; color: K.muted }
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 0
                                                Text {
                                                    textFormat: Text.PlainText
                                                    Layout.fillWidth: true
                                                    text: I18n.s.membersHideBots
                                                    color: K.text
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    textFormat: Text.PlainText
                                                    Layout.fillWidth: true
                                                    text: I18n.s.chatHideBotsHint
                                                    color: K.muted
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 11
                                                    wrapMode: Text.WordWrap
                                                }
                                            }
                                            KSwitch {
                                                checked: Prefs.hideBotMessages
                                                Accessible.name: I18n.s.membersHideBots
                                                onToggled: Prefs.hideBotMessages = checked
                                            }
                                        }
                                    }
                                }
                                delegate: RowLayout {
                                    required property var modelData
                                    width: ListView.view.width
                                    spacing: 12
                                    // A member opens their profile.
                                    TapHandler {
                                        enabled: (modelData.username || "") !== ""
                                        onTapped: screen.navigate("profile", modelData.username)
                                    }
                                    HoverHandler { cursorShape: (modelData.username || "") !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
                                    Avatar {
                                        size: 36
                                        userId: modelData.id || ""
                                        hasAvatar: !!modelData.hasAvatar
                                        version: modelData.avatarVersion || ""
                                        initials: modelData.initials || ""
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Text {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            text: modelData.name
                                            color: K.text
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 14
                                            font.weight: modelData.self ? Font.DemiBold : Font.Normal
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            visible: text !== ""
                                            text: [modelData.username ? "@" + modelData.username : "", modelData.self ? I18n.s.membersYou : ""]
                                                  .filter((t) => t).join(" · ")
                                            color: K.muted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }
                                    Rectangle {
                                        implicitHeight: 24
                                        implicitWidth: roleText.implicitWidth + 18
                                        radius: 12
                                        color: modelData.role === "member" ? K.glass : Qt.alpha(Theme.c.accent, 0.16)
                                        Text {
                                            textFormat: Text.StyledText
                                            id: roleText
                                            anchors.centerIn: parent
                                            text: Emoji.rich(modelData.role === "owner" ? I18n.s.roleOwner
                                                             : modelData.role === "moderator" ? I18n.s.roleModerator
                                                             : modelData.role === "bot" ? "🤖 " + (modelData.fandom ? I18n.s.roleRoomBot : I18n.s.roleGuestBot)
                                                             : I18n.s.roleMember, 13)
                                            color: modelData.role === "member" ? K.muted : Theme.c.accent
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                    // Moderation, as the website allows it; the server decides.
                                    IconButton {
                                        visible: !!modelData.canPromote
                                        diameter: 30
                                        iconName: "star"
                                        active: modelData.role === "moderator"
                                        enabled: !Room.moderating
                                        tip: modelData.role === "moderator" ? I18n.s.modDemote : I18n.s.modPromote
                                        onClicked: {
                                            const demote = modelData.role === "moderator", id = modelData.id
                                            confirmDialog.ask(I18n.s.modConfirmTitle,
                                                              (demote ? I18n.s.modConfirmDemote : I18n.s.modConfirmPromote).replace("{name}", modelData.name),
                                                              false, () => Room.moderate(id, demote ? "demote" : "promote"))
                                        }
                                    }
                                    IconButton {
                                        visible: !!modelData.canKick
                                        diameter: 30
                                        iconName: "close"
                                        enabled: !Room.moderating
                                        tip: I18n.s.modKick
                                        onClicked: {
                                            const id = modelData.id
                                            confirmDialog.ask(I18n.s.modConfirmTitle, I18n.s.modConfirmKick.replace("{name}", modelData.name),
                                                              true, () => Room.moderate(id, "kick"))
                                        }
                                    }
                                }
                                footer: ColumnLayout {
                                    width: ListView.view.width
                                    spacing: 18
                                    Item { implicitHeight: 4 }
                                    InvitePanel {
                                        Layout.fillWidth: true
                                        visible: Room.role === "owner" && !Room.closed
                                    }
                                    KButton {
                                        visible: Room.joined && Room.viewerId !== "" && !Room.closed
                                        kind: "ghost"
                                        small: true
                                        iconName: "leave"
                                        enabled: !Room.moderating
                                        text: Room.role === "owner" ? I18n.s.modClose : I18n.s.modLeave
                                        onClicked: {
                                            const close = Room.role === "owner"
                                            confirmDialog.ask(I18n.s.modConfirmTitle,
                                                              close ? I18n.s.modConfirmClose : I18n.s.modConfirmLeave, true,
                                                              () => Room.moderate(Room.viewerId, close ? "close" : "leave"))
                                        }
                                    }
                                    Item { implicitHeight: 12 }
                                }
                            }
                }
            }
        }
    }
}

