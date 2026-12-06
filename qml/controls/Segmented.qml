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
    // Too little room: only the chosen option keeps its label; the others
    // show their icon, with the label as a tooltip.
    property bool compact: false
    // The width with every label shown (to decide on compact from outside).
    readonly property real fullWidth: {
        let w = 8
        for (let i = 0; i < model.length; ++i)
            w += Math.max(labelMetrics.advanceWidth(model[i].label) + (model[i].icon ? 24 : 0) + (model[i].live ? 14 : 0) + 32, 72)
        return w
    }
    FontMetrics {
        id: labelMetrics
        font.family: Theme.fontFamily
        font.pixelSize: 14
        font.weight: Font.DemiBold
    }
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
                readonly property bool bare: root.compact && !on && (modelData.icon || "") !== ""
                height: root.height - 8
                width: bare ? content.implicitWidth + 24 : Math.max(content.implicitWidth + 32, 72)
                ToolTip.visible: bare && hovered
                ToolTip.delay: 400
                ToolTip.text: modelData.label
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
                            visible: !option.bare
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
