import QtQuick
import QtQuick.Templates as T
import Katsodi.App

// A thin line between groups of menu rows (the Katsodi.Style module).
T.MenuSeparator {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    padding: 4
    leftPadding: 10
    rightPadding: 10
    contentItem: Rectangle {
        implicitWidth: 180
        implicitHeight: 1
        color: Qt.alpha(Theme.c.foreground, 0.1)
    }
}
