import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The floating 72 px rail (the redesign): the sections and search as solid
// marks, then our Discord, settings and the account at the bottom. The
// active section sits on a rounded tile, and a thin accent marker on the
// rail's inner edge glides to it. The Katsodi mark is in the title bar above.
Glass {
    id: rail
    property string current: "home"
    signal navigate(string name, string id)
    signal searchRequested()
    /** Over a music room's cover: the marker in the text colour, not the theme's (the cover gives the colour). */
    property bool neutral: false
    implicitWidth: K.rail
    radius: K.rPanel
    strong: true

    readonly property var items: [
        { name: "home", icon: "home", label: I18n.s.navHome },
        { name: "rooms", icon: "rooms", label: I18n.s.navRooms },
        { name: "fandoms", icon: "fandoms", label: I18n.s.navFandoms },
        { name: "music", icon: "music", label: I18n.s.navMusic },
        { name: "library", icon: "library", label: I18n.s.navLibrary },
        { name: "friends", icon: "friends", label: I18n.s.navFriends }
    ]
    readonly property string section: current === "room" ? "rooms" : current === "fandom" ? "fandoms" : current === "profile" ? "friends"
                                     : current === "signin" ? "settings" : current
    function itemFor(name) {
        if (name === "settings")
            return settingsButton
        for (let i = 0; i < nav.count; ++i)
            if (rail.items[i].name === name)
                return nav.itemAt(i)
        return null
    }
    readonly property Item activeItem: itemFor(section)

    // The active tile and the marker glide together.
    Rectangle {
        id: tile
        visible: rail.activeItem !== null
        width: 48; height: 48; radius: K.rCard
        x: (rail.width - width) / 2
        // Layout positions are properties, so the tile follows reactively.
        y: rail.activeItem ? column.y + rail.activeItem.y + (rail.activeItem.height - height) / 2 : 0
        color: K.selected
        Behavior on y { NumberAnimation { duration: K.base; easing.type: K.easing } }
    }
    Rectangle {
        visible: tile.visible
        x: 3
        y: tile.y + (tile.height - height) / 2
        width: 3; height: 20; radius: 2
        color: rail.neutral ? Theme.c.foreground : Theme.c.accent
        Behavior on color { ColorAnimation { duration: K.slow } }
    }

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.topMargin: 11
        anchors.bottomMargin: 11
        spacing: 8

        Repeater {
            id: nav
            model: rail.items
            delegate: RailButton {
                required property var modelData
                Layout.alignment: Qt.AlignHCenter
                iconName: modelData.icon
                tip: modelData.label
                on: rail.section === modelData.name
                onClicked: rail.navigate(modelData.name, "")
            }
        }
        RailButton {
            Layout.alignment: Qt.AlignHCenter
            iconName: "search"
            tip: I18n.s.navSearch + "  (Ctrl K)"
            onClicked: rail.searchRequested()
        }

        Item { Layout.fillHeight: true }

        // The Katsodi Discord (opens in the browser).
        RailButton {
            Layout.alignment: Qt.AlignHCenter
            iconName: "discord"
            tip: I18n.s.freeWatchTip
            accessibleName: I18n.s.freeWatchJoin
            onClicked: Links.openExternal(Links.discord)
        }
        RailButton {
            id: settingsButton
            Layout.alignment: Qt.AlignHCenter
            iconName: "settings"
            tip: I18n.s.navSettings
            on: rail.section === "settings"
            onClicked: rail.navigate("settings", "")
        }
        AbstractButton {
            id: account
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 4
            implicitWidth: 48; implicitHeight: 48
            hoverEnabled: true
            focusPolicy: Qt.StrongFocus
            Accessible.name: Account.signedIn ? Account.displayName : I18n.s.signIn
            ToolTip.visible: hovered
            ToolTip.delay: 450
            ToolTip.text: Account.signedIn ? Account.displayName : I18n.s.signIn
            // Your own profile (the settings are the gear above).
            onClicked: Account.signedIn && Account.username ? rail.navigate("profile", Account.username)
                                                            : rail.navigate(Account.signedIn ? "settings" : "signin", "")
            background: Rectangle {
                radius: K.rCard
                color: account.hovered ? K.hover : "transparent"
                border.width: account.visualFocus ? 2 : 0
                border.color: Theme.c.focusRing
            }
            contentItem: Item {
                Rectangle {
                    anchors.centerIn: parent
                    width: 36; height: 36; radius: 18
                    color: K.selected
                    Avatar {
                        anchors.centerIn: parent
                        visible: Account.signedIn
                        size: 36
                        userId: Account.userId
                        hasAvatar: Account.signedIn && Account.hasAvatar
                        initials: Account.displayName ? Account.displayName.charAt(0).toUpperCase() : "K"
                    }
                    Icon {
                        anchors.centerIn: parent
                        visible: !Account.signedIn
                        name: "signin"
                        filled: true
                        size: 22
                        color: K.text
                    }
                    // The connection dot.
                    Rectangle {
                        visible: Account.signedIn
                        width: 10; height: 10; radius: 5
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.rightMargin: -1
                        anchors.bottomMargin: -1
                        border.width: 2
                        border.color: Theme.c.surface
                        color: Account.server === "online" ? Theme.c.success
                               : Account.server === "checking" ? Theme.c.mutedForeground : Theme.c.warning
                    }
                }
            }
        }
    }

    component RailButton: AbstractButton {
        id: button
        property string iconName
        property string tip
        property string accessibleName: tip
        property bool on: false
        implicitWidth: 48
        implicitHeight: 48
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: accessibleName
        Accessible.role: Accessible.Button
        ToolTip.visible: hovered
        ToolTip.delay: 450
        ToolTip.text: tip
        transform: Translate { y: button.down ? 1 : 0 }
        background: Rectangle {
            radius: K.rCard
            color: button.iconName === "discord" ? (button.hovered ? "#5865F2" : "transparent")
                   : button.hovered && !button.on ? K.hover : "transparent"
            border.width: button.visualFocus ? 2 : 0
            border.color: Theme.c.focusRing
            Behavior on color { ColorAnimation { duration: K.fast } }
        }
        contentItem: Item {
            Icon {
                anchors.centerIn: parent
                name: button.iconName
                filled: button.iconName !== "search"
                size: 24
                color: button.iconName === "discord" ? (button.hovered ? "#ffffff" : "#8C96F8")
                       : button.on || button.hovered ? K.text : K.muted
                Behavior on color { ColorAnimation { duration: K.fast } }
            }
        }
    }
}
