import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Settings as a window over the app (the redesign): a 300 px navigation pane
// (search, the sections in groups, the account at the bottom) and the chosen
// section on the right, which is SettingsScreen showing that one section.
// Esc or the close button closes it; every setting saves as it changes.
Popup {
    id: dialog
    signal navigate(string name, string id)
    property string section: "appearance"
    parent: Overlay.overlay
    modal: true
    dim: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width: parent ? Math.min(1120, parent.width - 80) : 1120
    height: parent ? Math.min(720, parent.height - 80) : 720
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0

    function openAt(key) {
        if (key)
            section = key
        open()
    }

    readonly property var entries: [
        { group: I18n.s.settingsGroupInterface, key: "appearance", label: I18n.s.appearance, icon: "fandoms" },
        { group: I18n.s.settingsGroupInterface, key: "background", label: I18n.s.backdropTitle, icon: "monitor" },
        { group: I18n.s.settingsGroupInterface, key: "language", label: I18n.s.language, icon: "chat" },
        { group: I18n.s.settingsGroupInterface, key: "size", label: I18n.s.settingsScaleTitle, icon: "expand" },
        { group: I18n.s.settingsGroupApp, key: "performance", label: I18n.s.performance, icon: "settings" },
        { group: I18n.s.settingsGroupApp, key: "updates", label: I18n.s.updatesTitle, icon: "down" },
        { group: I18n.s.settingsGroupIntegrations, key: "discord", label: I18n.s.discordTitle, icon: "discord" },
        { group: I18n.s.settingsGroupIntegrations, key: "services", label: I18n.s.stageServices, icon: "play" },
        { group: I18n.s.settingsGroupIntegrations, key: "browser", label: I18n.s.browserStart, icon: "globe" },
        { group: I18n.s.settingsGroupAccount, key: "account", label: I18n.s.account, icon: "friends" },
        { group: I18n.s.settingsGroupAbout, key: "legal", label: I18n.s.legalTitle, icon: "library" },
        { group: I18n.s.settingsGroupAbout, key: "opensource", label: I18n.s.openSourceTitle, icon: "link" }
    ]
    readonly property var current: {
        for (const e of entries)
            if (e.key === section)
                return e
        return entries[0]
    }
    // The navigation, filtered by the search field (labels and groups).
    readonly property var shown: {
        const q = search.text.trim().toLowerCase()
        return q ? entries.filter((e) => e.label.toLowerCase().includes(q) || e.group.toLowerCase().includes(q)) : entries
    }

    Overlay.modal: Rectangle { color: K.scrim }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base; easing.type: K.easing }
            NumberAnimation { property: "scale"; from: 0.98; to: 1; duration: K.base; easing.type: K.easing }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: K.fast } }

    background: Rectangle {
        radius: K.rModal
        color: Theme.dark ? Theme.c.surface : Theme.c.background
        border.width: 1
        border.color: K.hairline
    }

    contentItem: RowLayout {
        spacing: 0

        // --- Navigation --------------------------------------------------
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: dialog.width < 900 ? 240 : 300
            radius: K.rModal
            color: K.sunken
            // Square off the inner edge.
            Rectangle { anchors.right: parent.right; width: K.rModal; height: parent.height; color: parent.color }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 4

                KTextField {
                    id: search
                    Layout.fillWidth: true
                    Layout.bottomMargin: 8
                    iconName: "search"
                    placeholderText: I18n.s.settingsSearch
                    onAccepted: if (dialog.shown.length) dialog.section = dialog.shown[0].key
                }

                Scroller {
                    id: navScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentHeight: nav.implicitHeight
                    ColumnLayout {
                        id: nav
                        width: navScroll.width
                        spacing: 2
                        Repeater {
                            model: dialog.shown
                            delegate: ColumnLayout {
                                id: entry
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: 2
                                // The group's label before its first entry.
                                Text {
                                    textFormat: Text.PlainText
                                    visible: entry.index === 0 || dialog.shown[entry.index - 1].group !== entry.modelData.group
                                    Layout.topMargin: entry.index === 0 ? 0 : 12
                                    Layout.leftMargin: 10
                                    Layout.bottomMargin: 2
                                    text: entry.modelData.group
                                    color: K.faint
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                                AbstractButton {
                                    id: item
                                    readonly property bool on: dialog.section === entry.modelData.key
                                    Layout.fillWidth: true
                                    implicitHeight: 36
                                    hoverEnabled: true
                                    focusPolicy: Qt.StrongFocus
                                    Accessible.role: Accessible.PageTab
                                    Accessible.name: entry.modelData.label
                                    Accessible.selected: on
                                    onClicked: dialog.section = entry.modelData.key
                                    background: Rectangle {
                                        radius: 8
                                        color: item.on ? K.selected : item.hovered ? K.hover : "transparent"
                                        border.width: item.visualFocus ? 2 : 0
                                        border.color: Theme.c.focusRing
                                        Rectangle {
                                            visible: item.on
                                            x: -9
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 3; height: 18; radius: 2
                                            color: Theme.c.accent
                                        }
                                    }
                                    contentItem: RowLayout {
                                        spacing: 10
                                        Icon {
                                            Layout.leftMargin: 10
                                            name: entry.modelData.icon
                                            filled: true
                                            size: 18
                                            color: item.on || item.hovered ? K.text : K.muted
                                        }
                                        Text {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            text: entry.modelData.label
                                            color: item.on ? K.text : (item.hovered ? K.text : K.muted)
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 14
                                            font.weight: item.on ? Font.Bold : Font.DemiBold
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }
                        Text {
                            textFormat: Text.PlainText
                            visible: dialog.shown.length === 0
                            Layout.leftMargin: 10
                            text: I18n.s.settingsNothing
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }
                    }
                }

                // The account: your profile, or a way to sign in.
                AbstractButton {
                    id: accountCard
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    implicitHeight: 56
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.name: Account.signedIn ? Account.displayName : I18n.s.signIn
                    onClicked: {
                        if (!Account.signedIn) {
                            dialog.close()
                            dialog.navigate("signin", "")
                        } else {
                            dialog.section = "account"
                        }
                    }
                    background: Rectangle {
                        radius: 12
                        color: accountCard.hovered ? K.hover : K.raised
                        border.width: accountCard.visualFocus ? 2 : 1
                        border.color: accountCard.visualFocus ? Theme.c.focusRing : K.hairline
                    }
                    contentItem: RowLayout {
                        spacing: 10
                        Item {
                            Layout.leftMargin: 10
                            implicitWidth: 36; implicitHeight: 36
                            Avatar {
                                anchors.fill: parent
                                size: 36
                                userId: Account.userId
                                hasAvatar: Account.signedIn && Account.hasAvatar
                                initials: Account.signedIn && Account.displayName ? Account.displayName.charAt(0).toUpperCase() : "K"
                            }
                            Rectangle {
                                visible: Account.signedIn
                                width: 10; height: 10; radius: 5
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                border.width: 2
                                border.color: K.raised
                                color: Account.server === "online" ? Theme.c.success : Theme.c.warning
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: Account.signedIn ? Account.displayName : I18n.s.signIn
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                visible: Account.signedIn && Account.username !== ""
                                text: "@" + Account.username
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                        Icon {
                            Layout.rightMargin: 12
                            name: Account.signedIn ? "chevron" : "signin"
                            filled: !Account.signedIn
                            size: 16
                            color: K.muted
                        }
                    }
                }
            }
        }

        // --- The section ---------------------------------------------------
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            IconButton {
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 20
                diameter: 36
                flat: true
                iconName: "close"
                tip: I18n.s.close
                onClicked: dialog.close()
                z: 2
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 32
                anchors.rightMargin: 32
                anchors.topMargin: 28
                anchors.bottomMargin: 16
                spacing: 6

                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    Layout.rightMargin: 40
                    text: dialog.current.label
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 26
                    font.weight: Font.ExtraBold
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                SettingsScreen {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.topMargin: 18
                    section: dialog.current.key
                    onNavigate: (name, id) => { dialog.close(); dialog.navigate(name, id) }
                }
                Text {
                    textFormat: Text.PlainText
                    text: I18n.s.settingsFooter
                    color: K.faint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
            }
        }
    }
}
