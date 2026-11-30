import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Katsodi.App
import Katsodi.Ui

// Your own profile, the website's fields and rules: name (2-40), @username
// (a-z, 0-9, _; 3-24, starts with a letter), bio (up to 280), fandoms (up
// to 30), avatar (1:1) and banner (3:1, both cropped to the middle).
Popup {
    id: dialog
    property var profile: ({})
    property var chosen: []
    parent: Overlay.overlay
    modal: true
    focus: true
    padding: 0
    x: Math.round((parent.width - width) / 2)
    y: Math.round(Math.max(24, (parent.height - height) / 2))
    width: Math.min(680, parent.width - 48)
    height: Math.min(implicitHeight, parent.height - 48)
    closePolicy: Popup.CloseOnEscape

    readonly property bool nameOk: nameField.text.trim().length >= 2 && nameField.text.trim().length <= 40
    readonly property bool usernameOk: /^[a-z][a-z0-9_]{2,23}$/.test(usernameField.text.trim().toLowerCase())

    function openFor(p) {
        profile = p
        nameField.text = p.displayName || ""
        usernameField.text = p.username || ""
        bioField.text = p.bio || ""
        chosen = (p.fandoms || []).slice()
        search.text = ""
        open()
    }
    function toggle(id) {
        const i = chosen.indexOf(id)
        const next = chosen.slice()
        if (i >= 0) next.splice(i, 1)
        else if (next.length < 30) next.push(id)
        chosen = next
    }

    Connections {
        target: People
        function onProfileSaved() { dialog.close(); Account.reloadProfile() }
        // A new or removed picture: the rail's avatar follows.
        function onChanged() { if (People.outcome === "profileSaved") Account.reloadProfile() }
    }

    Overlay.modal: Rectangle { color: Qt.alpha(Theme.c.background, 0.84) }
    background: Glass { solid: true; radius: K.rPanel }

    contentItem: ScrollView {
        id: scroller
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: scroller.availableWidth
            spacing: 14
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                Layout.margins: 24
                Layout.bottomMargin: 0
                text: I18n.s.profileEdit
                color: K.text
                font.family: Theme.displayFamily
                font.pixelSize: 28
                font.weight: Font.Bold
            }

            // Pictures.
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                spacing: 14
                Avatar {
                    size: 72
                    userId: dialog.profile.id || ""
                    hasAvatar: !!dialog.profile.hasAvatar
                    version: dialog.profile.mediaVersion || ""
                    initials: dialog.profile.initials || "K"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    RowLayout {
                        spacing: 8
                        KButton { small: true; iconName: "image"; text: I18n.s.profileAvatarUpload; enabled: !People.busy
                                  onClicked: { picker.kind = "avatar"; picker.open() } }
                        KButton { small: true; kind: "quiet"; text: I18n.s.profileRemove; visible: !!dialog.profile.hasAvatar
                                  enabled: !People.busy; onClicked: People.removeMedia("avatar") }
                    }
                    RowLayout {
                        spacing: 8
                        KButton { small: true; iconName: "image"; text: I18n.s.profileBannerUpload; enabled: !People.busy
                                  onClicked: { picker.kind = "banner"; picker.open() } }
                        KButton { small: true; kind: "quiet"; text: I18n.s.profileRemove; visible: !!dialog.profile.hasBanner
                                  enabled: !People.busy; onClicked: People.removeMedia("banner") }
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: I18n.s.profilePictureHint
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                }
            }
            FileDialog {
                id: picker
                property string kind: "avatar"
                title: kind === "avatar" ? I18n.s.profileAvatarUpload : I18n.s.profileBannerUpload
                nameFilters: [I18n.s.chatImageFiles + " (*.png *.jpg *.jpeg *.webp)"]
                onAccepted: People.uploadMedia(kind, selectedFile)
            }

            // Name, @username, bio.
            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                columns: 2
                columnSpacing: 12
                rowSpacing: 6
                Text { textFormat: Text.PlainText; text: I18n.s.profileNameLabel; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12 }
                Text { textFormat: Text.PlainText; text: I18n.s.profileUsernameLabel; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12 }
                KTextField { id: nameField; Layout.fillWidth: true; maximumLength: 40 }
                KTextField { id: usernameField; Layout.fillWidth: true; maximumLength: 24; iconName: "friends" }
                Text {
                    textFormat: Text.PlainText
                    Layout.columnSpan: 2
                    visible: !dialog.nameOk || !dialog.usernameOk
                    text: !dialog.nameOk ? I18n.s.profileNameRule : I18n.s.profileUsernameRule
                    color: Theme.c.warning
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                spacing: 6
                Text { textFormat: Text.PlainText; text: I18n.s.profileAbout + "  ·  " + bioField.length + "/280"; color: K.muted
                       font.family: Theme.fontFamily; font.pixelSize: 12 }
                TextArea {
                    id: bioField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92
                    wrapMode: TextArea.Wrap
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    padding: 12
                    onTextChanged: if (length > 280) remove(280, length)
                    background: Rectangle {
                        radius: 14
                        color: K.glass
                        border.width: bioField.activeFocus ? 2 : 1
                        border.color: bioField.activeFocus ? Theme.c.focusRing : K.stroke
                    }
                }
            }

            // Fandoms.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                spacing: 8
                Text { textFormat: Text.PlainText; text: I18n.s.profileFandoms + "  ·  " + dialog.chosen.length + "/30"; color: K.muted
                       font.family: Theme.fontFamily; font.pixelSize: 12 }
                KTextField { id: search; Layout.fillWidth: true; iconName: "search"; placeholderText: I18n.s.profileFandomSearch }
                // The list scrolls in its own box (about four rows), so Save stays in reach.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(176, profileChips.implicitHeight + 16)
                    visible: profileChips.implicitHeight > 0
                    radius: 14
                    color: K.glass
                    border.width: 1
                    border.color: K.stroke
                    Flickable {
                        id: profileChipScroll
                        anchors.fill: parent
                        anchors.margins: 8
                        clip: true
                        contentWidth: width
                        contentHeight: profileChips.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar { policy: profileChipScroll.contentHeight > profileChipScroll.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                        Flow {
                            id: profileChips
                            width: profileChipScroll.width - 12
                            spacing: 6
                            Repeater {
                                model: Fandoms
                                delegate: AbstractButton {
                                    required property string fandomId
                                    required property string name
                                    readonly property bool on: dialog.chosen.indexOf(fandomId) >= 0
                                    readonly property string q: search.text.trim().toLowerCase()
                                    // Chosen ones always show; the rest by the search.
                                    visible: on || (q.length > 0 && name.toLowerCase().indexOf(q) >= 0)
                                    width: visible ? implicitWidth : 0
                                    height: visible ? 32 : 0
                                    hoverEnabled: true
                                    padding: 0
                                    leftPadding: 12
                                    rightPadding: 12
                                    background: Rectangle { radius: 16; color: parent.on ? Theme.c.primary : (parent.hovered ? K.glassHover : K.glass)
                                                            border.width: 1; border.color: parent.on ? Theme.c.primary : K.stroke }
                                    contentItem: Text { textFormat: Text.PlainText; text: parent.name; color: parent.on ? Theme.c.primaryForeground : K.text
                                                        font.family: Theme.fontFamily; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter }
                                    onClicked: dialog.toggle(fandomId)
                                }
                            }
                        }
                    }
                }
            }

            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                Layout.leftMargin: 24
                visible: People.outcome !== "" && People.outcome !== "profileSaved"
                text: I18n.s[People.outcome] || I18n.s.errorServer
                color: Theme.c.danger
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 24
                Layout.topMargin: 0
                spacing: 10
                Item { Layout.fillWidth: true }
                KButton { kind: "ghost"; text: I18n.s.cancel; onClicked: dialog.close() }
                KButton {
                    kind: "primary"
                    text: People.busy ? I18n.s.loading : I18n.s.profileSave
                    enabled: !People.busy && dialog.nameOk && dialog.usernameOk
                    onClicked: People.saveProfile(nameField.text, usernameField.text, bioField.text, dialog.chosen)
                }
            }
        }
    }
}
