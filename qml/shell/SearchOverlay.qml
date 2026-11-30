import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Universal search (Ctrl+K and the rail's search): one field over everything
// Katsodi can watch. Videos from the platforms a room plays (YouTube and
// Rutube, as thumbnails), then open rooms and fandoms. A video opens in the
// room you host, or starts a new room with it. Keyboard: ↑ ↓ Enter in the
// list of rooms and fandoms, Esc closes.
Popup {
    id: overlay
    signal openRoom(string id)
    signal openFandom(string id)
    /** A video picked: watch it together (Main plays it or starts a room). */
    signal watchVideo(string url, string title)
    modal: true
    focus: true
    padding: 0
    x: (parent.width - width) / 2
    y: Math.min(70, parent.height * 0.06)
    width: Math.min(1080, parent.width - 48)
    height: Math.min(820, parent.height - y - 24)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    readonly property bool typed: Search.query.trim().length >= 2
    readonly property bool showVideos: Search.filter === "all" || Search.filter === "videos"
    readonly property int columns: Math.max(2, Math.min(4, Math.floor((width - 40) / 230)))

    /** Opened by typing elsewhere (the home screen's field): keep typing on. */
    property bool continueTyping: false
    function openWith(text) {
        Search.query = text
        continueTyping = true
        open()
    }
    onOpened: {
        field.text = Search.query
        field.forceActiveFocus()
        if (continueTyping) field.cursorPosition = field.length
        else field.selectAll()
        continueTyping = false
        results.currentIndex = 0
    }

    Overlay.modal: Rectangle {
        color: Qt.alpha(Theme.c.background, 0.8)
        Behavior on opacity { NumberAnimation { duration: K.base } }
    }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base }
            NumberAnimation { property: "scale"; from: K.still ? 1 : 0.96; to: 1; duration: K.base; easing.type: K.easing }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: K.fast } }

    function activate(index) {
        const item = results.itemAtIndex(index)
        if (!item)
            return
        if (item.type === "room")
            overlay.openRoom(item.itemId)
        else
            overlay.openFandom(item.itemId)
        overlay.close()
    }
    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), r = s % 60
        return (h ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(r).padStart(2, "0")
    }

    background: Glass { solid: true; radius: K.rPanel }

    contentItem: ColumnLayout {
        spacing: 12
        KTextField {
            id: field
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.bottomMargin: 0
            iconName: "search"
            placeholderText: I18n.s.searchPlaceholder
            maximumLength: 120
            onTextEdited: { Search.query = text; results.currentIndex = 0 }
            Keys.onDownPressed: results.incrementCurrentIndex()
            Keys.onUpPressed: results.decrementCurrentIndex()
            Keys.onReturnPressed: overlay.activate(results.currentIndex)
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            spacing: 12
            Segmented {
                model: [{ value: "all", label: I18n.s.searchAll },
                        { value: "videos", label: I18n.s.searchTabVideos },
                        { value: "rooms", label: I18n.s.searchTabRooms },
                        { value: "fandoms", label: I18n.s.searchTabFandoms }]
                current: Search.filter
                onSelected: (value) => Search.filter = value
            }
            Item { Layout.fillWidth: true }
            // Where the videos come from.
            Text {
                textFormat: Text.PlainText
                text: I18n.s.searchVideoSources
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
            ServiceLogo { service: "youtube"; size: 16 }
            ServiceLogo { service: "rutube"; size: 16 }
        }

        Scroller {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.bottomMargin: 10
            contentHeight: sections.implicitHeight + 12

            ColumnLayout {
                id: sections
                width: body.width
                spacing: 14

                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    Layout.margins: 18
                    visible: !overlay.typed
                    text: I18n.s.searchHintAll
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                }

                // --- Videos -------------------------------------------------
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 18
                    Layout.rightMargin: 18
                    visible: overlay.typed && overlay.showVideos
                    spacing: 10
                    Icon { name: "video"; size: 17; color: K.text }
                    Text {
                        textFormat: Text.PlainText
                        text: I18n.s.searchVideos
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: Search.videosLoading ? I18n.s.loading
                              : Search.videosFailed ? (Account.signedIn ? I18n.s.searchVideosFailed : I18n.s.searchVideosSignIn)
                              : Search.videos.length === 0 ? I18n.s.searchVideosNone : ""
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
                GridLayout {
                    id: grid
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 14
                    visible: overlay.typed && overlay.showVideos && Search.videos.length > 0
                    columns: overlay.columns
                    columnSpacing: 12
                    rowSpacing: 14
                    Repeater {
                        // Four rows at most under "All", every one under "Videos".
                        model: Search.filter === "videos" ? Search.videos : Search.videos.slice(0, overlay.columns * 2)
                        delegate: AbstractButton {
                            id: card
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.alignment: Qt.AlignTop
                            implicitHeight: thumb.height + caption.implicitHeight + 10
                            hoverEnabled: true
                            Accessible.name: modelData.title
                            ToolTip.visible: hovered
                            ToolTip.delay: 700
                            ToolTip.text: I18n.s.searchWatchTogether
                            onClicked: { overlay.watchVideo(modelData.url, modelData.title); overlay.close() }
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
                                    // The platform, top left.
                                    Rectangle {
                                        x: 6; y: 6
                                        implicitWidth: source.implicitWidth + 12
                                        implicitHeight: 22
                                        radius: 7
                                        color: Qt.rgba(0, 0, 0, 0.62)
                                        ServiceLogo {
                                            id: source
                                            anchors.centerIn: parent
                                            service: card.modelData.source
                                            size: 12
                                            tint: "white"
                                        }
                                    }
                                    // Length or "live", bottom right.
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
                                            textFormat: Text.PlainText
                                            id: length
                                            anchors.centerIn: parent
                                            text: card.modelData.live ? I18n.s.roomLive.toUpperCase() : overlay.clock(card.modelData.duration)
                                            color: "white"
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                            font.features: { "tnum": 1 }
                                        }
                                    }
                                    Rectangle {
                                        anchors.fill: parent
                                        visible: card.hovered
                                        color: Qt.rgba(0, 0, 0, 0.35)
                                        Icon { anchors.centerIn: parent; name: "play"; size: 30; color: "white" }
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
                                        visible: text !== ""
                                        text: card.modelData.author || ""
                                        color: K.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }

                // --- Rooms and fandoms --------------------------------------
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 18
                    Layout.topMargin: 4
                    visible: overlay.typed && Search.filter !== "videos"
                    spacing: 10
                    Icon { name: "rooms"; size: 17; color: K.text }
                    Text {
                        textFormat: Text.PlainText
                        text: I18n.s.searchRoomsAndFandoms
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: Search.count === 0
                        text: I18n.s.searchEmpty
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                }
                ListView {
                    id: results
                    Layout.fillWidth: true
                    implicitHeight: contentHeight
                    visible: overlay.typed && Search.filter !== "videos"
                    interactive: false
                    model: Search
                    spacing: 2
                    keyNavigationWraps: true
                    highlightMoveDuration: K.fast
                    highlight: Rectangle {
                        radius: 14
                        color: K.glassHover
                        x: 8
                        width: results.width - 16
                    }
                    delegate: AbstractButton {
                        id: row
                        required property int index
                        required property string type
                        required property string itemId
                        required property string title
                        required property string subtitle
                        required property var art
                        required property string initials
                        width: results.width
                        height: 62
                        hoverEnabled: true
                        onHoveredChanged: if (hovered) results.currentIndex = index
                        onClicked: overlay.activate(index)
                        Accessible.name: title
                        background: Item {}
                        contentItem: RowLayout {
                            spacing: 14
                            Item { implicitWidth: 6 }
                            Poster {
                                implicitWidth: 44; implicitHeight: 44
                                radius: 10
                                art: row.type === "fandom" ? (row.art || "") : ""
                                initials: row.initials
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: row.title
                                    color: K.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: row.type === "fandom"
                                          ? ({ cinema: I18n.s.catCinema, anime: I18n.s.catAnime, games: I18n.s.catGames,
                                               music: I18n.s.catMusic, books: I18n.s.catBooks, sport: I18n.s.catSport })[row.subtitle] || row.subtitle
                                          : (row.subtitle === "music" ? I18n.s.roomMusic : row.subtitle === "video" ? I18n.s.roomVideo : row.subtitle)
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }
                            Rectangle {
                                implicitHeight: 24
                                implicitWidth: kind.implicitWidth + 18
                                radius: 12
                                color: K.glass
                                border.width: 1
                                border.color: K.stroke
                                Text {
                                    textFormat: Text.PlainText
                                    id: kind
                                    anchors.centerIn: parent
                                    text: row.type === "room" ? I18n.s.searchTabRooms : I18n.s.searchTabFandoms
                                    color: K.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                }
                            }
                            Item { implicitWidth: 10 }
                        }
                    }
                }
            }
        }
    }
}
