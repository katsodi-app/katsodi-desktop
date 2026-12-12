import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The room's Search tab: videos from YouTube and Rutube (the server's
// lookup, as on the website and Android), then VK Video, Yandex Video and
// Google to open with the same words. A click puts one in the room's
// queue, which every member may do; starting it stays with the host.
Rectangle {
    id: box
    radius: K.rPanel
    color: K.panel
    border.width: 1
    border.color: K.hairline
    // Links put in the queue from here, marked at once (the queue follows).
    property var added: []
    readonly property int columns: Math.max(1, Math.floor((width - 40) / 230))
    function clock(seconds) {
        const h = Math.floor(seconds / 3600), m = Math.floor(seconds % 3600 / 60), s = Math.floor(seconds % 60)
        const two = (n) => (n < 10 ? "0" : "") + n
        return h ? h + ":" + two(m) + ":" + two(s) : m + ":" + two(s)
    }
    function queued(url) {
        if (added.indexOf(url) >= 0)
            return true
        for (let i = 0; i < Room.queue.length; ++i)
            if (Room.queue[i].url === url)
                return true
        return false
    }
    function focusField() { field.forceActiveFocus() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 12
        RowLayout {
            spacing: 12
            Rectangle {
                implicitWidth: 40; implicitHeight: 40; radius: 12
                color: K.selected
                Icon { anchors.centerIn: parent; name: "search"; size: 20; color: Theme.c.accent }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text { textFormat: Text.PlainText; text: I18n.s.searchTabTitle; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 18; font.weight: Font.Bold }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: I18n.s.searchTabHint
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
            }
        }
        KTextField {
            id: field
            Layout.fillWidth: true
            iconName: "search"
            placeholderText: I18n.s.searchTabPlaceholder
            maximumLength: 120
            text: RoomSearch.query
            // The model waits a moment after typing stops, then asks the server.
            onTextChanged: RoomSearch.query = text
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            readonly property string q: RoomSearch.query.trim()
            visible: text !== ""
            text: q.length === 0 ? ""
                  : q.length < 2 ? I18n.s.searchTabShort
                  : RoomSearch.videosLoading ? I18n.s.loading
                  : RoomSearch.videosFailed ? (Account.signedIn ? I18n.s.searchTabFailed : I18n.s.searchTabSignIn)
                  : RoomSearch.videos.length === 0 ? I18n.s.searchTabEmpty : ""
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: grid.implicitHeight + (grid.implicitHeight > 0 ? 16 : 0) + elsewhere.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            GridLayout {
                id: grid
                width: parent.width
                columns: box.columns
                columnSpacing: 12
                rowSpacing: 14
                Repeater {
                    model: RoomSearch.query.trim().length >= 2 ? RoomSearch.videos : []
                    delegate: AbstractButton {
                        id: card
                        required property var modelData
                        readonly property bool inQueue: box.added.length >= 0 && Room.queue.length >= 0 && box.queued(modelData.url)
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        implicitHeight: thumb.height + caption.implicitHeight + 14
                        hoverEnabled: true
                        enabled: !inQueue && !Room.queueing && Room.canAddQueue
                        Accessible.name: (inQueue ? I18n.s.searchTabAdded : I18n.s.searchTabAdd) + ": " + modelData.title
                        onClicked: if (Room.addToQueue(modelData.url)) box.added = box.added.concat([modelData.url])
                        background: Rectangle {
                            radius: 12
                            color: card.hovered ? K.glassHover : "transparent"
                            border.width: card.visualFocus ? 2 : 0
                            border.color: Theme.c.focusRing
                        }
                        contentItem: Item {
                            Rectangle {
                                id: thumb
                                x: 4; y: 4
                                width: parent.width - 8
                                height: Math.round(width * 9 / 16)
                                radius: 10
                                color: Theme.c.selected
                                clip: true
                                Icon { anchors.centerIn: parent; name: "video"; size: 26; color: K.muted; visible: picture.status !== Image.Ready }
                                Image {
                                    id: picture
                                    anchors.fill: parent
                                    source: card.modelData.cover || ""
                                    sourceSize: Qt.size(480, 270)
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                }
                                Rectangle {
                                    x: 6; y: 6
                                    implicitWidth: logo.implicitWidth + 12
                                    implicitHeight: 22
                                    radius: 7
                                    color: Qt.rgba(0, 0, 0, 0.62)
                                    ServiceLogo { id: logo; anchors.centerIn: parent; service: card.modelData.source; size: 12; tint: "white" }
                                }
                                Rectangle {
                                    visible: card.modelData.live || card.modelData.duration > 0
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 6
                                    implicitWidth: length.implicitWidth + 10
                                    implicitHeight: 20
                                    radius: 6
                                    color: card.modelData.live ? Theme.c.danger : Qt.rgba(0, 0, 0, 0.72)
                                    Text {
                                        id: length
                                        textFormat: Text.PlainText
                                        anchors.centerIn: parent
                                        text: card.modelData.live ? I18n.s.searchTabLive : box.clock(card.modelData.duration)
                                        color: "white"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                    }
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    visible: card.hovered || card.inQueue
                                    color: Qt.rgba(0, 0, 0, 0.4)
                                    Icon { anchors.centerIn: parent; name: card.inQueue ? "check" : "plus"; size: 30; color: "white" }
                                }
                            }
                            ColumnLayout {
                                id: caption
                                anchors.top: thumb.bottom
                                anchors.topMargin: 8
                                x: 6
                                width: parent.width - 12
                                spacing: 2
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: card.modelData.title
                                    color: K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: (card.modelData.author ? card.modelData.author + "  ·  " : "")
                                          + (card.inQueue ? I18n.s.searchTabAdded : I18n.s.searchTabAdd)
                                    color: card.inQueue ? Theme.c.success : K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
            // Under the results: the same words on VK Video, Yandex Video and
            // Google, opened in the browser (VK searches only for a signed-in
            // person and search engines refuse programs), and where to paste.
            Rectangle {
                id: elsewhere
                y: grid.implicitHeight + (grid.implicitHeight > 0 ? 16 : 0)
                width: parent.width
                implicitHeight: elsewhereColumn.implicitHeight + 28
                radius: 12
                color: K.glass
                border.width: 1
                border.color: K.hairline
                readonly property string q: encodeURIComponent(RoomSearch.query.trim())
                ColumnLayout {
                    id: elsewhereColumn
                    x: 16; y: 14
                    width: parent.width - 32
                    spacing: 8
                    Text { textFormat: Text.PlainText; text: I18n.s.searchTabElsewhere; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: I18n.s.searchTabElsewhereHint
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        KButton {
                            small: true; kind: "ghost"; iconName: "video"
                            text: I18n.s.searchTabVk
                            onClicked: Links.openExternal(elsewhere.q ? "https://vkvideo.ru/?q=" + elsewhere.q : "https://vkvideo.ru/")
                        }
                        KButton {
                            small: true; kind: "ghost"; iconName: "video"
                            text: I18n.s.searchTabYandex
                            onClicked: Links.openExternal(elsewhere.q ? "https://yandex.ru/video/search?text=" + elsewhere.q : "https://yandex.ru/video/")
                        }
                        KButton {
                            small: true; kind: "ghost"; iconName: "globe"
                            text: I18n.s.searchTabWeb
                            onClicked: Links.openExternal(elsewhere.q ? "https://www.google.com/search?tbm=vid&q=" + elsewhere.q : "https://www.google.com/")
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: I18n.s.searchTabElsewhereWhy
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: I18n.s.searchTabMembersHint
            color: K.faint
            font.family: Theme.fontFamily
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
    }
}
