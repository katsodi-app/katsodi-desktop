import QtQuick
import QtQuick.Controls
import Katsodi.App
import Katsodi.Ui

// Glass pill input with an optional leading icon.
TextField {
    id: control
    property string iconName: ""
    implicitHeight: K.hControl
    leftPadding: iconName ? 38 : 12
    rightPadding: 12
    font.family: Theme.fontFamily
    font.pixelSize: 14
    color: Theme.c.foreground
    placeholderTextColor: K.faint
    selectionColor: Qt.alpha(Theme.c.accent, 0.35)
    selectedTextColor: Theme.c.foreground
    Accessible.name: placeholderText
    background: Rectangle {
        radius: K.rSmall
        color: K.raised
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? Theme.c.focusRing : (control.hovered ? K.line : K.hairline)
        Behavior on color { ColorAnimation { duration: K.fast } }
        Icon {
            visible: control.iconName !== ""
            name: control.iconName
            size: 16
            color: Theme.c.mutedForeground
            anchors.left: parent.left
            anchors.leftMargin: 13
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
