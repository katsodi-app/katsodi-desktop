import QtQuick
import Katsodi.App
import Katsodi.Ui

// A thin progress / volume bar: click or drag to set a value in 0..1.
// While dragging, `value` follows the pointer and `moved(value)` fires on
// release only, so a player is not flooded with seeks.
Item {
    id: scrub
    property real value: 0
    property bool enabled: true
    property color fill: K.text
    signal moved(real value)
    readonly property real shown: area.pressed ? area.dragValue : Math.max(0, Math.min(1, value))
    implicitHeight: 18
    implicitWidth: 200
    opacity: enabled ? 1 : 0.45

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: area.containsMouse || area.pressed ? 6 : 4
        radius: height / 2
        color: Qt.alpha(K.text, 0.18)
        Behavior on height { NumberAnimation { duration: K.fast } }
        Rectangle {
            width: parent.width * scrub.shown
            height: parent.height
            radius: parent.radius
            color: scrub.fill
        }
    }
    Rectangle {
        visible: scrub.enabled && (area.containsMouse || area.pressed)
        width: 14; height: 14; radius: 7
        color: "white"
        x: Math.max(0, Math.min(scrub.width - width, scrub.width * scrub.shown - width / 2))
        anchors.verticalCenter: parent.verticalCenter
    }
    MouseArea {
        id: area
        property real dragValue: 0
        anchors.fill: parent
        enabled: scrub.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        function at(x) { return Math.max(0, Math.min(1, x / width)) }
        onPressed: (mouse) => dragValue = at(mouse.x)
        onPositionChanged: (mouse) => { if (pressed) dragValue = at(mouse.x) }
        onReleased: (mouse) => scrub.moved(at(mouse.x))
    }
}
