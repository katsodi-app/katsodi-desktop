import QtQuick
import QtQuick.Controls
import Katsodi.App
import Katsodi.Ui

// Round icon-only button with a tooltip (Liner's control style).
AbstractButton {
    id: control
    property string iconName: "plus"
    property string tip: ""
    property bool active: false
    property int diameter: 40
    /** No ring: the icon alone, a soft glow on hover; "active" tints the icon. */
    property bool flat: false
    /** Corner radius; -1 is a circle. */
    property real corner: -1
    /** Icon scale within the button. */
    property real iconScale: 0.45
    implicitWidth: diameter
    implicitHeight: diameter
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: tip
    Accessible.role: Accessible.Button

    /**
     * Where the tip shows: "above" (the usual), or "left" / "right", level
     * with the button, for buttons right under the player: the player is a native
     * window that would hide a tip drawn over it.
     */
    property string tipSide: "above"

    ToolTip.visible: hovered && tip.length > 0 && tipSide === "above"
    ToolTip.delay: 450
    ToolTip.text: tip
    ToolTip {
        visible: control.hovered && control.tip.length > 0 && control.tipSide !== "above"
        delay: 450
        text: control.tip
        x: control.tipSide === "left" ? -implicitWidth - 6 : control.width + 6
        y: (control.height - implicitHeight) / 2
    }

    scale: down ? 0.92 : 1
    Behavior on scale { NumberAnimation { duration: K.fast; easing.type: K.easing } }

    background: Rectangle {
        radius: control.corner >= 0 ? control.corner : width / 2
        color: control.flat ? (control.hovered ? K.hover : "transparent")
               : control.active ? Theme.c.primary : control.down ? K.selected : control.hovered ? K.hover : K.raised
        border.width: control.active || control.flat ? 0 : 1
        border.color: K.hairline
        Behavior on color { ColorAnimation { duration: K.fast } }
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
            name: control.iconName
            size: Math.round(control.diameter * control.iconScale)
            color: control.flat ? (control.active ? Theme.c.accent : control.hovered ? Theme.c.foreground : Theme.c.mutedForeground)
                   : control.active ? Theme.c.primaryForeground : Theme.c.foreground
            opacity: control.enabled ? 1 : 0.4
        }
    }
}
