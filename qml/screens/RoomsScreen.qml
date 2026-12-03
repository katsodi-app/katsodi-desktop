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
    Component.onCompleted: { Rooms.reload(); Rooms.reloadForYou(I18n.locale) }
    Connections {
        target: I18n
        function onChanged() { Rooms.reloadForYou(I18n.locale) }
    }
    readonly property var catLabels: ({ cinema: I18n.s.catCinema, anime: I18n.s.catAnime, games: I18n.s.catGames,
                                        music: I18n.s.catMusic, books: I18n.s.catBooks, sport: I18n.s.catSport })
    // Why a room is in "For you", in the reader's language.
    function reasonText(item) {
        let text = I18n.s[item.reasonKey] || I18n.s.recoPopular
        const values = item.reasonValues || {}
        for (const key in values) {
            let value = values[key]
            if (key === "fandom" && item.fandomId) value = Fandoms.nameOf(item.fandomId) || value
            if (key === "category") value = catLabels[value] || value
            text = text.replace("{" + key + "}", value)
        }
        return text
    }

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

        // "For you": the server's picks, each with its reason.
        ColumnLayout {
            visible: Rooms.forYou.length > 0 && !Rooms.format && !Rooms.query
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            spacing: 6
            Text {
                text: I18n.s.forYou
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.Bold
            }
            Text {
                Layout.fillWidth: true
                text: I18n.s.forYouHint
                color: K.muted
                wrapMode: Text.Wrap
                font.family: Theme.fontFamily
                font.pixelSize: 13
            }
            ListView {
                id: forYou
                Layout.fillWidth: true
                Layout.topMargin: 6
                Layout.preferredHeight: 150 + 58
                orientation: ListView.Horizontal
                spacing: 16
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: Rooms.forYou
                delegate: RoomCard {
                    required property var modelData
                    required property int index
                    tile: 150
                    order: index
                    roomId: modelData.roomId
                    name: modelData.name
                    description: modelData.description
                    subtitle: page.reasonText(modelData)
                    format: modelData.format
                    visibility: modelData.visibility
                    art: modelData.art
                    fandomId: modelData.fandomId
                    url: modelData.url || ""
                    created: modelData.createdAt ?? null
                    onClicked: page.navigate("room", roomId)
                }
            }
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
