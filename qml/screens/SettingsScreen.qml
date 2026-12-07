import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Settings: palette previews, language, performance, account, about. In the
// settings window (SettingsDialog) it shows one section at a time.
Scroller {
    id: page
    signal navigate(string name, string id)
    /** One section ("appearance", "background", …); empty shows them all. */
    property string section: ""
    readonly property bool embedded: section !== ""
    readonly property int side: embedded ? 0 : width < 760 ? 20 : 48
    contentHeight: column.implicitHeight + (embedded ? 8 : 120)

    ColumnLayout {
        id: column
        width: page.width
        spacing: embedded ? 12 : 22

        PageHero {
            visible: !page.embedded
            Layout.fillWidth: true
            Layout.leftMargin: page.side
            Layout.rightMargin: page.side
            Layout.topMargin: 48
            Layout.bottomMargin: 8
            title: I18n.s.settingsDisplay
            accent: I18n.s.settingsAccent
            lead: I18n.s.settingsIntro
            size: Math.max(44, Math.min(88, page.width * 0.07))
        }

        Card {
            key: "appearance"
            title: I18n.s.appearance
            hint: I18n.s.themeHint
            Flow {
                Layout.fillWidth: true
                spacing: 14
                Repeater {
                    model: ["obsidian", "ember", "aurora", "violet", "paper", "system"]
                    delegate: AbstractButton {
                        id: option
                        required property string modelData
                        required property int index
                        readonly property var colors: Theme.paletteColors(modelData === "system" ? "obsidian" : modelData)
                        readonly property bool on: Prefs.theme === modelData
                        width: 156
                        height: 132
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: modelData === "system" ? I18n.s.themeSystem : modelData
                        Accessible.checked: on
                        onClicked: Prefs.theme = modelData
                        scale: down ? 0.97 : (hovered ? 1.02 : 1)
                        Behavior on scale { NumberAnimation { duration: K.fast } }
                        background: Rectangle {
                            radius: K.rCard
                            color: option.hovered ? K.glassHover : K.glass
                            border.width: option.on || option.visualFocus ? 2 : 1
                            border.color: option.visualFocus ? Theme.c.focusRing : option.on ? Theme.c.accent : K.stroke
                            Behavior on border.color { ColorAnimation { duration: K.fast } }
                        }
                        contentItem: ColumnLayout {
                            spacing: 8
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.margins: 8
                                Layout.bottomMargin: 0
                                Layout.preferredHeight: 72
                                radius: 12
                                color: option.colors.background
                                border.width: 1
                                border.color: option.colors.border
                                Rectangle { x: 6; y: 6; width: 18; height: parent.height - 12; radius: 9; color: option.colors.surface }
                                Rectangle { x: 32; y: 12; width: 64; height: 8; radius: 4; color: option.colors.foreground; opacity: 0.9 }
                                Rectangle { x: 32; y: 26; width: 40; height: 6; radius: 3; color: option.colors.accent }
                                Row {
                                    x: 32; y: 42; spacing: 5
                                    Repeater { model: 3; Rectangle { width: 24; height: 20; radius: 6; color: option.colors.surfaceElevated } }
                                }
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                Layout.leftMargin: 12
                                text: option.modelData === "system" ? I18n.s.themeSystem
                                      : option.modelData.charAt(0).toUpperCase() + option.modelData.slice(1)
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }

        // The window background: from the art on screen (default) or the palette's own.
        Card {
            key: "background"
            title: I18n.s.backdropTitle
            hint: Prefs.backdrop === "theme" ? I18n.s.backdropThemeHint : I18n.s.backdropAdaptiveHint
            Segmented {
                model: [{ value: "adaptive", label: I18n.s.backdropAdaptive },
                        { value: "theme", label: I18n.s.backdropTheme }]
                current: Prefs.backdrop
                onSelected: (value) => Prefs.backdrop = value
            }
        }

        Card {
            key: "language"
            title: I18n.s.language
            hint: I18n.s.languageHint
            Segmented {
                model: [{ value: "ru", label: "Русский" }, { value: "en", label: "English" }]
                current: Prefs.locale
                onSelected: (value) => Prefs.locale = value
            }
        }

        Card {
            key: "performance"
            title: I18n.s.performance
            hint: I18n.s.performanceHint
            Segmented {
                model: [{ value: "auto", label: I18n.s.resourceAuto },
                        { value: "standard", label: I18n.s.resourceStandard },
                        { value: "low", label: I18n.s.resourceLow }]
                current: Prefs.resourceMode
                onSelected: (value) => Prefs.resourceMode = value
            }
        }

        // Interface size (Qt applies it at start).
        Card {
            key: "size"
            title: I18n.s.settingsScaleTitle
            hint: I18n.s.settingsScaleHint
            // As in the design: the value in the heading, a slider over the five
            // steps with its marks, then "applies after a restart" and Restart.
            Text {
                textFormat: Text.PlainText
                id: scaleTitle
                readonly property var steps: [0.9, 1, 1.1, 1.25, 1.5]
                text: I18n.s.settingsScaleTitle + " · " + Math.round(Prefs.uiScale * 100) + " %"
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.Bold
            }
            Slider {
                id: scaleSlider
                Layout.fillWidth: true
                Layout.maximumWidth: 420
                from: 0
                to: scaleTitle.steps.length - 1
                stepSize: 1
                snapMode: Slider.SnapAlways
                value: Math.max(0, scaleTitle.steps.findIndex((s) => Math.abs(s - Prefs.uiScale) < 0.01))
                onMoved: Prefs.uiScale = scaleTitle.steps[Math.round(value)]
                Accessible.name: I18n.s.settingsScaleTitle
                background: Item {
                    x: scaleSlider.leftPadding
                    y: scaleSlider.topPadding + scaleSlider.availableHeight / 2 - 2
                    width: scaleSlider.availableWidth
                    height: 4
                    Rectangle { anchors.fill: parent; radius: 2; color: K.line }
                    Rectangle { width: scaleSlider.visualPosition * parent.width; height: 4; radius: 2; color: Theme.c.accent }
                }
                handle: Rectangle {
                    x: scaleSlider.leftPadding + scaleSlider.visualPosition * (scaleSlider.availableWidth - width)
                    y: scaleSlider.topPadding + scaleSlider.availableHeight / 2 - height / 2
                    width: 16; height: 16; radius: 8
                    color: K.light
                    border.width: scaleSlider.visualFocus ? 2 : 0
                    border.color: Theme.c.focusRing
                }
            }
            // The steps' marks under the slider, each under its stop.
            Item {
                Layout.fillWidth: true
                Layout.maximumWidth: 420
                implicitHeight: 16
                Repeater {
                    model: scaleTitle.steps
                    delegate: Text {
                        textFormat: Text.PlainText
                        required property var modelData
                        required property int index
                        x: scaleSlider.leftPadding + 8 + index / (scaleTitle.steps.length - 1) * (scaleSlider.availableWidth - 16) - width / 2
                        text: Math.round(modelData * 100) + " %"
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 12
                spacing: 10
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: I18n.s.settingsScaleRestart; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 13 }
                KButton {
                    Layout.preferredWidth: Math.max(implicitWidth, 120)
                    kind: "primary"
                    text: I18n.s.settingsRestart
                    enabled: Math.abs(Prefs.uiScale - Prefs.startedScale()) > 0.01
                    onClicked: Prefs.restart()
                }
            }
        }

        Card {
            key: "discord"
            title: I18n.s.discordTitle
            hint: I18n.s.discordHint
            KSwitch {
                text: I18n.s.discordToggle
                checked: Prefs.discordActivity
                enabled: Discord.configured
                onToggled: Prefs.discordActivity = checked
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                // What it actually does right now.
                text: !Discord.configured ? I18n.s.discordNotConfigured
                      : !Prefs.discordActivity ? I18n.s.discordOff
                      : Discord.connected ? I18n.s.discordConnected : I18n.s.discordWaiting
                color: Discord.configured && Discord.connected && Prefs.discordActivity ? Theme.c.success : K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        Card {
            key: "browser"
            title: I18n.s.browserStart
            hint: I18n.s.settingsBrowserHint
            KSwitch {
                text: I18n.s.settingsBrowserNotice
                checked: !Prefs.skipBrowserNotice
                onToggled: Prefs.skipBrowserNotice = !checked
            }
        }

        // Sign-ins to subscription services and Spotify, kept on this computer.
        Card {
            key: "services"
            id: servicesCard
            property string result: ""
            title: I18n.s.stageServices
            hint: I18n.s.settingsServicesHint
            KButton {
                kind: "ghost"
                iconName: "leave"
                text: I18n.s.settingsServicesForget
                onClicked: servicesCard.result = Links.forgetServiceSignIns() ? I18n.s.settingsServicesForgotten : I18n.s.settingsServicesBusy
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                visible: servicesCard.result !== ""
                text: servicesCard.result
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        Card {
            key: "account"
            title: I18n.s.account
            hint: Account.signedIn ? I18n.format("accountSignedIn", "name", Account.displayName) : I18n.s.accountSignedOut
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                visible: !Account.persistent
                text: I18n.s.accountSessionOnly
                color: Theme.c.warning
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            RowLayout {
                KButton { visible: Account.signedIn; kind: "ghost"; iconName: "leave"; text: I18n.s.signOut; onClicked: Account.signOut() }
                KButton { visible: !Account.signedIn; text: I18n.s.signIn; onClicked: page.navigate("signin", "") }
            }
        }

        Card {
            key: "updates"
            title: I18n.s.updatesTitle
            hint: I18n.format("updatesCurrent", "version", Updates.currentVersion)
            RowLayout {
                spacing: 10
                KButton {
                    visible: Updates.state === "available" || (Updates.state === "error" && Updates.version !== "")
                    kind: "primary"
                    iconName: "down"
                    text: I18n.format("updatesInstall", "version", Updates.version)
                    enabled: Updates.canInstall
                    onClicked: Updates.install()
                }
                KButton {
                    visible: Updates.state !== "downloading" && Updates.state !== "installing"
                    kind: "ghost"
                    small: true
                    text: Updates.state === "checking" ? I18n.s.loading : I18n.s.updatesCheck
                    enabled: Updates.state !== "checking"
                    onClicked: Updates.check()
                }
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                // What is true right now, in words.
                text: Updates.state === "current" ? I18n.s.updatesUpToDate
                      : Updates.state === "available" ? (Updates.canInstall ? I18n.format("updatesAvailable", "version", Updates.version)
                                                         : appChannel === "development" ? I18n.s.updatesDevBuild
                                                         // Linux packages that update elsewhere (software centre, a new download).
                                                         : Platform.packageFormat === "flatpak" ? I18n.s.linuxUpdateStore
                                                         : I18n.s.linuxUpdateManual)
                      : Updates.state === "downloading" ? I18n.format("updatesDownloading", "percent", Math.round(Updates.progress * 100))
                      : Updates.state === "installing" ? I18n.s.updatesInstalling
                      : Updates.state === "error" ? (I18n.s[Updates.errorKey] || I18n.s.errorServer)
                      : ""
                visible: text !== ""
                color: Updates.state === "error" ? Theme.c.danger : K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        // The website's legal pages (the same documents for the app).
        Card {
            key: "legal"
            title: I18n.s.legalTitle
            hint: I18n.s.legalHint
            Flow {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: [{ path: "terms", label: I18n.s.legalTerms }, { path: "privacy", label: I18n.s.legalPrivacy },
                            { path: "cookies", label: I18n.s.legalCookies }]
                    delegate: KButton {
                        required property var modelData
                        kind: "ghost"
                        small: true
                        iconName: "link"
                        text: modelData.label
                        onClicked: Links.openExternal("https://katsodi.watch/" + modelData.path)
                    }
                }
            }
        }

        // Open source: the code of the website and of every published app.
        Card {
            key: "opensource"
            title: I18n.s.openSourceTitle
            hint: I18n.s.openSourceHint
            Repeater {
                model: [{ label: I18n.s.openSourceWeb, url: "https://github.com/katsodi-app/katsodi-web" },
                        { label: I18n.s.openSourceDesktop, url: "https://github.com/katsodi-app/katsodi-desktop" },
                        { label: I18n.s.openSourceLinux, url: "https://github.com/katsodi-app/katsodi-linux" },
                        { label: I18n.s.openSourceAndroid, url: "https://github.com/katsodi-app/katsodi-mobile-android" }]
                delegate: AbstractButton {
                    id: repo
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: 56
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.name: modelData.label
                    onClicked: Links.openExternal(modelData.url)
                    background: Rectangle {
                        radius: K.rSmall
                        color: repo.hovered ? K.hover : K.panel
                        border.width: repo.visualFocus ? 2 : 1
                        border.color: repo.visualFocus ? Theme.c.focusRing : K.hairline
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        BrandMark { Layout.leftMargin: 14; name: "github"; size: 22 }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text { textFormat: Text.PlainText; text: repo.modelData.label; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.Bold }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: repo.modelData.url.replace("https://", "")
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                        Icon { Layout.rightMargin: 14; name: "arrow"; size: 16; color: K.muted }
                    }
                }
            }
        }

        Text {
            textFormat: Text.PlainText
            visible: !page.embedded || page.section === "updates"
            Layout.leftMargin: page.side
            Layout.bottomMargin: page.embedded ? 0 : 32
            text: I18n.format("aboutApp", "version", appVersion) + (appChannel === "development" ? " · dev" : "")
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 11
        }
        // Linux: the session and package (for bug reports), and the
        // applications-menu entry for an AppImage or a build.
        RowLayout {
            visible: Platform.sessionType !== "windows" && (!page.embedded || page.section === "updates")
            Layout.leftMargin: page.side
            Layout.bottomMargin: page.embedded ? 0 : 32
            spacing: 10
            Text {
                textFormat: Text.PlainText
                text: I18n.s.linuxAboutSession.replace("{session}", Platform.sessionType === "wayland" ? "Wayland" : "X11")
                                               .replace("{package}", Platform.packageFormat)
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
            KButton {
                kind: "ghost"
                small: true
                text: I18n.s.linuxCopyDetails
                onClicked: Platform.copyDetails(appVersion)
            }
            KButton {
                visible: Platform.canRegisterLinks
                kind: "ghost"
                small: true
                text: Platform.linksRegistered ? I18n.s.linuxUnregister : I18n.s.linuxRegister
                onClicked: Platform.linksRegistered ? Platform.unregisterLinks() : Platform.registerLinks()
            }
        }
    }

    component Card: Glass {
        id: card
        property string key
        property string title
        property string hint
        default property alias body: inner.data
        visible: !page.embedded || page.section === key
        Layout.fillWidth: true
        Layout.leftMargin: page.side
        Layout.rightMargin: page.side
        implicitHeight: cardColumn.implicitHeight + 40
        radius: K.rCard
        color: K.raised
        ColumnLayout {
            id: cardColumn
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12
            // In the settings window the section title is its heading.
            Text {
                textFormat: Text.PlainText
                visible: !page.embedded
                text: card.title
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 18
                font.weight: Font.Bold
                Accessible.role: Accessible.Heading
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: card.hint
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            ColumnLayout {
                id: inner
                Layout.fillWidth: true
                spacing: 10
            }
        }
    }
}
