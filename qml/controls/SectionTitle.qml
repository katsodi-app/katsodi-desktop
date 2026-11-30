import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Liner-style section heading: a small icon, a bold title and a quiet link.
RowLayout {
    id: section
    property string iconName: "flame"
    property string title
    property string action
    signal activated()
    spacing: 10

    Icon {
        name: section.iconName
        size: 22
        filled: true
        color: K.text
        Layout.alignment: Qt.AlignVCenter
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        text: section.title
        color: K.text
        font.family: Theme.fontFamily
        font.pixelSize: 22
        font.weight: Font.ExtraBold
        font.letterSpacing: -0.2
        elide: Text.ElideRight
        Accessible.role: Accessible.Heading
    }
    AbstractButton {
        id: link
        visible: section.action.length > 0
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: section.action
        onClicked: section.activated()
        implicitHeight: 32
        implicitWidth: linkRow.implicitWidth + 16
        background: Rectangle {
            radius: K.rSmall
            color: link.hovered ? K.hover : "transparent"
            border.width: link.visualFocus ? 2 : 0
            border.color: Theme.c.focusRing
        }
        contentItem: Item {
            Row {
                id: linkRow
                anchors.centerIn: parent
                spacing: 4
                Text {
                    textFormat: Text.PlainText
                    text: section.action
                    color: link.hovered ? K.text : K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    anchors.verticalCenter: parent.verticalCenter
                }
                Icon {
                    name: "chevron"
                    size: 14
                    color: link.hovered ? K.text : K.muted
                    anchors.verticalCenter: parent.verticalCenter
                    // A nudge drawn as a transform: the Row owns x, and moving
                    // x itself drew the chevron over the first letter.
                    transform: Translate {
                        x: link.hovered ? 3 : 0
                        Behavior on x { NumberAnimation { duration: K.fast } }
                    }
                }
            }
        }
    }
}
