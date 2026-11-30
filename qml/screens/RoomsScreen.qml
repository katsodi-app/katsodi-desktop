import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Shared rooms: the headline, then one toolbar (format, search, create),
// an invitation field, and a responsive grid of room cards.
Scroller {
    id: page
    signal navigate(string name, string id)
    signal createRequested()
    readonly property int side: width < 760 ? 20 : K.gutter
    contentHeight: column.implicitHeight + 64
    Component.onCompleted: Rooms.reload()

    ColumnLayout {
        id: column
        width: page.width
        spacing: 20

        PageHero {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: 8
            badge: I18n.s.homeOpenRooms
            title: I18n.s.roomsDisplay
            accent: I18n.s.roomsAccent
            lead: I18n.s.roomsIntro
        }

        // Format on the left; search and the actions on the right.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: 4
            spacing: 12
            Segmented {
                model: [{ value: "", label: I18n.s.filterAll },
                        { value: "video", label: I18n.s.filterVideo },
                        { value: "music", label: I18n.s.filterMusic }]
                current: Rooms.format
                onSelected: (value) => Rooms.format = value
            }
            Item { Layout.fillWidth: true }
            KTextField {
                Layout.preferredWidth: Math.min(260, page.width * 0.28)
                iconName: "search"
                placeholderText: I18n.s.searchRooms
                text: Rooms.query
                onTextEdited: Rooms.query = text
            }
            KButton { visible: !Account.signedIn; kind: "ghost"; text: I18n.s.signIn; onClicked: page.navigate("signin", "") }
            KButton { kind: "accent"; text: I18n.s.homeCreate; iconName: "plus"; onClicked: page.createRequested() }
        }

        // An invitation link or code from a friend (website or app).
        Flow {
            visible: Account.signedIn
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            spacing: 10
            KTextField {
                id: invitation
                width: Math.min(420, page.width - 2 * page.side)
                iconName: "link"
                placeholderText: I18n.s.inviteJoinPlaceholder
                Accessible.name: I18n.s.inviteJoinTitle
                property bool bad: false
                onTextEdited: bad = false
                onAccepted: join.clicked()
            }
            KButton {
                id: join
                kind: "ghost"
                text: I18n.s.inviteJoin
                enabled: invitation.text.trim().length > 0 && !Room.moderating
                onClicked: invitation.bad = !Room.redeemInvite(invitation.text)
            }
            Text {
                textFormat: Text.PlainText
                visible: invitation.bad || (Room.actionErrorKey !== "" && Room.roomId === "")
                width: Math.min(420, page.width - 2 * page.side)
                text: invitation.bad ? I18n.s.inviteBad : (I18n.s[Room.actionErrorKey] || I18n.s.errorServer)
                color: Theme.c.danger
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
        Connections {
            target: Room
            function onInvitationAccepted(roomId) {
                invitation.clear()
                page.navigate("room", roomId)
            }
        }

        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            visible: Rooms.loading && Rooms.total === 0
            text: I18n.s.loading
            color: K.muted
            font.family: Theme.fontFamily
        }
        RowLayout {
            Layout.leftMargin: page.side
            visible: !Rooms.loading && Rooms.errorKey !== ""
            spacing: 12
            Text { textFormat: Text.PlainText; text: I18n.s[Rooms.errorKey] || I18n.s.errorServer; color: Theme.c.danger; font.family: Theme.fontFamily }
            KButton { kind: "ghost"; small: true; text: I18n.s.retry; onClicked: Rooms.reload() }
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            visible: !Rooms.loading && !Rooms.errorKey && grid.count === 0
            text: Rooms.total === 0 ? I18n.s.roomsEmpty : I18n.s.roomsNoMatch
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }

        GridView {
            id: grid
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            // Wide cards (RoomCard: 1.7 × its tile): about 320 px each.
            readonly property int columns: Math.max(1, Math.floor((width + 20) / 330))
            cellWidth: Math.floor(width / columns)
            cellHeight: Math.round((cellWidth - 20) / 1.7) + 58 + 22
            Layout.preferredHeight: Math.ceil(count / columns) * cellHeight
            interactive: false
            model: Rooms
            delegate: Item {
                required property var model
                required property int index
                width: grid.cellWidth
                height: grid.cellHeight
                RoomCard {
                    tile: Math.round((grid.cellWidth - 20) / 1.7)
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
        }
    }
}
