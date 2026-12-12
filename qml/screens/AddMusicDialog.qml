import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Adding music to a music room: a track or a whole playlist or album
// (Spotify, YouTube, SoundCloud). It stays open to show what happened: how
// many tracks went in, or why not.
Popup {
    id: dialog
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(560, parent ? parent.width - 48 : 560)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: Qt.alpha(Theme.c.background, 0.7) }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: K.fast } }
    background: Glass { solid: true; radius: 20 }
    property bool sent: false
    onOpened: { sent = false; link.forceActiveFocus() }

    function add() {
        if (Room.addToQueue(link.text)) {
            sent = true
            link.clear()
        }
    }

    contentItem: ColumnLayout {
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 24
            Layout.bottomMargin: 0
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: I18n.s.addMusicTitle
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.Bold
            }
            IconButton { flat: true; iconName: "close"; tip: I18n.s.close; onClicked: dialog.close() }
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            text: I18n.s.addMusicAbout
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }
        Row {
            Layout.leftMargin: 24
            spacing: 18
            ServiceLogo { service: "spotify"; size: 22 }
            ServiceLogo { service: "youtube"; size: 22 }
            ServiceLogo { service: "soundcloud"; size: 22 }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            spacing: 8
            KTextField {
                id: link
                Layout.fillWidth: true
                iconName: "link"
                placeholderText: "https://open.spotify.com/playlist/…"
                maximumLength: 2048
                onAccepted: dialog.add()
            }
            KButton {
                kind: "accent"
                text: Room.queueing ? I18n.s.loading : I18n.s.queueAdd
                enabled: Room.canAddQueue && !Room.queueing && link.text.trim().length > 0
                onClicked: dialog.add()
            }
        }
        // What happened.
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            Layout.bottomMargin: 24
            visible: dialog.sent && (Room.queueing || Room.actionErrorKey !== "" || (Room.lastImport.found || 0) > 0)
            implicitHeight: outcome.implicitHeight + 24
            radius: 12
            color: Room.actionErrorKey ? Qt.alpha(Theme.c.danger, 0.12) : Qt.alpha(Theme.c.success, 0.12)
            RowLayout {
                id: outcome
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10
                BusyIndicator { visible: Room.queueing; running: visible && !K.still; implicitWidth: 22; implicitHeight: 22 }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: Room.queueing ? I18n.s.addMusicLoading
                          : Room.actionErrorKey ? (I18n.s[Room.actionErrorKey] || I18n.s.errorServer)
                          : I18n.s.musicRoomImported.replace("{added}", Room.lastImport.added || 0).replace("{found}", Room.lastImport.found || 0)
                            + (Room.playlist.title ? "  ·  " + Room.playlist.title : "")
                    color: Room.actionErrorKey ? Theme.c.danger : K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
            }
        }
        Item { implicitHeight: 6; visible: !dialog.sent }
    }
}
