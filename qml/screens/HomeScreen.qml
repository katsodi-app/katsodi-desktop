import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Home: the hero (a greeting by time of day with the headline, create, search),
// the services that play together, then filter chips (all, rooms, music,
// fandoms), a quick-access grid of what this person keeps, and shelves:
// for you, open now, watching and listening together, music collections,
// fandoms of each category, "browse all", drafts, Discord.
Scroller {
    id: home
    signal navigate(string name, string id)
    signal createRequested()
    /** Typing in the home screen's search field: the full search takes over. */
    signal searchRequested(string text)
    readonly property int side: width < 760 ? 20 : K.gutter
    /** Which shelves show: "" (all), "rooms", "music" or "fandoms". */
    property string filter: ""
    readonly property bool showRooms: filter === "" || filter === "rooms"
    readonly property bool showMusic: filter === "" || filter === "music"
    readonly property bool showFandoms: filter === "" || filter === "fandoms"
    contentHeight: column.implicitHeight + 64

    Component.onCompleted: {
        Rooms.reloadForYou(I18n.locale)
        if (Music.shelves.length === 0)
            Music.reload()
    }
    Connections {
        target: I18n
        function onChanged() { Rooms.reloadForYou(I18n.locale) }
    }

    readonly property var categories: ["cinema", "anime", "games", "music", "books", "sport"]
    readonly property var catLabels: ({ cinema: I18n.s.catCinema, anime: I18n.s.catAnime, games: I18n.s.catGames,
                                        music: I18n.s.catMusic, books: I18n.s.catBooks, sport: I18n.s.catSport })
    // Each category's tile in "Browse all", and the icon on it.
    readonly property var catTones: ({ cinema: "#c2410c", anime: "#db2777", games: "#7c3aed",
                                       music: "#059669", books: "#b45309", sport: "#2563eb" })
    readonly property var providers: ({ spotify: "Spotify", youtube: "YouTube", soundcloud: "SoundCloud",
                                        deezer: "Deezer", apple: "Apple Music", yandex: "Yandex Music" })

    // The greeting follows the local clock; refreshed every few minutes.
    property int hour: new Date().getHours()
    Timer { interval: 300000; running: true; repeat: true; onTriggered: home.hour = new Date().getHours() }
    readonly property string greeting: hour < 5 ? I18n.s.homeNight : hour < 12 ? I18n.s.homeMorning
                                     : hour < 18 ? I18n.s.homeAfternoon : hour < 23 ? I18n.s.homeEvening : I18n.s.homeNight

    // Why a room is in "For you", in the reader's language (as on Rooms).
    function reasonText(item) {
        let text = I18n.s[item.reasonKey] || I18n.s.recoPopular
        const values = item.reasonValues || {}
        for (const key in values) {
            let value = values[key]
            if (key === "fandom" && item.fandomId) value = Fandoms.nameOf(item.fandomId) || value
            if (key === "category") value = catLabels[value] || value
            text = text.replace("{" + key + "}", value)
        }
        return text
    }
    function shelfLabel(s) {
        if (s.id === "all-time") return I18n.s.musicShelfAllTime
        if (s.id === "popular") return I18n.s.musicShelfPopular
        if (s.id === "trending") return I18n.s.musicShelfTrending
        if (s.provider === "youtube") return I18n.s.musicShelfYoutube
        return I18n.s.musicShelfChart.replace("{provider}", providers[s.provider] || s.provider)
    }
    function initialsOf(name) {
        const words = String(name || "").trim().split(/\s+/).filter(w => w.length > 0)
        return words.length === 0 ? "K" : (words[0][0] + (words.length > 1 ? words[1][0] : "")).toUpperCase()
    }

    // Rooms from the loaded list (`Rooms.total` re-evaluates them when it loads).
    readonly property var openRooms: Rooms.total >= 0 ? Rooms.roomsOfFormat("", 20) : []
    readonly property var videoRooms: Rooms.total >= 0 ? Rooms.roomsOfFormat("video", 20) : []
    readonly property var musicRooms: Rooms.total >= 0 ? Rooms.roomsOfFormat("music", 20) : []
    // Quick access: saved rooms and followed fandoms first, then rooms open now; eight at most.
    readonly property var quick: {
        Library.version
        Rooms.total
        const out = []
        const seen = {}
        const push = (tile) => { if (out.length < 8 && !seen[tile.kind + tile.id]) { seen[tile.kind + tile.id] = true; out.push(tile) } }
        for (const room of Rooms.roomsOfFormat("", 8, Library.savedIds()))
            push({ kind: "room", id: room.roomId, name: room.name, fandomId: room.fandomId, format: room.format })
        for (const fandom of Fandoms.ofCategory("", 8, Library.followedIds()))
            push({ kind: "fandom", id: fandom.fandomId, name: fandom.name, art: fandom.art, initials: fandom.initials })
        for (const room of openRooms)
            push({ kind: "room", id: room.roomId, name: room.name, fandomId: room.fandomId, format: room.format })
        return out
    }

    // The feed, last on the page: rooms past the "For you" shelf and those
    // open now, tracks from every collection in turns, fandoms near the ones
    // followed (or any, for someone who follows none). Mixed room, track,
    // fandom, track; a kind that runs out leaves the rest. Each item once.
    readonly property var feed: {
        Library.version
        Music.shelves // re-evaluates when the library loads
        const rooms = []
        const seenRoom = {}
        if (showRooms) {
            for (const item of Rooms.forYou.slice(10)) {
                seenRoom[item.roomId] = true
                rooms.push({ kind: "room", item: item, reason: reasonText(item) })
            }
            for (const item of Rooms.forYou.slice(0, 10)) seenRoom[item.roomId] = true
            for (const room of (Rooms.total >= 0 ? Rooms.roomsOfFormat("", 60) : []).slice(20))
                if (!seenRoom[room.roomId]) rooms.push({ kind: "room", item: room, reason: I18n.s.recoPopular })
        }
        const tracks = showMusic ? Music.feedTracks(60).map(t => ({ kind: "track", item: t,
            reason: shelfLabel({ id: t.shelf, provider: String(t.shelf).replace(/^chart-/, "") }) })) : []
        const fandoms = []
        if (showFandoms) {
            const followed = Library.followedIds()
            const cats = []
            for (const f of Fandoms.ofCategory("", 150, followed))
                if (cats.indexOf(f.category) < 0) cats.push(f.category)
            // Past the twenty each category shelf above already shows.
            const lists = (cats.length > 0 ? cats : categories).map(c => Fandoms.ofCategory(c, 60).slice(20)
                .filter(f => followed.indexOf(f.fandomId) < 0))
            for (let i = 0; i < 60; ++i)
                for (const list of lists)
                    if (i < list.length) fandoms.push({ kind: "fandom", item: list[i],
                        reason: (cats.length > 0 ? I18n.s.homeFeedFandom : I18n.s.homeFeedFandomNew)
                                .replace("{category}", catLabels[list[i].category] || list[i].category) })
        }
        const out = []
        const lanes = [rooms, tracks, fandoms, tracks]
        const at = new Map([[rooms, 0], [tracks, 0], [fandoms, 0]])
        while (out.length < 180) {
            let added = false
            for (const lane of lanes) {
                const i = at.get(lane)
                if (i < lane.length) { out.push(lane[i]); at.set(lane, i + 1); added = true }
            }
            if (!added) break
        }
        return out
    }
    /** Scrolls to the feed (development capture "feed"). */
    function showFeed() { contentY = Math.max(0, Math.min(feedTitle.y - 12, contentHeight - height)) }
    /** How much of the feed shows; grows by a page near the bottom. */
    property int feedShown: 12
    onFilterChanged: feedShown = 12
    onContentYChanged: moreFeed()
    onContentHeightChanged: moreFeed()
    function moreFeed() {
        if (feedShown < feed.length && contentY + height > contentHeight - 900)
            feedShown = Math.min(feed.length, feedShown + 12)
    }

    // Inline components get the screen through `host` (they do not see its id).
    component Shelf: SectionTitle {
        property Flickable host: null
        Layout.fillWidth: true
        Layout.topMargin: 20
        Layout.leftMargin: host ? host.side : 0
        Layout.rightMargin: host ? host.side : 0
    }
    component RoomShelf: HRow {
        id: roomShelf
        property Flickable host: null
        Layout.fillWidth: true
        Layout.preferredHeight: 150 + 58 + 10
        Layout.leftMargin: host ? host.side : 0
        page: host
        property bool reasons: false
        delegate: RoomCard {
            required property var modelData
            required property int index
            tile: 150
            order: index
            roomId: modelData.roomId
            name: modelData.name
            description: modelData.description
            subtitle: roomShelf.reasons && roomShelf.host ? roomShelf.host.reasonText(modelData) : ""
            format: modelData.format
            visibility: modelData.visibility
            art: modelData.art
            fandomId: modelData.fandomId || ""
            url: modelData.url || ""
            created: modelData.createdAt ?? null
            onClicked: if (roomShelf.host) roomShelf.host.navigate("room", roomId)
        }
    }

    ColumnLayout {
        id: column
        width: home.width
        spacing: 12

        // The hero: the greeting and the headline on one line, then "create"
        // and the search field in one row.
        PageHero {
            Layout.fillWidth: true
            Layout.leftMargin: home.side
            Layout.rightMargin: home.side
            Layout.topMargin: 8
            title: home.greeting + ", " + I18n.s.homeDisplay
            accent: I18n.s.homeAccent
            KButton {
                kind: "accent"
                text: I18n.s.homeCreate
                iconName: "plus"
                Layout.preferredWidth: Math.max(implicitWidth, 200)
                onClicked: home.createRequested()
            }
            // Search, in plain sight: the first letter opens the full search
            // (videos, rooms, fandoms) with what was typed.
            AbstractButton {
                id: searchBar
                Layout.fillWidth: true
                Layout.maximumWidth: 640
                implicitHeight: K.hControl
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.name: I18n.s.searchPlaceholder
                onClicked: { homeField.forceActiveFocus(); home.searchRequested("") }
                background: Rectangle {
                    radius: K.rSmall
                    color: K.raised
                    border.width: homeField.activeFocus ? 2 : 1
                    border.color: homeField.activeFocus ? Theme.c.focusRing : (searchBar.hovered ? K.line : K.hairline)
                }
                contentItem: RowLayout {
                    spacing: 8
                    Icon { Layout.leftMargin: 13; name: "search"; size: 16; color: K.muted }
                    TextField {
                        id: homeField
                        Layout.fillWidth: true
                        background: null
                        leftPadding: 0
                        color: K.text
                        placeholderText: I18n.s.searchPlaceholder
                        placeholderTextColor: K.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        maximumLength: 120
                        onTextEdited: {
                            const typed = text
                            text = ""
                            home.searchRequested(typed)
                        }
                        Keys.onReturnPressed: home.searchRequested(text)
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.rightMargin: 12
                        text: "Ctrl K"
                        color: K.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
            }
        }

        // What plays together, in four small groups of logos.
        ServiceStrip {
            Layout.fillWidth: true
            Layout.leftMargin: home.side - 8
            Layout.rightMargin: home.side
            Layout.topMargin: 12
            onPicked: (service) => service === "spotify" || service === "soundcloud"
                                   ? home.navigate("music", "") : home.createRequested()
        }

        Item { implicitHeight: 12 }

        // Which shelves to show.
        Segmented {
            Layout.leftMargin: home.side
            Layout.topMargin: 24
            model: [{ value: "", label: I18n.s.searchAll },
                    { value: "rooms", label: I18n.s.searchTabRooms },
                    { value: "music", label: I18n.s.filterMusic },
                    { value: "fandoms", label: I18n.s.searchTabFandoms }]
            current: home.filter
            onSelected: (value) => home.filter = value
        }

        // Quick access: two to four columns of small tiles.
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: home.side
            Layout.rightMargin: home.side
            Layout.topMargin: 8
            visible: home.filter === "" && home.quick.length > 0
            columns: home.width < 760 ? 2 : home.width < 1180 ? 3 : 4
            columnSpacing: 12
            rowSpacing: 12
            Repeater {
                model: home.quick
                delegate: AbstractButton {
                    id: quickTile
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    implicitHeight: 64
                    hoverEnabled: true
                    Accessible.name: modelData.name
                    onClicked: home.navigate(modelData.kind, modelData.id)
                    background: Rectangle {
                        radius: K.rSmall
                        color: quickTile.hovered ? K.hover : K.raised
                        border.width: quickTile.visualFocus ? 2 : 0
                        border.color: Theme.c.focusRing
                        Behavior on color { ColorAnimation { duration: K.fast } }
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        Poster {
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 64
                            radius: K.rSmall
                            art: quickTile.modelData.kind === "fandom" ? (quickTile.modelData.art || "")
                                 : (quickTile.modelData.fandomId ? Fandoms.artOf(quickTile.modelData.fandomId) : "")
                            initials: quickTile.modelData.initials || home.initialsOf(quickTile.modelData.name)
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: quickTile.modelData.name
                            color: K.text
                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.Bold
                        }
                        Icon {
                            Layout.rightMargin: 14
                            name: quickTile.modelData.kind === "fandom" ? "fandoms"
                                  : quickTile.modelData.format === "music" ? "music" : "rooms"
                            size: 16
                            color: K.muted
                        }
                    }
                }
            }
        }

        // For you: the same picks as on Rooms, with the reason under each card.
        Shelf {
            host: home
            visible: home.showRooms && Rooms.forYou.length > 0
            iconName: "flame"
            title: I18n.s.forYou
            action: I18n.s.homeRoomsAll
            onActivated: home.navigate("rooms", "")
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.leftMargin: home.side
            Layout.rightMargin: home.side
            visible: home.showRooms && Rooms.forYou.length > 0
            text: I18n.s.forYouHint
            color: K.muted
            wrapMode: Text.Wrap
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
        RoomShelf {
            host: home
            visible: home.showRooms && Rooms.forYou.length > 0
            reasons: true
            model: Rooms.forYou.slice(0, 10)
        }

        Shelf {

            host: home
            visible: home.filter === ""
            iconName: "rooms"
            title: I18n.s.homeRooms
            action: I18n.s.homeRoomsAll
            onActivated: home.navigate("rooms", "")
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: home.side
            visible: home.filter === "" && !Rooms.loading && home.openRooms.length === 0
            text: Rooms.errorKey ? (I18n.s[Rooms.errorKey] || I18n.s.errorServer) : I18n.s.roomsEmpty
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
        RoomShelf {
            host: home
            visible: home.filter === "" && home.openRooms.length > 0
            model: home.openRooms
        }

        Shelf {

            host: home
            visible: home.showRooms && home.videoRooms.length > 0 && (home.filter === "rooms" || home.musicRooms.length > 0)
            iconName: "rooms"
            title: I18n.s.homeVideoRooms
            action: I18n.s.homeRoomsAll
            onActivated: { Rooms.format = "video"; home.navigate("rooms", "") }
        }
        RoomShelf {
            host: home
            visible: home.showRooms && home.videoRooms.length > 0 && (home.filter === "rooms" || home.musicRooms.length > 0)
            model: home.videoRooms
        }

        Shelf {

            host: home
            visible: (home.showRooms || home.showMusic) && home.musicRooms.length > 0
            iconName: "music"
            title: I18n.s.homeMusicRooms
            action: I18n.s.homeRoomsAll
            onActivated: { Rooms.format = "music"; home.navigate("rooms", "") }
        }
        RoomShelf {
            host: home
            visible: (home.showRooms || home.showMusic) && home.musicRooms.length > 0
            model: home.musicRooms
        }

        // Music collections: a cover opens Music on that collection.
        Shelf {
            host: home
            visible: home.showMusic && Music.shelves.length > 0
            iconName: "music"
            title: I18n.s.homeMusicShelves
            action: I18n.s.navMusic
            onActivated: home.navigate("music", "")
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 160 + 56
            Layout.leftMargin: home.side
            visible: home.showMusic && Music.shelves.length > 0
            page: home
            model: Music.shelves
            delegate: AbstractButton {
                id: shelfCard
                required property var modelData
                width: 160
                height: 160 + 56
                hoverEnabled: true
                Accessible.name: home.shelfLabel(modelData)
                onClicked: { Music.shelf = modelData.id; home.navigate("music", "") }
                contentItem: Column {
                    spacing: 10
                    Rectangle {
                        width: shelfCard.width
                        height: width
                        radius: K.rCard
                        color: K.raised
                        clip: true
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
                        Rectangle {
                            anchors.fill: parent
                            radius: K.rCard
                            color: shelfCard.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                            border.width: shelfCard.visualFocus ? 3 : 0
                            border.color: Theme.c.focusRing
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: shelfCard.width
                        text: home.shelfLabel(shelfCard.modelData)
                        color: K.text
                        elide: Text.ElideRight
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.Bold
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: shelfCard.width
                        text: String(shelfCard.modelData.count || 0)
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                }
            }
        }

        // Fandoms, one row per category.
        Repeater {
            model: home.showFandoms ? home.categories : []
            delegate: ColumnLayout {
                id: catRow
                required property string modelData
                readonly property var fandoms: Fandoms.ofCategory(modelData, 20)
                Layout.fillWidth: true
                spacing: 12
                visible: fandoms.length > 0
                Shelf {
                    host: home
                    iconName: "fandoms"
                    title: I18n.s.homeCategoryRow.replace("%1", home.catLabels[catRow.modelData] || catRow.modelData)
                    action: I18n.s.homeFandomsAll
                    onActivated: { Fandoms.category = catRow.modelData; home.navigate("fandoms", "") }
                }
                HRow {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 270
                    Layout.leftMargin: home.side
                    page: home
                    model: catRow.fandoms
                    delegate: FandomCard {
                        required property var modelData
                        required property int index
                        onOpenRequested: (id) => home.navigate("fandom", id)
                        tile: 140
                        order: index
                        fandomId: modelData.fandomId
                        name: modelData.name
                        category: modelData.category
                        art: modelData.art || ""
                        initials: modelData.initials
                    }
                }
            }
        }

        // Browse all: one coloured tile per category.
        Shelf {
            host: home
            visible: home.showFandoms
            iconName: "fandoms"
            title: I18n.s.homeBrowseAll
            action: I18n.s.homeFandomsAll
            onActivated: home.navigate("fandoms", "")
        }
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: home.side
            Layout.rightMargin: home.side
            visible: home.showFandoms
            columns: home.width < 760 ? 2 : 3
            columnSpacing: 14
            rowSpacing: 14
            Repeater {
                model: home.categories
                delegate: AbstractButton {
                    id: catTile
                    required property string modelData
                    readonly property var sample: Fandoms.ofCategory(modelData, 1)
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    implicitHeight: 112
                    hoverEnabled: true
                    Accessible.name: home.catLabels[modelData] || modelData
                    onClicked: { Fandoms.category = modelData; home.navigate("fandoms", "") }
                    background: Rectangle {
                        radius: K.rCard
                        color: home.catTones[catTile.modelData] || Theme.c.accent
                        clip: true
                        // A tilted poster of the category's first fandom, Spotify-style.
                        Poster {
                            visible: catTile.sample.length > 0
                            width: 70
                            height: 96
                            x: parent.width - 62
                            y: 26
                            rotation: 24
                            radius: 8
                            art: catTile.sample.length > 0 ? (catTile.sample[0].art || "") : ""
                            initials: catTile.sample.length > 0 ? catTile.sample[0].initials : "K"
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: K.rCard
                            color: catTile.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"
                            border.width: catTile.visualFocus ? 3 : 0
                            border.color: Theme.c.focusRing
                        }
                    }
                    contentItem: Item {
                        Text {
                            textFormat: Text.PlainText
                            x: 16
                            y: 14
                            width: catTile.width - 96
                            text: home.catLabels[catTile.modelData] || catTile.modelData
                            color: "#ffffff"
                            wrapMode: Text.Wrap
                            font.family: Theme.fontFamily
                            font.pixelSize: 20
                            font.weight: Font.ExtraBold
                        }
                    }
                }
            }
        }

        Shelf {

            host: home
            visible: home.filter === "" && Library.count > 0
            iconName: "library"
            title: I18n.s.homeDrafts
            action: I18n.s.navLibrary
            onActivated: home.navigate("library", "")
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 248
            Layout.leftMargin: home.side
            visible: home.filter === "" && Library.count > 0
            page: home
            model: Library
            delegate: RoomCard {
                required property var model
                required property int index
                order: index
                draft: true
                roomId: model.draftId
                name: model.name
                description: model.description
                format: model.format
                visibility: model.visibility
                art: model.art
                fandomId: model.fandomId || ""
                url: model.url || ""
                created: model.createdAt ?? null
                onRemoveRequested: Library.deleteDraft(roomId)
            }
        }

        DiscordCard {
            Layout.fillWidth: true
            Layout.maximumWidth: 720
            Layout.leftMargin: home.side
            Layout.topMargin: 16
            visible: home.filter === ""
        }

        // The feed: a grid of room, track and fandom cards that loads on as you scroll.
        Shelf {
            id: feedTitle
            host: home
            visible: home.feed.length > 0
            iconName: "flame"
            title: I18n.s.homeFeed
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.leftMargin: home.side
            Layout.rightMargin: home.side
            visible: home.feed.length > 0
            text: I18n.s.homeFeedHint
            color: K.muted
            wrapMode: Text.Wrap
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
        Flow {
            id: feedGrid
            readonly property int gap: 12
            readonly property int columns: Math.max(1, Math.floor((width + gap) / (340 + gap)))
            readonly property int cell: Math.floor((width - gap * (columns - 1)) / columns)
            Layout.fillWidth: true
            Layout.leftMargin: home.side
            Layout.rightMargin: home.side
            Layout.topMargin: 4
            visible: home.feed.length > 0
            spacing: gap
            Repeater {
                model: home.feed.slice(0, home.feedShown)
                delegate: FeedCard {
                    required property var modelData
                    required property int index
                    readonly property var thing: modelData.item
                    width: feedGrid.cell
                    order: index
                    kind: modelData.kind
                    title: kind === "track" ? (thing.title || "") : (thing.name || "")
                    subtitle: kind === "track" ? (thing.artists || "")
                              : kind === "fandom" ? (home.catLabels[thing.category] || "")
                              : (thing.fandomId ? Fandoms.nameOf(thing.fandomId)
                                 : (thing.format === "music" ? I18n.s.roomMusic : I18n.s.roomVideo))
                    reason: modelData.reason
                    image: kind === "track" ? (thing.cover || "")
                           : kind === "fandom" ? (thing.art || "")
                           : (thing.fandomId ? Fandoms.artOf(thing.fandomId) : "")
                    initials: thing.initials || home.initialsOf(title)
                    fandomId: kind === "fandom" ? (thing.fandomId || "") : ""
                    onClicked: {
                        if (kind === "room") {
                            home.navigate("room", thing.roomId)
                        } else if (kind === "fandom") {
                            home.navigate("fandom", thing.fandomId)
                        } else {
                            Music.shelf = thing.shelf
                            home.navigate("music", "")
                        }
                    }
                    onPlayRequested: Music.listen(thing.url, thing.title)
                }
            }
        }
        KButton {
            kind: "ghost"
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 8
            visible: home.feedShown < home.feed.length
            text: I18n.s.homeFeedMore
            onClicked: home.feedShown = Math.min(home.feed.length, home.feedShown + 12)
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.leftMargin: home.side
            Layout.rightMargin: home.side
            Layout.topMargin: 8
            horizontalAlignment: Text.AlignHCenter
            visible: home.feed.length > 0 && home.feedShown >= home.feed.length
            text: I18n.s.homeFeedEnd
            color: K.muted
            wrapMode: Text.Wrap
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
    }
}
