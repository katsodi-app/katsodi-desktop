import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Pill button (overview .ov-button): "primary" is the bright pill, "accent"
// the lime one, "ghost" glass, "quiet" text only. Presses sink slightly.
Button {
    id: control
    property string kind: "primary"
    property bool small: false
    /** 48 high: the main action of a hero or a sign-in form. */
    property bool large: false
    /** Corner radius; -1 keeps the pill. */
    property real corner: -1
    property string iconName: ""
    implicitHeight: small ? K.hSmall : large ? K.hLarge : K.hControl
    leftPadding: small ? 12 : 16
    rightPadding: leftPadding
    font.family: Theme.fontFamily
    font.pixelSize: small ? 13 : 14
    font.weight: Font.DemiBold
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: text

    // primary: the bright neutral (media actions); accent: the palette colour
    // (room and social actions); ghost: a raised surface; danger; quiet: text.
    readonly property color fill: kind === "primary" ? (hovered ? Qt.lighter(K.light, 1.04) : K.light)
                                 : kind === "accent" ? (hovered ? Qt.lighter(Theme.c.primary, 1.06) : Theme.c.primary)
                                 : kind === "danger" ? Qt.alpha(Theme.c.danger, hovered ? 0.24 : 0.16)
                                 : kind === "ghost" ? (hovered ? K.hover : K.raised)
                                 : (hovered ? K.hover : "transparent")
    readonly property color ink: kind === "primary" ? K.lightInk
                                : kind === "accent" ? Theme.c.primaryForeground
                                : kind === "danger" ? Theme.c.danger
                                : Theme.c.foreground

    // Presses sink 1 px.
    transform: Translate { y: control.down ? 1 : 0 }

    contentItem: RowLayout {
        spacing: 8
        opacity: control.enabled ? 1 : 0.45
        Icon {
            visible: control.iconName !== ""
            name: control.iconName
            size: control.small ? 16 : 18
            color: control.ink
            Layout.alignment: Qt.AlignVCenter
        }
        Text {
            textFormat: Text.PlainText
            text: control.text
            visible: text.length > 0
            font: control.font
            color: control.ink
            elide: Text.ElideRight
            Layout.alignment: Qt.AlignVCenter
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
        }
    }
    background: Rectangle {
        radius: control.corner >= 0 ? control.corner : K.rSmall
        color: control.fill
        opacity: control.enabled ? 1 : 0.5
        border.width: control.kind === "ghost" ? 1 : 0
        border.color: K.hairline
        Behavior on color { ColorAnimation { duration: K.fast } }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -4
            radius: (control.corner >= 0 ? control.corner : K.rSmall) + 3
            color: "transparent"
            border.width: 2
            border.color: Theme.c.focusRing
            visible: control.visualFocus
        }
    }
}
