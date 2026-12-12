import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// A room, a track or a fandom in the home feed, as a compact row card like
// the quick tiles: the picture on the left, the name, a quieter line and why
// it is in the feed on the right. A track's play button listens in a room.
AbstractButton {
    id: card
    /** "room", "track" or "fandom". */
    property string kind: "track"
    property string title
    property string subtitle
    property string reason
    /** A track's cover (https) or a poster ("fandoms/x.webp"). */
    property string image: ""
    property string initials: "K"
    property string fandomId: ""
    property int order: 0
    signal playRequested()

    implicitHeight: 112
    hoverEnabled: true
    Accessible.name: title + (subtitle ? ", " + subtitle : "") + (reason ? ". " + reason : "")
    opacity: K.still ? 1 : 0
    transform: Translate { id: rise; y: K.still ? 0 : 12 }
    Component.onCompleted: reveal.start()

    SequentialAnimation {
        id: reveal
        PauseAnimation { duration: K.still ? 0 : Math.min(card.order % 12, 10) * 35 }
        ParallelAnimation {
            NumberAnimation { target: card; property: "opacity"; to: 1; duration: K.base }
            NumberAnimation { target: rise; property: "y"; to: 0; duration: K.slow; easing.type: Easing.OutCubic }
        }
    }

    background: Rectangle {
        radius: K.rCard
        color: card.hovered ? K.hover : K.raised
        border.width: card.visualFocus ? 2 : 0
        border.color: Theme.c.focusRing
        Behavior on color { ColorAnimation { duration: K.fast } }
    }
    contentItem: RowLayout {
        spacing: 14
        Item {
            Layout.preferredWidth: card.height
            Layout.fillHeight: true
            Rectangle {
                visible: card.kind === "track"
                anchors.fill: parent
                radius: K.rCard
                color: K.sunken
                clip: true
                Image {
                    id: cover
                    anchors.fill: parent
                    source: card.kind === "track" ? card.image : ""
                    sourceSize: Qt.size(224, 224)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
                Icon {
                    visible: cover.status !== Image.Ready
                    anchors.centerIn: parent
                    name: "music"
                    size: 28
                    color: K.muted
                }
            }
            Poster {
                visible: card.kind !== "track"
                anchors.fill: parent
                radius: K.rCard
                art: card.kind !== "track" ? card.image : ""
                initials: card.initials
            }
            IconButton {
                visible: card.kind === "track" && (card.hovered || card.visualFocus)
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 6
                diameter: 36
                iconName: "play"
                active: true
                enabled: !Music.busy
                tip: Music.roomTakesTracks ? I18n.s.musicListenHere : I18n.s.musicListen
                onClicked: card.playRequested()
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            Layout.rightMargin: 8
            spacing: 3
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: card.title
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.Bold
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                visible: text.length > 0
                text: card.subtitle
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                visible: text.length > 0
                text: card.reason
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
        }
        IconButton {
            readonly property bool followed: Library.version >= 0 && Library.isFollowed(card.fandomId)
            visible: card.kind === "fandom"
            Layout.rightMargin: 10
            diameter: 32
            iconName: "star"
            flat: true
            active: followed
            tip: followed ? I18n.s.following : I18n.s.follow
            onClicked: Library.toggleFollowed(card.fandomId)
        }
    }
}
