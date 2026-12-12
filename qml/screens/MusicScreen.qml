import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The music library as playlists (design spec: docs/Features/Native Music
// Player.md). The shelves as square cover cards ("Music for right now"),
// then the chosen shelf as a playlist: a soft glow of
// its cover behind the header, the cover, title, artists, a count / length
// pill, Play all and Shuffle; search, Add to queue and sort on the right;
// the tracks in one panel. A row plays in the app's own player.
Item {
    id: page
    signal navigate(string name, string id)
    readonly property int side: width < 760 ? 16 : K.gutter
    readonly property bool narrow: width < 980
    readonly property var providers: ({ spotify: "Spotify", youtube: "YouTube", soundcloud: "SoundCloud",
                                        apple: "Apple Music", tiktok: "TikTok" })
    readonly property var shelf: Music.shelves.find(s => s.id === Music.shelf) || ({})
    /** "rank", "title" or "artist". */
    property string sortMode: "rank"
    readonly property var shown: {
        const list = Music.tracks.slice()
        const key = sortMode === "title" ? "title" : sortMode === "artist" ? "artists" : ""
        if (key)
            list.sort((a, b) => String(a[key]).localeCompare(String(b[key])))
        return list
    }
    readonly property var playable: shown.filter(t => Tune.kindOf(t.url) !== "")
    readonly property int totalSeconds: Music.tracks.reduce((sum, t) => sum + (t.duration || 0), 0)
    readonly property string art: (Music.tracks.find(t => t.cover) || {}).cover || ""
    /** The adaptive background (Main): what plays, else this shelf's first cover. */
    readonly property string ambientArt: Tune.current && Tune.current.cover ? Tune.current.cover : art
    readonly property var leadArtists: {
        const seen = []
        for (const t of Music.tracks)
            for (const name of String(t.artists).split(", "))
                if (name && seen.indexOf(name) < 0 && seen.length < 4) seen.push(name)
        return seen
    }

    function shelfLabel(s) {
        if (s.id === "all-time") return I18n.s.musicShelfAllTime
        if (s.id === "popular") return I18n.s.musicShelfPopular
        if (s.id === "trending") return I18n.s.musicShelfTrending
        if (s.provider === "youtube") return I18n.s.musicShelfYoutube
        return I18n.s.musicShelfChart.replace("{provider}", providers[s.provider] || s.provider)
    }
    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0") }
    function length(total) {
        return I18n.s.tuneLength.replace("{m}", Math.floor(total / 60)).replace("{s}", total % 60)
    }
    function playFrom(track) {
        Tune.playList(page.playable, page.playable.findIndex(t => t.url === track.url), false)
    }

    /** Open music rooms, the most recent first (as on Home). */
    readonly property var musicRooms: Rooms.total >= 0 ? Rooms.roomsOfFormat("music", 20) : []

    Component.onCompleted: { Music.reload(); if (Rooms.total === 0) Rooms.reload() }
    Connections {
        target: Music
        function onOpenRoom(roomId) { page.navigate("room", roomId) }
    }

    // A soft glow of the cover behind the header, fading into the page.
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 520
        // Softer in light themes, so the dark text over it stays readable.
        opacity: glowArt.status === Image.Ready ? (Theme.dark ? 0.55 : 0.22) : 0
        Behavior on opacity { NumberAnimation { duration: K.slow } }
        Image {
            id: glowArt
            anchors.fill: parent
            source: page.art
            sourceSize: Qt.size(160, 160)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: false
        }
        // Fades out downwards through a mask, so it has no edge.
        Rectangle {
            id: glowMask
            anchors.fill: parent
            visible: false
            layer.enabled: true
            gradient: Gradient {
                GradientStop { position: 0; color: "white" }
                GradientStop { position: 0.55; color: Qt.alpha("white", 0.6) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        MultiEffect {
            anchors.fill: parent
            source: glowArt
            blurEnabled: true
            blur: 1
            blurMax: 64
            saturation: -0.2
            brightness: -0.3
            maskEnabled: true
            maskSource: glowMask
            maskThresholdMin: 0
            maskSpreadAtMin: 1
        }
    }

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: page.side
        anchors.rightMargin: page.side
        clip: true
        model: page.shown
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        bottomMargin: 120
        // A vertical wheel turn over the rooms row scrolls the page (HRow).
        function wheel(event) {
            const delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y * 1.15
            const max = originY + Math.max(0, contentHeight - height)
            contentY = Math.max(originY, Math.min(max, contentY - delta))
        }

        header: ColumnLayout {
            width: list.width
            spacing: 0
            // The shelves load after the first layout: keep the page at its top
            // while the header is in view (otherwise the cards start cut off).
            onImplicitHeightChanged: if (list.contentY < 0 && !list.moving) Qt.callLater(list.positionViewAtBeginning)

            // Open music rooms first: listening together is what this page is
            // for; the collections follow.
            Text {
                textFormat: Text.PlainText
                Layout.topMargin: 16
                text: I18n.s.musicRoomsOpen
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.ExtraBold
                Accessible.role: Accessible.Heading
            }
            Text {
                textFormat: Text.PlainText
                Layout.topMargin: 8
                visible: page.musicRooms.length === 0
                text: Rooms.loading ? I18n.s.loading : I18n.s.musicRoomsNone
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
            HRow {
                visible: page.musicRooms.length > 0
                page: list
                Layout.fillWidth: true
                Layout.topMargin: 16
                Layout.preferredHeight: 150 + 58 + 10
                model: page.musicRooms
                delegate: RoomCard {
                    required property var modelData
                    required property int index
                    tile: 150
                    order: index
                    roomId: modelData.roomId
                    name: modelData.name
                    description: modelData.description
                    format: modelData.format
                    visibility: modelData.visibility
                    art: modelData.art
                    fandomId: modelData.fandomId || ""
                    url: modelData.url || ""
                    created: modelData.createdAt ?? null
                    onClicked: page.navigate("room", roomId)
                }
            }

            // The shelves: which playlist to show, as square cover cards.
            Text {
                textFormat: Text.PlainText
                Layout.topMargin: 16
                text: I18n.s.musicShelvesTitle
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.ExtraBold
                Accessible.role: Accessible.Heading
            }
            Flickable {
                Layout.fillWidth: true
                Layout.topMargin: 16
                implicitHeight: shelfRow.implicitHeight
                contentWidth: shelfRow.implicitWidth
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick
                Row {
                    id: shelfRow
                    spacing: 20
                    Repeater {
                        model: Music.shelves
                        delegate: AbstractButton {
                            id: shelfCard
                            required property var modelData
                            readonly property bool on: modelData.id === Music.shelf
                            width: page.narrow ? 132 : 160
                            height: width + 64
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            Accessible.role: Accessible.PageTab
                            Accessible.name: page.shelfLabel(modelData)
                            Accessible.selected: on
                            onClicked: { Music.shelf = modelData.id; page.sortMode = "rank" }
                            contentItem: Column {
                                spacing: 10
                                Item {
                                    width: shelfCard.width
                                    height: width
                                    Rectangle {
                                        id: shelfArt
                                        anchors.fill: parent
                                        radius: K.rCard
                                        color: K.raised
                                        layer.enabled: true
                                        layer.effect: MultiEffect {
                                            maskEnabled: true
                                            maskSource: shelfMask
                                            maskThresholdMin: 0.5
                                            maskSpreadAtMin: 1
                                        }
                                        Image {
                                            anchors.fill: parent
                                            source: shelfCard.modelData.cover || ""
                                            sourceSize: Qt.size(320, 320)
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                        }
                                        Icon {
                                            visible: !shelfCard.modelData.cover
                                            anchors.centerIn: parent
                                            name: "music"
                                            size: 36
                                            color: K.muted
                                        }
                                    }
                                    Rectangle {
                                        id: shelfMask
                                        anchors.fill: parent
                                        radius: K.rCard
                                        visible: false
                                        layer.enabled: true
                                    }
                                    // Hover: a light veil. The open shelf: an accent ring inside
                                    // the cover (nothing outside the card's bounds).
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: K.rCard
                                        color: shelfCard.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                                        border.width: shelfCard.on || shelfCard.visualFocus ? 3 : 0
                                        border.color: shelfCard.visualFocus ? Theme.c.focusRing : Theme.c.accent
                                    }
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    width: shelfCard.width
                                    text: page.shelfLabel(shelfCard.modelData)
                                    color: K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 15
                                    font.weight: Font.Bold
                                    elide: Text.ElideRight
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    width: shelfCard.width
                                    text: I18n.s.tuneTracks.replace("{n}", shelfCard.modelData.count || 0)
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }
                            }
                            background: Item {}
                        }
                    }
                }
            }

            // Playlist header.
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 32
                spacing: 28
                Rectangle {
                    id: cover
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: page.narrow ? 140 : 200
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: 14
                    color: Theme.c.selected
                    clip: true
                    layer.enabled: true
                    Image {
                        anchors.fill: parent
                        source: page.art
                        sourceSize: Qt.size(640, 640)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        smooth: true
                        mipmap: true
                    }
                    Icon { visible: !page.art; anchors.centerIn: parent; name: "music"; size: 48; color: Theme.c.accent }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: page.shelfLabel(page.shelf)
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: page.narrow ? 28 : 36
                        font.weight: Font.ExtraBold
                        font.letterSpacing: -0.4
                        elide: Text.ElideRight
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: page.leadArtists.length > 0
                        text: page.leadArtists.join(", ")
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: page.narrow ? 16 : 21
                        elide: Text.ElideRight
                    }
                    // Count and length.
                    RowLayout {
                        spacing: 12
                        Rectangle {
                            implicitHeight: 36
                            implicitWidth: meta.implicitWidth + 28
                            radius: 9
                            color: K.glass
                            Row {
                                id: meta
                                anchors.centerIn: parent
                                spacing: 9
                                Icon { name: "music"; size: 16; color: K.text; anchors.verticalCenter: parent.verticalCenter }
                                Text {
                                    textFormat: Text.PlainText
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: I18n.s.tuneTracks.replace("{n}", Music.tracks.length)
                                          + (page.totalSeconds > 0 ? "  ·  " + page.length(page.totalSeconds) : "")
                                    color: K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                        Text {
                            textFormat: Text.PlainText
                            visible: !!page.shelf.checked
                            text: I18n.s.musicChecked.replace("{date}", page.shelf.checked || "")
                                  + (page.shelf.stale === true ? "  ·  " + I18n.s.musicStale : "")
                            color: page.shelf.stale === true ? Theme.c.warning : K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                        }
                    }
                    // Actions: play and shuffle on the left; search, queue and sort on the right.
                    Flow {
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        spacing: 12
                        KButton {
                            corner: 10
                            kind: "primary"
                            iconName: "play"
                            text: I18n.s.tunePlayAll
                            enabled: page.playable.length > 0 && Tune.available
                            onClicked: Tune.playList(page.playable, 0, false)
                        }
                        IconButton {
                            diameter: 46
                            corner: 10
                            iconName: "shuffle"
                            iconScale: 0.42
                            tip: I18n.s.tuneShuffle
                            enabled: page.playable.length > 0 && Tune.available
                            onClicked: Tune.playList(page.playable, -1, true)
                        }
                        Item { width: page.narrow ? 0 : Math.max(0, list.width - cover.width - 30 - 760); height: 1 }
                        KTextField {
                            width: Math.min(300, list.width - 40)
                            iconName: "search"
                            placeholderText: I18n.s.tuneSearchPlaylist
                            text: Music.query
                            onTextEdited: Music.query = text
                        }
                        KButton {
                            corner: 10
                            kind: "ghost"
                            iconName: "plus"
                            text: I18n.s.tuneAddToQueue
                            enabled: page.playable.length > 0 && Tune.available
                            onClicked: Tune.enqueue(page.playable)
                        }
                        IconButton {
                            diameter: 46
                            corner: 10
                            iconName: "sort"
                            iconScale: 0.42
                            active: page.sortMode !== "rank"
                            tip: page.sortMode === "rank" ? I18n.s.tuneSortRank
                                 : page.sortMode === "title" ? I18n.s.tuneSortTitle : I18n.s.tuneSortArtist
                            onClicked: page.sortMode = page.sortMode === "rank" ? "title"
                                                     : page.sortMode === "title" ? "artist" : "rank"
                        }
                    }
                }
            }

            Text {
                textFormat: Text.PlainText
                Layout.topMargin: 12
                visible: Music.errorKey !== ""
                text: I18n.s[Music.errorKey] || I18n.s.errorServer
                color: Theme.c.danger
                font.family: Theme.fontFamily
            }
            Text {
                textFormat: Text.PlainText
                Layout.topMargin: 12
                visible: !Tune.available
                Layout.fillWidth: true
                text: I18n.s.tuneUnavailable
                color: Theme.c.warning
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            BusyIndicator { visible: Music.loading && Music.tracks.length === 0; running: visible && !K.still }
            Text {
                textFormat: Text.PlainText
                Layout.topMargin: 12
                visible: !Music.loading && Music.tracks.length === 0 && Music.errorKey === ""
                text: I18n.s.musicEmpty
                color: K.muted
                font.family: Theme.fontFamily
            }
            // The top of the track panel.
            Item {
                Layout.fillWidth: true
                Layout.topMargin: 30
                visible: Music.tracks.length > 0
                implicitHeight: 14
                clip: true
                Rectangle { width: parent.width; height: 40; radius: 18; color: K.glass }
            }
        }

        // The tracks sit in one panel: each row paints its slice of it.
        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            readonly property bool canPlay: Tune.available && Tune.kindOf(modelData.url) !== ""
            readonly property bool isCurrent: Tune.current.url === modelData.url
            readonly property bool last: index === ListView.view.count - 1
            width: ListView.view.width
            height: 88 + (last ? 14 : 0)
            color: last ? "transparent" : K.glass
            Item {
                visible: row.last
                anchors.fill: parent
                clip: true
                // Shifted up so only its bottom corners are rounded.
                Rectangle { width: parent.width; height: parent.height + 20; y: -20; radius: 18; color: K.glass }
            }

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                anchors.bottomMargin: row.last ? 14 : 0
                radius: 12
                color: row.isCurrent ? Qt.alpha(Theme.c.accent, 0.10) : hover.hovered ? Qt.alpha(K.text, 0.05) : "transparent"
            }
            HoverHandler { id: hover }
            TapHandler {
                enabled: row.canPlay
                onTapped: page.playFrom(row.modelData)
            }
            ToolTip.visible: hover.hovered && !row.canPlay
            ToolTip.delay: 600
            ToolTip.text: I18n.s.tuneNoPlayer.replace("{provider}", page.providers[row.modelData.kind] || row.modelData.kind)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 16
                anchors.bottomMargin: row.last ? 14 : 0
                spacing: 18
                Rectangle {
                    implicitWidth: 64; implicitHeight: 64; radius: 9
                    color: Theme.c.selected
                    clip: true
                    layer.enabled: true
                    Icon { anchors.centerIn: parent; name: "music"; size: 22; color: Theme.c.accent; visible: art.status !== Image.Ready }
                    Image {
                        id: art
                        anchors.fill: parent
                        source: row.modelData.cover
                        sourceSize: Qt.size(192, 192)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        mipmap: true
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: row.canPlay && (hover.hovered || row.isCurrent)
                        color: Qt.alpha("#000000", 0.45)
                        Icon {
                            anchors.centerIn: parent
                            name: row.isCurrent && Tune.playing ? "wave" : "play"
                            size: 22
                            color: "white"
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: row.modelData.title
                        color: row.isCurrent ? Theme.c.accent : row.canPlay ? K.text : K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 18
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: row.modelData.artists
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        elide: Text.ElideRight
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    visible: row.modelData.duration > 0
                    text: page.clock(row.modelData.duration)
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                }
                IconButton {
                    flat: true
                    diameter: 40
                    iconName: "more"
                    iconScale: 0.6
                    tip: I18n.s.tuneMore
                    onClicked: menu.popup()
                }
                Menu {
                    id: menu
                    MenuItem {
                        text: I18n.s.tunePlayNext
                        enabled: row.canPlay
                        onTriggered: Tune.playNext(row.modelData)
                    }
                    MenuItem {
                        text: I18n.s.tuneAddToQueue
                        enabled: row.canPlay
                        onTriggered: Tune.enqueue([row.modelData])
                    }
                    MenuItem {
                        text: Music.roomTakesTracks ? I18n.s.musicListenHere : I18n.s.musicListen
                        enabled: Account.signedIn && !Music.busy
                        onTriggered: Music.listen(row.modelData.url, row.modelData.title)
                    }
                    MenuItem {
                        text: I18n.s.tuneOpenSource
                        onTriggered: Links.openExternal(row.modelData.url)
                    }
                }
            }
        }
    }
}
