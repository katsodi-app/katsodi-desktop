import QtQuick
import QtQuick.Templates as T
import Katsodi.App

// A menu row (the Katsodi.Style module): the theme's text, a rounded hover
// highlight, a check mark for checkable items and an arrow for sub-menus.
T.MenuItem {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    padding: 8
    leftPadding: control.checkable ? 34 : 12
    rightPadding: control.subMenu ? 30 : 14
    spacing: 8
    hoverEnabled: true

    contentItem: Text {
        textFormat: Text.PlainText
        text: control.text
        font.family: Theme.fontFamily
        font.pixelSize: 13
        font.weight: Font.Medium
        color: !control.enabled ? Theme.c.mutedForeground
               : control.highlighted ? Theme.c.foreground : Qt.alpha(Theme.c.foreground, 0.9)
        opacity: control.enabled ? 1 : 0.6
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }

    indicator: Text {
        textFormat: Text.PlainText
        x: 12
        y: (control.height - height) / 2
        visible: control.checkable
        text: control.checked ? "✓" : ""
        color: Theme.c.accent
        font.pixelSize: 14
        font.weight: Font.Bold
    }

    arrow: Text {
        textFormat: Text.PlainText
        x: control.width - width - 12
        y: (control.height - height) / 2
        visible: control.subMenu
        text: "›"
        color: Theme.c.mutedForeground
        font.pixelSize: 16
    }

    background: Rectangle {
        implicitWidth: 200
        implicitHeight: 36
        radius: 9
        color: control.down ? Qt.alpha(Theme.c.foreground, 0.12)
               : control.highlighted ? Qt.alpha(Theme.c.foreground, 0.07) : "transparent"
        Behavior on color { ColorAnimation { duration: 90 } }
    }
}
