import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The room's mix in its own window: whose tracks are queued (how many
// each), the order a mix gives (a track from each person in turn, each in
// their own order), and the button that mixes. Hosts mix; everyone sees.
Popup {
    id: dialog
    /** [{ id, name, count }] in queue order. */
    property var contributors: []
    /** Queue item id -> details. */
    property var details: ({})
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(560, parent ? parent.width - 48 : 560)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: Qt.alpha(Theme.c.background, 0.7) }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: K.base } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: K.fast } }
    background: Glass { solid: true; radius: 20 }

    // The order a mix would give: round by round, a track from each person.
    readonly property var preview: {
        const lists = {}
        for (const item of Room.queue)
            (lists[item.addedById] = lists[item.addedById] || []).push(item)
        const out = []
        for (let round = 0; out.length < 8; ++round) {
            let any = false
            for (const person of dialog.contributors) {
                const list = lists[person.id] || []
                if (round < list.length) { out.push(list[round]); any = true }
                if (out.length === 8) break
            }
            if (!any) break
        }
        return out
    }

    contentItem: ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 24
            Layout.bottomMargin: 6
            Icon { name: "shuffle"; size: 22; color: Theme.c.accent }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: I18n.s.musicRoomMixTitle
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.Bold
            }
            IconButton { flat: true; iconName: "close"; tip: I18n.s.close; onClicked: dialog.close() }
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            text: I18n.s.mixAbout
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        // Who is in the mix.
        Flow {
            Layout.fillWidth: true
            Layout.margins: 24
            Layout.bottomMargin: 8
            spacing: 8
            Repeater {
                model: dialog.contributors
                delegate: Rectangle {
                    required property var modelData
                    implicitHeight: 40
                    implicitWidth: personRow.implicitWidth + 22
                    radius: 20
                    color: Qt.alpha(K.text, 0.07)
                    RowLayout {
                        id: personRow
                        anchors.centerIn: parent
                        spacing: 8
                        Avatar { size: 26; userId: modelData.id; hasAvatar: true; initials: modelData.name.slice(0, 1).toUpperCase() }
                        Text { textFormat: Text.PlainText; text: modelData.name; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text { textFormat: Text.PlainText; text: I18n.s.musicRoomTracks.replace("{n}", modelData.count); color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12 }
                    }
                }
            }
            Text {
                textFormat: Text.PlainText
                visible: dialog.contributors.length < 2
                text: I18n.s.mixNeedsTwo
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                width: parent.width
            }
        }

        // The order it gives.
        Text {
            textFormat: Text.PlainText
            Layout.leftMargin: 24
            Layout.topMargin: 6
            visible: dialog.contributors.length >= 2
            text: I18n.s.mixOrder.toUpperCase()
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 11
            font.weight: Font.Bold
            font.letterSpacing: 1.2
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 6
            visible: dialog.contributors.length >= 2
            spacing: 2
            Repeater {
                model: dialog.preview
                delegate: RowLayout {
                    required property var modelData
                    required property int index
                    readonly property var info: dialog.details[modelData.id] || {}
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    spacing: 10
                    Text { textFormat: Text.PlainText; text: index + 1; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12; Layout.preferredWidth: 18 }
                    Avatar { size: 22; userId: modelData.addedById || ""; hasAvatar: true; initials: (modelData.addedBy || "?").slice(0, 1).toUpperCase() }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: (info.title || Links.host(modelData.url)) + (info.author ? "  ·  " + info.author : "")
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 24
            spacing: 10
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: Room.canControl ? "" : I18n.s.mixHostOnly
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            KButton { kind: "ghost"; text: I18n.s.close; onClicked: dialog.close() }
            KButton {
                kind: "accent"
                iconName: "shuffle"
                text: Room.queueing ? I18n.s.loading : I18n.s.mixDo
                enabled: Room.canControl && dialog.contributors.length >= 2 && !Room.queueing
                onClicked: { Room.mixQueue(); dialog.close() }
            }
        }
    }
}
