import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// New room, laid out like the website's room studio: the form on the left
// (it scrolls), a live preview of the room's card on the right, the buttons
// always at the bottom. A shared room lives on the server (signed-in
// accounts, the website's rules); a draft stays on this device. The fandom
// is optional: without one the room is tagged "Other".
Popup {
    id: dialog
    signal createdShared(string roomId)
    signal createdDraft()
    modal: true
    focus: true
    padding: 0
    parent: Overlay.overlay
    width: Math.min(1000, parent.width - 48)
    height: Math.min(760, parent.height - 48)
    x: Math.round((parent.width - width) / 2)
    y: Math.round((parent.height - height) / 2)
    closePolicy: Popup.CloseOnEscape

    property string kind: Account.signedIn ? "shared" : "draft"
    property string format: "video"
    // Music rooms: "synced" or "own", chosen by the owner; nothing at first (migration 3400).
    property string musicMode: ""
    property string visibility: "public"
    property string errorKey: ""
    property bool working: false
    property string fandomId: ""
    property string art: "orbit"
    /** Set when a draft is being published: removed once the room exists. */
    property string fromDraft: ""
    property var draftFields: null
    readonly property bool wide: width >= 820

    onOpened: {
        errorKey = ""
        working = false
        musicMode = ""
        fandomSearch.text = ""
        form.contentY = 0
        if (draftFields) {
            // Publishing a draft: its fields, as a shared room.
            kind = "shared"
            nameField.text = draftFields.name || ""
            descriptionField.text = draftFields.description || ""
            url.text = draftFields.url || ""
            format = draftFields.format || "video"
            visibility = draftFields.visibility || "public"
            fandomId = draftFields.fandomId || ""
            art = draftFields.art || "orbit"
            draftFields = null
            return
        }
        fromDraft = ""
        kind = Account.signedIn ? "shared" : "draft"
        nameField.text = ""
        descriptionField.text = ""
        url.text = ""
        fandomId = ""
        format = "video"
        visibility = "public"
        art = ["orbit", "wave", "moon", "sun"][Math.floor(Math.random() * 4)]
        nameField.forceActiveFocus()
    }
    /** Opens for a found video: its link, its title as the room name. */
    function startWith(link, title) {
        draftFields = { name: String(title || "").slice(0, 60), url: link, format: "video", visibility: "public" }
        fromDraft = ""
        open()
    }
    /** Opens with a draft's fields, to publish it as a shared room. */
    function publishDraft(id) {
        draftFields = Library.draft(id)
        fromDraft = id
        open()
    }

    function submit() {
        errorKey = ""
        const input = { name: nameField.text, description: descriptionField.text, url: url.text,
                        format: format, visibility: visibility, fandomId: fandomId, art: art,
                        musicMode: format === "music" ? musicMode : "" }
        if (kind === "draft") {
            const error = Library.createDraft(input)
            if (error) { errorKey = error; return }
            dialog.close()
            dialog.createdDraft()
            return
        }
        if (!Account.signedIn) { errorKey = "createSignIn"; return }
        // Same checks as the server, for an immediate answer.
        const local = nameField.text.trim().length
        if (local < 3 || local > 80) { errorKey = "createNameInvalid"; return }
        if (format === "music" && musicMode === "") { errorKey = "musicModeRequired"; return }
        working = true
        Rooms.createShared(input)
    }

    // Development capture only (Main.captureStep).
    function captureFandom(query) { fandomSearch.text = query }

    Connections {
        target: Rooms
        function onCreated(roomId, importFailed) {
            if (!dialog.working)
                return
            dialog.working = false
            if (dialog.fromDraft !== "") {
                Library.deleteDraft(dialog.fromDraft)
                dialog.fromDraft = ""
            }
            dialog.close()
            dialog.createdShared(roomId)
        }
        function onCreateFailed(messageKey) {
            if (!dialog.working)
                return
            dialog.working = false
            dialog.errorKey = messageKey
        }
    }

    Overlay.modal: Rectangle { color: Qt.alpha(Theme.c.background, 0.8) }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base }
            NumberAnimation { property: "scale"; from: K.still ? 1 : 0.97; to: 1; duration: K.base; easing.type: K.easing }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: K.fast } }
    background: Glass { solid: true; radius: K.rPanel }

    // A choice drawn as a card: icon, title, one line, a check when chosen.
    component ChoiceCard: AbstractButton {
        id: choice
        property string iconName
        property string title
        property string hint
        property bool selected: false
        Layout.fillWidth: true
        implicitHeight: Math.max(74, contentItem.implicitHeight + 20)
        hoverEnabled: true
        background: Rectangle {
            radius: 16
            color: choice.selected ? Qt.alpha(Theme.c.primary, 0.12) : (choice.hovered ? K.glassHover : K.glass)
            border.width: choice.selected ? 2 : 1
            border.color: choice.selected ? Theme.c.primary : (choice.visualFocus ? Theme.c.focusRing : K.stroke)
            Behavior on color { ColorAnimation { duration: K.fast } }
        }
        contentItem: RowLayout {
            spacing: 12
            Rectangle {
                Layout.leftMargin: 14
                implicitWidth: 40; implicitHeight: 40; radius: 12
                color: choice.selected ? Theme.c.primary : Theme.c.selected
                Icon { anchors.centerIn: parent; name: choice.iconName; size: 19
                       color: choice.selected ? Theme.c.primaryForeground : Theme.c.accent }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: choice.title; color: K.text; font.family: Theme.fontFamily
                       font.pixelSize: 15; font.weight: Font.Bold; elide: Text.ElideRight }
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: choice.hint; color: K.muted; font.family: Theme.fontFamily
                       font.pixelSize: 12; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight }
            }
            Icon { Layout.rightMargin: 14; visible: choice.selected; name: "check"; size: 18; color: Theme.c.primary }
        }
    }
    component FieldLabel: Text {
        textFormat: Text.PlainText
        color: K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 11
        font.weight: Font.Bold
        font.letterSpacing: 1.2
    }

    contentItem: ColumnLayout {
        spacing: 0
        // Heading.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 28
            Layout.bottomMargin: 14
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                FieldLabel { text: I18n.s.createEyebrow; color: Theme.c.accent }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: I18n.s.createTitle
                    color: K.text
                    font.family: Theme.displayFamily
                    font.pixelSize: 38
                    font.weight: Font.Bold
                    Accessible.role: Accessible.Heading
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: I18n.s.createHint
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                }
            }
            IconButton { Layout.alignment: Qt.AlignTop; iconName: "close"; tip: I18n.s.close; onClicked: dialog.close() }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // The form: scrolls on its own, so nothing is ever out of reach.
            Flickable {
                id: form
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: fields.implicitHeight + 24
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: form.contentHeight > form.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                ColumnLayout {
                    id: fields
                    x: 28
                    width: form.width - 56
                    spacing: 14

                    Segmented {
                        model: [{ value: "shared", label: I18n.s.createShared }, { value: "draft", label: I18n.s.createDraft }]
                        current: dialog.kind
                        onSelected: (value) => { dialog.kind = value; dialog.errorKey = "" }
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: dialog.kind === "shared" ? (Account.signedIn ? I18n.s.createSharedHint : I18n.s.createSignIn) : I18n.s.createDraftHint
                        color: dialog.kind === "shared" && !Account.signedIn ? Theme.c.warning : K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    FieldLabel { Layout.topMargin: 6; text: I18n.s.createDetails }
                    KTextField { id: nameField; Layout.fillWidth: true; placeholderText: I18n.s.createName; maximumLength: 80 }
                    KTextField { id: descriptionField; Layout.fillWidth: true; placeholderText: I18n.s.createDescription; maximumLength: 500 }

                    FieldLabel { Layout.topMargin: 6; text: I18n.s.createFormat.toUpperCase() }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: dialog.wide ? 2 : 1
                        columnSpacing: 10
                        rowSpacing: 10
                        ChoiceCard { iconName: "video"; title: I18n.s.roomVideo; hint: I18n.s.createVideoHint
                                     selected: dialog.format === "video"; onClicked: dialog.format = "video" }
                        ChoiceCard { iconName: "music"; title: I18n.s.roomMusic; hint: I18n.s.createMusicHint
                                     selected: dialog.format === "music"; onClicked: dialog.format = "music" }
                    }
                    // How music plays: required for a shared music room (a draft keeps none).
                    FieldLabel { Layout.topMargin: 6; visible: dialog.format === "music" && dialog.kind === "shared"; text: I18n.s.musicMode.toUpperCase() }
                    GridLayout {
                        Layout.fillWidth: true
                        visible: dialog.format === "music" && dialog.kind === "shared"
                        columns: dialog.wide ? 2 : 1
                        columnSpacing: 10
                        rowSpacing: 10
                        ChoiceCard { iconName: "friends"; title: I18n.s.musicModeSynced; hint: I18n.s.musicModeSyncedHint
                                     selected: dialog.musicMode === "synced"; onClicked: dialog.musicMode = "synced" }
                        ChoiceCard { iconName: "headphones"; title: I18n.s.musicModeOwn; hint: I18n.s.musicModeOwnHint
                                     selected: dialog.musicMode === "own"; onClicked: dialog.musicMode = "own" }
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: dialog.format === "music" && dialog.kind === "shared" && dialog.musicMode === ""
                        text: I18n.s.musicModeRequired
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    KTextField {
                        id: url
                        Layout.fillWidth: true
                        iconName: "link"
                        placeholderText: dialog.format === "music" ? I18n.s.createMusicSource : I18n.s.createUrl
                        maximumLength: 2048
                    }

                    FieldLabel { Layout.topMargin: 6; text: I18n.s.createAccess }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: dialog.wide ? 2 : 1
                        columnSpacing: 10
                        rowSpacing: 10
                        ChoiceCard { iconName: "globe"; title: I18n.s.roomPublic; hint: I18n.s.createPublicHint
                                     selected: dialog.visibility === "public"; onClicked: dialog.visibility = "public" }
                        ChoiceCard { iconName: "lock"; title: I18n.s.roomPrivate; hint: I18n.s.createPrivateHint
                                     selected: dialog.visibility === "private"; onClicked: dialog.visibility = "private" }
                    }

                    // Fandom: optional; the chosen one stays visible, the list scrolls in its own box.
                    FieldLabel { Layout.topMargin: 6; text: I18n.s.createFandom }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: dialog.fandomId ? Fandoms.nameOf(dialog.fandomId) + "  ·  " + I18n.s.createFandomClear
                                              : I18n.s.createFandomOptional
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    KTextField { id: fandomSearch; Layout.fillWidth: true; iconName: "search"; placeholderText: I18n.s.profileFandomSearch }
                    // Results come from the whole catalogue (not the Fandoms
                    // screen's filter); the chosen one stays first.
                    Rectangle {
                        id: fandomBox
                        readonly property string q: fandomSearch.text.trim()
                        readonly property var results: {
                            const list = q.length > 0 ? Fandoms.search(q, 60) : []
                            if (dialog.fandomId && !list.some((f) => f.fandomId === dialog.fandomId))
                                list.unshift({ fandomId: dialog.fandomId, name: Fandoms.nameOf(dialog.fandomId) })
                            return list
                        }
                        Layout.fillWidth: true
                        // Up to about four rows of chips; more scroll inside.
                        Layout.preferredHeight: results.length ? Math.min(176, chips.implicitHeight + 16) : empty.implicitHeight + 24
                        visible: results.length > 0 || q.length > 0
                        radius: 14
                        color: K.glass
                        border.width: 1
                        border.color: K.stroke
                        onVisibleChanged: if (visible) Qt.callLater(() => form.contentY = Math.max(0, form.contentHeight - form.height))
                        Text {
                            textFormat: Text.PlainText
                            id: empty
                            anchors.centerIn: parent
                            visible: fandomBox.results.length === 0
                            text: I18n.s.createFandomNone
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }
                        Flickable {
                            id: chipScroll
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            contentWidth: width
                            contentHeight: chips.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar { policy: chipScroll.contentHeight > chipScroll.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                            Flow {
                                id: chips
                                width: chipScroll.width - 12
                                spacing: 6
                                Repeater {
                                    model: fandomBox.results
                                    delegate: AbstractButton {
                                        required property var modelData
                                        readonly property bool on: dialog.fandomId === modelData.fandomId
                                        height: 32
                                        hoverEnabled: true
                                        padding: 0
                                        leftPadding: 12
                                        rightPadding: 12
                                        Accessible.name: modelData.name
                                        background: Rectangle { radius: 16; color: parent.on ? Theme.c.primary : (parent.hovered ? K.glassHover : Theme.c.surfaceElevated)
                                                                border.width: 1; border.color: parent.on ? Theme.c.primary : K.stroke }
                                        contentItem: Text { textFormat: Text.PlainText; text: parent.modelData.name; color: parent.on ? Theme.c.primaryForeground : K.text
                                                            font.family: Theme.fontFamily; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter }
                                        // A second click clears it.
                                        onClicked: dialog.fandomId = on ? "" : modelData.fandomId
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Live preview: the card the room will have in the lists.
            Rectangle {
                visible: dialog.wide
                Layout.fillHeight: true
                Layout.preferredWidth: 380
                Layout.rightMargin: 28
                Layout.bottomMargin: 8
                radius: 20
                color: K.glass
                border.width: 1
                border.color: K.stroke
                ColumnLayout {
                    id: previewColumn
                    anchors.fill: parent
                    anchors.margins: 22
                    spacing: 14
                    FieldLabel { text: I18n.s.createPreview }
                    // Sized to the panel (the card is 1.7 times as wide as its tile).
                    RoomCard {
                        Layout.alignment: Qt.AlignHCenter
                        tile: Math.floor(previewColumn.width / 1.7)
                        enabled: false
                        url: url.text.trim()
                        name: nameField.text.trim() || I18n.s.createUntitled
                        description: descriptionField.text.trim() || (dialog.fandomId ? "" : I18n.s.createOther)
                        format: dialog.format
                        visibility: dialog.visibility
                        art: dialog.art
                        fandomId: dialog.fandomId
                        draft: dialog.kind === "draft"
                    }
                    Item { Layout.fillHeight: true }
                }
            }
        }

        // Always reachable: the error and the buttons.
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: K.stroke }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 20
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 10
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: dialog.errorKey !== "" ? (I18n.s[dialog.errorKey] || I18n.s.errorServer) : ""
                color: Theme.c.danger
                font.family: Theme.fontFamily
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Accessible.role: Accessible.AlertMessage
            }
            KButton { kind: "ghost"; text: I18n.s.cancel; onClicked: dialog.close() }
            KButton {
                kind: "accent"
                text: dialog.working ? I18n.s.createWorking : I18n.s.createSubmit
                enabled: !dialog.working && nameField.text.trim().length > 0 && (dialog.kind === "draft" || Account.signedIn)
                         && (dialog.kind === "draft" || dialog.format !== "music" || dialog.musicMode !== "")
                onClicked: dialog.submit()
            }
        }
    }
}
