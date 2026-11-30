import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The app's music player bar (design spec: docs/Features/Native Music
// Player.md): the playing track on the left, plain previous / next around a
// white play disc in the middle, and shuffle, repeat, volume and the full
// player grouped on the right. Progress fills the bar from the left.
Glass {
    id: bar
    property bool shown: Tune.index >= 0
    signal expandRequested()
    strong: true
    radius: 20
    implicitHeight: 84
    opacity: shown ? 1 : 0
    visible: opacity > 0
    transform: Translate { y: bar.shown ? 0 : 24; Behavior on y { NumberAnimation { duration: K.base; easing.type: K.easing } } }
    Behavior on opacity { NumberAnimation { duration: K.base } }

    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0") }

    // Progress fills the bar itself from the left, a lighter layer with a
    // clean edge; pressing or dragging anywhere on the bar outside the
    // buttons seeks, and hovering shows where and when.
    readonly property real progress: Tune.duration > 0 ? Math.min(1, Tune.position / Tune.duration) : 0
    Item {
        id: fillClip
        x: 0
        width: Math.round(bar.width * (seek.pressed ? seek.mouseX / bar.width : bar.progress))
        height: bar.height
        clip: true
        Behavior on width { enabled: !seek.pressed; NumberAnimation { duration: 240 } }
        Rectangle {
            width: bar.width
            height: bar.height
            radius: bar.radius
            color: Qt.alpha(K.text, 0.09)
        }
        Rectangle {
            anchors.right: parent.right
            width: 2
            height: parent.height
            visible: parent.width > bar.radius && parent.width < bar.width - bar.radius
            color: Qt.alpha(K.text, 0.35)
        }
    }
    MouseArea {
        id: seek
        anchors.fill: parent
        enabled: Tune.canSeek
        hoverEnabled: true
        preventStealing: true
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onReleased: (mouse) => Tune.seek(Math.max(0, Math.min(1, mouse.x / width)) * Tune.duration)
    }
    Rectangle {
        visible: seek.containsMouse && !seek.pressed && Tune.duration > 0
        x: seek.mouseX
        width: 1
        height: bar.height
        color: Qt.alpha(K.text, 0.25)
    }
    Text {
        textFormat: Text.PlainText
        visible: (seek.containsMouse || seek.pressed) && Tune.duration > 0
        x: Math.max(8, Math.min(bar.width - width - 8, seek.mouseX - width / 2))
        y: 4
        text: bar.clock(Math.max(0, Math.min(1, seek.mouseX / bar.width)) * Tune.duration)
        color: K.text
        font.family: Theme.fontFamily
        font.pixelSize: 11
        font.weight: Font.Medium
    }

    // Track: cover, title, artists. Clicking opens the full player.
    RowLayout {
        id: trackInfo
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 14
        width: Math.min(360, bar.width * 0.3)
        spacing: 14
        Rectangle {
            implicitWidth: 58; implicitHeight: 58; radius: 9
            color: Theme.c.selected
            clip: true
            layer.enabled: true
            Icon { anchors.centerIn: parent; name: "music"; size: 20; color: Theme.c.accent; visible: cover.status !== Image.Ready }
            Image {
                id: cover
                anchors.fill: parent
                source: Tune.current.cover || ""
                sourceSize: Qt.size(174, 174)
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                mipmap: true
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: Tune.current.title || ""
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 17
                font.weight: Font.Medium
                elide: Text.ElideRight
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: Tune.state === "error" ? (I18n.s[Tune.errorKey] || I18n.s.tuneError)
                      : Tune.state === "loading" ? I18n.s.loading
                      : Tune.current.artists || ""
                color: Tune.state === "error" ? Theme.c.danger : K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 14
                elide: Text.ElideRight
            }
        }
        // Takes the press, so the seek area under the bar does not.
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: bar.expandRequested() }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    // Transport, centred on the bar.
    Row {
        id: transport
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: bar.width < 820 ? (trackInfo.width + 14 - controls.width) / 2 : 0
        spacing: 14
        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            flat: true
            diameter: 44
            iconName: "previous"
            iconScale: 0.5
            tip: I18n.s.tunePrevious
            onClicked: Tune.previous()
        }
        PlayButton {
            anchors.verticalCenter: parent.verticalCenter
            diameter: 54
            playing: Tune.playing
            enabled: Tune.state !== "loading"
            Accessible.name: Tune.playing ? I18n.s.tunePause : I18n.s.tunePlay
            ToolTip.visible: hovered
            ToolTip.delay: 450
            ToolTip.text: Tune.playing ? I18n.s.tunePause : I18n.s.tunePlay
            onClicked: Tune.togglePlay()
        }
        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            flat: true
            diameter: 44
            iconName: "next"
            iconScale: 0.5
            tip: I18n.s.tuneNext
            onClicked: Tune.next()
        }
        Text {
            textFormat: Text.PlainText
            visible: bar.width >= 1000
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: 6
            text: bar.clock(Tune.position) + " / " + bar.clock(Tune.duration)
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
    }

    // Modes, volume, full player: one rounded group.
    Rectangle {
        id: controls
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.rightMargin: 14
        visible: bar.width >= 720
        width: group.implicitWidth + 16
        height: 54
        radius: 14
        color: K.glass
        border.width: 1
        border.color: K.stroke
        Row {
            id: group
            anchors.centerIn: parent
            spacing: 2
            IconButton {
                flat: true
                diameter: 40
                iconName: "shuffle"
                active: Tune.shuffle
                tip: I18n.s.tuneShuffle
                onClicked: Tune.shuffle = !Tune.shuffle
            }
            IconButton {
                flat: true
                diameter: 40
                iconName: Tune.repeat === "one" ? "repeatOne" : "repeat"
                active: Tune.repeat !== "off"
                tip: Tune.repeat === "off" ? I18n.s.tuneRepeatOff : Tune.repeat === "all" ? I18n.s.tuneRepeatAll : I18n.s.tuneRepeatOne
                onClicked: Tune.cycleRepeat()
            }
            IconButton {
                flat: true
                diameter: 40
                iconName: Tune.volume === 0 ? "volumeOff" : "volume"
                tip: Tune.canVolume ? I18n.s.tuneVolume : I18n.s.tuneSpotifyVolume
                onClicked: if (Tune.canVolume) Tune.volume = Tune.volume === 0 ? 70 : 0
            }
            Scrub {
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: 90
                visible: bar.width >= 980
                enabled: Tune.canVolume
                value: Tune.volume / 100
                onMoved: (v) => Tune.volume = Math.round(v * 100)
            }
            Rectangle { width: 1; height: 24; color: K.stroke; anchors.verticalCenter: parent.verticalCenter }
            IconButton { flat: true; diameter: 40; iconName: "expand"; tip: I18n.s.tuneOpen; onClicked: bar.expandRequested() }
            IconButton { flat: true; diameter: 40; iconName: "close"; tip: I18n.s.tuneStop; onClicked: Tune.stop() }
        }
    }
}
