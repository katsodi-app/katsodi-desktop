import QtQuick
import QtQuick.Templates as T
import Katsodi.App

// Every tooltip in the app (the Katsodi.Style module): a small glass card in
// the theme's colours instead of the system's white box, fading in.
T.ToolTip {
    id: control
    x: parent ? Math.round((parent.width - implicitWidth) / 2) : 0
    y: -implicitHeight - 6
    implicitWidth: Math.min(360, Math.max(implicitBackgroundWidth + leftInset + rightInset,
                                          implicitContentWidth + leftPadding + rightPadding))
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    margins: 8
    topPadding: 7
    bottomPadding: 7
    leftPadding: 12
    rightPadding: 12
    delay: 450
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent | T.Popup.CloseOnReleaseOutsideParent

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90 }
    }

    contentItem: Text {
        textFormat: Text.PlainText
        text: control.text
        font.family: Theme.fontFamily
        font.pixelSize: 12
        font.weight: Font.Medium
        color: Theme.c.foreground
        wrapMode: Text.Wrap
        lineHeight: 1.1
    }
    background: Rectangle {
        radius: 10
        color: Qt.alpha(Theme.c.surfaceElevated, 0.96)
        border.width: 1
        border.color: Qt.alpha(Theme.c.foreground, 0.1)
        // A soft shadow under the card.
        Rectangle {
            z: -1
            anchors.fill: parent
            anchors.topMargin: 3
            anchors.leftMargin: -1
            anchors.rightMargin: -1
            anchors.bottomMargin: -4
            radius: parent.radius + 2
            color: Qt.rgba(0, 0, 0, Theme.dark ? 0.35 : 0.12)
        }
    }
}
