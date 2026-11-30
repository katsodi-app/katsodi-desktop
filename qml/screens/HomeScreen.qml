import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Home: a compact hero (create a room, search), what plays together, then
// shelves: rooms open now, fandoms, drafts from this device, and our Discord.
Scroller {
    id: page
    signal navigate(string name, string id)
    signal createRequested()
    /** Typing in the home screen's search field: the full search takes over. */
    signal searchRequested(string text)
    readonly property int side: width < 760 ? 20 : K.gutter
    contentHeight: column.implicitHeight + 64

    ColumnLayout {
        id: column
        width: page.width
        spacing: 16

        // A compact hero: the headline, then "create" and the search field in one row.
        PageHero {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: 8
            badge: I18n.s.homeOpenRooms
            title: I18n.s.homeDisplay
            accent: I18n.s.homeAccent
            lead: I18n.s.homeIntro
            KButton {
                kind: "accent"
                text: I18n.s.homeCreate
                iconName: "plus"
                Layout.preferredWidth: Math.max(implicitWidth, 200)
                onClicked: page.createRequested()
            }
            // Search, in plain sight: the first letter opens the full search
            // (videos, rooms, fandoms) with what was typed.
            AbstractButton {
                id: searchBar
                Layout.fillWidth: true
                Layout.maximumWidth: 640
                implicitHeight: K.hControl
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.name: I18n.s.searchPlaceholder
                onClicked: { homeField.forceActiveFocus(); page.searchRequested("") }
                background: Rectangle {
                    radius: K.rSmall
                    color: K.raised
                    border.width: homeField.activeFocus ? 2 : 1
                    border.color: homeField.activeFocus ? Theme.c.focusRing : (searchBar.hovered ? K.line : K.hairline)
                }
                contentItem: RowLayout {
                    spacing: 8
                    Icon { Layout.leftMargin: 13; name: "search"; size: 16; color: K.muted }
                    TextField {
                        id: homeField
                        Layout.fillWidth: true
                        background: null
                        leftPadding: 0
                        color: K.text
                        placeholderText: I18n.s.searchPlaceholder
                        placeholderTextColor: K.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        maximumLength: 120
                        onTextEdited: {
                            const typed = text
                            text = ""
                            page.searchRequested(typed)
                        }
                        Keys.onReturnPressed: page.searchRequested(text)
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.rightMargin: 12
                        text: "Ctrl K"
                        color: K.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
            }
        }

        // What plays together, in four small groups of logos.
        ServiceStrip {
            Layout.fillWidth: true
            Layout.leftMargin: page.side - 8
            Layout.rightMargin: page.side
            Layout.topMargin: 12
            onPicked: (service) => service === "spotify" || service === "soundcloud"
                                   ? page.navigate("music", "") : page.createRequested()
        }

        Item { implicitHeight: 12 }

        SectionTitle {
            Layout.fillWidth: true
            Layout.topMargin: 24
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            iconName: "rooms"
            title: I18n.s.homeRooms
            action: I18n.s.homeRoomsAll
            onActivated: page.navigate("rooms", "")
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            visible: !Rooms.loading && Rooms.total === 0
            text: Rooms.errorKey ? (I18n.s[Rooms.errorKey] || I18n.s.errorServer) : I18n.s.roomsEmpty
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 248
            Layout.leftMargin: page.side
            visible: Rooms.total > 0
            page: page
            model: Rooms
            delegate: RoomCard {
                required property var model
                required property int index
                order: index
                roomId: model.roomId
                name: model.name
                description: model.description
                format: model.format
                visibility: model.visibility
                art: model.art
                fandomId: model.fandomId
                url: model.url || ""
                created: model.createdAt ?? null
                onClicked: page.navigate("room", roomId)
            }
        }

        SectionTitle {
            Layout.fillWidth: true
            Layout.topMargin: 24
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            iconName: "fandoms"
            title: I18n.s.homeFandoms
            action: I18n.s.homeFandomsAll
            onActivated: page.navigate("fandoms", "")
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 290
            Layout.leftMargin: page.side
            page: page
            model: Fandoms
            delegate: FandomCard {
                onOpenRequested: (id) => page.navigate("fandom", id)
                required property var model
                required property int index
                order: index
                fandomId: model.fandomId
                name: model.name
                category: model.category
                art: model.art || ""
                initials: model.initials
            }
        }

        SectionTitle {
            Layout.fillWidth: true
            Layout.topMargin: 24
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            visible: Library.count > 0
            iconName: "library"
            title: I18n.s.homeDrafts
            action: I18n.s.navLibrary
            onActivated: page.navigate("library", "")
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 248
            Layout.leftMargin: page.side
            visible: Library.count > 0
            page: page
            model: Library
            delegate: RoomCard {
                required property var model
                required property int index
                order: index
                draft: true
                roomId: model.draftId
                name: model.name
                description: model.description
                format: model.format
                visibility: model.visibility
                art: model.art
                fandomId: model.fandomId || ""
                url: model.url || ""
                created: model.createdAt ?? null
                onRemoveRequested: Library.deleteDraft(roomId)
            }
        }

        DiscordCard {
            Layout.fillWidth: true
            Layout.maximumWidth: 720
            Layout.leftMargin: page.side
            Layout.topMargin: 16
        }
    }
}
