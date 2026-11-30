import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// What belongs to this device: drafts, saved shared rooms, my fandoms. A
// page title, then one toolbar (which section, search by name, create).
Scroller {
    id: page
    signal navigate(string name, string id)
    signal createRequested()

    // Publishing a draft in one click (a fandom is optional; without one the
    // room is tagged "Other"). The draft goes away only once the server made
    // the room, which then opens.
    property string publishing: ""
    property string publishError: ""
    signal publishDraft(string id)
    function publish(id) {
        const d = Library.draft(id)
        if (!d.name || publishing !== "")
            return
        publishError = ""
        publishing = id
        Rooms.createShared({ name: d.name, description: d.description || "", url: d.url || "", format: d.format,
                             visibility: d.visibility, art: d.art || "orbit", fandomId: d.fandomId || "" })
    }
    Connections {
        target: Rooms
        function onCreated(roomId, importFailed) {
            if (page.publishing === "")
                return
            Library.deleteDraft(page.publishing)
            page.publishing = ""
            page.navigate("room", roomId)
        }
        function onCreateFailed(messageKey) {
            if (page.publishing === "")
                return
            page.publishing = ""
            page.publishError = messageKey || "errorServer"
        }
    }
    readonly property int side: width < 760 ? 20 : K.gutter
    contentHeight: column.implicitHeight + 64
    /** "", "drafts", "saved" or "fandoms". */
    property string filter: ""
    property string query: ""
    function matches(name) {
        const q = query.trim().toLowerCase()
        return !q || String(name || "").toLowerCase().includes(q)
    }
    function showing(section) { return filter === "" || filter === section }

    // Saved rooms that are currently open on the server.
    readonly property var savedRooms: {
        Library.version; Rooms.total
        return Library.savedIds().map((id) => Rooms.room(id)).filter((room) => room.roomId !== undefined)
    }

    ColumnLayout {
        id: column
        width: page.width
        spacing: 16

        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            Layout.topMargin: 16
            text: I18n.s.navLibrary
            color: K.text
            font.family: Theme.fontFamily
            font.pixelSize: 30
            font.weight: Font.ExtraBold
            font.letterSpacing: -0.2
            Accessible.role: Accessible.Heading
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            spacing: 12
            Segmented {
                model: [{ value: "", label: I18n.s.filterAll },
                        { value: "drafts", label: I18n.s.draftsTitle },
                        { value: "saved", label: I18n.s.savedTitle },
                        { value: "fandoms", label: I18n.s.followedTitle }]
                current: page.filter
                onSelected: (value) => page.filter = value
            }
            Item { Layout.fillWidth: true }
            KTextField {
                Layout.preferredWidth: Math.min(260, page.width * 0.26)
                iconName: "search"
                placeholderText: I18n.s.librarySearch
                onTextEdited: page.query = text
            }
            KButton { kind: "accent"; text: I18n.s.homeCreate; iconName: "plus"; onClicked: page.createRequested() }
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.fillWidth: true
            text: I18n.s.libraryIntro
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        Glass {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            visible: Library.recovered || !Library.available
            implicitHeight: notice.implicitHeight + 28
            Text {
                textFormat: Text.PlainText
                id: notice
                anchors.fill: parent
                anchors.margins: 14
                text: Library.available ? I18n.s.libraryRecovered : I18n.s.libraryUnavailable
                color: Theme.c.warning
                font.family: Theme.fontFamily
                wrapMode: Text.WordWrap
            }
        }

        SectionTitle {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: 16
            visible: page.showing("drafts")
            iconName: "library"
            title: I18n.s.draftsTitle
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.fillWidth: true
            visible: page.showing("drafts") && Library.count === 0
            text: I18n.s.draftsEmpty
            color: K.muted
            font.family: Theme.fontFamily
            wrapMode: Text.WordWrap
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 248
            Layout.leftMargin: page.side
            visible: page.showing("drafts") && Library.count > 0
            page: page
            model: Library
            delegate: RoomCard {
                required property var model
                required property int index
                // Hidden by the search: no space in the shelf.
                readonly property bool shown: page.matches(model.name)
                visible: shown
                width: shown ? implicitWidth : -18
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
                publishing: page.publishing === roomId
                onPublishRequested: page.publish(roomId)
            }
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.fillWidth: true
            visible: page.publishError !== ""
            text: I18n.s[page.publishError] || I18n.s.errorServer
            color: Theme.c.danger
            font.family: Theme.fontFamily
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        SectionTitle {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: 16
            visible: page.showing("saved")
            iconName: "bookmark"
            title: I18n.s.savedTitle
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.fillWidth: true
            visible: page.showing("saved") && page.savedRooms.length === 0
            text: I18n.s.savedEmpty
            color: K.muted
            font.family: Theme.fontFamily
            wrapMode: Text.WordWrap
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 248
            Layout.leftMargin: page.side
            visible: page.showing("saved") && page.savedRooms.length > 0
            page: page
            model: page.savedRooms
            delegate: RoomCard {
                required property var modelData
                required property int index
                // Hidden by the search: no space in the shelf.
                readonly property bool shown: page.matches(modelData.name)
                visible: shown
                width: shown ? implicitWidth : -18
                order: index
                roomId: modelData.roomId
                name: modelData.name
                description: modelData.description
                format: modelData.format
                visibility: modelData.visibility
                art: modelData.art
                fandomId: modelData.fandomId || ""
                url: modelData.url || ""
                created: modelData.createdAt ?? null
                onClicked: page.navigate("room", roomId)
            }
        }

        SectionTitle {
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: 16
            visible: page.showing("fandoms")
            iconName: "star"
            title: I18n.s.followedTitle
        }
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.fillWidth: true
            visible: page.showing("fandoms") && Library.version >= 0 && Library.followedCount() === 0
            text: I18n.s.followedEmpty
            color: K.muted
            font.family: Theme.fontFamily
            wrapMode: Text.WordWrap
        }
        HRow {
            Layout.fillWidth: true
            Layout.preferredHeight: 290
            Layout.leftMargin: page.side
            visible: page.showing("fandoms") && Library.version >= 0 && Library.followedCount() > 0
            page: page
            model: Fandoms
            delegate: FandomCard {
                onOpenRequested: (id) => page.navigate("fandom", id)
                required property var model
                required property int index
                // Only followed fandoms take space in the shelf.
                readonly property bool shown: Library.version >= 0 && Library.isFollowed(model.fandomId) && page.matches(model.name)
                visible: shown
                width: shown ? implicitWidth : -18
                order: index
                fandomId: model.fandomId
                name: model.name
                category: model.category
                art: model.art || ""
                initials: model.initials
            }
        }
    }
}
