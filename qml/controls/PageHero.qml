import QtQuick
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Overview headline (the redesign's PageHero): a quiet overline, condensed
// Oswald words with the last word in the accent colour, a short lead and the
// actions. Compact: the hero stays within about 180 px.
ColumnLayout {
    id: hero
    property string badge
    property string title
    property string accent
    property string lead
    property int size: 48
    default property alias actions: actionRow.data
    spacing: 10

    Text {
        textFormat: Text.PlainText
        visible: hero.badge.length > 0
        text: hero.badge
        color: K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 13
        font.weight: Font.DemiBold
    }

    Flow {
        Layout.fillWidth: true
        spacing: hero.size * 0.22
        Text {
            textFormat: Text.PlainText
            text: hero.title
            color: K.text
            font.family: Theme.displayFamily
            font.capitalization: Font.AllUppercase
            font.pixelSize: hero.size
            font.weight: Font.DemiBold
            lineHeight: 1
            Accessible.role: Accessible.Heading
            Accessible.name: hero.title + " " + hero.accent
        }
        Text {
            textFormat: Text.PlainText
            visible: hero.accent.length > 0
            text: hero.accent
            color: Theme.c.accent
            font.family: Theme.displayFamily
            font.capitalization: Font.AllUppercase
            font.pixelSize: hero.size
            font.weight: Font.DemiBold
            lineHeight: 1
        }
    }

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        Layout.maximumWidth: 620
        visible: hero.lead.length > 0
        text: hero.lead
        color: K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 14
        font.weight: Font.Medium
        lineHeight: 1.3
        wrapMode: Text.WordWrap
    }

    RowLayout {
        id: actionRow
        spacing: 16
        visible: children.length > 0
        Layout.topMargin: 14
    }
}
