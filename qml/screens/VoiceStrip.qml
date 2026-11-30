import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Voice in one line (the room's conversation column and full screen): who is in the call (an
// avatar each, a microphone mark, a ring while speaking), your microphone
// and a way out. Not in the call: one button that gets you there (sign in,
// join the room, or join voice).
RowLayout {
    id: strip
    signal signInRequested()
    /** The join button's KButton kind. */
    property string joinKind: "accent"
    spacing: 8
    readonly property bool inCall: Voice.state === "connected" || Voice.state === "reconnecting"

    // Not in the call yet: the one step that is missing.
    KButton {
        visible: !strip.inCall
        Layout.fillWidth: true
        small: true
        corner: 10
        kind: strip.joinKind
        iconName: !Account.signedIn ? "leave" : "headphones"
        text: !Account.signedIn ? I18n.s.signIn
              : !Room.joined ? I18n.s.roomJoin
              : Voice.state === "joining" ? I18n.s.voiceJoining
              : I18n.s.voiceJoin
        enabled: Voice.state !== "joining" && (Account.signedIn ? Voice.available || !Room.joined : true)
        onClicked: !Account.signedIn ? strip.signInRequested() : !Room.joined ? Room.join() : Voice.join()
    }

    // In the call: avatars, then your own controls.
    Flickable {
        visible: strip.inCall
        Layout.fillWidth: true
        implicitHeight: 40
        contentWidth: people.implicitWidth
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: people
            spacing: 6
            Repeater {
                model: Voice.peers
                delegate: Item {
                    required property var modelData
                    width: 38
                    height: 38
                    ToolTip.visible: personHover.hovered
                    ToolTip.text: modelData.name
                    HoverHandler { id: personHover }
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: Theme.c.selected
                        border.width: modelData.speaking ? 2 : 0
                        border.color: Theme.c.success
                        Text {
                            textFormat: Text.PlainText
                            anchors.centerIn: parent
                            text: modelData.initial
                            color: Theme.c.accent
                            font.family: Theme.displayFamily
                            font.pixelSize: 15
                            font.weight: Font.Bold
                        }
                    }
                    Rectangle {
                        width: 16; height: 16; radius: 8
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: -2
                        color: modelData.microphone ? Theme.c.success : Theme.c.danger
                        Icon {
                            anchors.centerIn: parent
                            name: modelData.microphone ? "mic" : "micOff"
                            size: 10
                            color: "white"
                        }
                    }
                }
            }
        }
    }
    IconButton {
        visible: strip.inCall
        flat: true
        diameter: 36
        iconName: Voice.microphone ? "mic" : "micOff"
        active: Voice.microphone
        enabled: !Voice.deafened
        tip: Voice.microphone ? I18n.s.voiceMute : I18n.s.voiceUnmute
        onClicked: Voice.toggleMicrophone()
    }
    IconButton {
        visible: strip.inCall
        flat: true
        diameter: 36
        iconName: Voice.deafened ? "headphonesOff" : "headphones"
        active: Voice.deafened
        tip: Voice.deafened ? I18n.s.voiceUndeafen : I18n.s.voiceDeafen
        onClicked: Voice.toggleDeafen()
    }
    IconButton {
        visible: strip.inCall
        flat: true
        diameter: 36
        iconName: "sliders"
        tip: I18n.s.voiceDevices
        onClicked: { Voice.refreshDevices(); devices.open() }
        Popup {
            id: devices
            // While open, the room's player (a separate window over the app) steps aside.
            onVisibleChanged: { const w = parent && parent.Window ? parent.Window.window : null; if (w && w.cover) w.cover(visible) }
            y: parent.height + 8
            x: Math.min(0, -width + parent.width)
            width: 300
            padding: 18
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            background: Glass { solid: true; radius: K.rCard }
            contentItem: ColumnLayout {
                spacing: 8
                Text { textFormat: Text.PlainText; text: I18n.s.voiceInput; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.Bold }
                ComboBox {
                    Layout.fillWidth: true
                    model: Voice.inputs
                    textRole: "name"
                    valueRole: "id"
                    onActivated: Voice.setInput(currentValue)
                    Accessible.name: I18n.s.voiceInput
                }
                Text { textFormat: Text.PlainText; text: I18n.s.voiceOutput; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.Bold }
                ComboBox {
                    Layout.fillWidth: true
                    model: Voice.outputs
                    textRole: "name"
                    valueRole: "id"
                    onActivated: Voice.setOutput(currentValue)
                    Accessible.name: I18n.s.voiceOutput
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: I18n.s.voiceNoRecording
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
    IconButton {
        visible: strip.inCall
        flat: true
        diameter: 36
        iconName: "leave"
        tip: I18n.s.voiceLeave
        onClicked: Voice.leave()
    }
}
