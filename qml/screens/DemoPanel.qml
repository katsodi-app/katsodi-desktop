import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Shapes
import QtQuick.Layouts
import QtMultimedia
import Katsodi.App
import Katsodi.Ui

// The room's demo stage, shown by two tabs: "demo" (screen sharing, by the
// website's rules: ask to show a link; hosts accept, pause or end; the
// presenter picks a window or a screen and sees their own picture) and
// "browser" (the shared browser a host runs on their computer; the people
// they give access click and type in it). A room has one demo at a time,
// so each tab shows the running one only when it is its kind.
ColumnLayout {
    id: panel
    spacing: 12
    /** "demo" or "browser": which tab this panel is. */
    property string mode: "demo"
    /** What starts sharing once this person's demo runs: "foreground" (the
        browser a link just opened), "picker", or nothing. */
    property string autoShare: ""
    function showLink(text) {
        const url = text.trim()
        if (!url || !Demo.request(url))
            return
        Links.openExternal(url)
        demoField.clear()
        panel.autoShare = "foreground"
    }
    function showWindow() {
        if (Demo.requestWindow())
            panel.autoShare = "picker"
    }
    // A link the room's player could not show, handed over from the queue.
    function prefillLink(url) { demoField.text = url; demoField.forceActiveFocus() }
    function prefillBrowser(url) { browserField.text = url; siteField.text = url; browserField.forceActiveFocus() }
    readonly property bool readyToShare: Demo.presenter && !Demo.sharing && Room.demoStatus === "live"
    onReadyToShareChanged: {
        if (!readyToShare || autoShare === "")
            return
        if (autoShare === "picker") {
            autoShare = ""
            picker.open()
        } else {
            autoShareDelay.restart()
        }
    }
    // The browser takes a moment to open and come to the front.
    Timer {
        id: autoShareDelay
        interval: 1500
        onTriggered: {
            panel.autoShare = ""
            if (panel.readyToShare && !Demo.shareForeground())
                picker.open()
        }
    }
    /** The stage fills the window. */
    property bool full: false
    // Full screen with the bars hidden: the picture, and one slim row with
    // the buttons that bring the bars back (the shared browser is a native
    // window: nothing can float over it).
    property bool bare: false
    onFullChanged: if (!full) bare = false
    readonly property bool bars: !(full && bare)
    /** Room kept free on the right of the header (the full-screen Chat button). */
    property real headerInset: 0
    signal switchTo(string mode)
    signal fullToggled()
    readonly property bool running: Room.demoStatus === "live" || Room.demoStatus === "paused"
    readonly property bool pending: Room.demoStatus === "pending"
    /** The running (or pending) demo belongs to this tab. */
    readonly property bool ours: (panel.mode === "browser") === (Demo.browserDemo || Demo.browserSession)
    readonly property bool shown: (panel.running || panel.pending) && panel.ours

    // Watching costs decoding: only while this pane is on screen.
    onVisibleChanged: Demo.setWanted(visible)
    Component.onCompleted: {
        Demo.setWanted(visible)
        Demo.setVideoSink(remoteVideo.videoSink)
        Demo.setPreviewSink(selfVideo.videoSink)
    }
    Component.onDestruction: {
        Demo.setWanted(false)
        Demo.setVideoSink(null)
        Demo.setPreviewSink(null)
    }

    // --- Nothing running: two ways to start, in one centred panel ----------
    // A link: it opens in the default browser and that window is shown at
    // once. A window: the picker of this computer's windows and screens.
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: Room.demoStatus === "" && panel.mode === "demo"
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width, 720)
            height: idleDemo.implicitHeight + 56
            radius: K.rPanel
            color: K.panel
            border.width: 1
            border.color: K.hairline
            ColumnLayout {
                id: idleDemo
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 28
                spacing: 16
                RowLayout {
                    spacing: 14
                    Rectangle {
                        implicitWidth: 48; implicitHeight: 48; radius: 14
                        color: K.selected
                        Icon { anchors.centerIn: parent; name: "monitor"; size: 24; color: Theme.c.accent }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { textFormat: Text.PlainText; text: I18n.s.stageScreen; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 20; font.weight: Font.Bold }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: I18n.s.demoIdle
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                        }
                    }
                }
                // A link, shown in the default browser.
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: linkColumn.implicitHeight + 32
                    radius: K.rCard
                    color: K.raised
                    ColumnLayout {
                        id: linkColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 16
                        spacing: 10
                        Text { textFormat: Text.PlainText; text: I18n.s.demoLinkTitle; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.Bold }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: I18n.s.demoLinkHint
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            KTextField {
                                id: demoField
                                Layout.fillWidth: true
                                iconName: "link"
                                placeholderText: I18n.s.demoPlaceholder
                                maximumLength: 2048
                                onAccepted: panel.showLink(text)
                            }
                            KButton {
                                kind: "accent"
                                iconName: "globe"
                                text: Demo.busy ? I18n.s.loading : I18n.s.demoLinkButton
                                enabled: !Demo.busy && demoField.text.trim().length > 0
                                onClicked: panel.showLink(demoField.text)
                            }
                        }
                    }
                }
                // A window or a screen, from the picker.
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: windowRow.implicitHeight + 32
                    radius: K.rCard
                    color: K.raised
                    RowLayout {
                        id: windowRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 16
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { textFormat: Text.PlainText; text: I18n.s.demoWindowTitle; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.Bold }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: I18n.s.demoWindowHint
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                            }
                        }
                        KButton {
                            kind: "primary"
                            iconName: "monitor"
                            text: I18n.s.demoWindowButton
                            enabled: !Demo.busy
                            onClicked: panel.showWindow()
                        }
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: I18n.s.demoViewOnlyNote
                    color: K.faint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Text {
                    textFormat: Text.PlainText
                    visible: Demo.errorKey !== ""
                    text: I18n.s[Demo.errorKey] || I18n.s.errorServer
                    color: Theme.c.danger
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
            }
        }
    }

    // --- Nothing running, browser tab: the shared browser -------------------
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: Room.demoStatus === "" && panel.mode === "browser"
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width, 720)
            height: idleBrowser.implicitHeight + 56
            radius: K.rPanel
            color: K.panel
            border.width: 1
            border.color: K.hairline
    ColumnLayout {
        id: idleBrowser
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 14
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 72; implicitHeight: 72; radius: 22
            color: Theme.c.selected
            Icon { anchors.centerIn: parent; name: "globe"; size: 32; color: Theme.c.accent }
        }
        Text {
            textFormat: Text.PlainText
            Layout.alignment: Qt.AlignHCenter
            text: I18n.s.browserStart
            color: K.text
            font.family: Theme.fontFamily
            font.pixelSize: 22
            font.weight: Font.Bold
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.maximumWidth: 560
            Layout.alignment: Qt.AlignHCenter
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: Room.canControl ? I18n.s.browserStartHint : I18n.s.browserHostOnly
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: 620
            Layout.alignment: Qt.AlignHCenter
            visible: Room.canControl && Browser.available
            spacing: 8
            KTextField {
                id: browserField
                Layout.fillWidth: true
                iconName: "globe"
                placeholderText: I18n.s.browserUrlPlaceholder
                maximumLength: 2048
                text: "https://www.google.com/"
                // An empty field opens Google; words search it.
                onAccepted: panel.openBrowser(text)
            }
            KButton {
                kind: "primary"
                iconName: "globe"
                text: I18n.s.browserOpenButton
                enabled: !Demo.busy
                onClicked: panel.openBrowser(browserField.text)
            }
        }
        // Picture of the shared browser: lower costs the host less.
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            visible: Room.canControl && Browser.available
            spacing: 10
            Text { textFormat: Text.PlainText; text: I18n.s.browserQualityLabel; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12 }
            Segmented {
                model: [{ value: "720", label: "720p" }, { value: "1080", label: "1080p" }]
                current: String(Prefs.browserQuality)
                onSelected: (value) => Prefs.browserQuality = Number(value)
                Accessible.name: I18n.s.browserQualityLabel
            }
            Item { implicitWidth: 6 }
            Text { textFormat: Text.PlainText; text: I18n.s.browserFpsLabel; color: K.muted; font.family: Theme.fontFamily; font.pixelSize: 12 }
            Segmented {
                model: [{ value: "15", label: "15" }, { value: "30", label: "30" }]
                current: String(Prefs.browserFramesPerSecond)
                onSelected: (value) => Prefs.browserFramesPerSecond = Number(value)
                Accessible.name: I18n.s.browserFpsLabel
            }
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.maximumWidth: 560
            Layout.alignment: Qt.AlignHCenter
            horizontalAlignment: Text.AlignHCenter
            visible: Room.canControl && Browser.available && Prefs.browserQuality === 1080
            wrapMode: Text.WordWrap
            text: I18n.s.browserQualityNote
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
        Text {
            textFormat: Text.PlainText
            Layout.alignment: Qt.AlignHCenter
            visible: Room.canControl && !Browser.available
            text: I18n.s.browserUnavailable
            color: Theme.c.warning
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
        Text {
            textFormat: Text.PlainText
            Layout.alignment: Qt.AlignHCenter
            visible: Demo.errorKey !== ""
            text: I18n.s[Demo.errorKey] || I18n.s.errorServer
            color: Theme.c.danger
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
        // "Open on each device": the page loads on every device by itself,
        // each person scrolls their own (no shared control, no sync).
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: 6
            visible: Room.siteAvailable
            implicitHeight: eachColumn.implicitHeight + 32
            radius: K.rCard
            color: K.raised
            ColumnLayout {
                id: eachColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 8
                RowLayout {
                    spacing: 8
                    Icon { name: "link"; size: 16; color: Theme.c.accent }
                    Text { textFormat: Text.PlainText; text: I18n.s.browserEachTitle; color: K.text; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.Bold }
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: I18n.s.browserEachHint
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                // Open now: every device has the link, each opens it itself.
                RowLayout {
                    Layout.fillWidth: true
                    visible: Room.siteUrl !== ""
                    spacing: 8
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: I18n.s.browserEachNow + " " + Room.siteUrl
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                    KButton {
                        small: true
                        kind: "accent"
                        iconName: "globe"
                        text: I18n.s.browserEachOpen
                        onClicked: Links.openExternal(Room.siteUrl)
                    }
                    KButton {
                        small: true
                        kind: "ghost"
                        visible: Room.canControl
                        text: I18n.s.browserEachClose
                        enabled: !Room.siteSaving
                        onClicked: Room.setSite("")
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: Room.canControl
                    spacing: 8
                    KTextField {
                        id: siteField
                        Layout.fillWidth: true
                        iconName: "link"
                        placeholderText: I18n.s.browserEachPlaceholder
                        maximumLength: 2048
                        onAccepted: if (Room.setSite(text)) clear()
                    }
                    KButton {
                        kind: "ghost"
                        text: Room.siteSaving ? I18n.s.loading : I18n.s.browserEachButton
                        enabled: !Room.siteSaving && siteField.text.trim().startsWith("https://")
                        onClicked: if (Room.setSite(siteField.text)) siteField.clear()
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    visible: !Room.canControl
                    text: I18n.s.browserEachHostOnly
                    color: K.faint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
        }
    }

    // --- The other tab's demo is running: say so, offer to go there ----------
    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: (panel.running || panel.pending) && !panel.ours
        spacing: 12
        Item { Layout.fillHeight: true }
        Icon {
            Layout.alignment: Qt.AlignHCenter
            name: panel.mode === "browser" ? "monitor" : "globe"
            size: 30
            color: K.muted
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.maximumWidth: 520
            Layout.alignment: Qt.AlignHCenter
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: panel.mode === "browser" ? I18n.s.stageOtherDemo : I18n.s.stageOtherBrowser
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
        KButton {
            Layout.alignment: Qt.AlignHCenter
            kind: "ghost"
            text: panel.mode === "browser" ? I18n.s.stageGoDemo : I18n.s.stageGoBrowser
            onClicked: panel.switchTo(panel.mode === "browser" ? "demo" : "browser")
        }
        Item { Layout.fillHeight: true }
    }

    // --- A request waiting for a host -------------------------------------
    Glass {
        Layout.fillWidth: true
        visible: panel.pending && panel.ours
        implicitHeight: pendingRow.implicitHeight + 28
        radius: 16
        RowLayout {
            id: pendingRow
            anchors.fill: parent
            anchors.margins: 14
            spacing: 12
            Icon { name: "clock"; size: 20; color: Theme.c.accent }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: Room.demoMine ? I18n.s.demoPendingMine : I18n.s.demoPendingHost.replace("{name}", Room.demoUserName)
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: Room.demoUrl
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    elide: Text.ElideMiddle
                }
            }
            KButton {
                visible: Room.canControl && !Room.demoMine
                small: true; kind: "primary"
                text: I18n.s.demoAccept
                enabled: !Demo.busy
                onClicked: Demo.decide(true)
            }
            KButton {
                visible: Room.canControl && !Room.demoMine
                small: true; kind: "ghost"
                text: I18n.s.demoDecline
                enabled: !Demo.busy
                onClicked: Demo.decide(false)
            }
            KButton {
                visible: Room.demoMine
                small: true; kind: "ghost"
                text: I18n.s.demoWithdraw
                enabled: !Demo.busy
                onClicked: Demo.stop()
            }
        }
    }
    Item { Layout.fillHeight: true; visible: panel.pending && panel.ours }

    // --- A running demo ---------------------------------------------------
    RowLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.rightMargin: panel.headerInset
        visible: panel.running && panel.ours
        spacing: 8
        Item { Layout.fillWidth: true; visible: !panel.bars }
        IconButton {
            visible: !panel.bars
            iconName: "sliders"
            diameter: 30
            flat: true
            tip: I18n.s.stageShowBars
            onClicked: panel.bare = false
        }
        Rectangle {
            visible: panel.bars
            width: 8; height: 8; radius: 4
            color: Room.demoStatus === "live" ? Theme.c.danger : K.muted
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            visible: panel.bars
            text: Demo.browserSession ? (Browser.title || I18n.s.browserStart)
                  : Demo.sharing ? I18n.s.demoYouShare
                  : Room.demoStatus === "paused" ? I18n.s.demoPausedBy
                  : I18n.s.demoLive.replace("{name}", Room.demoUserName)
            color: K.text
            font.family: Theme.fontFamily
            font.pixelSize: 14
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        IconButton {
            iconName: "link"
            diameter: 34
            tip: I18n.s.demoOpenLink
            visible: panel.bars && Room.demoUrl !== ""
            onClicked: Links.openExternal(Room.demoUrl)
        }
        KButton {
            visible: panel.bars && Room.canControl
            small: true; kind: "ghost"
            text: Room.demoStatus === "paused" ? I18n.s.demoResume : I18n.s.demoPause
            enabled: !Demo.busy
            onClicked: Demo.togglePause()
        }
        KButton {
            visible: panel.bars && Demo.browserSession
            small: true; kind: "ghost"
            iconName: "rooms"
            text: I18n.s.browserAccess + (Demo.controlAll ? " · ∞" : Demo.controllers.length ? " · " + Demo.controllers.length : "")
            onClicked: access.open()
        }
        KButton {
            visible: panel.bars && Demo.presenter && !Demo.sharing
            small: true; kind: "primary"
            iconName: "monitor"
            text: I18n.s.demoShare
            onClicked: picker.open()
        }
        KButton {
            visible: panel.bars && Demo.sharing
            small: true; kind: "primary"
            text: I18n.s.demoStopSharing
            onClicked: Demo.stopSharing()
        }
        KButton {
            visible: panel.bars && (Room.canControl || Room.demoMine) && !Demo.sharing
            small: true; kind: "ghost"
            text: I18n.s.demoEnd
            enabled: !Demo.busy
            onClicked: Demo.stop()
        }
        IconButton {
            visible: panel.full && panel.bars
            iconName: "minimize"
            diameter: 34
            tip: I18n.s.stageHideBars
            onClicked: panel.bare = true
        }
        IconButton {
            iconName: panel.full ? "collapse" : "expand"
            diameter: panel.bars ? 34 : 30
            flat: !panel.bars
            tip: panel.full ? I18n.s.stageExitFull : I18n.s.stageFull
            onClicked: panel.fullToggled()
        }
    }

    // Tabs of the shared browser (the host's): a page opened by a click lands
    // in a new tab, so the page being watched stays one click away.
    Flickable {
        Layout.fillWidth: true
        visible: panel.bars && panel.running && panel.ours && Demo.browserSession
        implicitHeight: 38
        contentWidth: tabRow.implicitWidth
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: tabRow
            spacing: 6
            Repeater {
                model: Browser.tabs
                delegate: Rectangle {
                    id: tabChip
                    required property var modelData
                    width: Math.min(220, tabLabel.implicitWidth + 64)
                    height: 36
                    radius: 10
                    color: modelData.active ? K.glassHover : tabHover.hovered ? K.glass : "transparent"
                    border.width: modelData.active ? 1 : 0
                    border.color: K.stroke
                    HoverHandler { id: tabHover }
                    TapHandler { onTapped: Browser.selectTab(tabChip.modelData.id) }
                    Text {
                        textFormat: Text.PlainText
                        id: tabLabel
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.right: closeTab.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: tabChip.modelData.title || tabChip.modelData.url || I18n.s.browserNewTab
                        color: tabChip.modelData.active ? K.text : K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.weight: tabChip.modelData.active ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }
                    IconButton {
                        id: closeTab
                        visible: Browser.tabs.length > 1
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        flat: true
                        diameter: 28
                        iconScale: 0.5
                        iconName: "close"
                        tip: I18n.s.browserCloseTab
                        onClicked: Browser.closeTab(tabChip.modelData.id)
                    }
                }
            }
            IconButton {
                flat: true
                diameter: 36
                iconName: "plus"
                tip: I18n.s.browserNewTab
                enabled: Browser.tabs.length < 8
                onClicked: Browser.newTab("https://www.google.com/")
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: panel.bars && panel.running && panel.ours && Demo.browserSession
        spacing: 6
        IconButton { iconName: "back"; diameter: 34; tip: I18n.s.browserBack; enabled: Browser.canBack; onClicked: Browser.back() }
        IconButton { iconName: "chevron"; diameter: 34; tip: I18n.s.browserForward; enabled: Browser.canForward; onClicked: Browser.forward() }
        IconButton { iconName: "clock"; diameter: 34; tip: I18n.s.browserReload; onClicked: Browser.reload() }
        IconButton { iconName: "home"; diameter: 34; tip: I18n.s.browserHome; onClicked: Browser.navigate("") }
        KTextField {
            id: address
            Layout.fillWidth: true
            iconName: "globe"
            placeholderText: I18n.s.browserUrlPlaceholder
            maximumLength: 2048
            text: Browser.url
            onAccepted: Browser.navigate(text)
        }
    }

    Rectangle {
        id: pictureArea
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 220
        visible: panel.running && panel.ours
        radius: panel.full ? 0 : 16
        // The shared browser renders in this area's shape (no side bars for
        // the host; everyone sees the same page, fitted to their screen).
        function fitBrowser() { if (Demo.browserSession && visible && width > 0 && height > 0) Browser.fitViewport(width, height) }
        onWidthChanged: fitBrowser()
        onHeightChanged: fitBrowser()
        onVisibleChanged: fitBrowser()
        Connections { target: Demo; function onChanged() { pictureArea.fitBrowser() } }
        // The stage, as on the website: dark, lit by the picture's own
        // colours; the picture sits in a thin device frame (a phone or a
        // monitor) at its own shape, black bars inside the frame cut off
        // (Demo.pictureCrop), so there is never a black box around it.
        readonly property bool framed: (Demo.sharing || Demo.remote) && !Demo.browserSession
        readonly property bool phone: Demo.pictureDevice === "phone"
        readonly property rect crop: Demo.pictureCrop
        readonly property real bezel: phone ? 7 : 8
        readonly property real stand: framed && !phone ? 18 : 0
        readonly property real pad: framed ? (panel.full ? 28 : 22) : 1
        // The drawing tools stand at the left edge; the device moves right of them.
        readonly property real toolSpace: framed && drawing.visible ? Math.max(0, drawing.toolsWidth - pad) : 0
        // No box of its own: only the device frame and its glow show on the
        // page, the glow fading out before the area's edges.
        color: "transparent"
        clip: true

        // Ambient light: three soft radial glows in the picture's colours
        // (left, middle, right), cheap enough for low resource mode too.
        Item {
            id: ambientLight
            anchors.fill: parent
            visible: pictureArea.framed
            readonly property var colors: Demo.ambient
            opacity: Prefs.resourceMode === "low" ? 0.45 : 0.8
            Repeater {
                model: 3
                Shape {
                    id: glow
                    required property int index
                    property color tint: ambientLight.colors.length === 3 ? ambientLight.colors[index] : "#4a4e68"
                    Behavior on tint { ColorAnimation { duration: 1400 } }
                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeWidth: -1
                        fillGradient: RadialGradient {
                            // Around the device (left, middle, right of it),
                            // reaching nothing past the nearest edge.
                            centerX: view.x + view.width * [0.18, 0.5, 0.82][glow.index]
                            centerY: view.y + view.height / 2
                            centerRadius: Math.max(1, Math.min(centerX, ambientLight.width - centerX, centerY, ambientLight.height - centerY))
                            focalX: centerX
                            focalY: centerY
                            GradientStop { position: 0; color: Qt.alpha(glow.tint, glow.index === 1 ? 0.45 : 0.7) }
                            GradientStop { position: 1; color: Qt.alpha(glow.tint, 0) }
                        }
                        PathRectangle { width: ambientLight.width; height: ambientLight.height }
                    }
                }
            }
        }

        // The device's edge, drawn outside the picture so it covers nothing.
        Rectangle {
            id: monitorStand
            visible: pictureArea.framed && !pictureArea.phone
            width: Math.max(48, Math.min(140, view.width * 0.14))
            height: 26
            x: view.x + (view.width - width) / 2
            y: view.y + view.height + pictureArea.bezel - 10
            radius: 10
            gradient: Gradient { GradientStop { position: 0; color: "#1a1b20" } GradientStop { position: 1; color: "#0e0f12" } }
        }
        Rectangle {
            visible: pictureArea.framed
            x: view.x - pictureArea.bezel
            y: view.y - pictureArea.bezel
            width: view.width + 2 * pictureArea.bezel
            height: view.height + 2 * pictureArea.bezel
            radius: view.radius + pictureArea.bezel
            color: "#0b0c0f"
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.13)
        }

        // The part of the picture shown, at its own shape; the whole frame
        // (both VideoOutputs) moved inside it so only the picture shows.
        Item {
            id: view
            readonly property real aspect: Math.max(0.1, Demo.pictureAspect)
            readonly property real roomWidth: Math.max(1, pictureArea.width - 2 * pictureArea.pad - pictureArea.toolSpace - (pictureArea.framed ? 2 * pictureArea.bezel : 0))
            readonly property real roomHeight: Math.max(1, pictureArea.height - 2 * pictureArea.pad - pictureArea.stand
                                                        - (pictureArea.framed ? 2 * pictureArea.bezel : 0))
            readonly property real radius: !pictureArea.framed ? 0 : pictureArea.phone ? Math.min(width, height) * 0.09 : 6
            // The whole frame in this item's coordinates.
            readonly property real frameWidth: width / Math.max(0.05, pictureArea.crop.width)
            readonly property real frameHeight: height / Math.max(0.05, pictureArea.crop.height)
            readonly property real frameX: -pictureArea.crop.x * frameWidth
            readonly property real frameY: -pictureArea.crop.y * frameHeight
            width: Demo.browserSession ? pictureArea.width - 2 : Math.min(roomWidth, roomHeight * aspect)
            height: Demo.browserSession ? pictureArea.height - 2 : width / aspect
            x: pictureArea.toolSpace + (pictureArea.width - pictureArea.toolSpace - width) / 2
            y: (pictureArea.height - pictureArea.stand - height) / 2
            clip: true
            layer.enabled: radius > 0 && (remoteVideo.visible || selfVideo.visible)
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: viewMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
            // What everyone else receives.
            VideoOutput {
                id: remoteVideo
                x: view.frameX
                y: view.frameY
                width: view.frameWidth
                height: view.frameHeight
                fillMode: VideoOutput.Stretch
                visible: Demo.remote && !Demo.sharing
            }
            // The presenter's own picture, straight from the capture; for a
            // shared browser, the same frames everyone else receives.
            VideoOutput {
                id: selfVideo
                x: view.frameX
                y: view.frameY
                width: view.frameWidth
                height: view.frameHeight
                fillMode: VideoOutput.Stretch
                visible: Demo.sharing
            }
        }
        Item {
            id: viewMask
            width: view.width
            height: view.height
            visible: false
            layer.enabled: true
            Rectangle { anchors.fill: parent; radius: view.radius; color: "black" }
        }

        // The presenter's shared browser is drawn here by the helper process.
        Item {
            id: browserSurface
            anchors.fill: parent
            anchors.margins: 1
            visible: Demo.browserSession
            function report() {
                const window = browserSurface.Window.window
                if (!window)
                    return
                const p = browserSurface.mapToItem(null, 0, 0)
                const x = Math.max(0, p.x), y = Math.max(0, p.y)
                const w = Math.min(p.x + width, window.width) - x
                const h = Math.min(p.y + height, window.height) - y
                Browser.setSurface(window, x, y, Math.max(0, w), Math.max(0, h),
                                   browserSurface.visible && panel.visible && panel.ours && w > 40 && h > 40)
            }
            Connections {
                target: browserSurface.Window.window
                function onAfterAnimating() { if (Demo.browserSession) browserSurface.report() }
            }
            onVisibleChanged: report()
            Connections {
                target: panel
                function onVisibleChanged() { browserSurface.report() }
                function onOursChanged() { browserSurface.report() }
            }
            onWidthChanged: report()
            onHeightChanged: report()
            Component.onDestruction: {
                const window = browserSurface.Window.window
                if (window)
                    Browser.setSurface(window, 0, 0, 0, 0, false)
            }
        }

        // A viewer with control: clicks, wheel and keys go to the presenter's browser.
        MouseArea {
            id: remoteInput
            // The picture being driven: the host's own browser, or the presenter's.
            anchors.fill: view
            visible: Demo.browserSession || (Demo.canControl && Demo.remote && !Demo.sharing)
            enabled: visible
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
            cursorShape: Qt.PointingHandCursor
            property real lastMove: 0
            // A point of the whole frame (the view shows its cropped part).
            function point(mouse) {
                return { x: Math.max(0, Math.min(1, (mouse.x - view.frameX) / Math.max(1, view.frameWidth))),
                         y: Math.max(0, Math.min(1, (mouse.y - view.frameY) / Math.max(1, view.frameHeight))) }
            }
            function button(b) { return b === Qt.RightButton ? "right" : b === Qt.MiddleButton ? "middle" : "left" }
            onPositionChanged: (mouse) => {
                const now = Date.now()
                if (now - lastMove < 33)
                    return
                lastMove = now
                const p = point(mouse)
                Demo.sendInput({ type: "mouse", action: "move", x: p.x, y: p.y, button: "none" })
            }
            onPressed: (mouse) => {
                keys.forceActiveFocus()
                const p = point(mouse)
                Demo.sendInput({ type: "mouse", action: "down", x: p.x, y: p.y, button: button(mouse.button), clicks: 1 })
            }
            onReleased: (mouse) => {
                const p = point(mouse)
                Demo.sendInput({ type: "mouse", action: "up", x: p.x, y: p.y, button: button(mouse.button), clicks: 1 })
            }
            onWheel: (wheel) => {
                const p = point(wheel)
                Demo.sendInput({ type: "mouse", action: "wheel", x: p.x, y: p.y, dx: -wheel.angleDelta.x, dy: -wheel.angleDelta.y })
            }
        }
        // Drawing over the share: everyone sees it; tools for those allowed.
        DrawOverlay {
            id: drawing
            anchors.fill: parent
            // Marks lie on the whole frame, wherever it is (part of it may be cut off).
            frame: Qt.rect(view.x + view.frameX, view.y + view.frameY, view.frameWidth, view.frameHeight)
            visible: panel.running && (Demo.sharing || Demo.remote)
        }
        Item {
            id: keys
            anchors.fill: remoteInput
            visible: remoteInput.visible
            focus: false
            // Text goes as text (any language); special keys as key events.
            readonly property var special: ({
                [Qt.Key_Return]: ["Enter", "Enter", 13], [Qt.Key_Enter]: ["Enter", "NumpadEnter", 13],
                [Qt.Key_Backspace]: ["Backspace", "Backspace", 8], [Qt.Key_Tab]: ["Tab", "Tab", 9],
                [Qt.Key_Escape]: ["Escape", "Escape", 27], [Qt.Key_Delete]: ["Delete", "Delete", 46],
                [Qt.Key_Left]: ["ArrowLeft", "ArrowLeft", 37], [Qt.Key_Up]: ["ArrowUp", "ArrowUp", 38],
                [Qt.Key_Right]: ["ArrowRight", "ArrowRight", 39], [Qt.Key_Down]: ["ArrowDown", "ArrowDown", 40],
                [Qt.Key_Home]: ["Home", "Home", 36], [Qt.Key_End]: ["End", "End", 35],
                [Qt.Key_PageUp]: ["PageUp", "PageUp", 33], [Qt.Key_PageDown]: ["PageDown", "PageDown", 34]
            })
            function modifiers(event) {
                return (event.modifiers & Qt.ControlModifier ? 2 : 0) | (event.modifiers & Qt.ShiftModifier ? 8 : 0)
            }
            function send(event, action) {
                const known = special[event.key]
                if (known) {
                    Demo.sendInput({ type: "key", action: action, key: known[0], code: known[1], vk: known[2],
                                     modifiers: modifiers(event), text: known[0] === "Enter" && action === "down" ? "\r" : "" })
                    return true
                }
                // Ctrl + letter (select all, undo, redo); the presenter filters the rest.
                if (event.modifiers & Qt.ControlModifier && event.key >= Qt.Key_A && event.key <= Qt.Key_Z) {
                    const letter = String.fromCharCode(event.key + 32)
                    Demo.sendInput({ type: "key", action: action, key: letter, code: "Key" + letter.toUpperCase(),
                                     vk: event.key, modifiers: modifiers(event) })
                    return true
                }
                if (action === "down" && event.text.length > 0 && event.text.charCodeAt(0) >= 32) {
                    Demo.sendInput({ type: "text", text: event.text })
                    return true
                }
                return false
            }
            Keys.onPressed: (event) => { event.accepted = send(event, "down") }
            Keys.onReleased: (event) => { event.accepted = send(event, "up") }
        }
        Rectangle {
            visible: Demo.browserSession === false && !Demo.sharing && Demo.remote && Room.demoStatus === "live"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12
            radius: 12
            height: 26
            width: controlLabel.implicitWidth + 22
            color: Qt.alpha("#000000", 0.6)
            Text {
                textFormat: Text.PlainText
                id: controlLabel
                anchors.centerIn: parent
                text: Demo.canControl ? I18n.s.browserYouControl : ""
                color: "#ffffff"
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }
        Rectangle {
            visible: Demo.sharing && !Demo.browserSession
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 12
            radius: 12
            height: 26
            width: selfLabel.implicitWidth + 22
            color: Qt.alpha("#000000", 0.6)
            Text {
                textFormat: Text.PlainText
                id: selfLabel
                anchors.centerIn: parent
                text: I18n.s.demoSelfPreview
                color: "#ffffff"
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }
        // The presenter's sound, for viewers: on or off.
        IconButton {
            visible: Demo.remoteAudio && !Demo.sharing
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 12
            z: 2
            diameter: 36
            iconName: Demo.remoteAudioMuted ? "headphonesOff" : "headphones"
            tip: Demo.remoteAudioMuted ? I18n.s.demoSoundOn : I18n.s.demoSoundOff
            onClicked: Demo.remoteAudioMuted = !Demo.remoteAudioMuted
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            width: parent.width - 40
            visible: !Demo.sharing && !Demo.remote
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: Demo.state === "error" ? (I18n.s[Demo.errorKey] || I18n.s.screenUnavailable)
                  : Demo.presenter ? I18n.s.demoChoose
                  : I18n.s.demoWaiting.replace("{name}", Room.demoUserName)
            color: Demo.state === "error" ? Theme.c.danger : Theme.c.mutedForeground
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        visible: panel.bars && panel.running && panel.ours && (Demo.sharing || (Demo.errorKey !== "" && Demo.state !== "error"))
        text: Demo.errorKey !== "" ? (I18n.s[Demo.errorKey] || I18n.s.errorServer)
              : (({ window: I18n.s.demoAudioWindow, system: I18n.s.demoAudioSystem, unavailable: I18n.s.demoAudioUnavailable })[Demo.audioState]
                    || I18n.s.demoAudioOff)
                + "  ·  " + I18n.s.demoQualityNote.replace("{size}", Demo.quality + "p").replace("{fps}", Demo.liveFramesPerSecond)
        color: Demo.errorKey !== "" ? Theme.c.danger : K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        visible: panel.bars && panel.running && panel.ours && !Demo.sharing && Demo.remote
        text: Demo.browserDemo ? (Demo.canControl ? I18n.s.browserYouControl : I18n.s.browserViewOnly)
              : I18n.s.demoViewOnlyNote
        color: Demo.canControl ? Theme.c.success : K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 12
        font.weight: Font.DemiBold
    }

    // The player and the shared browser are native windows: they step aside
    // under these popups, since nothing can be drawn over them.
    Binding { target: Player; property: "obscured"; value: true; when: picker.visible || disclaimer.visible || access.visible }
    Binding { target: Browser; property: "obscured"; value: true; when: picker.visible || disclaimer.visible || access.visible }

    // Development capture mode only (RoomScreen.captureDemo).
    function captureDialog(name) {
        picker.close(); disclaimer.close(); access.close()
        if (name === "disclaimer") { disclaimer.url = "https://example.com/"; disclaimer.open() }
        else if (name === "access") access.open()
        else if (name === "picker") picker.open()
    }

    // The warning first, unless the host turned it off.
    function openBrowser(text) {
        const url = text.trim() || "https://www.google.com/"
        if (Prefs.skipBrowserNotice) {
            if (Demo.startBrowser(url)) demoField.clear()
        } else {
            disclaimer.url = url
            disclaimer.open()
        }
    }

    SharePicker { id: picker }
    BrowserDisclaimer {
        id: disclaimer
        onConfirmed: (url) => { if (Demo.startBrowser(url)) demoField.clear() }
    }
    BrowserAccess { id: access }
}
