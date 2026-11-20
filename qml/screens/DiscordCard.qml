import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// The Katsodi Discord: where the community shares links to the free and
// legal places to watch what they love.
AbstractButton {
    id: card
    hoverEnabled: true
    padding: 18
    implicitHeight: content.implicitHeight + 36
    Accessible.name: I18n.s.freeWatchTitle
    onClicked: Links.openExternal(Links.discord)

    background: Rectangle {
        radius: 22
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Qt.alpha("#5865F2", card.hovered ? 0.42 : 0.32) }
            GradientStop { position: 1; color: Qt.alpha("#5865F2", card.hovered ? 0.18 : 0.1) }
        }
        border.width: card.visualFocus ? 2 : 1
        border.color: card.visualFocus ? Theme.c.focusRing : Qt.alpha("#5865F2", 0.55)
        Behavior on opacity { NumberAnimation { duration: K.fast } }
    }
    contentItem: RowLayout {
        id: content
        spacing: 16
        Rectangle {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 52; implicitHeight: 52; radius: 16
            color: "#5865F2"
            BrandMark { anchors.centerIn: parent; name: "discord"; size: 28; tint: "#ffffff" }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: I18n.s.freeWatchTitle
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 17
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
            }
            Text {
                Layout.fillWidth: true
                text: I18n.s.freeWatchLead
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            Text {
                Layout.topMargin: 4
                text: I18n.s.freeWatchJoin + "  →"
                color: "#AAB2FF"
                font.family: Theme.fontFamily
                font.pixelSize: 13
                font.weight: Font.Bold
            }
        }
    }
}
