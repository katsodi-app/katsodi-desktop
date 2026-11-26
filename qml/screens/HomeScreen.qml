import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Home: the overview's hero over the night sky, then Liner shelves:
// rooms open now, fandoms, drafts and saved rooms from this device.
Scroller {
    id: page
    signal navigate(string name, string id)
    signal createRequested()
    /** Typing in the home screen's search field: the full search takes over. */
    signal searchRequested(string text)
    readonly property int side: width < 760 ? 20 : 48
    contentHeight: column.implicitHeight + 120

    ColumnLayout {
        id: column
        width: page.width
        spacing: 24

        PageHero {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: Math.max(28, page.height * 0.05)
            title: I18n.s.homeDisplay
            accent: I18n.s.homeAccent
            lead: I18n.s.homeIntro
            size: Math.max(44, Math.min(84, page.width * 0.062))
            KButton { text: I18n.s.homeOpenRooms; iconName: "rooms"; onClicked: page.navigate("rooms", "") }
            KButton { kind: "ghost"; text: I18n.s.homeCreate; iconName: "plus"; onClicked: page.createRequested() }
        }

        // Search, in plain sight: the first letter opens the full search
        // (videos, rooms, fandoms) with what was typed.
        AbstractButton {
            id: searchBar
            Layout.fillWidth: true
            Layout.maximumWidth: 860
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            implicitHeight: 60
            hoverEnabled: true
            focusPolicy: Qt.NoFocus
            Accessible.name: I18n.s.searchPlaceholder
            onClicked: { homeField.forceActiveFocus(); page.searchRequested("") }
            background: Rectangle {
                radius: 30
                color: searchBar.hovered || homeField.activeFocus ? K.glassHover : K.glass
                border.width: homeField.activeFocus ? 2 : 1
                border.color: homeField.activeFocus ? Theme.c.focusRing : K.stroke
                Behavior on color { ColorAnimation { duration: K.fast } }
            }
            contentItem: RowLayout {
                spacing: 14
                Icon { Layout.leftMargin: 22; name: "search"; size: 22; color: K.muted }
                TextField {
                    id: homeField
                    Layout.fillWidth: true
                    background: null
                    color: K.text
                    placeholderText: I18n.s.searchPlaceholder
                    placeholderTextColor: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 17
                    maximumLength: 120
                    onTextEdited: {
                        const typed = text
                        text = ""
                        page.searchRequested(typed)
                    }
                    Keys.onReturnPressed: page.searchRequested(text)
                }
                Rectangle {
                    Layout.rightMargin: 14
                    implicitWidth: hint.implicitWidth + 16
                    implicitHeight: 26
                    radius: 8
                    color: K.glass
                    border.width: 1
                    border.color: K.stroke
                    Text {
                        id: hint
                        anchors.centerIn: parent
                        text: "Ctrl K"
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
            }
        }

        // What plays together (logos) and, beside it, the Discord invitation.
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            columns: page.width >= 1180 ? 2 : 1
            columnSpacing: 18
            rowSpacing: 18
            ServiceStrip {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                onPicked: (service) => service === "spotify" || service === "soundcloud"
                                       ? page.navigate("music", "") : page.createRequested()
            }
            DiscordCard {
                Layout.fillWidth: page.width < 1180
                Layout.preferredWidth: page.width >= 1180 ? 400 : -1
                Layout.alignment: Qt.AlignTop
            }
        }

        SectionTitle {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            iconName: "flame"
            title: I18n.s.homeRooms
            action: I18n.s.homeRoomsAll
            onActivated: page.navigate("rooms", "")
        }
        Text {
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
    }
}
