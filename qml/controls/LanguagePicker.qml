import QtQuick
import QtQuick.Controls
import Katsodi.App
import Katsodi.Ui

// The interface language, as on the website: a flag button that opens the
// list of languages, each with its flag (Apple emoji images, so Windows shows
// flags too) and its own name.
AbstractButton {
    id: root
    readonly property var languages: [
        { value: "en", flag: "🇺🇸", label: "English" },
        { value: "ru", flag: "🇷🇺", label: "Русский" },
        { value: "pl", flag: "🇵🇱", label: "Polski" }
    ]
    readonly property var current: {
        for (const language of languages)
            if (language.value === Prefs.locale)
                return language
        return languages[0]
    }
    implicitHeight: K.hControl
    implicitWidth: content.implicitWidth + 28
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.ComboBox
    Accessible.name: I18n.s.language + ": " + current.label
    onClicked: menu.opened ? menu.close() : menu.open()

    background: Rectangle {
        radius: K.rSmall
        color: root.hovered || menu.opened ? K.hover : K.raised
        border.width: root.visualFocus ? 2 : 1
        border.color: root.visualFocus ? Theme.c.focusRing : K.hairline
    }
    contentItem: Item {
        Row {
            id: content
            anchors.centerIn: parent
            spacing: 10
            Image {
                anchors.verticalCenter: parent.verticalCenter
                width: 22; height: 22
                sourceSize: Qt.size(44, 44)
                source: Emoji.image(root.current.flag)
                smooth: true
            }
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                text: root.current.label
                font.family: Theme.fontFamily
                font.pixelSize: 14
                font.weight: Font.DemiBold
                color: K.text
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "down"
                size: 14
                color: K.muted
                rotation: menu.opened ? 180 : 0
                Behavior on rotation { NumberAnimation { duration: K.fast } }
            }
        }
    }

    Popup {
        id: menu
        y: root.height + 6
        width: Math.max(root.width, 220)
        padding: 6
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onOpened: list.itemAt(Math.max(0, root.languages.indexOf(root.current))).forceActiveFocus()
        background: Rectangle {
            radius: K.rCard
            color: K.raised
            border.width: 1
            border.color: K.line
        }
        contentItem: Column {
            spacing: 2
            Repeater {
                id: list
                model: root.languages
                delegate: AbstractButton {
                    id: option
                    required property var modelData
                    required property int index
                    readonly property bool on: modelData.value === Prefs.locale
                    width: menu.availableWidth
                    height: 42
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.label
                    Accessible.checked: on
                    Keys.onDownPressed: list.itemAt((index + 1) % list.count).forceActiveFocus()
                    Keys.onUpPressed: list.itemAt((index + list.count - 1) % list.count).forceActiveFocus()
                    onClicked: {
                        Prefs.locale = modelData.value
                        menu.close()
                        root.forceActiveFocus()
                    }
                    background: Rectangle {
                        radius: K.rSmall - 2
                        color: option.hovered || option.activeFocus ? K.selected : "transparent"
                    }
                    contentItem: Item {
                        Image {
                            id: flag
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 22; height: 22
                            sourceSize: Qt.size(44, 44)
                            source: Emoji.image(option.modelData.flag)
                            smooth: true
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.left: flag.right
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: option.modelData.label
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: option.on ? Font.DemiBold : Font.Normal
                            color: K.text
                        }
                        Icon {
                            visible: option.on
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            name: "check"
                            size: 16
                            color: Theme.c.accent
                        }
                    }
                }
            }
        }
    }
}
