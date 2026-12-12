import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import Katsodi.App
import Katsodi.Ui

// A music room laid out like a music player's playlist page: the cover's
// colours flow behind the whole window (Main's cover field, so this page has
// no background or edges of its own), the album header (its
// cover, title, description, "N tracks · length", Play all, Mix, search,
// add), the tracks as rows, and the player bar. The chrome stays neutral;
// the cover gives the colour. Played tracks stay in the list (dimmed), so
// the room keeps its playlist and can go back.
// The sound comes from the provider's official player, kept off screen
// (Player.setAudioSurface); everyone hears the same moment.
Item {
    id: hero
    signal nowPlayingRequested(bool lyrics)
    /** The source plays on the room's shared timeline (a track, not a playlist). */
    readonly property bool shared: Room.syncKind !== ""
    readonly property string cover: Room.media.cover || ""
    readonly property bool narrow: width < 860
    /** The colour the page and the chat take (from the album cover). */
    property color tone: "transparent"

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), r = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }
    function length(seconds) {
        const m = Math.round(seconds / 60)
        return m >= 60 ? I18n.s.musicRoomHours.replace("{h}", Math.floor(m / 60)).replace("{m}", m % 60)
                       : I18n.s.musicRoomMinutes.replace("{m}", m)
    }
    // Neutral glass over whatever the cover gives.
    readonly property color glass: Qt.alpha(K.text, 0.08)
    readonly property color glassHover: Qt.alpha(K.text, 0.14)

    // Every queued row's details, re-read when more arrive.
    readonly property var details: {
        const v = Room.tracksVersion
        const out = {}
        for (const item of Room.queue)
            out[item.id] = Room.track(item.id)
        return out
    }
    // The playlist as one list: what played (oldest first), what plays, what comes.
    readonly property var rows: {
        const out = []
        // "Everyone their own": the queue stays as it is; the track playing
        // here is marked in it, and nothing of the room's history applies.
        const own = Room.ownMusic
        const played = own ? [] : Room.history
        for (let i = played.length - 1; i >= 0; --i)
            out.push({ key: "h" + i, id: "", url: played[i].url, info: played[i].media || {}, state: "played",
                       addedBy: "", addedById: "", mine: false })
        if (hero.shared && !own)
            out.push({ key: "now", id: "", url: Room.source, info: Room.media, state: "now", addedBy: "", addedById: "", mine: false })
        for (const item of Room.queue)
            out.push({ key: item.id, id: item.id, url: item.url, info: hero.details[item.id] || {},
                       state: own && item.id === Room.ownItem ? "now" : "next",
                       addedBy: item.addedBy || "", addedById: item.addedById || "", mine: item.mine })
        return out
    }
    // The people whose tracks are queued (a mix when there are two or more).
    readonly property var contributors: {
        const seen = {}, out = []
        for (const item of Room.queue)
            if (item.addedById && !seen[item.addedById]) {
                seen[item.addedById] = { id: item.addedById, name: item.addedBy || "?", count: 0 }
                out.push(seen[item.addedById])
            }
        for (const item of Room.queue)
            if (seen[item.addedById]) seen[item.addedById].count += 1
        return out
    }
    readonly property bool mix: contributors.length >= 2
    readonly property real total: {
        let s = 0, known = 0
        for (const row of hero.rows) {
            const d = row.state === "now" && Player.duration > 0 ? Player.duration : (row.info.duration || 0)
            if (d > 0) { s += d; known += 1 }
        }
        // A length only when most tracks tell theirs.
        return known >= Math.max(1, hero.rows.length * 0.6) ? s : 0
    }
    // The album's art: the playlist's own cover, or four of its tracks' covers.
    readonly property var mosaic: {
        const seen = {}, out = []
        for (const row of hero.rows) {
            const c = row.info.cover || ""
            if (c && !seen[c]) { seen[c] = true; out.push(c) }
            if (out.length === 4) break
        }
        return out
    }
    readonly property string albumCover: Room.playlist.cover || (hero.mosaic.length > 0 ? hero.mosaic[0] : hero.cover)

    // Sound only: the provider's player runs off screen while this room is open.
    readonly property bool wantsSound: visible && Room.joined && !Room.closed
    onWantsSoundChanged: if (wantsSound) Player.setAudioSurface(hero.Window.window)
    Component.onCompleted: if (wantsSound) Qt.callLater(() => Player.setAudioSurface(hero.Window.window))

    // The colour for the page and the chat, read from the album cover.
    Image {
        id: toneSource
        visible: false
        width: 48; height: 48
        source: hero.albumCover
        sourceSize: Qt.size(48, 48)
        asynchronous: true
        onStatusChanged: if (status === Image.Ready) Qt.callLater(() => toneSource.grabToImage((r) => hero.tone = Links.coverTone(r.image)))
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Album header.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: hero.narrow ? 18 : 24
            Layout.topMargin: 6
            Layout.bottomMargin: 18
            spacing: hero.narrow ? 16 : 26

            AbstractButton {
                id: art
                Layout.alignment: Qt.AlignTop
                implicitWidth: hero.narrow ? 140 : Math.min(264, Math.max(180, hero.height * 0.3))
                implicitHeight: implicitWidth
                hoverEnabled: true
                Accessible.name: I18n.s.musicRoomOpenPlayer
                onClicked: hero.nowPlayingRequested(false)
                background: Rectangle {
                    radius: 10
                    color: Theme.c.selected
                    clip: true
                    layer.enabled: true
                    Icon { anchors.centerIn: parent; name: "music"; size: 48; color: K.muted
                           visible: !hero.mix && one.status !== Image.Ready && hero.mosaic.length < 4 }
                    // One cover: the playlist's own, or the only one known.
                    Image {
                        id: one
                        anchors.fill: parent
                        visible: !hero.mix && (Room.playlist.cover || hero.mosaic.length < 4)
                        source: visible ? hero.albumCover : ""
                        sourceSize: Qt.size(464, 464)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        mipmap: true
                    }
                    // Four tracks' covers, two by two.
                    Grid {
                        anchors.fill: parent
                        visible: !hero.mix && !Room.playlist.cover && hero.mosaic.length >= 4
                        columns: 2
                        Repeater {
                            model: parent.visible ? hero.mosaic : []
                            delegate: Image {
                                required property string modelData
                                width: art.width / 2
                                height: art.height / 2
                                source: modelData
                                sourceSize: Qt.size(232, 232)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }
                        }
                    }
                    // A mix: the people, in shades of the room's colour.
                    Grid {
                        id: collage
                        anchors.fill: parent
                        visible: hero.mix
                        columns: 2
                        Repeater {
                            model: !hero.mix ? 0 : hero.contributors.length === 2 ? 2 : 4
                            delegate: Rectangle {
                                required property int index
                                readonly property var person: hero.contributors[index % hero.contributors.length]
                                width: collage.width / 2
                                height: hero.contributors.length === 2 ? collage.height : collage.height / 2
                                color: hero.tone.a > 0 ? Qt.darker(hero.tone, 1.1 + index * 0.22)
                                                       : Qt.tint(Theme.c.selected, Qt.alpha(Theme.c.accent, 0.08 + index * 0.06))
                                Avatar {
                                    anchors.centerIn: parent
                                    size: Math.round(Math.min(parent.width, parent.height) * 0.68)
                                    userId: parent.person.id
                                    hasAvatar: true
                                    initials: parent.person.name.slice(0, 1).toUpperCase()
                                }
                            }
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        color: art.hovered ? Qt.alpha("#000000", 0.25) : "transparent"
                        Icon { anchors.centerIn: parent; visible: art.hovered; name: "expand"; size: 30; color: "white" }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: 8
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: hero.mix ? I18n.s.musicRoomMixTitle : (Room.playlist.title || Room.name)
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: hero.narrow ? 28 : 42
                    font.weight: Font.Bold
                    font.letterSpacing: -0.5
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.WordWrap
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: hero.mix ? I18n.s.musicRoomMixOf.replace("{names}", hero.contributors.map((p) => p.name).join(", "))
                          : Room.playlist.title ? [I18n.s.musicRoomPlaylistOf.replace("{owner}", Room.playlist.owner || "…"),
                                                   I18n.s.musicRoomInRoom.replace("{room}", Room.name)].join("  ·  ")
                          : Room.description || I18n.s.musicRoomAbout
                    color: K.text
                    opacity: 0.7
                    font.family: Theme.fontFamily
                    font.pixelSize: hero.narrow ? 14 : 17
                    elide: Text.ElideRight
                }
                Rectangle {
                    Layout.topMargin: 2
                    visible: hero.rows.length > 0
                    implicitHeight: 32
                    implicitWidth: countRow.implicitWidth + 24
                    radius: 9
                    color: hero.glass
                    RowLayout {
                        id: countRow
                        anchors.centerIn: parent
                        spacing: 8
                        Icon { name: "music"; size: 15; color: K.text }
                        Text {
                            textFormat: Text.PlainText
                            text: I18n.s.musicRoomTracks.replace("{n}", hero.rows.length)
                                  + (hero.total > 0 ? "  ·  " + hero.length(hero.total) : "")
                            color: K.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }
        }

        // Actions.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: hero.narrow ? 18 : 28
            Layout.rightMargin: hero.narrow ? 18 : 28
            spacing: 10
            // Play all: the first track for everyone, or for oneself in an "own"
            // room (or pause / resume what plays).
            AbstractButton {
                id: playAll
                implicitHeight: 44
                implicitWidth: playRow.implicitWidth + 36
                hoverEnabled: true
                enabled: Room.joined && (hero.shared ? Player.state === "ready"
                                                     : (Room.playerControl && !Room.queueing
                                                        && (Room.queue.length > 0 || (!Room.ownMusic && Room.sourceIsPlaylist))))
                opacity: enabled ? 1 : 0.5
                onClicked: {
                    if (hero.shared) Player.togglePlay()
                    else if (Room.queue.length > 0) Room.playItem(Room.queue[0].id)
                    else Room.queueSourceTracks()
                }
                background: Rectangle { radius: 10; color: playAll.hovered ? Qt.darker(K.text, 1.08) : K.text }
                contentItem: Item {
                    RowLayout {
                        id: playRow
                        anchors.centerIn: parent
                        spacing: 8
                        Icon { name: hero.shared && Player.playing ? "pause" : "play"; size: 17; color: Theme.c.background }
                        Text { textFormat: Text.PlainText; text: hero.shared && Player.playing ? I18n.s.playerPause : I18n.s.musicRoomPlayAll
                               color: Theme.c.background; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold }
                    }
                }
            }
            GlassButton {
                iconName: "shuffle"
                tip: I18n.s.musicRoomMix
                on: hero.mix
                onClicked: mixDialog.open()
            }
            Item { Layout.fillWidth: true }
            // Search in the playlist.
            Rectangle {
                Layout.preferredWidth: hero.narrow ? 160 : 280
                implicitHeight: 44
                radius: 10
                color: search.activeFocus ? hero.glassHover : hero.glass
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 10
                    spacing: 8
                    Icon { name: "search"; size: 16; color: K.muted }
                    TextField {
                        id: search
                        Layout.fillWidth: true
                        background: null
                        color: K.text
                        placeholderText: I18n.s.musicRoomSearch
                        placeholderTextColor: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        maximumLength: 80
                    }
                }
            }
            GlassButton {
                iconName: "plus"
                text: hero.narrow ? "" : I18n.s.musicRoomAddShort
                enabled: Room.canAddQueue
                onClicked: addDialog.open()
            }
            GlassButton {
                iconName: "more"
                tip: I18n.s.musicRoomMore
                onClicked: moreMenu.popup()
                Menu {
                    id: moreMenu
                    MenuItem {
                        text: I18n.s.musicRoomLoadTracks
                        enabled: Room.sourceIsPlaylist && !Room.queueing && Room.canAddQueue
                        onTriggered: Room.queueSourceTracks()
                    }
                    MenuItem {
                        text: I18n.s.musicRoomDedupe
                        enabled: Room.joined && !Room.queueing && Room.queue.length > 1
                        onTriggered: Room.removeDuplicates()
                    }
                    MenuItem {
                        text: I18n.s.musicRoomLyrics
                        enabled: hero.shared
                        onTriggered: hero.nowPlayingRequested(true)
                    }
                    MenuItem {
                        text: I18n.s.stageOpenSource
                        enabled: Room.source !== ""
                        onTriggered: Links.openExternal(Room.source)
                    }
                }
            }
        }

        // Owner and moderators: one shared player, or everyone their own (migration 3400).
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: hero.narrow ? 18 : 28
            Layout.rightMargin: hero.narrow ? 18 : 28
            Layout.topMargin: 10
            visible: Room.canControl
            spacing: 8
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: I18n.s.musicModeSetting; color: K.text
                       font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideRight }
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: I18n.s.musicModeSettingHint; color: K.muted
                       font.family: Theme.fontFamily; font.pixelSize: 12; wrapMode: Text.WordWrap }
            }
            Repeater {
                model: ["synced", "own"]
                delegate: GlassButton {
                    required property string modelData
                    iconName: modelData === "own" ? "headphones" : "friends"
                    text: modelData === "own" ? I18n.s.musicModeOwn : I18n.s.musicModeSynced
                    on: Room.musicMode === modelData
                    enabled: !Room.musicModeSaving && Room.musicMode !== modelData
                    onClicked: Room.setMusicMode(modelData)
                }
            }
        }

        // Owner and moderators: members add and play tracks, or only the
        // hosts do (migration 3500). The queue stays either way.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: hero.narrow ? 18 : 28
            Layout.rightMargin: hero.narrow ? 18 : 28
            Layout.topMargin: 8
            visible: Room.canControl
            spacing: 8
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: I18n.s.membersQueue; color: K.text
                       font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideRight }
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: I18n.s.membersQueueHint; color: K.muted
                       font.family: Theme.fontFamily; font.pixelSize: 12; wrapMode: Text.WordWrap }
            }
            KSwitch {
                checked: Room.membersQueue
                enabled: !Room.musicModeSaving
                Accessible.name: I18n.s.membersQueue
                onToggled: Room.setMembersQueue(checked)
            }
        }
        // Members of a room whose hosts keep the queue: why there is no "Add".
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.leftMargin: hero.narrow ? 18 : 28
            Layout.rightMargin: hero.narrow ? 18 : 28
            Layout.topMargin: 8
            visible: Room.joined && !Room.closed && !Room.canAddQueue
            text: Room.ownMusic ? I18n.s.membersQueueClosedOwn : I18n.s.membersQueueClosed
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        // What just happened (a load, an error) or why nothing plays.
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.leftMargin: hero.narrow ? 18 : 28
            Layout.rightMargin: hero.narrow ? 18 : 28
            Layout.topMargin: 10
            visible: text !== ""
            text: Room.actionErrorKey ? (I18n.s[Room.actionErrorKey] || I18n.s.errorServer)
                  : Player.state === "error" ? (I18n.s[Player.errorKey] || I18n.s.playerFailed)
                  : Room.ownMusic && Room.joined ? (Room.source ? I18n.s.ownMusicHint : I18n.s.ownMusicEmpty)
                  : Room.sourceIsPlaylist && Room.queue.length === 0 && Room.joined ? I18n.s.musicRoomPlaylistHint
                  : Room.syncKind === "spotify" ? I18n.s.musicRoomSpotifyNote : ""
            color: Room.actionErrorKey || Player.state === "error" ? Theme.c.danger : K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        // The tracks.
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 14
            Layout.leftMargin: hero.narrow ? 6 : 14
            Layout.rightMargin: hero.narrow ? 6 : 14
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            // The last rows fade out above the player bar (and the first under the header when scrolled).
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: listFade
                maskThresholdMin: 0
                maskSpreadAtMin: 1
            }
            readonly property string query: search.text.trim().toLowerCase()
            model: list.query ? hero.rows.filter((row) => ((row.info.title || row.url) + " " + (row.info.author || "") + " " + row.addedBy)
                                                            .toLowerCase().indexOf(list.query) >= 0)
                              : hero.rows
            // The playing track in view when the room opens.
            onCountChanged: if (!positioned && count > 0) { positioned = true; Qt.callLater(() => positionViewAtIndex(Math.max(0, Room.history.length - 1), ListView.Beginning)) }
            property bool positioned: false
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool current: modelData.state === "now"
                readonly property bool canPlay: Room.playerControl && !current && (Room.ownMusic || !Room.queueing)
                width: list.width - 14
                height: 62
                radius: 12
                color: current ? Qt.alpha(K.text, 0.09) : over.hovered ? Qt.alpha(K.text, 0.06) : "transparent"
                opacity: modelData.state === "played" ? 0.55 : 1
                HoverHandler { id: over; cursorShape: row.canPlay ? Qt.PointingHandCursor : Qt.ArrowCursor }
                // A row plays its track (hosts); played ones come back into the queue first.
                TapHandler {
                    onTapped: {
                        if (!row.canPlay) return
                        if (row.modelData.id) Room.playItem(row.modelData.id)
                        else Room.playNow(row.modelData.url)
                    }
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 6
                    spacing: 14
                    // The cover: opens the player (with this track's lyrics when it plays).
                    AbstractButton {
                        implicitWidth: 46; implicitHeight: 46
                        hoverEnabled: true
                        Accessible.name: I18n.s.musicRoomOpenPlayer
                        onClicked: {
                            if (!row.current && row.canPlay) {
                                if (row.modelData.id) Room.playItem(row.modelData.id)
                                else Room.playNow(row.modelData.url)
                            }
                            hero.nowPlayingRequested(false)
                        }
                        background: Rectangle {
                            radius: 7
                            color: Theme.c.selected
                            clip: true
                            Icon { anchors.centerIn: parent; name: "music"; size: 18; color: K.muted; visible: thumb.status !== Image.Ready }
                            Image {
                                id: thumb
                                anchors.fill: parent
                                source: row.modelData.info.cover || ""
                                sourceSize: Qt.size(92, 92)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }
                            Rectangle {
                                anchors.fill: parent
                                visible: row.current || parent.parent.hovered
                                color: Qt.alpha("#000000", 0.45)
                                Icon { anchors.centerIn: parent; size: 20; color: "white"
                                       name: row.current ? (Player.playing ? "wave" : "pause") : "expand" }
                            }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: row.modelData.info.title || Links.host(row.modelData.url) || row.modelData.url
                            color: K.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 15
                            font.weight: row.current ? Font.Bold : Font.Medium
                            elide: Text.ElideRight
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Avatar {
                                visible: hero.mix && row.modelData.addedById !== ""
                                size: 18
                                userId: row.modelData.addedById
                                hasAvatar: true
                                initials: row.modelData.addedBy.slice(0, 1).toUpperCase()
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: [row.modelData.info.author || (row.modelData.info.title ? "" : row.modelData.url),
                                       hero.mix && row.modelData.addedBy ? I18n.s.musicRoomFrom.replace("{name}", row.modelData.addedBy) : ""]
                                      .filter((part) => part !== "").join("  ·  ")
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: text !== ""
                        text: row.current ? (Player.duration > 0 ? hero.clock(Player.duration) : "")
                              : (row.modelData.info.duration || 0) > 0 ? hero.clock(row.modelData.info.duration) : ""
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.features: { "tnum": 1 }
                    }
                    IconButton {
                        visible: row.modelData.id !== "" && (Room.canControl || row.modelData.mine || Room.ownMusic)
                        opacity: over.hovered ? 1 : 0.45
                        flat: true
                        diameter: 34
                        iconName: "more"
                        tip: I18n.s.musicRoomMore
                        onClicked: rowMenu.popup()
                        Menu {
                            id: rowMenu
                            MenuItem { text: Room.ownMusic ? I18n.s.playForMe : I18n.s.queuePlayNow; enabled: row.canPlay; onTriggered: Room.playItem(row.modelData.id) }
                            MenuItem { text: I18n.s.stageOpenSource; onTriggered: Links.openExternal(row.modelData.url) }
                            MenuItem { text: I18n.s.queueRemove; enabled: !Room.queueing && (Room.canControl || row.modelData.mine); onTriggered: Room.removeFromQueue(row.modelData.id) }
                        }
                    }
                }
            }
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                width: parent.width - 60
                horizontalAlignment: Text.AlignHCenter
                visible: list.count === 0
                text: list.query ? I18n.s.musicRoomNothingFound : I18n.s.musicRoomEmpty
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 14
                wrapMode: Text.WordWrap
            }
            // Room under the last row, so it can scroll clear of the fade.
            footer: Item { width: 1; height: 64 }
            ScrollBar.vertical: ScrollBar {}
        }
        Item {
            id: listFade
            visible: false
            width: list.width
            height: list.height
            layer.enabled: true
            readonly property real head: list.contentY > list.originY + 1 ? Math.min(0.08, 28 / Math.max(1, height)) : 0
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: listFade.head > 0 ? "transparent" : "white" }
                    GradientStop { position: Math.max(0.001, listFade.head); color: "white" }
                    GradientStop { position: Math.max(0.002, 1 - Math.min(0.2, 90 / Math.max(1, listFade.height))); color: "white" }
                    GradientStop { position: 1; color: "transparent" }
                }
            }
        }

        // The player bar: what plays, transport with the shared timeline, volume.
        // Glass over the cover, like the header's buttons: no line, no own colour.
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: hero.narrow ? 4 : 8
            Layout.rightMargin: hero.narrow ? 4 : 8
            Layout.topMargin: 6
            implicitHeight: 84
            radius: 18
            color: Qt.alpha(K.text, Theme.dark ? 0.07 : 0.05)
            border.width: 1
            border.color: Qt.alpha(K.text, 0.07)
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 18
                spacing: 16
                // What plays (opens the player).
                AbstractButton {
                    Layout.preferredWidth: hero.narrow ? 170 : 300
                    implicitHeight: 60
                    hoverEnabled: true
                    Accessible.name: I18n.s.musicRoomOpenPlayer
                    onClicked: hero.nowPlayingRequested(false)
                    background: Rectangle { radius: 10; color: parent.hovered ? Qt.alpha(K.text, 0.06) : "transparent" }
                    contentItem: RowLayout {
                        spacing: 12
                        Rectangle {
                            Layout.leftMargin: 4
                            implicitWidth: 52; implicitHeight: 52; radius: 7
                            color: Theme.c.selected
                            clip: true
                            Icon { anchors.centerIn: parent; name: "music"; size: 20; color: K.muted; visible: barArt.status !== Image.Ready }
                            Image {
                                id: barArt
                                anchors.fill: parent
                                source: hero.shared ? hero.cover : ""
                                sourceSize: Qt.size(104, 104)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: hero.shared ? (Room.media.title || Links.host(Room.source)) : I18n.s.musicRoomNothing
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                visible: text !== ""
                                // "Everyone their own": what plays is this person's alone.
                                text: !hero.shared ? (Room.ownMusic && Room.joined ? I18n.s.ownMusicEmpty : "")
                                      : Room.ownMusic ? [I18n.s.playingForMe, Room.media.author || ""].filter((t) => t !== "").join(" · ")
                                      : (Room.media.author || "")
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 14
                        IconButton {
                            flat: true; diameter: 38; iconScale: 0.55
                            iconName: "previous"
                            tip: I18n.s.musicRoomPrevious
                            enabled: Room.playerControl && ((!Room.ownMusic && Room.history.length > 0) || (hero.shared && Player.position > 3))
                            onClicked: Player.position > 3 && hero.shared ? Player.seek(0) : Room.previous()
                        }
                        PlayButton {
                            diameter: 46
                            playing: hero.shared && Player.playing
                            enabled: hero.shared ? Player.state === "ready" : (Room.playerControl && Room.queue.length > 0 && !Room.queueing)
                            Accessible.name: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                            onClicked: hero.shared ? Player.togglePlay() : Room.playNext()
                        }
                        IconButton {
                            flat: true; diameter: 38; iconScale: 0.55
                            iconName: "next"
                            tip: I18n.s.musicRoomNext
                            enabled: Room.playerControl && Room.queue.length > 0 && !Room.queueing
                            onClicked: Room.playNext()
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 620
                        Layout.alignment: Qt.AlignHCenter
                        visible: hero.shared && !hero.narrow
                        spacing: 10
                        Text { textFormat: Text.PlainText; text: hero.clock(Player.position); color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 11; font.features: { "tnum": 1 } }
                        Scrub {
                            Layout.fillWidth: true
                            implicitHeight: 12
                            fill: K.text
                            // Hosts move the shared timeline; members follow it.
                            enabled: Room.playerControl && Player.duration > 0
                            value: Player.duration > 0 ? Player.position / Player.duration : 0
                            onMoved: (v) => Player.seek(v * Player.duration)
                        }
                        Text { textFormat: Text.PlainText; text: Player.duration > 0 ? hero.clock(Player.duration) : "0:00"; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 11; font.features: { "tnum": 1 } }
                    }
                }
                RowLayout {
                    spacing: 4
                    IconButton {
                        flat: true; diameter: 36; iconScale: 0.5
                        iconName: "shuffle"
                        tip: I18n.s.musicRoomMix
                        onClicked: mixDialog.open()
                    }
                    IconButton {
                        flat: true; diameter: 36; iconScale: 0.5
                        iconName: "text"
                        tip: I18n.s.musicRoomLyrics
                        enabled: hero.shared
                        onClicked: hero.nowPlayingRequested(true)
                    }
                    IconButton {
                        flat: true; diameter: 36; iconScale: 0.5
                        iconName: Player.volume === 0 ? "volumeOff" : "volume"
                        tip: I18n.s.playerVolume
                        onClicked: Player.volume = Player.volume === 0 ? 80 : 0
                    }
                    Scrub {
                        visible: !hero.narrow
                        Layout.preferredWidth: 110
                        implicitHeight: 12
                        fill: K.text
                        value: Player.volume / 100
                        onMoved: (v) => Player.volume = Math.round(v * 100)
                    }
                    IconButton {
                        flat: true; diameter: 36; iconScale: 0.5
                        iconName: "expand"
                        tip: I18n.s.musicRoomOpenPlayer
                        onClicked: hero.nowPlayingRequested(false)
                    }
                }
            }
        }
    }

    // A glass button of the header (icon, optional label).
    component GlassButton: AbstractButton {
        id: glassButton
        property string iconName
        property string tip
        property bool on: false
        implicitHeight: 44
        implicitWidth: text ? glassRow.implicitWidth + 30 : 44
        hoverEnabled: true
        opacity: enabled ? 1 : 0.5
        ToolTip.visible: hovered && tip !== ""
        ToolTip.delay: 500
        ToolTip.text: tip
        Accessible.name: text || tip
        background: Rectangle {
            radius: 10
            color: glassButton.on ? Qt.alpha(K.text, 0.2) : glassButton.hovered ? hero.glassHover : hero.glass
            border.width: glassButton.visualFocus ? 2 : 0
            border.color: Theme.c.focusRing
        }
        contentItem: Item {
            RowLayout {
                id: glassRow
                anchors.centerIn: parent
                spacing: 8
                Icon { name: glassButton.iconName; size: 17; color: K.text }
                Text { textFormat: Text.PlainText; visible: glassButton.text !== ""; text: glassButton.text; color: K.text
                       font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold }
            }
        }
    }

    // Opens the mix or Add music window (the room player's shuffle; development captures).
    function captureDialog(name) { if (name === "mix") mixDialog.open(); else addDialog.open() }

    MixDialog { id: mixDialog; contributors: hero.contributors; details: hero.details }
    AddMusicDialog { id: addDialog }
}
