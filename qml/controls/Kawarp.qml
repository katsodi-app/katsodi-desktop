import QtQuick
import QtQuick.Effects
import Katsodi.App
import Katsodi.Ui

// A cover as a living backdrop (kawarp by Better Lyrics, MIT): the cover is
// blurred once at a small size, then warped by slow noise on the GPU. A new
// cover fades in over the old one. Still when motion is reduced, in Low
// resource mode or while hidden.
Item {
    id: root
    /** The cover's address (https or an image provider). */
    property string source: ""
    property real intensity: 1.0
    property real saturation: 1.5
    /** > 1 zooms into the middle. */
    property real zoom: 1.12
    property real speed: 1.0
    /** False: the picture stands still (window in the background). */
    property bool running: true
    readonly property bool ready: a.ready || b.ready
    clip: true

    // Two layers: the visible one and the one that fades in on top.
    property bool front: false
    onSourceChanged: {
        const next = front ? a : b
        next.url = source
        front = !front
    }
    Component.onCompleted: { a.url = source; front = false }

    property real time: 0
    FrameAnimation {
        running: root.visible && root.running && !K.still && (a.ready || b.ready)
        onTriggered: root.time += frameTime * root.speed
    }

    component Layer: Item {
        id: layer
        property string url: ""
        readonly property bool ready: picture.status === Image.Ready && url !== ""
        anchors.fill: parent

        Image {
            id: picture
            width: 128
            height: 128
            visible: false
            source: layer.url
            sourceSize: Qt.size(128, 128)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true
        }
        // The blur, done once per cover (its layer redraws only when the picture changes).
        MultiEffect {
            id: blurred
            width: 128
            height: 128
            visible: false
            source: picture
            blurEnabled: true
            blur: 1.0
            blurMax: 48
            autoPaddingEnabled: false
            layer.enabled: true
            layer.smooth: true
        }
        ShaderEffect {
            anchors.fill: parent
            visible: layer.ready
            property variant source: blurred
            property real time: root.time
            property real intensity: root.intensity
            property real saturation: root.saturation
            property real dithering: 0.008
            property real scale: root.zoom
            property size resolution: Qt.size(width, height)
            property color tint: Qt.rgba(0.157, 0.157, 0.235, 1)
            property real tintIntensity: 0.15
            fragmentShader: "qrc:/katsodi/shaders/kawarp.frag.qsb"
        }
    }

    Layer { id: a; opacity: root.front ? 0 : 1; Behavior on opacity { NumberAnimation { duration: K.slow * 2; easing.type: Easing.InOutSine } } }
    Layer { id: b; opacity: root.front ? 1 : 0; Behavior on opacity { NumberAnimation { duration: K.slow * 2; easing.type: Easing.InOutSine } } }
}
