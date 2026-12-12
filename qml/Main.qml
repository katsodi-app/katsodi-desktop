import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

ApplicationWindow {
    id: window
    title: route.name === "room" && Room.name ? Room.name + " · Katsodi" : "Katsodi"
    minimumWidth: 360
    minimumHeight: 480
    visible: false // main.cpp restores geometry, then shows
    // Our own title bar and resize edges (TitleBar, ResizeFrame).
    flags: Qt.Window | Qt.FramelessWindowHint
    color: Theme.c.background
    font.family: Theme.fontFamily

    // Typed in-app destinations; no web router or URL is involved.
    property var route: ({ name: "home", id: "" })
    property var history: []
    /** Where "forward" goes (cleared by a new navigation). */
    property var future: []
    /** Bumped on every history change (the arrays are not observable). */
    property int historyVersion: 0
    // A room's stage in full screen: no rail, title bar or bottom bars.
    property bool immersive: false
    property int visibilityBefore: Window.Windowed
    function setImmersive(on) {
        if (on === immersive)
            return
        if (on) {
            visibilityBefore = window.visibility === Window.FullScreen ? Window.Windowed : window.visibility
            immersive = true
            window.showFullScreen()
        } else {
            immersive = false
            if (visibilityBefore === Window.Maximized) window.showMaximized()
            else window.showNormal()
        }
    }
    readonly property bool compact: width < 720

    function navigate(name, id) {
        // Settings open as a window over the current screen (no route).
        if (name === "settings") {
            settingsDialog.openAt(id || "")
            return
        }
        const next = { name: name, id: id || "" }
        if (route.name === next.name && route.id === next.id)
            return
        history.push(route)
        if (history.length > 50)
            history.shift()
        future = []
        historyVersion++
        route = next
    }
    // Development capture mode (main.cpp): a route, or an overlay to show.
    function captureStep(name, id) {
        search.close()
        settingsDialog.close()
        create.close()
        servicesPreview.close()
        if (name === "search") {
            Search.query = id
            search.open()
        } else if (name === "stage" || name === "dialog" || name === "panel") {
            // Development capture only: the room stage pane, or a demo dialog.
            if (screen.item && screen.item.captureDemo)
                screen.item.captureDemo(name, id)
        } else if (name === "shelf") {
            Music.shelf = id
        } else if (name === "tune") {
            // Development capture only: a silent SoundCloud track from Popular.
            Tune.volume = 0
            Music.shelf = "popular"
            if (id === "full") nowPlaying.open()
            else Tune.playList(Music.tracks, 0, false)
        } else if (name === "profile" && id === "me") {
            // Development capture only: your own profile.
            navigate("profile", Account.username)
        } else if (name === "sample") {
            // Development capture only: a made-up room (RoomController.captureSample).
            navigate("room", "")
            Qt.callLater(() => {
                Room.captureSample(id || "video")
                // "demo-phone" / "demo-monitor": a received screen on the demo stage.
                if ((id || "").startsWith("demo-")) {
                    Demo.captureSample(id.slice(5))
                    Qt.callLater(() => { if (screen.item && screen.item.captureDemo) screen.item.captureDemo("stage", "demo") })
                }
            })
        } else if (name === "tips") {
            // Development capture only: the themed menu and tooltip.
            styleMenu.popup(rail.width + 380, 300)
            styleTip.open()
        } else if (name === "feed") {
            // Development capture only: the home screen scrolled to its feed.
            navigate("home", "")
            Qt.callLater(() => { if (screen.item && screen.item.showFeed) screen.item.showFeed() })
        } else if (name === "services") {
            // Development capture only: the Services panel on its own.
            servicesPreview.open()
        } else if (name === "create") {
            create.open()
            if (id) create.captureFandom(id) // development capture: a fandom search
        } else {
            navigate(name, id)
        }
    }
    // Development capture only (captureStep "services").
    Popup {
        id: servicesPreview
        parent: Overlay.overlay
        x: 120; y: 120
        width: Math.min(1100, (parent ? parent.width : 1200) - 240)
        padding: 24
        background: Glass { solid: true; radius: K.rPanel }
        contentItem: Loader { active: servicesPreview.visible; sourceComponent: ServicesPanel {} }
    }
    // A katsodi:// link (main.cpp, already checked): room, invite, profile, fandom.
    property var pendingLink: null
    function openLink(route, id) {
        // At start-up the saved sign-in is still being restored: wait for it,
        // or profiles and invitations would be asked for as a guest.
        if (Account.state === "starting" || Account.state === "authenticating") {
            pendingLink = { route: route, id: id }
            return
        }
        if (route === "invite") {
            if (!Account.signedIn) { navigate("signin", ""); return }
            Room.redeemInvite(id)
            return
        }
        navigate(route, id)
    }
    Connections {
        target: Account
        function onChanged() {
            if (window.pendingLink && Account.state !== "starting" && Account.state !== "authenticating") {
                const link = window.pendingLink
                window.pendingLink = null
                window.openLink(link.route, link.id)
            }
        }
    }
    Connections {
        target: Room
        // An invitation accepted from a link opens its room (the Rooms screen does the same for its field).
        function onInvitationAccepted(roomId) { if (window.route.name !== "rooms") window.navigate("room", roomId) }
    }
    function back() {
        future.push(route)
        route = history.length ? history.pop() : { name: "home", id: "" }
        historyVersion++
    }
    function forward() {
        if (!future.length)
            return
        history.push(route)
        route = future.pop()
        historyVersion++
    }

    // Alt+Left only: StandardKey.Back also means Backspace on Windows, which
    // must reach whatever is being typed in (the shared browser included).
    Shortcut { sequence: "Alt+Left"; onActivated: window.back() }
    Shortcut { sequence: "Ctrl+,"; onActivated: window.navigate("settings") }
    Shortcut { sequences: ["Ctrl+K", StandardKey.Find]; onActivated: search.open() }
    Shortcut { sequence: "Ctrl+N"; onActivated: create.open() }

    // The room's colours tint the ambient glow while it is open.
    readonly property var roomTones: ({ orbit: [Theme.c.accent, Theme.c.info], wave: [Theme.c.info, Theme.c.success],
                                       moon: [Theme.c.warning, Theme.c.accent], sun: [Theme.c.danger, Theme.c.warning] })
    // --- Adaptive background (Settings → Background, the default) ---------
    // The window takes the colours of the art on screen: every room and
    // fandom card shown registers its poster (ambientAdd/ambientRemove), the
    // background moves through them slowly and follows the card under the
    // pointer; a screen may name its own (a room's video, a track's cover).
    // "theme" keeps the palette's own background.
    readonly property bool adaptiveBackdrop: Prefs.backdrop !== "theme"
    property var ambientCounts: ({})
    property var ambientArts: []
    property string ambientHover: ""
    property int ambientIndex: 0
    function posterUrl(art) { return art ? "image://poster/240x340x0/" + art : "" }
    function ambientAdd(url) {
        if (!url) return
        const counts = ambientCounts
        counts[url] = (counts[url] || 0) + 1
        if (counts[url] === 1) ambientArts = Object.keys(counts)
    }
    function ambientRemove(url) {
        const counts = ambientCounts
        if (!url || !counts[url]) return
        counts[url] -= 1
        if (counts[url] <= 0) {
            delete counts[url]
            ambientArts = Object.keys(counts)
        }
        if (ambientHover === url) { ambientHover = ""; ambientHoverHeld = false }
    }
    Timer {
        interval: 14000
        repeat: true
        running: window.adaptiveBackdrop && (window.ambientArts.length > 1 || window.ambientHover !== "") && window.active && !K.still
        // A card that led after a hover stays until this regular change.
        onTriggered: {
            if (window.ambientHover !== "" && !window.ambientHoverHeld) window.ambientHover = ""
            else if (window.ambientHover === "") window.ambientIndex += 1
        }
    }
    /** True while the pointer is still on the card that leads. */
    property bool ambientHoverHeld: false
    readonly property string screenArt: screen.item && typeof screen.item.ambientArt === "string" ? screen.item.ambientArt : ""
    readonly property string ambientArt: screenArt || ambientHover
                                         || (ambientArts.length ? ambientArts[ambientIndex % ambientArts.length] : "")
    // Screens without art of their own (Settings) keep the last one: no jump.
    property string lastAmbientArt: ""
    onAmbientArtChanged: if (ambientArt !== "") lastAmbientArt = ambientArt
    // The art's main colour, for the colour fields under it (and the rail).
    property color ambientTone: "transparent"
    Image {
        id: ambientToneSource
        visible: false
        width: 48; height: 48
        source: coverField.shown
        sourceSize: Qt.size(48, 48)
        asynchronous: true
        onStatusChanged: if (status === Image.Ready)
            Qt.callLater(() => ambientToneSource.grabToImage((r) => window.ambientTone = Links.coverTone(r.image)))
    }

    readonly property var tone: {
        // A music room gives its album cover's colour to the whole window.
        const cover = route.name === "room" && screen.item && screen.item.tone !== undefined ? screen.item.tone : null
        if (cover && cover.a > 0)
            return [cover, Qt.darker(cover, 1.5)]
        // Adaptive: the colour of the art behind the window.
        if (coverField.wanted !== "" && ambientTone.a > 0)
            return [ambientTone, Qt.darker(ambientTone, 1.6)]
        const room = Room.roomId ? Rooms.room(Room.roomId) : null
        return room && room.art ? roomTones[room.art] : roomTones.orbit
    }
    Backdrop {
        anchors.fill: parent
        drift: K.still ? 0 : 3200
        tintA: window.tone[0]
        tintB: window.tone[1]
        running: window.active && window.visibility !== Window.Minimized && window.visibility !== Window.Hidden
    }
    // A music room's album cover — or, with the adaptive background, the art
    // on screen — flows behind the whole window (title bar, rail, page and
    // chat alike), so nothing has an edge of its own colour.
    Item {
        id: coverField
        anchors.fill: parent
        readonly property string musicCover: route.name === "room" && screen.item && screen.item.cover ? screen.item.cover : ""
        readonly property string wanted: musicCover || (window.adaptiveBackdrop ? (window.ambientArt || window.lastAmbientArt) : "")
        // The last cover stays while the field fades out.
        property string shown: ""
        onWantedChanged: if (wanted !== "") shown = wanted
        opacity: wanted !== "" && field.ready ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: K.slow * 2 } }
        Kawarp {
            id: field
            anchors.fill: parent
            source: coverField.shown
            zoom: 1.35
            saturation: 1.35
            speed: 0.6
            // Paused while the window is in the background or minimized.
            running: window.active && window.visibility !== Window.Minimized
            // Page art blends in slowly (a few seconds); a music room's cover a bit quicker.
            fade: K.still ? 0 : coverField.musicCover !== "" ? 1400 : 3200
            // Behind ordinary pages a little calmer than behind a music room.
            opacity: coverField.musicCover !== "" ? (Theme.dark ? 0.7 : 0.5) : (Theme.dark ? 0.55 : 0.4)
            Behavior on opacity { NumberAnimation { duration: K.slow } }
        }
        // Calmer towards the bottom, where the list and the player bar sit.
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.alpha(Theme.c.background, Theme.dark ? 0.18 : 0.30) }
                GradientStop { position: 0.55; color: Qt.alpha(Theme.c.background, Theme.dark ? 0.46 : 0.55) }
                GradientStop { position: 1; color: Qt.alpha(Theme.c.background, Theme.dark ? 0.66 : 0.72) }
            }
        }
    }

    Rail {
        id: rail
        visible: !window.compact && !window.immersive
        // A floating 72 px rail under the title bar (the mark sits above it).
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.leftMargin: 12
        anchors.bottomMargin: 12
        anchors.topMargin: titleBar.height + 12
        current: settingsDialog.opened ? "settings" : window.route.name
        neutral: coverField.musicCover !== ""
        onNavigate: (name, id) => window.navigate(name, id || "")
        onSearchRequested: search.open()
    }

    // Screens: created on demand, with a short rise-and-fade entrance.
    Loader {
        id: screen
        anchors.left: rail.visible ? rail.right : parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: window.immersive ? 0 : titleBar.height
        anchors.leftMargin: 0
        anchors.bottomMargin: (nowBar.shown ? nowBar.height + 24 : 0) + (musicBar.shown ? musicBar.height + 24 : 0) + (window.compact && !window.immersive ? 64 : 0)
        Behavior on anchors.bottomMargin { NumberAnimation { duration: K.base; easing.type: K.easing } }
        sourceComponent: {
            switch (window.route.name) {
            case "rooms": return roomsScreen
            case "room": return roomScreen
            case "fandoms": return fandomsScreen
            case "fandom": return fandomScreen
            case "friends": return friendsScreen
            case "music": return musicScreen
            case "profile": return profileScreen
            case "library": return libraryScreen
            case "settings": return settingsScreen
            case "signin": return signInScreen
            default: return homeScreen
            }
        }
        onLoaded: {
            if (K.still)
                return
            item.opacity = 0
            entrance.restart()
        }
    }
    ParallelAnimation {
        id: entrance
        NumberAnimation { target: screen.item; property: "opacity"; from: 0; to: 1; duration: K.base; easing.type: K.easing }
        NumberAnimation { target: screen.item; property: "y"; from: 14; to: 0; duration: K.slow; easing.type: K.easing }
    }

    Component { id: homeScreen; HomeScreen { onNavigate: (name, id) => window.navigate(name, id); onCreateRequested: create.open()
                                             onSearchRequested: (text) => search.openWith(text) } }
    Component { id: roomsScreen; RoomsScreen { onNavigate: (name, id) => window.navigate(name, id); onCreateRequested: create.open() } }
    Component { id: fandomsScreen; FandomsScreen { onNavigate: (name, id) => window.navigate(name, id) } }
    Component { id: musicScreen; MusicScreen { onNavigate: (name, id) => window.navigate(name, id) } }
    Component { id: friendsScreen; FriendsScreen { onNavigate: (name, id) => window.navigate(name, id) } }
    Component {
        id: profileScreen
        ProfileScreen {
            username: window.route.id
            onBack: window.back()
            onNavigate: (name, id) => window.navigate(name, id)
        }
    }
    Component {
        id: fandomScreen
        FandomScreen {
            fandomId: window.route.id
            onBack: window.back()
            onNavigate: (name, id) => window.navigate(name, id)
            onCreateRequested: create.open()
        }
    }
    Component { id: libraryScreen; LibraryScreen { onNavigate: (name, id) => window.navigate(name, id); onCreateRequested: create.open()
                                                    onPublishDraft: (id) => create.publishDraft(id) } }
    Component { id: settingsScreen; SettingsScreen { onNavigate: (name, id) => window.navigate(name, id) } }
    Component { id: signInScreen; SignInScreen { onDone: window.back() } }
    Component {
        id: roomScreen
        RoomScreen {
            roomId: window.route.id
            onBack: window.back()
            onNavigate: (name, id) => window.navigate(name, id)
            onImmersive: (on) => window.setImmersive(on)
        }
    }

    TitleBar {
        id: titleBar
        visible: !window.immersive
        window: window
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        canBack: window.historyVersion >= 0 && window.history.length > 0
        canForward: window.historyVersion >= 0 && window.future.length > 0
        onBackRequested: window.back()
        onForwardRequested: window.forward()
        onHomeRequested: window.navigate("home", "")
    }
    // A thin outline, since a frameless window has no system border.
    Rectangle {
        anchors.fill: parent
        visible: window.visibility === Window.Windowed
        color: "transparent"
        border.width: 1
        border.color: K.strokeStrong
        z: 999
    }
    ResizeFrame { window: window }

    NowBar {
        id: nowBar
        shown: Room.roomId !== "" && window.route.name !== "room" && !window.immersive
        anchors.left: screen.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.bottomMargin: 12 + (musicBar.shown ? musicBar.height + 8 : 0) + (window.compact ? 64 : 0)
        onReturnRequested: window.navigate("room", Room.roomId)
    }
    // The room's picture in a corner while you are elsewhere (a video room
    // whose player is running). Closing it hides it until you are back in the room.
    property bool miniDismissed: false
    Connections {
        target: Room
        function onRoomChanged() { window.miniDismissed = false }
    }
    onRouteChanged: if (route.name === "room") miniDismissed = false
    MiniPlayer {
        id: miniPlayer
        shown: Room.roomId !== "" && Room.joined && !Room.closed && window.route.name !== "room" && !window.immersive
               && !window.miniDismissed && Room.format === "video" && Player.available
               && (Room.syncKind !== "" || Room.embedUrl !== "")
        area: Qt.rect(screen.x, screen.y, screen.width, screen.height)
        onReturnRequested: window.navigate("room", Room.roomId)
        onCloseRequested: window.miniDismissed = true
    }
    // The app's own music player: a bar at the bottom, the full view on demand.
    MusicBar {
        id: musicBar
        shown: Tune.index >= 0 && !window.immersive
        anchors.left: screen.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.bottomMargin: 12 + (window.compact ? 64 : 0)
        onExpandRequested: nowPlaying.open()
    }
    NowPlaying { id: nowPlaying }
    SettingsDialog {
        id: settingsDialog
        onNavigate: (name, id) => window.navigate(name, id)
    }
    Component.onCompleted: Tune.attach(window)

    // Compact navigation for narrow windows.
    Glass {
        visible: window.compact && !window.immersive
        strong: true
        radius: 24
        height: 58
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        RowLayout {
            anchors.fill: parent
            anchors.margins: 6
            Repeater {
                model: [{ name: "home", icon: "home", label: I18n.s.navHome },
                        { name: "rooms", icon: "rooms", label: I18n.s.navRooms },
                        { name: "fandoms", icon: "fandoms", label: I18n.s.navFandoms },
                        { name: "music", icon: "music", label: I18n.s.navMusic },
                        { name: "library", icon: "library", label: I18n.s.navLibrary },
                        { name: "friends", icon: "friends", label: I18n.s.navFriends },
                        { name: "settings", icon: "settings", label: I18n.s.navSettings }]
                delegate: Item {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    IconButton {
                        anchors.centerIn: parent
                        iconName: modelData.icon
                        tip: modelData.label
                        active: window.route.name === modelData.name || (modelData.name === "rooms" && window.route.name === "room")
                        onClicked: window.navigate(modelData.name)
                    }
                }
            }
        }
    }

    // The provider player is a separate native window: it hides while a
    // popup covers the stage, since nothing can be drawn over it.
    // The room's player and the shared browser are separate windows drawn over
    // the app: they step aside while anything opens over them (settings, menus,
    // dialogs report through cover()).
    property int covers: 0
    function cover(on) { covers = Math.max(0, covers + (on ? 1 : -1)) }
    readonly property bool covered: covers > 0 || search.visible || create.visible || settingsDialog.visible
    // Linux draws the player in the scene (decision A-5): popups draw over it,
    // so only the full-window Now playing view hides it there.
    Binding { target: Player; property: "obscured"; value: Platform.playerIsSceneItem ? nowPlaying.visible
                                                                                     : (window.covered || nowPlaying.visible) }
    Binding { target: Browser; property: "obscured"; value: window.covered }
    Binding { target: Demo; property: "remoteAudioMuted"; value: true; when: Voice.deafened }
    Connections {
        target: Player
        function onExternalRequested(url) { Links.openExternal(url) }
    }

    // Development capture only ("tips"): the style's menu and tooltip.
    Menu {
        id: styleMenu
        MenuItem { text: I18n.s.musicRoomLoadTracks }
        MenuItem { text: I18n.s.stageOpenSource; checkable: true; checked: true }
        MenuSeparator {}
        MenuItem { text: I18n.s.queueRemove; enabled: false }
    }
    ToolTip { id: styleTip; parent: rail; x: rail.width + 12; y: 260; text: I18n.s.homeServiceSync }
    SearchOverlay {
        id: search
        parent: Overlay.overlay
        onOpenRoom: (id) => window.navigate("room", id)
        onOpenFandom: (id) => window.navigate("fandom", id)
        // A found video: in the video room you host it plays there; otherwise
        // a new room starts with it (the name and link already filled in).
        onWatchVideo: (url, title) => {
            if (Room.roomId && Room.joined && Room.canControl && Room.format !== "music" && Room.playNow(url))
                window.navigate("room", Room.roomId)
            else
                create.startWith(url, title)
        }
    }
    CreateRoomDialog {
        id: create
        parent: Overlay.overlay
        onCreatedShared: (roomId) => window.navigate("room", roomId)
        onCreatedDraft: window.navigate("library")
    }
}
