import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The full player over the whole window: the cover, title and artists,
// a progress bar with times, transport, volume, and what plays next. The
// backdrop is the cover itself, blurred and darkened.
Popup {
    id: view
    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: K.fast } }
    Overlay.modal: Item {}

    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0") }
    readonly property bool narrow: width < 900

    background: Rectangle {
        color: Theme.c.background
        clip: true
        Image {
            id: backdropArt
            anchors.fill: parent
            source: Tune.current.cover || ""
            sourceSize: Qt.size(320, 320)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: false
        }
        MultiEffect {
            anchors.fill: parent
            source: backdropArt
            visible: backdropArt.status === Image.Ready
            blurEnabled: true
            blur: 1
            blurMax: 64
            saturation: 0.1
            brightness: -0.35
        }
        Rectangle { anchors.fill: parent; color: Qt.alpha(Theme.c.background, 0.55) }
    }

    contentItem: Item {
        Keys.onSpacePressed: Tune.togglePlay()

        IconButton {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 14
            flat: true
            iconName: "down"
            tip: I18n.s.tuneClose
            onClicked: view.close()
        }

        GridLayout {
            anchors.fill: parent
            anchors.margins: view.narrow ? 24 : 64
            anchors.topMargin: 64
            columns: view.narrow ? 1 : 2
            columnSpacing: 64
            rowSpacing: 28

            // Left: cover, title, progress, transport, volume.
            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: view.narrow ? -1 : Math.min(560, view.width * 0.42)
                Layout.fillWidth: view.narrow
                spacing: 20
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Math.min(parent.width, view.height - 380, 560)
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: 14
                    color: Theme.c.selected
                    clip: true
                    layer.enabled: true
                    Icon { anchors.centerIn: parent; name: "music"; size: 64; color: Theme.c.accent; visible: big.status !== Image.Ready }
                    Image {
                        id: big
                        anchors.fill: parent
                        source: Tune.current.cover || ""
                        sourceSize: Qt.size(1000, 1000)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: Tune.current.title || ""
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 30
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: Tune.current.artists || ""
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        elide: Text.ElideRight
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: Tune.current.kind === "spotify"
                        text: I18n.s.tuneSpotifyPreview
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: Tune.state === "error"
                        text: I18n.s[Tune.errorKey] || I18n.s.tuneError
                        color: Theme.c.danger
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Scrub {
                        Layout.fillWidth: true
                        enabled: Tune.canSeek
                        value: Tune.duration > 0 ? Tune.position / Tune.duration : 0
                        onMoved: (v) => Tune.seek(v * Tune.duration)
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Text { textFormat: Text.PlainText; text: view.clock(Tune.position); color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 13 }
                        Item { Layout.fillWidth: true }
                        Text { textFormat: Text.PlainText; text: view.clock(Tune.duration); color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 13 }
                    }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 14
                    IconButton {
                        flat: true
                        diameter: 46
                        iconName: "shuffle"
                        active: Tune.shuffle
                        tip: I18n.s.tuneShuffle
                        onClicked: Tune.shuffle = !Tune.shuffle
                    }
                    IconButton { flat: true; diameter: 54; iconScale: 0.5; iconName: "previous"; tip: I18n.s.tunePrevious; onClicked: Tune.previous() }
                    PlayButton {
                        diameter: 72
                        playing: Tune.playing
                        enabled: Tune.state !== "loading"
                        Accessible.name: Tune.playing ? I18n.s.tunePause : I18n.s.tunePlay
                        onClicked: Tune.togglePlay()
                    }
                    IconButton { flat: true; diameter: 54; iconScale: 0.5; iconName: "next"; tip: I18n.s.tuneNext; onClicked: Tune.next() }
                    IconButton {
                        flat: true
                        diameter: 46
                        iconName: Tune.repeat === "one" ? "repeatOne" : "repeat"
                        active: Tune.repeat !== "off"
                        tip: Tune.repeat === "off" ? I18n.s.tuneRepeatOff : Tune.repeat === "all" ? I18n.s.tuneRepeatAll : I18n.s.tuneRepeatOne
                        onClicked: Tune.cycleRepeat()
                    }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 340
                    spacing: 12
                    Icon { name: Tune.volume === 0 ? "volumeOff" : "volume"; size: 18; color: Tune.canVolume ? K.text : K.muted }
                    Scrub {
                        Layout.fillWidth: true
                        enabled: Tune.canVolume
                        value: Tune.volume / 100
                        onMoved: (v) => Tune.volume = Math.round(v * 100)
                    }
                }
            }

            // Right: up next.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !view.narrow
                spacing: 12
                Text {
                    textFormat: Text.PlainText
                    text: I18n.s.tuneUpNext
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 26
                    font.weight: Font.Bold
                }
                ListView {
                    id: upNext
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: Tune.queue
                    spacing: 2
                    currentIndex: Tune.index
                    ScrollBar.vertical: ScrollBar {}
                    onCurrentIndexChanged: positionViewAtIndex(Math.max(0, currentIndex), ListView.Beginning)
                    delegate: Rectangle {
                        id: item
                        required property var modelData
                        required property int index
                        readonly property bool isCurrent: index === Tune.index
                        width: ListView.view.width
                        height: 62
                        radius: 12
                        color: isCurrent ? Qt.alpha(Theme.c.accent, 0.16) : over.hovered ? K.glass : "transparent"
                        opacity: index < Tune.index ? 0.5 : 1
                        HoverHandler { id: over }
                        TapHandler { onTapped: Tune.playAt(item.index) }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 12
                            Rectangle {
                                implicitWidth: 44; implicitHeight: 44; radius: 8
                                color: Theme.c.selected
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: item.modelData.cover
                                    sourceSize: Qt.size(88, 88)
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: item.modelData.title
                                    color: item.isCurrent ? Theme.c.accent : K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 16
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: item.modelData.artists
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }
                            }
                            Icon { visible: item.isCurrent && Tune.playing; name: "wave"; size: 18; color: Theme.c.accent }
                        }
                    }
                }
            }
        }
    }
}
