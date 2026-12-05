import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The players a video room plays from a link: their logos and one field for
// the link. Every one of them keeps the room on one timeline in the app
// (live channels follow play and pause). A logo puts an example of its link
// shape in the field. Hosts paste and play; members see what is supported.
ColumnLayout {
    id: box
    /** A smaller heading (inside the empty player). */
    property bool compact: false
    signal played()
    spacing: 12

    readonly property var players: [
        { id: "youtube", example: "https://www.youtube.com/watch?v=…" },
        { id: "vk", example: "https://vkvideo.ru/video-…_…" },
        { id: "twitch", example: "https://www.twitch.tv/…" },
        { id: "kick", example: "https://kick.com/…" },
        { id: "vimeo", example: "https://vimeo.com/…" },
        { id: "rutube", example: "https://rutube.ru/video/…" },
        { id: "ok", example: "https://ok.ru/video/…" },
        { id: "googledrive", example: "https://drive.google.com/file/d/…/view" },
        { id: "tiktok", example: "https://www.tiktok.com/@…/video/…" }
    ]
    property int picked: 0

    function play() {
        const link = field.text.trim()
        if (link && Room.playNow(link)) {
            field.text = ""
            box.played()
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 3
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: I18n.s.linkServicesTitle
            color: K.text
            font.family: Theme.fontFamily
            font.pixelSize: box.compact ? 15 : 17
            font.weight: Font.Bold
            wrapMode: Text.WordWrap
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: I18n.s.linkServicesAbout
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: box.players
            delegate: AbstractButton {
                id: chip
                required property var modelData
                required property int index
                readonly property bool on: box.picked === index
                hoverEnabled: true
                implicitHeight: 44
                implicitWidth: logo.implicitWidth + 28
                Accessible.name: logo.names[modelData.id] || modelData.id
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: I18n.s.homeServiceSync
                background: Rectangle {
                    radius: 13
                    color: chip.on ? Qt.alpha(K.text, 0.12) : chip.hovered ? K.glassHover : K.glass
                    border.width: chip.on || chip.visualFocus ? 2 : 1
                    border.color: chip.visualFocus ? Theme.c.focusRing : chip.on ? Qt.alpha(K.text, 0.35) : K.stroke
                    Behavior on color { ColorAnimation { duration: K.fast } }
                }
                contentItem: Item {
                    ServiceLogo {
                        id: logo
                        anchors.centerIn: parent
                        service: chip.modelData.id
                        size: 20
                    }
                }
                onClicked: { box.picked = index; field.forceActiveFocus() }
            }
        }
    }

    // The link (hosts only).
    RowLayout {
        Layout.fillWidth: true
        visible: Room.canControl
        spacing: 10
        KTextField {
            id: field
            Layout.fillWidth: true
            iconName: "link"
            placeholderText: box.players[box.picked].example
            maximumLength: 2048
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
            onAccepted: box.play()
        }
        KButton {
            text: Room.queueing ? I18n.s.loading : I18n.s.linkServicesPlay
            iconName: "play"
            enabled: field.text.trim() !== "" && !Room.queueing && Room.joined
            onClicked: box.play()
        }
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        visible: !Room.canControl
        text: I18n.s.servicesHostOnly
        color: K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
}
