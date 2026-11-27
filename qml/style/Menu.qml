import QtQuick
import QtQuick.Templates as T
import Katsodi.App

// Every pop-up menu in the app (the Katsodi.Style module): a rounded glass
// panel in the theme's colours with a soft shadow, opening with a short fade.
T.Menu {
    id: control
    // While open, the room's player (a separate window over the app) steps aside.
    onVisibleChanged: { const w = parent && parent.Window ? parent.Window.window : null; if (w && w.cover) w.cover(visible) }
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)
    margins: 0
    padding: 6
    overlap: 1

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.97; to: 1; duration: 140; easing.type: Easing.OutCubic }
        }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90 }
    }

    delegate: MenuItem {}

    contentItem: ListView {
        implicitHeight: contentHeight
        model: control.contentModel
        interactive: Window.window ? contentHeight + control.topPadding + control.bottomPadding > Window.window.height : false
        clip: true
        currentIndex: control.currentIndex
        spacing: 1
    }

    background: Rectangle {
        implicitWidth: 220
        implicitHeight: 40
        radius: 14
        color: Qt.alpha(Theme.c.surfaceElevated, 0.97)
        border.width: 1
        border.color: Qt.alpha(Theme.c.foreground, 0.1)
        Rectangle {
            z: -1
            anchors.fill: parent
            anchors.topMargin: 4
            anchors.leftMargin: -2
            anchors.rightMargin: -2
            anchors.bottomMargin: -6
            radius: parent.radius + 3
            color: Qt.rgba(0, 0, 0, Theme.dark ? 0.4 : 0.14)
        }
    }

    T.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.15) }
    T.Overlay.modeless: Rectangle { color: "transparent" }
}
