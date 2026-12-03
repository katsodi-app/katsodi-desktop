import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// A profile as the website shows it to you: name, @username, about, level
// and achievements, fandoms; befriend or block. Visible to yourself and to
// people you share an active room with.
Item {
    id: page
    property string username
    signal back()
    signal navigate(string name, string id)
    readonly property var p: People.profile
    readonly property int side: width < 760 ? 20 : 40

    Component.onCompleted: { People.openProfile(username); if (Account.signedIn) People.reload() }
    onUsernameChanged: People.openProfile(username)

    Scroller {
        id: scroller
        anchors.fill: parent
        contentHeight: column.implicitHeight + 80

        ColumnLayout {
            id: column
            x: page.side
            y: 24
            width: scroller.width - page.side * 2
            spacing: 26

            IconButton { iconName: "back"; tip: I18n.s.back; onClicked: page.back() }

            Text {
                textFormat: Text.PlainText
                visible: !People.profileLoading && People.profileErrorKey !== ""
                Layout.fillWidth: true
                text: I18n.s.profileHidden
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 15
                wrapMode: Text.WordWrap
            }
            BusyIndicator { visible: People.profileLoading; running: visible && !K.still }

            // Banner, as on the website (3:1); without one, a calm field in the
            // theme's colours. The avatar overlaps its lower edge.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(width / 3, page.p.hasBanner ? 260 : 180)
                visible: page.p.id !== undefined
                radius: K.rPanel
                clip: true
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Qt.alpha(Theme.c.accent, Theme.dark ? 0.22 : 0.3) }
                    GradientStop { position: 1; color: K.raised }
                }
                Image {
                    anchors.fill: parent
                    asynchronous: true
                    cache: false
                    fillMode: Image.PreserveAspectCrop
                    source: page.p.hasBanner ? "image://profile/" + page.p.id + "/banner?v=" + (page.p.mediaVersion || "") : ""
                    sourceSize: Qt.size(Math.ceil(parent.width * Screen.devicePixelRatio), 0)
                }
            }

            // Header.
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.topMargin: -74
                visible: page.p.id !== undefined
                spacing: 20
                Avatar {
                    Layout.alignment: Qt.AlignTop
                    size: 96
                    ringed: true
                    userId: page.p.id || ""
                    hasAvatar: !!page.p.hasAvatar
                    version: page.p.mediaVersion || ""
                    initials: page.p.initials || "K"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    // Below the banner, beside the avatar.
                    Layout.topMargin: 56
                    spacing: 6
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: page.p.displayName || ""
                        color: K.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 28
                        font.weight: Font.ExtraBold
                        elide: Text.ElideRight
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: "@" + (page.p.username || "")
                              + (page.p.createdAt ? "  ·  " + I18n.s.profileSince.replace("{date}", page.p.createdAt) : "")
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                    RowLayout {
                        spacing: 10
                        // What you can do depends on how you two are connected.
                        KButton {
                            visible: page.p.relation === "none"
                            kind: "primary"; iconName: "plus"
                            text: I18n.s.profileAddFriend
                            enabled: !People.busy
                            onClicked: People.ask(page.p.username)
                        }
                        KButton {
                            visible: page.p.relation === "incoming"
                            kind: "primary"; iconName: "plus"
                            text: I18n.s.friendsAccept
                            enabled: !People.busy
                            onClicked: {
                                for (const r of People.incoming)
                                    if (r.userId === page.p.id) People.answer(r.requestId, true)
                            }
                        }
                        Rectangle {
                            visible: ["friend", "outgoing", "self"].indexOf(page.p.relation) >= 0
                            implicitHeight: 34
                            implicitWidth: state.implicitWidth + 28
                            radius: 17
                            color: K.glass
                            border.width: 1
                            border.color: K.stroke
                            Text {
                                textFormat: Text.PlainText
                                id: state
                                anchors.centerIn: parent
                                text: page.p.relation === "friend" ? I18n.s.profileFriend
                                      : page.p.relation === "outgoing" ? I18n.s.profileRequested : I18n.s.profileYou
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }
                        KButton {
                            visible: !!page.p.self
                            kind: "primary"; small: true; iconName: "sliders"
                            text: I18n.s.profileEdit
                            onClicked: editor.openFor(page.p)
                        }
                        KButton {
                            visible: page.p.relation !== "self" && page.p.relation !== undefined
                            kind: "quiet"; small: true
                            text: page.p.relation === "blocked" ? I18n.s.friendsUnblock : I18n.s.friendsBlock
                            enabled: !People.busy
                            onClicked: People.change(page.p.id, page.p.relation === "blocked" ? "unblock" : "block")
                        }
                    }
                }
            }

            // Level.
            Glass {
                Layout.fillWidth: true
                visible: page.p.level !== undefined
                implicitHeight: level.implicitHeight + 40
                radius: K.rPanel
                ColumnLayout {
                    id: level
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 20
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            textFormat: Text.PlainText
                            text: I18n.s.profileLevel.replace("{n}", page.p.level || 1)
                            color: K.text
                            font.family: Theme.displayFamily
                            font.pixelSize: 28
                            font.weight: Font.Bold
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            textFormat: Text.PlainText
                            text: I18n.s.profileAchievements.replace("{u}", page.p.unlocked || 0).replace("{n}", page.p.achievements || 0)
                            color: K.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 8
                        radius: 4
                        color: K.stroke
                        Rectangle {
                            width: parent.width * Math.min(1, (page.p.intoLevel || 0) / Math.max(1, page.p.nextLevel || 1))
                            height: parent.height
                            radius: 4
                            color: Theme.c.primary
                            Behavior on width { NumberAnimation { duration: K.slow; easing.type: K.easing } }
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: I18n.s.profileXp.replace("{into}", page.p.intoLevel || 0).replace("{next}", page.p.nextLevel || 1)
                        color: K.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                }
            }

            // Time in rooms: hours, watched together, with you, favourite sites.
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.p.minutes !== undefined
                spacing: 12
                SectionTitle { Layout.fillWidth: true; iconName: "rooms"; title: I18n.s.profileTimeTitle }
                Text {
                    visible: !page.p.minutes
                    textFormat: Text.PlainText
                    text: I18n.s.profileNoTime
                    color: K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                }
                Flow {
                    visible: !!page.p.minutes
                    Layout.fillWidth: true
                    spacing: 36
                    Repeater {
                        model: [
                            { value: page.p.minutes || 0, label: I18n.s.profileInRooms },
                            { value: page.p.watchMinutes || 0, label: I18n.s.profileWatchedTogether }
                        ].concat(page.p.together >= 60 ? [{ value: page.p.together / 60, label: I18n.s.profileWithYou }] : [])
                        delegate: Column {
                            required property var modelData
                            Text {
                                textFormat: Text.PlainText
                                text: K.duration(modelData.value)
                                color: K.text
                                font.family: Theme.displayFamily
                                font.pixelSize: 30
                                font.weight: Font.Bold
                            }
                            Text {
                                textFormat: Text.PlainText
                                text: modelData.label
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                        }
                    }
                }
                Text {
                    visible: (page.p.sites || []).length > 0
                    textFormat: Text.PlainText
                    text: I18n.s.profileTopSites
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: page.p.sites || []
                        delegate: Rectangle {
                            required property var modelData
                            radius: 10
                            color: K.glass
                            implicitWidth: site.implicitWidth + 28
                            implicitHeight: site.implicitHeight + 16
                            Text {
                                id: site
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: modelData.id + "   " + K.duration(modelData.minutes)
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }

            // Your friends with the time spent together (your own profile).
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.p.self === true && People.friends.length > 0
                spacing: 8
                SectionTitle { Layout.fillWidth: true; iconName: "friends"; title: I18n.s.profileFriendsTitle }
                Repeater {
                    model: People.friends.slice().sort((a, b) => (b.seconds || 0) - (a.seconds || 0)).slice(0, 8)
                    delegate: AbstractButton {
                        id: friend
                        required property var modelData
                        Layout.fillWidth: true
                        hoverEnabled: true
                        onClicked: People.openProfile(modelData.username)
                        background: Rectangle { radius: 10; color: friend.hovered ? K.glassHover : "transparent" }
                        contentItem: Column {
                            leftPadding: 10; topPadding: 6; bottomPadding: 6
                            Text {
                                textFormat: Text.PlainText
                                text: friend.modelData.name
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Text {
                                textFormat: Text.PlainText
                                text: friend.modelData.seconds >= 60
                                      ? I18n.s.profileTogether.replace("{time}", K.duration(friend.modelData.seconds / 60))
                                      : I18n.s.profileNotTogether
                                color: K.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }

            // About.
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.p.id !== undefined
                spacing: 8
                SectionTitle { Layout.fillWidth: true; iconName: "library"; title: I18n.s.profileAbout }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: page.p.bio || I18n.s.profileNoBio
                    color: page.p.bio ? K.text : K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    wrapMode: Text.WordWrap
                }
            }

            // Fandoms.
            ColumnLayout {
                Layout.fillWidth: true
                // Followed fandoms, else the ones watched most.
                readonly property bool followed: (page.p.fandoms || []).length > 0
                readonly property var shown: followed ? page.p.fandoms : (page.p.statFandoms || []).map(f => f.id)
                visible: shown.length > 0
                spacing: 12
                SectionTitle { Layout.fillWidth: true; iconName: "fandoms"; title: parent.followed ? I18n.s.profileFandoms : I18n.s.profileMostWatched }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: parent.parent.shown
                        delegate: AbstractButton {
                            id: chip
                            required property string modelData
                            readonly property string label: {
                                const known = Fandoms.nameOf(modelData)
                                if (known)
                                    return known
                                for (const c of (page.p.communityFandoms || []))
                                    if (c.id === modelData) return c.name
                                return ""
                            }
                            visible: label !== ""
                            hoverEnabled: true
                            onClicked: if (Fandoms.nameOf(modelData)) page.navigate("fandom", modelData)
                            background: Rectangle {
                                radius: 16
                                color: chip.hovered ? K.glassHover : K.glass
                                border.width: 1
                                border.color: K.stroke
                            }
                            contentItem: Text {
                                textFormat: Text.PlainText
                                leftPadding: 14; rightPadding: 14; topPadding: 7; bottomPadding: 7
                                text: chip.label
                                color: K.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }
        }
    }
    EditProfileDialog { id: editor }
    // Development capture mode (Main.captureStep "dialog:edit").
    function captureDemo(name, id) { if (id === "edit") editor.openFor(page.p) }
}
