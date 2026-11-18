import QtQuick
import QtQuick.Controls
import Katsodi.App
import Katsodi.Ui

// The main play / pause control: a white disc with a dark mark, as in the
// reference players. Presses sink slightly; a ring shows keyboard focus.
AbstractButton {
    id: control
    property bool playing: false
    property int diameter: 52
    implicitWidth: diameter
    implicitHeight: diameter
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.Button
    scale: down ? 0.93 : hovered ? 1.04 : 1
    Behavior on scale { NumberAnimation { duration: K.fast; easing.type: K.easing } }
    background: Rectangle {
        radius: width / 2
        color: "#f4f4f2"
        opacity: control.enabled ? 1 : 0.5
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: width / 2
            color: "transparent"
            border.width: 2
            border.color: Theme.c.focusRing
            visible: control.visualFocus
        }
    }
    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: control.playing ? 0 : control.diameter * 0.04
            name: control.playing ? "pause" : "play"
            size: Math.round(control.diameter * 0.42)
            color: "#121212"
            stroke: 2.4
        }
    }
}
