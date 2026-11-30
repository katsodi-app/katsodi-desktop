import QtQuick
import QtQuick.Controls
import Katsodi.App
import Katsodi.Ui

// Pill segmented control with a highlight that glides to the selection
// (overview .ov-pills). model: [{ value, label }].
Rectangle {
    id: root
    property var model: []
    property string current: ""
    signal selected(string value)
    implicitHeight: K.hControl
    implicitWidth: row.implicitWidth + 8
    radius: K.rSmall
    color: K.raised
    border.width: 1
    border.color: K.hairline
    Accessible.role: Accessible.PageTabList

    readonly property Item currentItem: {
        for (let i = 0; i < repeater.count; ++i)
            if (root.model[i] && root.model[i].value === root.current)
                return repeater.itemAt(i)
        return null
    }

    Rectangle {
        id: highlight
        y: 4
        height: root.height - 8
        radius: K.rSmall - 3
        color: K.light
        visible: root.currentItem !== null
        x: root.currentItem ? root.currentItem.x + row.x : 4
        width: root.currentItem ? root.currentItem.width : 0
        Behavior on x { NumberAnimation { duration: K.base; easing.type: K.easing } }
        Behavior on width { NumberAnimation { duration: K.base; easing.type: K.easing } }
    }

    Row {
        id: row
        x: 4
        anchors.verticalCenter: parent.verticalCenter
        Repeater {
            id: repeater
            model: root.model
            delegate: AbstractButton {
                id: option
                required property var modelData
                readonly property bool on: modelData.value === root.current
                height: root.height - 8
                width: Math.max(content.implicitWidth + 32, 72)
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData.label
                Accessible.selected: on
                onClicked: root.selected(modelData.value)
                // An optional icon before the label, and a live dot after it
                // (model: { value, label, icon?, live? }).
                readonly property color ink: option.on ? K.lightInk : (option.hovered ? Theme.c.foreground : Theme.c.mutedForeground)
                contentItem: Item {
                    Row {
                        id: content
                        anchors.centerIn: parent
                        spacing: 8
                        Icon {
                            visible: (option.modelData.icon || "") !== ""
                            anchors.verticalCenter: parent.verticalCenter
                            name: option.modelData.icon || "home"
                            size: 16
                            color: option.ink
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.verticalCenter: parent.verticalCenter
                            text: option.modelData.label
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: option.ink
                            Behavior on color { ColorAnimation { duration: K.fast } }
                        }
                        Rectangle {
                            visible: option.modelData.live === true
                            anchors.verticalCenter: parent.verticalCenter
                            width: 6; height: 6; radius: 3
                            color: K.live
                        }
                    }
                }
                background: Rectangle {
                    radius: K.rSmall - 3
                    color: "transparent"
                    border.width: option.visualFocus ? 2 : 0
                    border.color: Theme.c.focusRing
                }
            }
        }
    }
}
