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
    // A fandom page names the fandom; elsewhere the general invitation.
    property string title: I18n.s.freeWatchTitle
    property string lead: I18n.s.freeWatchLead
    Accessible.name: card.title
    onClicked: Links.openExternal(Links.discord)

    background: Rectangle {
        // A quiet card: the brand colour stays in its mark.
        radius: K.rCard
        color: card.hovered ? K.hover : K.raised
        border.width: card.visualFocus ? 2 : 1
        border.color: card.visualFocus ? Theme.c.focusRing : K.hairline
        Behavior on color { ColorAnimation { duration: K.fast } }
        Behavior on opacity { NumberAnimation { duration: K.fast } }
    }
    contentItem: RowLayout {
        id: content
        spacing: 16
        Rectangle {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 44; implicitHeight: 44; radius: 12
            color: "#5865F2"
            BrandMark { anchors.centerIn: parent; name: "discord"; size: 28; tint: "#ffffff" }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: card.title
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 17
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: card.lead
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            Text {
                textFormat: Text.PlainText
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
