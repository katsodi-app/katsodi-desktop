import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Katsodi.App
import Katsodi.Ui

// A shared room. The room stays open when you go to another screen (the
// floating bar brings you back), like the website's room dock; leaving
// is explicit. Layout: stage with source, playback and queue; a side
// column with the voice lounge and the conversation.
Item {
    id: screen
    ConfirmDialog { id: confirmDialog }
    property string roomId
    signal back()
    signal navigate(string name, string id)
    /** The stage fills the whole window (Main hides its own chrome). */
    property bool stageFull: false
    /** Full screen: the side column with chat and voice (at most 20% wide). */
    property bool fullChat: true
    /** Chat text size, adjustable in full screen (0.8 to 1.6). */
    property real chatScale: 1.0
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

    Component.onCompleted: if (roomId && Room.roomId !== roomId.toLowerCase()) Room.open(roomId)
    onRoomIdChanged: if (roomId && Room.roomId !== roomId.toLowerCase()) Room.open(roomId)

    // Development capture mode (Main.captureStep): show a stage pane or a demo dialog.
    function captureDemo(name, id) {
        if (name === "stage" && id === "full")
            stageFull = true
        else if (name === "stage")
            stageMode = id
        else if (name === "panel")
            tabs.current = id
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

    // Wide windows: everything fits and fills the height. Narrow windows:
    // panels get fixed heights and the page scrolls.
    Scroller {
        id: page
        anchors.fill: parent
        contentHeight: screen.narrow ? column.implicitHeight + 46 : height
        interactive: screen.narrow

    ColumnLayout {
        id: column
        readonly property int gutter: screen.stageFull ? 8 : screen.side
        x: gutter
        y: screen.stageFull ? 8 : 26
        width: page.width - 2 * gutter
        height: screen.narrow && !screen.stageFull ? implicitHeight : page.height - (screen.stageFull ? 16 : 46)
        spacing: 18

        RowLayout {
            Layout.fillWidth: true
            visible: !screen.stageFull
            spacing: 14
            IconButton { iconName: "back"; tip: I18n.s.back; onClicked: screen.back() }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    text: Room.name || (Room.loading ? I18n.s.loading : "")
                    color: K.text
                    font.family: Theme.displayFamily
                    font.pixelSize: 40
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                Text {
                    Layout.fillWidth: true
                    visible: Room.name !== ""
                    text: [Room.format === "music" ? I18n.s.roomMusic : I18n.s.roomVideo,
                           Room.visibility === "private" ? I18n.s.roomPrivate : I18n.s.roomPublic,
                           Room.fandomId ? Fandoms.nameOf(Room.fandomId) : I18n.s.roomOther].join("  ·  ")
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
            }
            IconButton {
                visible: Room.name !== ""
                iconName: "bookmark"
                active: Library.version >= 0 && Library.isSaved(Room.roomId)
                tip: active ? I18n.s.roomUnsave : I18n.s.roomSave
                onClicked: Library.toggleSaved(Room.roomId)
            }
            KButton {
                visible: Room.name !== "" && !Room.joined && Account.signedIn && !Room.closed
                kind: "accent"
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

        Item { Layout.fillHeight: true; visible: Room.name === "" && !screen.narrow }

        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: !screen.narrow
            visible: Room.name !== ""
            columns: screen.narrow && !screen.stageFull ? 1 : 2
            columnSpacing: 18
            rowSpacing: 18

            // Stage: source, timeline and queue.
            Glass {
                id: stage
                Layout.fillWidth: true
                Layout.fillHeight: !screen.narrow || screen.stageFull
                // Narrow: as tall as its content needs (at least 420), never cut.
                Layout.preferredHeight: screen.narrow && !screen.stageFull ? Math.max(420, stageColumn.implicitHeight + 44) : -1
                Layout.minimumHeight: 260
                radius: K.rPanel
                KButton {
                    id: chatTab
                    visible: screen.stageFull && !screen.fullChat
                    z: 5
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 12
                    small: true
                    corner: 10
                    kind: "ghost"
                    iconName: "back"
                    text: I18n.s.roomChat
                    onClicked: screen.fullChat = true
                }
                ColumnLayout {
                    id: stageColumn
                    anchors.fill: parent
                    anchors.margins: screen.stageFull ? 10 : 22
                    spacing: 16

                    // Player or demo, one at a time, as on the website.
                    Segmented {
                        visible: Room.joined && !Room.closed && !screen.stageFull && Room.format !== "music"
                        readonly property bool live: Room.demoStatus !== ""
                        model: [{ value: "player", label: I18n.s.stagePlayer },
                                { value: "services", label: I18n.s.stageServices }]
                               .concat(Demo.available
                                   ? [{ value: "demo", label: I18n.s.stageScreen + (live && !Demo.browserDemo ? "  •" : "") },
                                      { value: "browser", label: I18n.s.browserStart + (live && Demo.browserDemo ? "  •" : "") }]
                                   : [])
                        current: screen.stageMode
                        onSelected: (value) => screen.stageMode = value
                        Accessible.name: I18n.s.stageSwitch
                    }

                    // What this part of the room is for.
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !screen.stageFull && Room.joined && !Room.closed
                        spacing: 10
                        Icon {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 1
                            size: 16
                            name: screen.stageMode === "browser" ? "globe" : screen.stageMode === "demo" ? "monitor" : screen.stageMode === "services" && Room.format !== "music" ? "star" : (Room.format === "music" ? "music" : "video")
                            color: Theme.c.accent
                        }
                        Text {
                            Layout.fillWidth: true
                            text: screen.stageMode === "browser" ? I18n.s.stageAboutBrowser
                                  : screen.stageMode === "demo" ? I18n.s.stageAboutScreen
                                  : screen.stageMode === "services" && Room.format !== "music" ? I18n.s.stageAboutServices
                                  : Room.format === "music" ? I18n.s.stageAboutMusic : I18n.s.stageAboutPlayer
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            lineHeight: 1.15
                            wrapMode: Text.WordWrap
                        }
                    }

                    // Subscription services: each person with their own account, one timeline.
                    // Created only while shown.
                    Loader {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        active: screen.stageMode === "services" && Room.format !== "music" && Room.joined && !Room.closed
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

                    ColumnLayout {
                        id: playerPane
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: screen.stageMode === "player" || Room.format === "music"
                        spacing: 16
                        // Everything in this pane but the picture, so the picture
                        // takes only what is left and the queue never spills out.
                        readonly property real reserve: 0
                            + (sourceRow.visible ? sourceRow.implicitHeight + 16 : 0)
                            + 17 + queueHeading.implicitHeight + 16
                            + (queueInput.visible ? queueInput.implicitHeight + 16 : 0)
                            + 120 /* two queue rows at least */ + 64 /* the controls row */

                        // A music room: the Music section's player and the track list.
                        MusicRoomHero {
                            id: musicHero
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: screen.narrow ? 760 : 420
                            visible: Room.format === "music" && !screen.stageFull
                        }
                        RowLayout {
                            id: sourceRow
                            Layout.fillWidth: true
                            visible: !screen.stageFull && Room.format !== "music"
                            spacing: 14
                            Rectangle {
                                implicitWidth: 64; implicitHeight: 64; radius: 16
                                color: Theme.c.selected
                                Icon { anchors.centerIn: parent; size: 28; name: Room.format === "music" ? "music" : "video"; color: Theme.c.accent }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                Text {
                                    text: I18n.s.stageSource.toUpperCase()
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    font.letterSpacing: 1.4
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: Room.syncKind === "service" && Player.pageTitle ? Player.pageTitle
                                          : Room.source ? Links.host(Room.source) : I18n.s.stageNoSource
                                    color: K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 20
                                    font.weight: Font.Bold
                                    elide: Text.ElideMiddle
                                }
                                // Shared timeline from the server (synchronized sources).
                                RowLayout {
                                    spacing: 8
                                    visible: Room.source !== ""
                                    Rectangle {
                                        width: 8; height: 8; radius: 4
                                        color: Room.playback === "playing" ? Theme.c.success : K.muted
                                        SequentialAnimation on opacity {
                                            running: Room.playback === "playing" && !K.still
                                            loops: Animation.Infinite
                                            NumberAnimation { to: 0.3; duration: 900 }
                                            NumberAnimation { to: 1; duration: 900 }
                                        }
                                    }
                                    Text {
                                        id: timeline
                                        property real base: Room.playbackPosition
                                        property real ticks: 0
                                        text: Room.playback === "playing" ? I18n.s.playbackPlaying + "  ·  " + screen.clock(base + ticks)
                                              : Room.playback === "paused" ? I18n.s.playbackPaused + "  ·  " + screen.clock(base)
                                              : I18n.s.playbackNone
                                        color: K.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 12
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
                            }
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
                                kind: "accent"; small: true
                                iconName: "rooms"
                                text: I18n.s.servicesTogether
                                enabled: !Room.queueing
                                onClicked: Room.playNow(Player.pageUrl)
                            }
                            KButton {
                                visible: Room.source !== "" && stage.width >= 620 && Room.syncKind !== "service"
                                kind: "ghost"; small: true
                                iconName: "link"
                                text: I18n.s.stageOpenSource
                                onClicked: Links.openExternal(Room.source)
                            }
                            IconButton {
                                visible: Room.source !== "" && stage.width < 620 && Room.syncKind !== "service"
                                iconName: "link"
                                tip: I18n.s.stageOpenSource
                                onClicked: Links.openExternal(Room.source)
                            }
                        }
                        Loader {
                            // Not created in music rooms: a hidden stage would still report
                            // its (empty) surface and take the player back from the sound-only mode.
                            Layout.fillWidth: true
                            Layout.fillHeight: screen.stageFull
                            active: Room.format !== "music"
                            visible: active && (Room.syncKind !== "" || Room.embedUrl !== "") && Player.available
                            Layout.preferredHeight: item ? item.implicitHeight : 0
                            sourceComponent: stageComponent
                        }
                        Component {
                            id: stageComponent
                        PlayerStage {
                            Layout.fillWidth: true
                            Layout.fillHeight: screen.stageFull
                            visible: (Room.syncKind !== "" || Room.embedUrl !== "") && Player.available
                            maxVideoHeight: screen.narrow ? Math.max(180, stage.height * 0.5) : Math.max(150, playerPane.height - playerPane.reserve)
                            full: screen.stageFull
                            showControls: Room.format !== "music" || screen.stageFull
                            onFullToggled: screen.stageFull = !screen.stageFull
                        }
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: Room.format !== "music" && Room.source !== "" && !((Room.syncKind !== "" || Room.embedUrl !== "") && Player.available)
                            text: Room.syncKind === "" ? I18n.s.playerOpenOutside : I18n.s.playerUnavailable
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }

                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: K.stroke; visible: !screen.stageFull && Room.format !== "music" }

                        SectionTitle {
                            id: queueHeading
                            Layout.fillWidth: true
                            visible: !screen.stageFull && Room.format !== "music"
                            iconName: "queue"
                            title: I18n.s.queueTitle + (Room.queue.length ? " · " + Room.queue.length : "")
                        }
                        RowLayout {
                            id: queueInput
                            Layout.fillWidth: true
                            visible: Room.joined && !Room.closed && !screen.stageFull && Room.format !== "music"
                            spacing: 8
                            KTextField {
                                id: queueField
                                Layout.fillWidth: true
                                iconName: "link"
                                placeholderText: I18n.s.queuePlaceholder
                                maximumLength: 2048
                                onAccepted: if (Room.addToQueue(text)) queueField.clear()
                            }
                            KButton {
                                text: Room.queueing ? I18n.s.loading : I18n.s.queueAdd
                                enabled: !Room.queueing && queueField.text.trim().length > 0
                                onClicked: if (Room.addToQueue(queueField.text)) queueField.clear()
                            }
                        }
                        ListView {
                            id: queueList
                            visible: !screen.stageFull && Room.format !== "music"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 60
                            clip: true
                            spacing: 4
                            model: Room.queue
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}
                            delegate: Rectangle {
                                required property var modelData
                                required property int index
                                width: queueList.width - 6
                                height: 48
                                radius: 12
                                color: rowHover.hovered ? K.glassHover : "transparent"
                                HoverHandler { id: rowHover }
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 12
                                    Text {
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
                                            Layout.fillWidth: true
                                            text: modelData.host || modelData.url
                                            color: K.text
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.url
                                            color: K.muted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            elide: Text.ElideMiddle
                                        }
                                    }
                                    Text {
                                        visible: (modelData.addedBy || "") !== ""
                                        text: modelData.addedBy || ""
                                        color: K.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                    }
                                    IconButton {
                                        visible: Room.canControl
                                        diameter: 32
                                        iconName: "play"
                                        tip: I18n.s.queuePlayNow
                                        enabled: !Room.queueing
                                        onClicked: Room.playFromQueue(modelData.id)
                                    }
                                    IconButton {
                                        visible: modelData.mine || Room.canControl
                                        diameter: 32
                                        iconName: "trash"
                                        tip: I18n.s.queueRemove
                                        enabled: !Room.queueing
                                        onClicked: Room.removeFromQueue(modelData.id)
                                    }
                                }
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: queueList.count === 0
                                text: I18n.s.queueEmpty
                                color: K.muted
                                font.family: Theme.fontFamily
                            }
                        }
                    }

                    DemoPanel {
                        id: demoPanel
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        mode: screen.stageMode === "browser" ? "browser" : "demo"
                        full: screen.stageFull
                        headerInset: chatTab.visible ? chatTab.width + 12 : 0
                        visible: (screen.stageMode === "demo" || screen.stageMode === "browser")
                                 && Room.format !== "music" && Room.joined && !Room.closed && Demo.available
                        onSwitchTo: (mode) => screen.stageMode = mode
                        onFullToggled: screen.stageFull = !screen.stageFull
                    }
                }
            }

            // Side column: voice lounge and conversation.
            ColumnLayout {
                visible: !screen.stageFull || screen.fullChat
                Layout.fillHeight: !screen.narrow || screen.stageFull
                Layout.fillWidth: screen.narrow && !screen.stageFull
                Layout.preferredWidth: screen.stageFull ? Math.round(screen.width * 0.2) : screen.narrow ? -1 : 380
                Layout.maximumWidth: screen.stageFull ? Math.round(screen.width * 0.2) : 100000
                spacing: screen.stageFull ? 10 : 18

                VoicePanel { Layout.fillWidth: true; visible: !screen.stageFull }
                // Full screen: chat size and hide, then voice in one line.
                RowLayout {
                    visible: screen.stageFull
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        text: I18n.s.roomChat
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    IconButton {
                        flat: true; diameter: 30; iconScale: 0.5
                        iconName: "minimize"
                        tip: I18n.s.chatSmaller
                        enabled: screen.chatScale > 0.8
                        onClicked: screen.chatScale = Math.max(0.8, Math.round((screen.chatScale - 0.1) * 10) / 10)
                    }
                    IconButton {
                        flat: true; diameter: 30; iconScale: 0.5
                        iconName: "plus"
                        tip: I18n.s.chatLarger
                        enabled: screen.chatScale < 1.6
                        onClicked: screen.chatScale = Math.min(1.6, Math.round((screen.chatScale + 0.1) * 10) / 10)
                    }
                    IconButton {
                        flat: true; diameter: 30; iconScale: 0.5
                        iconName: "chevron"
                        tip: I18n.s.chatHide
                        onClicked: screen.fullChat = false
                    }
                }
                VoiceStrip {
                    visible: screen.stageFull
                    Layout.fillWidth: true
                    onSignInRequested: screen.navigate("signin", "")
                }

                Glass {
                    Layout.fillWidth: true
                    Layout.fillHeight: !screen.narrow
                    Layout.preferredHeight: screen.narrow ? 520 : -1
                    Layout.minimumHeight: 300
                    radius: K.rPanel
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        Segmented {
                            id: tabs
                            Layout.alignment: Qt.AlignHCenter
                            model: [{ value: "chat", label: I18n.s.roomChat },
                                    { value: "members", label: I18n.s.roomMembers + " · " + Room.members.length }]
                            current: "chat"
                            onSelected: (value) => current = value
                        }

                        StackLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            currentIndex: tabs.current === "chat" ? 0 : 1

                            ColumnLayout {
                                spacing: 10
                                ListView {
                                    id: chat
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    model: Room.chat
                                    spacing: 2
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
                                        width: chat.width - 8
                                        height: bubble.implicitHeight + (grouped ? 2 : 8)
                                        Column {
                                            id: bubble
                                            width: parent.width
                                            anchors.bottom: parent.bottom
                                            spacing: 3
                                            Row {
                                                visible: !message.grouped
                                                spacing: 8
                                                topPadding: 6
                                                Text {
                                                    text: message.author
                                                    color: message.own ? Theme.c.accent : K.text
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: Math.round(12 * screen.chatScale)
                                                    font.weight: Font.Bold
                                                }
                                                Text {
                                                    text: Qt.formatTime(message.time, "HH:mm")
                                                    color: K.muted
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: Math.round(11 * screen.chatScale)
                                                }
                                            }
                                            Text {
                                                visible: message.kind === "text"
                                                width: parent.width
                                                // Plain text: no markup from other users is interpreted.
                                                textFormat: Text.PlainText
                                                text: message.body
                                                color: K.text
                                                font.family: Theme.fontFamily
                                                font.pixelSize: Math.round(14 * screen.chatScale)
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
                                    Layout.fillWidth: true
                                    visible: !Room.joined
                                    text: Account.signedIn ? I18n.s.roomJoin + " — " + I18n.s.roomChat : I18n.s.roomSignInToJoin
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: Room.joined && !Room.closed
                                    spacing: 8
                                    id: composerRow
                                    // A narrow chat (full-screen side column): one "+" with a small menu.
                                    readonly property bool compact: width < 340
                                    IconButton {
                                        visible: composerRow.compact
                                        diameter: 36
                                        flat: true
                                        iconName: "plus"
                                        tip: I18n.s.chatAttach
                                        enabled: !Room.sending
                                        onClicked: attachMenu.popup()
                                        Menu {
                                            id: attachMenu
                                            MenuItem { text: I18n.s.chatSticker; onTriggered: stickerPicker.open() }
                                            MenuItem { text: I18n.s.chatAttachImage; onTriggered: imagePicker.open() }
                                        }
                                    }
                                    IconButton {
                                        visible: !composerRow.compact
                                        diameter: 40
                                        flat: true
                                        iconName: "sticker"
                                        tip: I18n.s.chatSticker
                                        enabled: !Room.sending
                                        onClicked: stickerPicker.open()
                                        Popup {
                                            id: stickerPicker
                                            // On the row: it opens from the "+" menu as well.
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
                                                        background: Rectangle { radius: 14; color: parent.hovered ? K.glassHover : "transparent" }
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
                                    IconButton {
                                        visible: !composerRow.compact
                                        diameter: 40
                                        flat: true
                                        iconName: "image"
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
                                    ScrollView {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: Math.min(120, Math.max(46, composer.implicitHeight))
                                        TextArea {
                                            id: composer
                                            placeholderText: I18n.s.roomComposer
                                            placeholderTextColor: K.muted
                                            color: K.text
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 14
                                            wrapMode: TextArea.Wrap
                                            leftPadding: 16
                                            rightPadding: 16
                                            topPadding: 13
                                            bottomPadding: 13
                                            Accessible.name: I18n.s.roomComposer
                                            background: Rectangle {
                                                radius: 23
                                                color: composer.activeFocus ? K.glassHover : K.glass
                                                border.width: composer.activeFocus ? 2 : 1
                                                border.color: composer.activeFocus ? Theme.c.focusRing : K.stroke
                                            }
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
                                                Room.send(composer.text)
                                            }
                                        }
                                    }
                                    IconButton {
                                        diameter: 46
                                        iconName: "chevron"
                                        active: composer.text.trim().length > 0
                                        tip: Room.sending ? I18n.s.roomSending : I18n.s.roomSend
                                        enabled: !Room.sending && composer.text.trim().length > 0 && composer.text.trim().length <= 2000
                                        onClicked: Room.send(composer.text)
                                    }
                                }
                                Connections {
                                    target: Room
                                    // Clear only after the server accepted the message.
                                    function onSent() { composer.clear(); chat.pinned = true }
                                    function onMediaSent() { chat.pinned = true }
                                }
                                Popup {
                                    id: viewer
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
                                model: Room.members
                                spacing: 6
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
                                    Rectangle {
                                        implicitWidth: 36; implicitHeight: 36; radius: 18
                                        color: Theme.c.selected
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.initials
                                            color: Theme.c.accent
                                            font.family: Theme.displayFamily
                                            font.pixelSize: 14
                                            font.weight: Font.Bold
                                        }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.name
                                        color: K.text
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 14
                                        elide: Text.ElideRight
                                    }
                                    Rectangle {
                                        implicitHeight: 24
                                        implicitWidth: roleText.implicitWidth + 18
                                        radius: 12
                                        color: modelData.role === "member" ? K.glass : Qt.alpha(Theme.c.accent, 0.16)
                                        Text {
                                            id: roleText
                                            anchors.centerIn: parent
                                            text: modelData.role === "owner" ? I18n.s.roleOwner
                                                  : modelData.role === "moderator" ? I18n.s.roleModerator : I18n.s.roleMember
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
    }
}
}
