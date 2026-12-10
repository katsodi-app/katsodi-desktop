import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The room's provider player, in one piece like a streaming site's: the
// picture and, fused under it, a control bar (play, volume, time, the
// shared timeline for hosts, the chat column and full screen). The video is
// drawn by the separate katsodi-player helper as a child window exactly over
// `surface`; this item reserves the space and shows state while it starts.
ColumnLayout {
    id: box
    spacing: 0
    property real maxVideoHeight: 560
    /** The room's full screen: the picture takes all the height it is given. */
    property bool full: false
    signal fullToggled()
    /** The chat column is hidden (theater view); the bar's button brings it back. */
    property bool chatHidden: false
    signal chatToggled()
    /** Where the page shows this item: the video is clipped to it while the page scrolls. */
    property Item viewport: null
    property bool music: Room.format === "music" || Room.syncKind === "soundcloud"
    /** Spotify, Twitch or a playlist: their own player in the frame, played by each person (no shared timeline). */
    readonly property bool embedOnly: Room.syncKind === "" && Room.embedUrl !== ""
    /** The control bar (a music room shows its own player instead). */
    property bool showControls: true

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), r = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }

    // Reports where the helper should draw: on every frame the window
    // renders (nothing renders while idle, so this costs nothing at rest).
    // The helper is a window: it cannot be clipped by the scene, so the
    // rectangle is cut to the window and to the scrolling page.
    function report() {
        const window = surface.Window.window
        if (!window)
            return
        const p = surface.mapToItem(null, 0, 0)
        let left = Math.max(0, p.x), top = Math.max(0, p.y)
        let right = Math.min(p.x + surface.width, window.width), bottom = Math.min(p.y + surface.height, window.height)
        if (box.viewport) {
            const v = box.viewport.mapToItem(null, 0, 0)
            left = Math.max(left, v.x)
            top = Math.max(top, v.y)
            right = Math.min(right, v.x + box.viewport.width)
            bottom = Math.min(bottom, v.y + box.viewport.height)
        }
        const w = right - left, h = bottom - top
        // Linux: the picture is an item of this scene, held by this stage.
        if (Platform.playerIsSceneItem && box.visible)
            Player.attachItem(surface)
        // Partly scrolled away: only a full picture is shown (a cut one would
        // lose its rounded corners and controls); a sliver hides it.
        const whole = h >= surface.height - 1 && w >= surface.width - 1
        Player.setSurface(window, left, top, Math.max(0, w), Math.max(0, h),
                          box.visible && w > 40 && h > 40 && (whole || !box.viewport))
    }
    Connections {
        target: surface.Window.window
        function onAfterAnimating() { box.report() }
    }
    onVisibleChanged: report()
    Component.onCompleted: Qt.callLater(report)
    Component.onDestruction: {
        const window = surface.Window.window
        if (window)
            Player.setSurface(window, 0, 0, 0, 0, false)
    }

    // The picture and its bar: one rounded block.
    Rectangle {
        id: frame
        Layout.fillWidth: true
        Layout.fillHeight: box.full && !box.music
        // A playlist widget (Spotify, SoundCloud set, YouTube playlist) needs room for its list.
        Layout.preferredHeight: picture.Layout.preferredHeight + (bar.visible ? bar.implicitHeight : 0)
                                + (slowHint.visible ? slowHint.implicitHeight + 12 : 0)
        radius: 16
        color: Theme.c.surfaceElevated
        border.width: 1
        border.color: K.stroke
        clip: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            Rectangle {
                id: picture
                color: "#000000"
                radius: 15
                Layout.fillWidth: true
                Layout.fillHeight: box.full && !box.music
                Layout.preferredHeight: box.music ? (box.embedOnly ? 380 : 166)
                                                  : Math.min(Math.round(width * 9 / 16), box.full ? 100000 : box.maxVideoHeight)

                Item {
                    id: surface
                    anchors.fill: parent
                    onWidthChanged: box.report()
                    onHeightChanged: box.report()
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 40, 420)
                    visible: Player.state !== "ready"
                    spacing: 12
                    BusyIndicator {
                        Layout.alignment: Qt.AlignHCenter
                        visible: Player.state === "starting" || Player.state === "loading" || Player.state === "off"
                        running: visible && !K.still
                        implicitWidth: 34; implicitHeight: 34
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        // The helper's code after the message, so a report says which failure it was.
                        text: Player.state === "error" ? (I18n.s[Player.errorKey] || I18n.s.playerFailed)
                                                         + (/^[a-z_]{1,24}$/.test(Player.errorCode) ? " (" + Player.errorCode + ")" : "")
                              : Player.state === "loading" ? I18n.s.playerLoading
                              : I18n.s.playerStarting
                        color: Player.state === "error" ? Theme.c.danger : "#c8c8c8"
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        visible: Player.state === "error"
                        spacing: 8
                        KButton {
                            small: true; kind: "ghost"
                            visible: Player.errorKey !== "playerBlocked" && Player.errorKey !== "playerUnavailable"
                            text: I18n.s.playerRetry
                            onClicked: Player.retry()
                        }
                        KButton {
                            small: true; kind: "primary"
                            iconName: "link"
                            text: I18n.s.stageOpenSource
                            onClicked: Links.openExternal(Room.source)
                        }
                    }
                }
            }

            // Still loading after 10 s: load again, or ask support. Under the
            // picture, since the player's window may already cover it.
            RowLayout {
                id: slowHint
                visible: Player.loadingSlow
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 10
                Layout.topMargin: 8
                Layout.bottomMargin: 4
                spacing: 8
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: I18n.s.playerSlow
                    color: Theme.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                }
                KButton {
                    small: true; kind: "primary"
                    iconName: "repeat"
                    text: I18n.s.playerReload
                    onClicked: Player.reload()
                }
                KButton {
                    small: true; kind: "ghost"
                    text: I18n.s.playerSupport
                    onClicked: Links.openExternal(Player.supportUrl)
                }
            }

            // The control bar: the shared timeline as a thin line on top, then
            // play, volume and time on the left, the view buttons on the right.
            ColumnLayout {
                id: bar
                Layout.fillWidth: true
                visible: box.showControls
                spacing: 0
                Slider {
                    id: seek
                    Layout.fillWidth: true
                    Layout.leftMargin: 6
                    Layout.rightMargin: 6
                    implicitHeight: 14
                    visible: !box.embedOnly
                    padding: 0
                    from: 0
                    to: Math.max(1, Player.duration)
                    enabled: Room.playerControl && Player.duration > 0 && Player.state === "ready"
                    value: pressed ? value : Player.position
                    onPressedChanged: if (!pressed) Player.seek(value)
                    hoverEnabled: true
                    // Below the line: the player above is a native window that hides tips.
                    ToolTip {
                        visible: seek.hovered && !Room.playerControl
                        delay: 450
                        text: I18n.s.playerHostOnly
                        x: (seek.width - implicitWidth) / 2
                        y: seek.height + 4
                    }
                    Accessible.name: I18n.s.stageSource
                    background: Rectangle {
                        x: seek.leftPadding
                        y: seek.topPadding + seek.availableHeight / 2 - height / 2
                        width: seek.availableWidth
                        height: seek.hovered || seek.pressed ? 5 : 3
                        radius: height / 2
                        color: K.stroke
                        Behavior on height { NumberAnimation { duration: K.fast } }
                        Rectangle {
                            width: seek.visualPosition * parent.width
                            height: parent.height
                            radius: parent.radius
                            color: Theme.c.primary
                        }
                    }
                    handle: Rectangle {
                        x: seek.leftPadding + seek.visualPosition * (seek.availableWidth - width)
                        y: seek.topPadding + seek.availableHeight / 2 - height / 2
                        width: 12; height: 12; radius: 6
                        visible: seek.enabled && (seek.hovered || seek.pressed)
                        color: Theme.c.primary
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 4
                    spacing: 4
                    IconButton {
                        visible: !box.embedOnly
                        flat: true; diameter: 38
                        iconName: Player.playing ? "pause" : "play"
                        // Members follow the room's timeline; they play on their own only before there is one.
                        enabled: Player.state === "ready" && (Room.playerControl || Room.playback === "")
                        tipSide: "right"
                        tip: enabled || Room.playerControl ? (Player.playing ? I18n.s.playerPause : I18n.s.playerPlay)
                                                        : I18n.s.playerHostOnly
                        onClicked: Player.togglePlay()
                    }
                    IconButton {
                        flat: true; diameter: 38
                        iconName: Player.volume === 0 ? "volumeOff" : "volume"
                        tipSide: "right"
                        tip: I18n.s.playerVolume
                        onClicked: Player.volume = Player.volume === 0 ? 80 : 0
                    }
                    Slider {
                        id: volume
                        implicitWidth: 84
                        from: 0; to: 100
                        value: Player.volume
                        onMoved: Player.volume = Math.round(value)
                        Accessible.name: I18n.s.playerVolume
                        background: Rectangle {
                            x: volume.leftPadding
                            y: volume.topPadding + volume.availableHeight / 2 - height / 2
                            width: volume.availableWidth
                            height: 3
                            radius: 2
                            color: K.stroke
                            Rectangle { width: volume.visualPosition * parent.width; height: parent.height; radius: 2; color: K.text }
                        }
                        handle: Rectangle {
                            x: volume.leftPadding + volume.visualPosition * (volume.availableWidth - width)
                            y: volume.topPadding + volume.availableHeight / 2 - height / 2
                            width: 10; height: 10; radius: 5
                            color: K.text
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.leftMargin: 8
                        visible: !box.embedOnly
                        text: box.clock(seek.pressed ? seek.value : Player.position)
                              + (Player.duration > 0 ? " / " + box.clock(Player.duration) : "")
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.leftMargin: 8
                        Layout.fillWidth: true
                        visible: box.embedOnly || (Room.playback === "" && Player.state === "ready")
                        text: box.embedOnly ? I18n.s.playerEmbedOwn.replace("{provider}", Room.embedProvider) : I18n.s.playerIndependent
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                    Item { Layout.fillWidth: true; visible: !(box.embedOnly || (Room.playback === "" && Player.state === "ready")) }
                    IconButton {
                        flat: true; diameter: 38; tipSide: "left"
                        iconName: box.chatHidden ? "chat" : "theater"
                        tip: box.chatHidden ? I18n.s.chatShow : I18n.s.chatHide
                        onClicked: box.chatToggled()
                    }
                    IconButton {
                        flat: true; diameter: 38; tipSide: "left"
                        iconName: box.full ? "collapse" : "expand"
                        tip: box.full ? I18n.s.stageExitFull : I18n.s.stageFull
                        onClicked: box.fullToggled()
                    }
                }
            }
        }
    }
}
