import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import Katsodi.App
import Katsodi.Ui

// Room card: what plays and where, at a glance. The room's name top left,
// the video's preview on the right with its platform's logo, and the
// fandom's poster as the label of a record that turns slowly (faster under
// the pointer). The card's colours come from the preview (top) and the
// fandom poster (bottom). Rooms without a video show the poster in the
// preview's place; rooms without a fandom, the Katsodi mark on the record.
AbstractButton {
    id: card
    property string roomId
    property string name
    property string description
    property string format
    property string visibility
    property string art: "orbit"
    property string fandomId
    /** The room's source link (its preview and platform). */
    property string url: ""
    property bool draft: false
    property int order: 0
    /** The shelf's base size: the card is this tall (plus 58) and ~1.7× as wide. */
    property int tile: 176
    signal removeRequested()
    /** A draft: make it a shared room (signed in). */
    signal publishRequested()
    property bool publishing: false
    implicitWidth: Math.round(tile * 1.7)
    implicitHeight: tile + 58
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: name
    Accessible.role: Accessible.Link

    readonly property var tones: ({ orbit: [Theme.c.accent, Theme.c.info], wave: [Theme.c.info, Theme.c.success],
                                   moon: [Theme.c.warning, Theme.c.accent], sun: [Theme.c.danger, Theme.c.warning] })
    readonly property var tone: tones[art] || tones.orbit
    readonly property string fandomArt: fandomId ? Fandoms.artOf(fandomId) : ""
    readonly property string posterUrl: fandomArt && Window.window && Window.window.posterUrl ? Window.window.posterUrl(fandomArt) : ""

    // --- What plays: the preview picture and the platform -------------------
    /** A preview without any request of our own: YouTube's thumbnail, a Twitch channel's live preview. */
    function previewOf(link) {
        const yt = link.match(/^https:\/\/(?:www\.|m\.)?(?:youtube\.com\/(?:watch\?(?:.*&)?v=|shorts\/|live\/|embed\/)|youtu\.be\/)([A-Za-z0-9_-]{11})/)
        if (yt) return "https://i.ytimg.com/vi/" + yt[1] + "/hqdefault.jpg"
        const twitch = link.match(/^https:\/\/(?:www\.)?twitch\.tv\/([A-Za-z0-9_]{3,25})\/?$/)
        if (twitch) return "https://static-cdn.jtvnw.net/previews-ttv/live_user_" + twitch[1].toLowerCase() + "-640x360.jpg"
        return ""
    }
    /** The platform's logo (ServiceLogo names), by the link's host. */
    function platformOf(link) {
        const host = (link.match(/^https:\/\/([^/?#]+)/) || [])[1] || ""
        const h = host.replace(/^(www|m)\./, "")
        const known = { "youtube.com": "youtube", "youtu.be": "youtube", "vk.com": "vk", "vk.ru": "vk", "vkvideo.ru": "vk",
                        "twitch.tv": "twitch", "clips.twitch.tv": "twitch", "kick.com": "kick", "vimeo.com": "vimeo",
                        "rutube.ru": "rutube", "ok.ru": "ok", "drive.google.com": "googledrive", "soundcloud.com": "soundcloud",
                        "open.spotify.com": "spotify", "netflix.com": "netflix", "play.hbomax.com": "hbomax", "max.com": "hbomax",
                        "primevideo.com": "primevideo", "disneyplus.com": "disneyplus", "crunchyroll.com": "crunchyroll" }
        return known[h] || ""
    }
    readonly property string preview: url ? previewOf(url) : ""
    readonly property string platform: url ? platformOf(url) : ""

    // --- Colours from the preview and the poster --------------------------
    property color topTone: tone[0]
    property color bottomTone: tone[1]
    Behavior on topTone { ColorAnimation { duration: K.slow * 2 } }
    Behavior on bottomTone { ColorAnimation { duration: K.slow * 2 } }
    // The colour of a small copy of a picture, once loaded, while this card
    // is in the window (delegates come and go as the list scrolls).
    function readTone(image, apply) {
        if (image.status !== Image.Ready || !card.Window.window)
            return
        Qt.callLater(() => {
            if (image.status === Image.Ready && card.Window.window)
                image.grabToImage((r) => { const c = Links.coverTone(r.image); if (c.a > 0) apply(c) })
        })
    }
    Component.onCompleted: { reveal.start(); ambientSync(); readTone(previewTone, (c) => card.topTone = c); readTone(posterTone, (c) => card.bottomTone = c) }
    Image {
        id: previewTone
        visible: false
        width: 32; height: 32
        source: card.preview || card.posterUrl
        sourceSize: Qt.size(32, 32)
        asynchronous: true
        onStatusChanged: card.readTone(previewTone, (c) => card.topTone = c)
    }
    Image {
        id: posterTone
        visible: false
        width: 32; height: 32
        source: card.posterUrl
        sourceSize: Qt.size(32, 32)
        asynchronous: true
        onStatusChanged: card.readTone(posterTone, (c) => card.bottomTone = c)
    }

    // --- The adaptive background (Main) ------------------------------------
    // This card's picture joins it while shown; after 3 s under the pointer it
    // leads, and stays after the pointer leaves until the next regular change.
    readonly property string ambientUrl: preview || posterUrl
    property string ambientRegistered: ""
    function ambientSync() {
        const w = Window.window
        if (!w || !w.ambientAdd || ambientUrl === ambientRegistered) return
        w.ambientRemove(ambientRegistered)
        w.ambientAdd(ambientUrl)
        ambientRegistered = ambientUrl
    }
    onAmbientUrlChanged: ambientSync()
    Component.onDestruction: if (Window.window && Window.window.ambientRemove) Window.window.ambientRemove(ambientRegistered)
    Timer {
        id: ambientHoverDelay
        interval: 3000
        onTriggered: {
            const w = Window.window
            if (!w || !card.ambientUrl) return
            w.ambientHover = card.ambientUrl
            w.ambientHoverHeld = true
        }
    }
    onHoveredChanged: {
        const w = Window.window
        if (hovered) {
            ambientHoverDelay.restart()
        } else {
            ambientHoverDelay.stop()
            if (w && w.ambientHover === ambientUrl) w.ambientHoverHeld = false
        }
    }

    // Staggered entrance.
    opacity: 0
    transform: Translate { id: rise; y: K.still ? 0 : 18 }

    SequentialAnimation {
        id: reveal
        PauseAnimation { duration: K.still ? 0 : Math.min(card.order, 10) * 45 }
        ParallelAnimation {
            NumberAnimation { target: card; property: "opacity"; to: 1; duration: K.base }
            NumberAnimation { target: rise; property: "y"; to: 0; duration: K.slow; easing.type: Easing.OutCubic }
        }
    }

    background: Item {}
    contentItem: Item {
        Item {
            id: face
            width: card.width
            height: card.height
            scale: card.hovered ? 1.02 : 1
            y: card.hovered ? -3 : 0
            Behavior on scale { NumberAnimation { duration: K.base; easing.type: K.easing } }
            Behavior on y { NumberAnimation { duration: K.base; easing.type: K.easing } }

            // A soft shadow under the card.
            Rectangle {
                anchors.fill: body
                anchors.topMargin: 6
                anchors.bottomMargin: -6
                radius: body.radius + 2
                color: Qt.rgba(0, 0, 0, Theme.dark ? 0.35 : 0.16)
            }
            Rectangle {
                id: body
                anchors.fill: parent
                radius: K.rCard
                clip: true
                border.width: card.visualFocus ? 2 : 1
                border.color: card.visualFocus ? Theme.c.focusRing : Qt.rgba(1, 1, 1, 0.08)
                // From the preview's colour (top) to the fandom's (bottom), deep enough for white text.
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.darker(card.topTone, 1.25) }
                    GradientStop { position: 1; color: Qt.darker(card.bottomTone, 2.6) }
                }
                // A glow behind the preview and a calm shade under the text.
                Rectangle {
                    x: parent.width * 0.38; y: -parent.height * 0.4
                    width: parent.width * 0.9; height: width
                    radius: width / 2
                    opacity: 0.35
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.lighter(card.topTone, 1.3) }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.28) }
                        GradientStop { position: 0.6; color: Qt.rgba(0, 0, 0, 0.0) }
                    }
                }
            }

            // The name, large, and what the room is about.
            Column {
                id: heading
                x: 16; y: 14
                width: card.width * 0.5 - 34
                spacing: 4
                Text {
                    width: parent.width
                    text: (card.name || "Katsodi").toUpperCase()
                    color: "#ffffff"
                    font.family: Theme.displayFamily
                    font.pixelSize: Math.round(card.tile * 0.13)
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: Math.round(card.tile * 0.1)
                    font.weight: Font.Bold
                    lineHeight: 0.92
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.25)
                }
                Text {
                    width: parent.width
                    text: card.draft ? I18n.s.draftLocal
                          : (card.fandomId ? Fandoms.nameOf(card.fandomId) : (card.description || (card.format === "music" ? I18n.s.roomMusic : I18n.s.roomVideo)))
                    color: Qt.rgba(1, 1, 1, 0.72)
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
            }

            // The preview, right; the platform's logo under it.
            Item {
                id: previewBox
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.rightMargin: 14
                anchors.topMargin: 18
                width: card.width * 0.5
                height: Math.round(width * 9 / 16)
                Rectangle { // its shadow
                    anchors.fill: parent
                    anchors.topMargin: 5
                    anchors.bottomMargin: -5
                    radius: 12
                    color: Qt.rgba(0, 0, 0, 0.35)
                }
                Rectangle {
                    id: previewFrame
                    anchors.fill: parent
                    radius: 12
                    color: Qt.rgba(0, 0, 0, 0.35)
                    clip: true
                    layer.enabled: true
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: previewMask
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1
                    }
                    Image {
                        id: previewImage
                        anchors.fill: parent
                        source: card.preview
                        sourceSize: Qt.size(480, 270)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        opacity: status === Image.Ready ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: K.base } }
                    }
                    // No preview: the fandom poster, softly, or the room's lights.
                    Poster {
                        anchors.fill: parent
                        visible: previewImage.status !== Image.Ready && card.fandomArt !== ""
                        art: card.fandomArt
                        initials: ""
                        opacity: 0.85
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: previewImage.status !== Image.Ready
                        color: Qt.rgba(0, 0, 0, 0.35)
                        Icon {
                            anchors.centerIn: parent
                            name: card.format === "music" ? "music" : "video"
                            size: 26
                            color: Qt.rgba(1, 1, 1, 0.85)
                        }
                    }
                    // Play, under the pointer.
                    Rectangle {
                        anchors.fill: parent
                        color: Qt.rgba(0, 0, 0, 0.3)
                        opacity: card.hovered && previewImage.status === Image.Ready ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: K.fast } }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 46; height: 46; radius: 23
                            color: Qt.rgba(1, 1, 1, 0.92)
                            Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: 2; name: "play"; size: 20; color: "#111111" }
                        }
                    }
                    // Kind and access, small, in the corner.
                    Row {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.margins: 7
                        spacing: 5
                        Repeater {
                            model: [card.format === "music" ? "music" : "video"].concat(card.draft ? ["library"] : card.visibility === "private" ? ["lock"] : [])
                            delegate: Rectangle {
                                required property string modelData
                                width: 24; height: 24; radius: 12
                                color: Qt.rgba(0, 0, 0, 0.5)
                                Icon { anchors.centerIn: parent; size: 13; name: parent.modelData; color: "#ffffff" }
                            }
                        }
                    }
                }
                Rectangle {
                    id: previewMask
                    anchors.fill: parent
                    radius: 12
                    visible: false
                    layer.enabled: true
                }
            }
            ServiceLogo {
                visible: card.platform !== ""
                anchors.right: previewBox.right
                anchors.top: previewBox.bottom
                anchors.topMargin: 10
                service: card.platform
                size: 16
                tint: "#ffffff"
                opacity: 0.92
            }

            // The record: the fandom's poster as its label, turning slowly.
            Item {
                id: record
                x: 14
                width: Math.round(card.height * 0.38)
                height: width
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 14
                Rectangle { // its shadow
                    anchors.fill: parent
                    anchors.topMargin: 4
                    anchors.bottomMargin: -4
                    radius: width / 2
                    color: Qt.rgba(0, 0, 0, 0.4)
                }
                Item {
                    id: disc
                    anchors.fill: parent
                    // Vinyl with grooves.
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: "#121212"
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.12)
                    }
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            anchors.centerIn: parent
                            width: disc.width * (0.9 - index * 0.09)
                            height: width
                            radius: width / 2
                            color: "transparent"
                            border.width: 1
                            border.color: Qt.rgba(1, 1, 1, 0.06 + index * 0.015)
                        }
                    }
                    // The label: the fandom's poster (or the Katsodi mark).
                    Poster {
                        id: label
                        anchors.centerIn: parent
                        width: disc.width * 0.56
                        height: width
                        radius: width / 2
                        visible: card.fandomArt !== ""
                        art: card.fandomArt
                        initials: ""
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        visible: card.fandomArt === ""
                        width: disc.width * 0.56
                        height: width
                        radius: width / 2
                        color: Theme.c.primary
                        Logo { anchors.centerIn: parent; size: parent.width * 0.6; glyph: true }
                    }
                    // A light sheen and the spindle hole.
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        gradient: Gradient {
                            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.1) }
                            GradientStop { position: 0.5; color: "transparent" }
                        }
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: Math.max(5, disc.width * 0.06); height: width; radius: width / 2
                        color: "#0b0b0b"
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.2)
                    }
                    // Turns slowly; faster under the pointer. Still with reduced
                    // motion, low resources or the window in the background.
                    RotationAnimation on rotation {
                        id: spin
                        from: 0; to: 360
                        loops: Animation.Infinite
                        duration: card.hovered ? 3200 : 12000
                        running: !K.still && card.visible && Window.window && Window.window.active
                    }
                }
            }

            // A draft becomes a shared room in one click.
            KButton {
                visible: card.draft && Account.signedIn && (card.hovered || activeFocus || card.publishing)
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 12
                small: true
                kind: "primary"
                iconName: "globe"
                text: card.publishing ? I18n.s.loading : I18n.s.draftPublish
                enabled: !card.publishing
                onClicked: card.publishRequested()
                z: 2
            }
            IconButton {
                visible: card.hovered || activeFocus
                anchors.right: previewBox.left
                anchors.top: parent.top
                anchors.rightMargin: 8
                anchors.topMargin: 12
                diameter: 34
                iconName: card.draft ? "trash" : "bookmark"
                active: !card.draft && Library.version >= 0 && Library.isSaved(card.roomId)
                tip: card.draft ? I18n.s.remove : (Library.version >= 0 && Library.isSaved(card.roomId) ? I18n.s.roomUnsave : I18n.s.roomSave)
                onClicked: card.draft ? card.removeRequested() : Library.toggleSaved(card.roomId)
            }
        }
    }
}
