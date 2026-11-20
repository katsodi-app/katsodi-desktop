import QtQuick
import Katsodi.App
import Katsodi.Ui

// A service as a logo: its Simple Icons mark and name, or a lettered
// wordmark for brands without a mark there (Prime Video, Disney+), or the
// shared browser's globe. `height` sets the size.
Row {
    id: logo
    property string service: "youtube"
    property color tint: "transparent"
    height: 30
    spacing: Math.round(height * 0.28)

    readonly property var names: ({
        youtube: "YouTube", spotify: "Spotify", soundcloud: "SoundCloud", vk: "VK Видео", vimeo: "Vimeo",
        twitch: "Twitch", netflix: "Netflix", hbomax: "HBO Max", primevideo: "prime video",
        disneyplus: "Disney+", crunchyroll: "Crunchyroll", discord: "Discord", browser: I18n.s.browserStart
    })
    // Wordmark colours for brands drawn as letters.
    readonly property var letters: ({ primevideo: "#00A8E1", disneyplus: "#6E8BFF" })
    readonly property bool hasMark: mark.has(service)

    BrandMark {
        id: mark
        visible: logo.hasMark
        name: logo.service
        size: logo.height
        tint: logo.tint
        anchors.verticalCenter: parent.verticalCenter
    }
    Icon {
        visible: logo.service === "browser"
        name: "globe"
        size: logo.height
        color: logo.tint.a > 0 ? logo.tint : Theme.c.accent
        anchors.verticalCenter: parent.verticalCenter
    }
    Text {
        anchors.verticalCenter: parent.verticalCenter
        text: logo.names[logo.service] || logo.service
        color: logo.tint.a > 0 ? logo.tint : (logo.letters[logo.service] || K.text)
        font.family: logo.letters[logo.service] ? Theme.displayFamily : Theme.fontFamily
        font.pixelSize: Math.round(logo.height * (logo.letters[logo.service] ? 0.78 : 0.6))
        font.weight: Font.Bold
        font.letterSpacing: logo.letters[logo.service] ? -0.5 : -0.2
    }
}
