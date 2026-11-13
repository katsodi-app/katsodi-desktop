import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The app's music player bar: the playing track on the left, transport in
// the middle with a thin progress line, shuffle / repeat / volume and the
// full player on the right. Shown while the personal queue has a track.
Glass {
    id: bar
    property bool shown: Tune.index >= 0
    signal expandRequested()
    strong: true
    radius: 22
    implicitHeight: 76
    opacity: shown ? 1 : 0
    visible: opacity > 0
    transform: Translate { y: bar.shown ? 0 : 24; Behavior on y { NumberAnimation { duration: K.base; easing.type: K.easing } } }
    Behavior on opacity { NumberAnimation { duration: K.base } }

    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0") }

    // Progress along the top edge; seeking where the provider allows it.
    Scrub {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.topMargin: -2
        implicitHeight: 12
        fill: Theme.c.accent
        enabled: Tune.canSeek
        value: Tune.duration > 0 ? Tune.position / Tune.duration : 0
        onMoved: (v) => Tune.seek(v * Tune.duration)
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 14

        // Track: cover, title, artists. Clicking opens the full player.
        RowLayout {
            Layout.preferredWidth: Math.min(320, bar.width * 0.32)
            Layout.fillWidth: bar.width < 720
            spacing: 12
            Rectangle {
                implicitWidth: 52; implicitHeight: 52; radius: 10
                color: Theme.c.selected
                clip: true
                Icon { anchors.centerIn: parent; name: "music"; size: 20; color: Theme.c.accent; visible: cover.status !== Image.Ready }
                Image {
                    id: cover
                    anchors.fill: parent
                    source: Tune.current.cover || ""
                    sourceSize: Qt.size(104, 104)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    text: Tune.current.title || ""
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: Tune.state === "error" ? (I18n.s[Tune.errorKey] || I18n.s.tuneError)
                          : Tune.state === "loading" ? I18n.s.loading
                          : Tune.current.artists || ""
                    color: Tune.state === "error" ? Theme.c.danger : K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
            }
            TapHandler { onTapped: bar.expandRequested() }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }

        Item { Layout.fillWidth: true; visible: bar.width >= 720 }

        // Transport.
        RowLayout {
            spacing: 6
            IconButton { iconName: "previous"; tip: I18n.s.tunePrevious; onClicked: Tune.previous() }
            IconButton {
                diameter: 48
                iconName: Tune.playing ? "pause" : "play"
                active: true
                tip: Tune.playing ? I18n.s.tunePause : I18n.s.tunePlay
                enabled: Tune.state !== "loading"
                onClicked: Tune.togglePlay()
            }
            IconButton { iconName: "next"; tip: I18n.s.tuneNext; onClicked: Tune.next() }
            Text {
                visible: bar.width >= 900
                text: bar.clock(Tune.position) + " / " + bar.clock(Tune.duration)
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                Layout.leftMargin: 8
            }
        }

        Item { Layout.fillWidth: true; visible: bar.width >= 720 }

        // Modes, volume, full player.
        RowLayout {
            visible: bar.width >= 720
            spacing: 4
            IconButton {
                iconName: "shuffle"
                active: Tune.shuffle
                tip: I18n.s.tuneShuffle
                onClicked: Tune.shuffle = !Tune.shuffle
            }
            IconButton {
                iconName: Tune.repeat === "one" ? "repeatOne" : "repeat"
                active: Tune.repeat !== "off"
                tip: Tune.repeat === "off" ? I18n.s.tuneRepeatOff : Tune.repeat === "all" ? I18n.s.tuneRepeatAll : I18n.s.tuneRepeatOne
                onClicked: Tune.cycleRepeat()
            }
            Icon {
                name: Tune.volume === 0 ? "volumeOff" : "volume"
                size: 18
                color: Tune.canVolume ? K.text : K.muted
                Layout.leftMargin: 6
            }
            Scrub {
                implicitWidth: 96
                enabled: Tune.canVolume
                value: Tune.volume / 100
                onMoved: (v) => Tune.volume = Math.round(v * 100)
                ToolTip.visible: !Tune.canVolume && volumeHover.hovered
                ToolTip.text: I18n.s.tuneSpotifyVolume
                HoverHandler { id: volumeHover }
            }
            IconButton { iconName: "expand"; tip: I18n.s.tuneOpen; onClicked: bar.expandRequested() }
            IconButton { iconName: "close"; tip: I18n.s.tuneStop; onClicked: Tune.stop() }
        }
    }
}
