import QtQuick
import Katsodi.App
import Katsodi.Ui

// A service as a logo: its Simple Icons mark and name, or a lettered
// wordmark for brands without a mark there (Prime Video, Disney+, Rutube), or the
// shared browser's globe. `size` sets the size (not `height`: a layout may
// set the height, and a size that follows it would grow without end).
Row {
    id: logo
    property string service: "youtube"
    property color tint: "transparent"
    property real size: 30
    spacing: Math.round(size * 0.28)

    readonly property var names: ({
        youtube: "YouTube", spotify: "Spotify", soundcloud: "SoundCloud", vk: "VK Видео", vimeo: "Vimeo",
        twitch: "Twitch", netflix: "Netflix", hbomax: "HBO Max", primevideo: "prime video",
        disneyplus: "Disney+", crunchyroll: "Crunchyroll", discord: "Discord", browser: I18n.s.browserStart,
        kick: "Kick", googledrive: "Google Drive", rutube: "RUTUBE", ok: "OK Видео", dailymotion: "Dailymotion",
        tiktok: "TikTok"
    })
    // Brands drawn as letters, in their colour ("" for the theme text colour).
    readonly property var letters: ({ primevideo: "#00A8E1", disneyplus: "#6E8BFF", rutube: "" })
    readonly property bool lettered: letters[service] !== undefined
    readonly property bool hasMark: mark.has(service)

    BrandMark {
        id: mark
        visible: logo.hasMark
        name: logo.service
        size: logo.size
        tint: logo.tint
        anchors.verticalCenter: parent.verticalCenter
    }
    Icon {
        visible: logo.service === "browser"
        name: "globe"
        size: logo.size
        color: logo.tint.a > 0 ? logo.tint : Theme.c.accent
        anchors.verticalCenter: parent.verticalCenter
    }
    Text {
        textFormat: Text.PlainText
        anchors.verticalCenter: parent.verticalCenter
        text: logo.names[logo.service] || logo.service
        color: logo.tint.a > 0 ? logo.tint : (logo.letters[logo.service] || K.text)
        font.family: logo.lettered ? Theme.displayFamily : Theme.fontFamily
        font.pixelSize: Math.round(logo.size * (logo.lettered ? 0.78 : 0.6))
        font.weight: Font.Bold
        font.letterSpacing: logo.lettered ? -0.5 : -0.2
    }
}
