import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The music library as playlists: a shelf picker (all-time top, the
// providers' weekly charts, popular, trending), then the chosen shelf with
// its cover, track count and length, Play all / Shuffle, a filter, and the
// track list. A row plays in the app's own player; its menu also offers
// "Play next" and "Listen in a room".
Item {
    id: page
    signal navigate(string name, string id)
    readonly property int side: width < 760 ? 16 : 32
    readonly property var providers: ({ spotify: "Spotify", youtube: "YouTube", soundcloud: "SoundCloud",
                                        apple: "Apple Music", tiktok: "TikTok" })
    readonly property var shelf: Music.shelves.find(s => s.id === Music.shelf) || ({})
    readonly property var playable: Music.tracks.filter(t => Tune.kindOf(t.url) !== "")
    readonly property int totalSeconds: Music.tracks.reduce((sum, t) => sum + (t.duration || 0), 0)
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
        return I18n.s.musicShelfChart.replace("{provider}", providers[s.provider] || s.provider)
    }
    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0") }
    function length(total) {
        return I18n.s.tuneLength.replace("{m}", Math.floor(total / 60)).replace("{s}", total % 60)
    }
    function playFrom(track) {
        const list = page.playable
        Tune.playList(list, list.findIndex(t => t.url === track.url), false)
    }

    Component.onCompleted: Music.reload()
    Connections {
        target: Music
        function onOpenRoom(roomId) { page.navigate("room", roomId) }
    }

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: page.side
        anchors.rightMargin: page.side
        clip: true
        model: Music.tracks
        spacing: 2
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        bottomMargin: 110

        header: ColumnLayout {
            width: list.width
            spacing: 18

            // Shelves: which playlist to show.
            Flickable {
                Layout.fillWidth: true
                Layout.topMargin: 20
                implicitHeight: shelfRow.implicitHeight
                contentWidth: shelfRow.implicitWidth
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Segmented {
                    id: shelfRow
                    model: Music.shelves.map(s => ({ value: s.id, label: page.shelfLabel(s) }))
                    current: Music.shelf
                    onSelected: (value) => Music.shelf = value
                }
            }

            // Playlist header: cover, title, artists, count and length.
            RowLayout {
                Layout.fillWidth: true
                spacing: 26
                Rectangle {
                    id: cover
                    readonly property string art: (Music.tracks.find(t => t.cover) || {}).cover || ""
                    Layout.preferredWidth: page.width < 760 ? 132 : 220
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: 18
                    color: Theme.c.selected
                    clip: true
                    Image {
                        anchors.fill: parent
                        source: cover.art
                        sourceSize: Qt.size(440, 440)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                    Rectangle {
                        anchors.fill: parent
                        gradient: Gradient {
                            GradientStop { position: 0.45; color: "transparent" }
                            GradientStop { position: 1; color: Qt.alpha("#000000", 0.72) }
                        }
                    }
                    Icon { visible: !cover.art; anchors.centerIn: parent; name: "music"; size: 48; color: Theme.c.accent }
                    Text {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 14
                        text: page.shelfLabel(page.shelf)
                        color: "white"
                        font.family: Theme.displayFamily
                        font.pixelSize: cover.width < 160 ? 18 : 26
                        font.weight: Font.Bold
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Text {
                        Layout.fillWidth: true
                        text: page.shelfLabel(page.shelf)
                        color: K.text
                        font.family: Theme.displayFamily
                        font.pixelSize: page.width < 760 ? 30 : 46
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: page.leadArtists.length > 0
                        text: page.leadArtists.join(", ")
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 17
                        elide: Text.ElideRight
                    }
                    // Count, length and freshness in one pill.
                    Rectangle {
                        implicitHeight: 34
                        implicitWidth: meta.implicitWidth + 28
                        radius: 10
                        color: K.glass
                        border.width: 1
                        border.color: K.stroke
                        Row {
                            id: meta
                            anchors.centerIn: parent
                            spacing: 8
                            Icon { name: "music"; size: 15; color: K.text; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: I18n.s.tuneTracks.replace("{n}", Music.tracks.length)
                                      + (page.totalSeconds > 0 ? "  ·  " + page.length(page.totalSeconds) : "")
                                      + (page.shelf.checked ? "  ·  " + I18n.s.musicChecked.replace("{date}", page.shelf.checked) : "")
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        spacing: 10
                        KButton {
                            kind: "primary"
                            iconName: "play"
                            text: I18n.s.tunePlayAll
                            enabled: page.playable.length > 0 && Tune.available
                            onClicked: Tune.playList(page.playable, 0, false)
                        }
                        IconButton {
                            diameter: 46
                            iconName: "shuffle"
                            tip: I18n.s.tuneShuffle
                            enabled: page.playable.length > 0 && Tune.available
                            onClicked: Tune.playList(page.playable, -1, true)
                        }
                        KTextField {
                            width: Math.min(320, list.width - 40)
                            iconName: "search"
                            placeholderText: I18n.s.musicSearch
                            text: Music.query
                            onTextEdited: Music.query = text
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: page.shelf.stale === true
                        text: I18n.s.musicStale
                        color: Theme.c.warning
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                }
            }

            Text {
                visible: Music.errorKey !== ""
                text: I18n.s[Music.errorKey] || I18n.s.errorServer
                color: Theme.c.danger
                font.family: Theme.fontFamily
            }
            Text {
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
                visible: !Music.loading && Music.tracks.length === 0 && Music.errorKey === ""
                text: I18n.s.musicEmpty
                color: K.muted
                font.family: Theme.fontFamily
            }
            Item { implicitHeight: 4 }
        }

        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            readonly property bool canPlay: Tune.available && Tune.kindOf(modelData.url) !== ""
            readonly property bool isCurrent: Tune.current.url === modelData.url
            width: ListView.view.width
            height: 72
            radius: 14
            color: isCurrent ? Qt.alpha(Theme.c.accent, 0.12) : hover.hovered ? K.glass : "transparent"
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
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 16
                Rectangle {
                    implicitWidth: 52; implicitHeight: 52; radius: 8
                    color: Theme.c.selected
                    clip: true
                    Icon { anchors.centerIn: parent; name: "music"; size: 20; color: Theme.c.accent; visible: art.status !== Image.Ready }
                    Image {
                        id: art
                        anchors.fill: parent
                        source: row.modelData.cover
                        sourceSize: Qt.size(104, 104)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                    // Hover or now playing: a play / equaliser mark over the art.
                    Rectangle {
                        anchors.fill: parent
                        visible: row.canPlay && (hover.hovered || row.isCurrent)
                        color: Qt.alpha("#000000", 0.5)
                        Icon {
                            anchors.centerIn: parent
                            name: row.isCurrent && Tune.playing ? "wave" : "play"
                            size: 20
                            color: "white"
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        Layout.fillWidth: true
                        text: row.modelData.title
                        color: row.isCurrent ? Theme.c.accent : row.canPlay ? K.text : K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: row.modelData.artists
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }
                }
                Text {
                    visible: row.modelData.duration > 0
                    text: page.clock(row.modelData.duration)
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                }
                IconButton {
                    diameter: 36
                    iconName: "more"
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
