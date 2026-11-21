import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import Katsodi.App
import Katsodi.Ui

// A music room laid out like a music app's playlist page: a header (cover,
// title, description, "N tracks · length", Play all, Mix, search, add) over
// a backdrop tinted with the cover's colour, the tracks as large rows, and
// the player bar at the bottom. When several people queued tracks the
// header is the room's mix: their avatars make the cover.
// The sound comes from the provider's official player, kept off screen
// (Player.setAudioSurface); everyone hears the same moment.
Rectangle {
    id: hero
    /** The source plays on the room's shared timeline (a track, not a playlist). */
    readonly property bool shared: Room.syncKind !== ""
    readonly property string cover: Room.media.cover || ""
    readonly property bool narrow: width < 860
    /** The cover's colour (transparent until known): the page and the chat take it. */
    property color tone: "transparent"
    radius: 22
    color: Theme.c.surfaceElevated
    clip: true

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

    // The people whose tracks are queued, in queue order (for the mix).
    readonly property var contributors: {
        const seen = {}, out = []
        for (const item of Room.queue)
            if (item.addedById && !seen[item.addedById]) {
                seen[item.addedById] = true
                out.push({ id: item.addedById, name: item.addedBy || "?" })
            }
        return out
    }
    readonly property bool mix: contributors.length >= 2
    // Every row's details, re-read when more arrive.
    readonly property var details: {
        const v = Room.tracksVersion
        const out = {}
        for (const item of Room.queue)
            out[item.id] = Room.track(item.id)
        return out
    }
    readonly property real total: {
        let s = hero.shared ? Player.duration : 0
        for (const item of Room.queue)
            s += (hero.details[item.id] || {}).duration || 0
        return s
    }
    readonly property int count: Room.queue.length + (hero.shared ? 1 : 0)

    // Sound only: the provider's player runs off screen while this room is open.
    readonly property bool wantsSound: visible && Room.joined && !Room.closed
    onWantsSoundChanged: if (wantsSound) Player.setAudioSurface(hero.Window.window)
    Component.onCompleted: if (wantsSound) Qt.callLater(() => Player.setAudioSurface(hero.Window.window))

    // The cover's colour, read once it is drawn.
    function readTone() {
        if (headerArt.status !== Image.Ready)
            return
        headerArt.grabToImage((result) => { hero.tone = Links.coverTone(result.image) }, Qt.size(48, 48))
    }
    onCoverChanged: if (!cover) tone = "transparent"

    // Backdrop: the cover's colour fading down into the page.
    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        gradient: Gradient {
            GradientStop { position: 0; color: hero.tone.a > 0 ? Qt.alpha(hero.tone, 0.95) : Qt.alpha(Theme.c.accent, 0.12) }
            GradientStop { position: 0.42; color: hero.tone.a > 0 ? Qt.alpha(hero.tone, 0.28) : "transparent" }
            GradientStop { position: 1; color: "transparent" }
        }
        Behavior on opacity { NumberAnimation { duration: K.slow } }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header.
        GridLayout {
            Layout.fillWidth: true
            Layout.margins: hero.narrow ? 18 : 26
            Layout.bottomMargin: 18
            columns: 2
            columnSpacing: hero.narrow ? 16 : 26
            rowSpacing: 12

            // The cover, or the mix's avatars.
            Rectangle {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: hero.narrow ? 120 : Math.min(220, Math.max(150, hero.height * 0.26))
                Layout.preferredHeight: Layout.preferredWidth
                radius: 14
                color: Theme.c.selected
                clip: true
                layer.enabled: true
                Icon { anchors.centerIn: parent; name: "music"; size: 44; color: Theme.c.accent; visible: !hero.mix && headerArt.status !== Image.Ready }
                Image {
                    id: headerArt
                    anchors.fill: parent
                    visible: !hero.mix
                    source: hero.cover
                    sourceSize: Qt.size(440, 440)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    mipmap: true
                    onStatusChanged: if (status === Image.Ready) Qt.callLater(hero.readTone)
                }
                // A mix: up to four of the people, two by two, over the room's colour.
                Grid {
                    id: collage
                    visible: hero.mix
                    anchors.fill: parent
                    columns: 2
                    readonly property int cell: width / 2
                    Repeater {
                        // Two people: two halves; three or more: four quarters.
                        model: !hero.mix ? 0 : hero.contributors.length === 2 ? 2 : 4
                        delegate: Rectangle {
                            required property int index
                            readonly property var person: hero.contributors[index % hero.contributors.length]
                            width: collage.cell
                            height: hero.contributors.length === 2 ? collage.height : collage.cell
                            // Shades of the cover's colour, one per person.
                            color: hero.tone.a > 0 ? Qt.darker(hero.tone, 1.1 + index * 0.22)
                                                   : Qt.tint(Theme.c.selected, Qt.alpha(Theme.c.accent, 0.08 + index * 0.06))
                            Avatar {
                                anchors.centerIn: parent
                                size: Math.round(parent.width * 0.72)
                                userId: parent.person.id
                                hasAvatar: true
                                initials: parent.person.name.slice(0, 1).toUpperCase()
                            }
                        }
                    }
                }
                Rectangle {
                    visible: hero.mix
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 8
                    implicitWidth: mixLabel.implicitWidth + 14
                    implicitHeight: 22
                    radius: 11
                    color: Qt.alpha("#000000", 0.6)
                    Text { id: mixLabel; anchors.centerIn: parent; text: I18n.s.musicRoomMixBadge; color: "white"
                           font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.Bold }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBottom
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: hero.mix ? I18n.s.musicRoomMixTitle
                          : Room.sourceIsPlaylist || !hero.shared ? (Room.media.title || Room.name) : Room.name
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: hero.narrow ? 26 : 38
                    font.weight: Font.Bold
                    font.letterSpacing: -0.6
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: hero.mix ? hero.contributors.map((p) => p.name).join(", ")
                          : Room.description || (Room.sourceIsPlaylist ? Room.media.author || "" : "")
                    color: K.text
                    opacity: 0.72
                    font.family: Theme.fontFamily
                    font.pixelSize: hero.narrow ? 14 : 17
                    elide: Text.ElideRight
                }
                Rectangle {
                    visible: hero.count > 0
                    implicitHeight: 30
                    implicitWidth: countRow.implicitWidth + 22
                    radius: 10
                    color: Qt.alpha(K.text, 0.1)
                    RowLayout {
                        id: countRow
                        anchors.centerIn: parent
                        spacing: 8
                        Icon { name: "music"; size: 15; color: K.text }
                        Text {
                            text: I18n.s.musicRoomTracks.replace("{n}", hero.count)
                                  + (hero.total > 0 ? "  •  " + hero.length(hero.total) : "")
                            color: K.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }

            // Actions.
            RowLayout {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.topMargin: 6
                spacing: 10
                // Play all: the first track for everyone (or play/pause what plays).
                KButton {
                    kind: "primary"
                    iconName: hero.shared && Player.playing ? "pause" : "play"
                    text: hero.shared && Player.playing ? I18n.s.playerPause : I18n.s.musicRoomPlayAll
                    enabled: Room.joined && (hero.shared ? Player.state === "ready"
                                                         : (Room.canControl && !Room.queueing && (Room.queue.length > 0 || Room.sourceIsPlaylist)))
                    onClicked: {
                        if (hero.shared) Player.togglePlay()
                        else if (Room.queue.length > 0) Room.playFromQueue(Room.queue[0].id)
                        else Room.queueSourceTracks()
                    }
                }
                // Mix: a track from each person in turn.
                IconButton {
                    visible: Room.canControl
                    iconName: "shuffle"
                    active: hero.mix
                    tip: I18n.s.musicRoomMix
                    enabled: hero.contributors.length >= 2 && !Room.queueing
                    onClicked: Room.mixQueue()
                }
                Item { Layout.fillWidth: true }
                KTextField {
                    id: search
                    Layout.preferredWidth: hero.narrow ? 150 : 260
                    iconName: "search"
                    placeholderText: I18n.s.musicRoomSearch
                    maximumLength: 80
                }
                KButton {
                    kind: "ghost"
                    iconName: "plus"
                    text: hero.narrow ? "" : I18n.s.musicRoomAddShort
                    enabled: Room.joined && !Room.closed
                    onClicked: addPopup.open()
                    Popup {
                        id: addPopup
                        y: parent.height + 8
                        x: parent.width - width
                        width: 420
                        padding: 14
                        focus: true
                        background: Glass { solid: true; radius: 18 }
                        contentItem: ColumnLayout {
                            spacing: 10
                            Text { Layout.fillWidth: true; text: I18n.s.musicRoomAdd; color: K.muted; font.family: Theme.fontFamily
                                   font.pixelSize: 12; wrapMode: Text.WordWrap }
                            RowLayout {
                                spacing: 8
                                KTextField {
                                    id: addField
                                    Layout.fillWidth: true
                                    iconName: "link"
                                    placeholderText: "https://"
                                    maximumLength: 2048
                                    onAccepted: if (Room.addToQueue(text)) { addField.clear(); addPopup.close() }
                                }
                                KButton {
                                    text: Room.queueing ? I18n.s.loading : I18n.s.queueAdd
                                    enabled: !Room.queueing && addField.text.trim().length > 0
                                    onClicked: if (Room.addToQueue(addField.text)) { addField.clear(); addPopup.close() }
                                }
                            }
                        }
                    }
                }
                IconButton {
                    iconName: "more"
                    tip: I18n.s.musicRoomMore
                    onClicked: moreMenu.popup()
                    Menu {
                        id: moreMenu
                        MenuItem {
                            text: I18n.s.musicRoomLoadTracks
                            enabled: Room.sourceIsPlaylist && !Room.queueing && Room.joined
                            onTriggered: Room.queueSourceTracks()
                        }
                        MenuItem {
                            text: I18n.s.musicRoomMix
                            enabled: Room.canControl && hero.contributors.length >= 2 && !Room.queueing
                            onTriggered: Room.mixQueue()
                        }
                        MenuItem {
                            text: I18n.s.stageOpenSource
                            enabled: Room.source !== ""
                            onTriggered: Links.openExternal(Room.source)
                        }
                    }
                }
            }
            // A playlist that is not loaded yet, or what the last load added.
            Text {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                visible: text !== ""
                text: (Room.lastImport.found || 0) > 0
                      ? I18n.s.musicRoomImported.replace("{added}", Room.lastImport.added || 0).replace("{found}", Room.lastImport.found || 0)
                      : Room.sourceIsPlaylist && Room.queue.length === 0 && Room.joined ? I18n.s.musicRoomPlaylistHint
                      : Player.state === "error" ? (I18n.s[Player.errorKey] || I18n.s.playerFailed)
                      : Room.syncKind === "spotify" ? I18n.s.musicRoomSpotifyNote : ""
                color: (Room.lastImport.found || 0) > 0 ? Theme.c.success : Player.state === "error" ? Theme.c.danger : K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        // The tracks: what plays now, then what plays next.
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            readonly property string query: search.text.trim().toLowerCase()
            model: {
                const rows = []
                if (hero.shared)
                    rows.push({ id: "", url: Room.source, current: true, info: Room.media, addedBy: "", addedById: "" })
                for (const item of Room.queue) {
                    const info = hero.details[item.id] || {}
                    if (list.query && ((info.title || item.url) + " " + (info.author || "") + " " + (item.addedBy || ""))
                                          .toLowerCase().indexOf(list.query) < 0)
                        continue
                    rows.push({ id: item.id, url: item.url, current: false, info: info, addedBy: item.addedBy || "",
                                addedById: item.addedById || "", mine: item.mine })
                }
                return rows
            }
            delegate: Rectangle {
                id: row
                required property var modelData
                width: list.width - 8
                height: 70
                radius: 12
                color: modelData.current ? Qt.alpha(Theme.c.accent, 0.12) : over.hovered ? Qt.alpha(K.text, 0.06) : "transparent"
                HoverHandler { id: over }
                TapHandler {
                    enabled: !row.modelData.current && Room.canControl
                    onDoubleTapped: Room.playFromQueue(row.modelData.id)
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    spacing: 16
                    Rectangle {
                        implicitWidth: 52; implicitHeight: 52; radius: 8
                        color: Theme.c.selected
                        clip: true
                        Icon { anchors.centerIn: parent; name: "music"; size: 20; color: Theme.c.accent; visible: thumb.status !== Image.Ready }
                        Image {
                            id: thumb
                            anchors.fill: parent
                            source: row.modelData.info.cover || ""
                            sourceSize: Qt.size(104, 104)
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                        // Now playing: the wave over the cover.
                        Rectangle {
                            anchors.fill: parent
                            visible: row.modelData.current
                            color: Qt.alpha("#000000", 0.45)
                            Icon { anchors.centerIn: parent; name: Player.playing ? "wave" : "pause"; size: 22; color: Theme.c.accent }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            Layout.fillWidth: true
                            text: row.modelData.info.title || Links.host(row.modelData.url) || row.modelData.url
                            color: row.modelData.current ? Theme.c.accent : K.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            // In a mix: whose track this is.
                            Avatar {
                                visible: hero.mix && row.modelData.addedById !== ""
                                size: 18
                                userId: row.modelData.addedById
                                hasAvatar: true
                                initials: row.modelData.addedBy.slice(0, 1).toUpperCase()
                            }
                            Text {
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
                        visible: text !== ""
                        text: row.modelData.current ? (Player.duration > 0 ? hero.clock(Player.duration) : "")
                              : (row.modelData.info.duration || 0) > 0 ? hero.clock(row.modelData.info.duration) : ""
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.features: { "tnum": 1 }
                    }
                    IconButton {
                        visible: !row.modelData.current && (Room.canControl || row.modelData.mine)
                        flat: true
                        diameter: 34
                        iconName: "more"
                        tip: I18n.s.musicRoomMore
                        onClicked: rowMenu.popup()
                        Menu {
                            id: rowMenu
                            MenuItem { text: I18n.s.queuePlayNow; enabled: Room.canControl && !Room.queueing
                                       onTriggered: Room.playFromQueue(row.modelData.id) }
                            MenuItem { text: I18n.s.stageOpenSource; onTriggered: Links.openExternal(row.modelData.url) }
                            MenuItem { text: I18n.s.queueRemove; enabled: !Room.queueing
                                       onTriggered: Room.removeFromQueue(row.modelData.id) }
                        }
                    }
                }
            }
            Text {
                anchors.centerIn: parent
                width: parent.width - 60
                horizontalAlignment: Text.AlignHCenter
                visible: list.count === 0
                text: list.query ? I18n.s.musicRoomNothingFound : I18n.s.musicRoomEmpty
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
        }

        // The player bar: what plays, transport, the shared timeline, volume.
        Rectangle {
            Layout.fillWidth: true
            Layout.margins: 10
            implicitHeight: 76
            radius: 18
            color: hero.tone.a > 0 ? Qt.tint(Theme.c.surfaceElevated, Qt.alpha(hero.tone, 0.35)) : Theme.c.selected
            border.width: 1
            border.color: K.stroke
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 16
                spacing: 14
                Rectangle {
                    implicitWidth: 52; implicitHeight: 52; radius: 8
                    color: Theme.c.surfaceElevated
                    clip: true
                    Icon { anchors.centerIn: parent; name: "music"; size: 20; color: Theme.c.accent; visible: barArt.status !== Image.Ready }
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
                    Layout.preferredWidth: hero.narrow ? 120 : 220
                    spacing: 1
                    Text {
                        Layout.fillWidth: true
                        text: hero.shared ? (Room.media.title || Links.host(Room.source)) : I18n.s.musicRoomNothing
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: hero.shared ? (Room.media.author || "") : ""
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 10
                        IconButton {
                            flat: true; diameter: 36; iconScale: 0.55
                            iconName: "previous"
                            tip: I18n.s.musicRoomRestart
                            enabled: hero.shared && Room.canControl && Player.state === "ready"
                            onClicked: Player.seek(0)
                        }
                        PlayButton {
                            diameter: 42
                            playing: hero.shared && Player.playing
                            enabled: hero.shared ? Player.state === "ready" : (Room.canControl && Room.queue.length > 0 && !Room.queueing)
                            Accessible.name: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                            onClicked: hero.shared ? Player.togglePlay() : Room.playFromQueue(Room.queue[0].id)
                        }
                        IconButton {
                            flat: true; diameter: 36; iconScale: 0.55
                            iconName: "next"
                            tip: I18n.s.musicRoomNext
                            enabled: Room.canControl && Room.queue.length > 0 && !Room.queueing
                            onClicked: Room.playFromQueue(Room.queue[0].id)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: hero.shared && !hero.narrow
                        spacing: 8
                        Text { text: hero.clock(Player.position); color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 11; font.features: { "tnum": 1 } }
                        Scrub {
                            Layout.fillWidth: true
                            implicitHeight: 12
                            fill: Theme.c.primary
                            // Hosts move the shared timeline; members follow it.
                            enabled: Room.canControl && Player.duration > 0
                            value: Player.duration > 0 ? Player.position / Player.duration : 0
                            onMoved: (v) => Player.seek(v * Player.duration)
                        }
                        Text { text: Player.duration > 0 ? hero.clock(Player.duration) : ""; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 11; font.features: { "tnum": 1 } }
                    }
                }
                RowLayout {
                    Layout.preferredWidth: hero.narrow ? 40 : 150
                    spacing: 8
                    Icon { name: Player.volume === 0 ? "volumeOff" : "volume"; size: 18; color: K.text }
                    Scrub {
                        Layout.fillWidth: true
                        visible: !hero.narrow
                        implicitHeight: 12
                        value: Player.volume / 100
                        onMoved: (v) => Player.volume = Math.round(v * 100)
                    }
                }
            }
        }
    }
}
