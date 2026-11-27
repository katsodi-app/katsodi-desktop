import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Our own title bar for the frameless window (56 high): the Katsodi mark
// above the rail, then the drag area (Windows snap still works: the move is
// the system's; double-click maximizes or restores), and on the right two
// pills: back / forward through the app's history, and minimize /
// maximize / close.
Item {
    id: bar
    required property var window
    /** Back / forward (Main's history); hidden when false. */
    property bool canBack: false
    property bool canForward: false
    signal backRequested()
    signal forwardRequested()
    signal homeRequested()
    implicitHeight: 56
    readonly property bool maximized: window.visibility === Window.Maximized

    function toggleMaximized() {
        if (bar.maximized)
            window.showNormal()
        else
            window.showMaximized()
    }

    // The empty part of the bar moves the window.
    Item {
        anchors.fill: parent
        DragHandler {
            target: null
            grabPermissions: PointerHandler.TakeOverForbidden
            onActiveChanged: if (active) bar.window.startSystemMove()
        }
        TapHandler {
            acceptedButtons: Qt.LeftButton
            onDoubleTapped: bar.toggleMaximized()
        }
    }

    // The mark, centred over the rail (x 12, 72 wide).
    AbstractButton {
        x: 12 + (K.rail - width) / 2
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: 40
        implicitHeight: 40
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: "Katsodi"
        onClicked: bar.homeRequested()
        background: Rectangle {
            radius: K.rSmall
            color: "transparent"
            border.width: parent.visualFocus ? 2 : 0
            border.color: Theme.c.focusRing
        }
        contentItem: Item {
            Logo { anchors.centerIn: parent; size: 34; opacity: parent.parent.hovered ? 1 : 0.94 }
        }
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        Pill {
            WindowButton {
                iconName: "back"
                tip: I18n.s.back
                enabled: bar.canBack
                onClicked: bar.backRequested()
            }
            WindowButton {
                iconName: "chevron"
                tip: I18n.s.forward
                enabled: bar.canForward
                onClicked: bar.forwardRequested()
            }
        }
        Pill {
            WindowButton {
                iconName: "minimize"
                tip: I18n.s.windowMinimize
                onClicked: bar.window.showMinimized()
            }
            WindowButton {
                iconName: bar.maximized ? "restore" : "maximize"
                tip: bar.maximized ? I18n.s.windowRestore : I18n.s.windowMaximize
                onClicked: bar.toggleMaximized()
            }
            WindowButton {
                iconName: "close"
                tip: I18n.s.windowClose
                danger: true
                onClicked: bar.window.close()
            }
        }
    }

    // A group of 32 px buttons in one rounded pill (40 high, 4 px inside).
    component Pill: Rectangle {
        default property alias buttons: row.data
        width: row.implicitWidth + 8
        height: 40
        radius: 12
        color: K.railFill
        border.width: 1
        border.color: K.hairline
        Row {
            id: row
            anchors.centerIn: parent
        }
    }

    component WindowButton: AbstractButton {
        id: button
        property string iconName
        property string tip
        property bool danger: false
        width: 36
        height: 32
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        Accessible.name: tip
        ToolTip.visible: hovered && enabled
        ToolTip.delay: 600
        ToolTip.text: tip
        background: Rectangle {
            radius: 8
            color: button.danger && button.hovered ? K.closeHover
                   : button.down ? K.selected
                   : button.hovered && button.enabled ? K.hover : "transparent"
            Behavior on color { ColorAnimation { duration: K.fast } }
        }
        contentItem: Item {
            Icon {
                anchors.centerIn: parent
                name: button.iconName
                size: 16
                stroke: 1.7
                opacity: button.enabled ? 1 : 0.35
                color: button.danger && button.hovered ? "#ffffff" : (button.hovered ? K.text : K.muted)
            }
        }
    }
}
