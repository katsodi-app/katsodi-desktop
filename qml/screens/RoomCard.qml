import QtQuick
import QtQuick.Controls
import QtQuick.Shapes
import Katsodi.App
import Katsodi.Ui

// Room card in Liner's shelf style: a square cover (the fandom artwork
// as on the website, or the room's motif lights; the white Katsodi mark;
// the name, large), title and subtitle below. Lifts on hover; the bookmark appears on hover for shared rooms.
AbstractButton {
    id: card
    // The adaptive background (Main): this card's poster joins it while shown,
    // and leads it while the pointer is on the card.
    readonly property string ambientUrl: card.fandomArt && Window.window && Window.window.posterUrl ? Window.window.posterUrl(card.fandomArt) : ""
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
    // Leads the background after 3 s on the card (a passing pointer changes
    // nothing); stays after the pointer leaves, until the next regular change.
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
    property string roomId
    property string name
    property string description
    property string format
    property string visibility
    property string art: "orbit"
    property string fandomId
    property bool draft: false
    property int order: 0
    property int tile: 176
    signal removeRequested()
    /** A draft: make it a shared room (signed in). */
    signal publishRequested()
    property bool publishing: false
    implicitWidth: tile
    implicitHeight: tile + 58
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: name
    Accessible.role: Accessible.Link

    readonly property var tones: ({ orbit: [Theme.c.accent, Theme.c.info], wave: [Theme.c.info, Theme.c.success],
                                   moon: [Theme.c.warning, Theme.c.accent], sun: [Theme.c.danger, Theme.c.warning] })
    readonly property var tone: tones[art] || tones.orbit
    readonly property string fandomArt: fandomId ? Fandoms.artOf(fandomId) : ""

    // Staggered entrance.
    opacity: 0
    transform: Translate { id: rise; y: K.still ? 0 : 18 }
    Component.onCompleted: { reveal.start(); ambientSync() }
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
        Rectangle {
            id: artTile
            width: card.tile
            height: card.tile
            radius: K.rCard
            scale: card.hovered ? 1.03 : 1
            y: card.hovered ? -4 : 0
            Behavior on scale { NumberAnimation { duration: K.base; easing.type: K.easing } }
            Behavior on y { NumberAnimation { duration: K.base; easing.type: K.easing } }
            color: Theme.c.surfaceElevated
            border.width: card.visualFocus ? 2 : 1
            border.color: card.visualFocus ? Theme.c.focusRing : K.stroke

            // Two soft lights in the room's motif colours.
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.GeometryRenderer
                ShapePath {
                    strokeWidth: -1
                    fillGradient: RadialGradient {
                        centerX: artTile.width * 0.78; centerY: artTile.height * 0.18
                        centerRadius: artTile.width * 0.75
                        focalX: centerX; focalY: centerY
                        GradientStop { position: 0; color: Qt.alpha(card.tone[0], 0.75) }
                        GradientStop { position: 1; color: "transparent" }
                    }
                    PathRectangle { x: 0; y: 0; width: artTile.width; height: artTile.height; radius: K.rCard }
                }
                ShapePath {
                    strokeWidth: -1
                    fillGradient: RadialGradient {
                        centerX: artTile.width * 0.12; centerY: artTile.height * 0.95
                        centerRadius: artTile.width * 0.65
                        focalX: centerX; focalY: centerY
                        GradientStop { position: 0; color: Qt.alpha(card.tone[1], 0.6) }
                        GradientStop { position: 1; color: "transparent" }
                    }
                    PathRectangle { x: 0; y: 0; width: artTile.width; height: artTile.height; radius: K.rCard }
                }
            }
            // As on the website: the fandom's artwork fills the cover; the
            // room's motif lights stay for rooms without a fandom. The white
            // Katsodi mark sits top left and the name, large, bottom left.
            Poster {
                visible: card.fandomArt !== ""
                anchors.fill: parent
                radius: K.rCard
                art: card.fandomArt
                initials: ""
            }
            Rectangle {
                anchors.fill: parent
                radius: K.rCard
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.rgba(0, 0, 0, card.fandomArt !== "" ? 0.35 : 0.12) }
                    GradientStop { position: 0.4; color: Qt.rgba(0, 0, 0, 0.04) }
                    GradientStop { position: 1; color: Qt.rgba(0, 0, 0, card.fandomArt !== "" ? 0.78 : 0.45) }
                }
            }
            Logo {
                x: 12; y: 12
                size: 30
                glyph: true
                opacity: 0.95
            }
            Row {
                visible: !card.hovered
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 6
                Repeater {
                    model: [card.format === "music" ? "music" : "video"].concat(card.draft ? ["library"] : card.visibility === "private" ? ["lock"] : [])
                    delegate: Rectangle {
                        required property string modelData
                        width: 30; height: 30; radius: 15
                        color: Qt.rgba(0, 0, 0, 0.42)
                        Icon { anchors.centerIn: parent; size: 15; name: parent.modelData; color: "#ffffff" }
                    }
                }
            }
            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                anchors.bottomMargin: 10
                height: card.tile * 0.42
                verticalAlignment: Text.AlignBottom
                text: (card.name || "Katsodi").toUpperCase()
                color: "#ffffff"
                font.family: Theme.displayFamily
                font.pixelSize: card.tile * 0.19
                minimumPixelSize: 14
                fontSizeMode: Text.Fit
                font.weight: Font.Bold
                lineHeight: 0.9
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                style: Text.Raised
                styleColor: Qt.rgba(0, 0, 0, 0.25)
            }
            // A draft becomes a shared room in one click.
            KButton {
                visible: card.draft && Account.signedIn && (card.hovered || activeFocus || card.publishing)
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 10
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
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                diameter: 36
                iconName: card.draft ? "trash" : "bookmark"
                active: !card.draft && Library.version >= 0 && Library.isSaved(card.roomId)
                tip: card.draft ? I18n.s.remove : (Library.version >= 0 && Library.isSaved(card.roomId) ? I18n.s.roomUnsave : I18n.s.roomSave)
                onClicked: card.draft ? card.removeRequested() : Library.toggleSaved(card.roomId)
            }
        }

        Text {
            id: title
            anchors.top: artTile.bottom
            anchors.topMargin: 12
            width: card.tile
            text: card.name
            color: K.text
            font.family: Theme.fontFamily
            font.pixelSize: 14
            font.weight: Font.Bold
            elide: Text.ElideRight
        }
        Text {
            anchors.top: title.bottom
            anchors.topMargin: 3
            width: card.tile
            text: card.draft ? I18n.s.draftLocal
                  : (card.description || (card.fandomId ? Fandoms.nameOf(card.fandomId) : (card.format === "music" ? I18n.s.roomMusic : I18n.s.roomVideo)))
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 12
            elide: Text.ElideRight
        }
    }
}
