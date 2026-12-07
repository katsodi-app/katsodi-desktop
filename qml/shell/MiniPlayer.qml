import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The room's picture in a corner while you are elsewhere in the app, like a
// call's pop-out on chat apps: a 16:9 picture with a bar above (back to the
// room, close) and a bar below (what plays, play/pause, expand). Drag it by
// a bar; it settles in the nearest corner. The picture is the same helper
// window as on the room's stage (it moves here), so nothing restarts.
Item {
    id: mini
    property bool shown: false
    /** The area it may sit in (window coordinates). */
    property rect area: Qt.rect(0, 0, 800, 600)
    signal returnRequested()
    signal closeRequested()
    readonly property int videoWidth: 336
    readonly property int videoHeight: Math.round(videoWidth * 9 / 16)
    width: videoWidth + 2
    height: frame.implicitHeight
    visible: shown
    z: 50

    // 0 top left, 1 top right, 2 bottom left, 3 bottom right.
    property int corner: 3
    readonly property real homeX: corner % 2 === 0 ? area.x + 16 : area.x + area.width - width - 16
    readonly property real homeY: corner < 2 ? area.y + 16 : area.y + area.height - height - 16
    property bool dragging: false
    x: dragging ? x : homeX
    y: dragging ? y : homeY
    Behavior on x { enabled: !mini.dragging && !K.still; NumberAnimation { duration: K.base; easing.type: K.easing } }
    Behavior on y { enabled: !mini.dragging && !K.still; NumberAnimation { duration: K.base; easing.type: K.easing } }

    function settle() {
        const cx = x + width / 2, cy = y + height / 2
        corner = (cy < area.y + area.height / 2 ? 0 : 2) + (cx < area.x + area.width / 2 ? 0 : 1)
        dragging = false
        Qt.callLater(report)
    }

    // Where the helper draws: every rendered frame while shown.
    function report() {
        const window = surface.Window.window
        if (!window)
            return
        const p = surface.mapToItem(null, 0, 0)
        if (Platform.playerIsSceneItem && mini.shown)
            Player.attachItem(surface)
        // While it is dragged the picture (a separate window) steps aside, so the
        // frame moves smoothly; it comes back where the player settles.
        Player.setSurface(window, p.x, p.y, surface.width, surface.height, mini.shown && !mini.dragging)
    }
    Connections {
        target: mini.shown ? surface.Window.window : null
        function onAfterAnimating() { mini.report() }
    }
    onShownChanged: {
        if (shown) Qt.callLater(report)
        else {
            // Hand the picture back: hidden until the stage reports again.
            const window = surface.Window.window
            if (window)
                Player.setSurface(window, 0, 0, 0, 0, false)
        }
    }

    // A bar moves the player from anywhere on it, its buttons included: a
    // press that moves drags, a click still clicks.
    component Bar: Item {
        Layout.fillWidth: true
        implicitHeight: 38
        DragHandler {
            target: mini
            dragThreshold: 4
            grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfDifferentType
            cursorShape: active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            onActiveChanged: active ? mini.dragging = true : mini.settle()
        }
        HoverHandler { cursorShape: Qt.OpenHandCursor }
    }

    Rectangle {
        id: frame
        width: parent.width
        implicitHeight: column.implicitHeight + 2
        radius: 14
        color: Theme.c.surfaceElevated
        border.width: 1
        border.color: K.strokeStrong

        ColumnLayout {
            id: column
            x: 1
            y: 1
            width: mini.videoWidth
            spacing: 0

            // Above: back to the room, close.
            Bar {
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 4
                    spacing: 4
                    AbstractButton {
                        Layout.fillWidth: true
                        implicitHeight: 30
                        hoverEnabled: true
                        Accessible.name: I18n.s.nowReturn
                        onClicked: mini.returnRequested()
                        background: Rectangle { radius: 8; color: parent.hovered ? K.glass : "transparent" }
                        contentItem: RowLayout {
                            spacing: 6
                            Icon { Layout.leftMargin: 4; name: "back"; size: 14; color: K.text }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: Room.name
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                        }
                    }
                    IconButton {
                        flat: true; diameter: 30; iconScale: 0.5
                        iconName: "close"
                        tip: I18n.s.miniClose
                        onClicked: mini.closeRequested()
                    }
                }
            }

            // The picture (the helper's window sits exactly here).
            Rectangle {
                Layout.preferredWidth: mini.videoWidth
                Layout.preferredHeight: mini.videoHeight
                color: "#000000"
                Item {
                    id: surface
                    anchors.fill: parent
                }
                // While dragged: a calm placeholder where the picture was.
                Icon {
                    anchors.centerIn: parent
                    visible: mini.dragging
                    name: "video"
                    size: 28
                    color: K.muted
                }
                BusyIndicator {
                    anchors.centerIn: parent
                    visible: Player.state !== "ready" && Player.state !== "error"
                    running: visible && !K.still
                    implicitWidth: 28; implicitHeight: 28
                }
            }

            // Below: what plays, play/pause, back to the full stage.
            Bar {
                implicitHeight: 44
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 4
                    spacing: 4
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: Room.media.title || (Room.source ? Links.host(Room.source) : "")
                            color: K.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: Room.playback === "playing" ? I18n.s.roomLive : Room.playback === "paused" ? I18n.s.playbackPaused : I18n.s.playbackNone
                            color: Room.playback === "playing" ? Theme.c.danger : K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                    }
                    IconButton {
                        visible: Room.syncKind !== ""
                        flat: true; diameter: 32; iconScale: 0.5
                        iconName: Player.playing ? "pause" : "play"
                        enabled: Player.state === "ready"
                        tip: Player.playing ? I18n.s.playerPause : I18n.s.playerPlay
                        onClicked: Player.togglePlay()
                    }
                    IconButton {
                        flat: true; diameter: 32; iconScale: 0.5
                        iconName: Player.volume === 0 ? "volumeOff" : "volume"
                        tip: I18n.s.playerVolume
                        onClicked: Player.volume = Player.volume === 0 ? 80 : 0
                    }
                    IconButton {
                        flat: true; diameter: 32; iconScale: 0.5
                        iconName: "expand"
                        tip: I18n.s.nowReturn
                        onClicked: mini.returnRequested()
                    }
                }
            }
        }
    }
}
