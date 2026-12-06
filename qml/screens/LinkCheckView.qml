import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// What the server found out about a link (Room.linkCheck, Room.queueInfo):
// loading, the title, the player's support on each app, the page or stream
// facts and the limits; for a link the room's player cannot show, the two
// other ways to show it (screen sharing, the shared browser) with the link
// already filled in. Nothing here works around a block.
ColumnLayout {
    id: view
    property var check: ({})
    /** The screen-sharing and shared-browser buttons (when they can run here). */
    property bool offerElsewhere: false
    readonly property string phase: check.state || ""
    readonly property string elsewhere: phase === "done" && check.canAdd !== true && check.status !== "invalid"
                                        ? (check.url || "") : ""
    signal retry()
    signal useScreen(string url)
    signal useBrowser(string url)
    spacing: 6

    Text {
        Layout.fillWidth: true
        visible: view.phase === "checking"
        textFormat: Text.PlainText
        text: I18n.s.mediaChecking
        color: K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 13
        Accessible.role: Accessible.StaticText
    }
    RowLayout {
        Layout.fillWidth: true
        visible: view.phase === "done" && (view.check.title || "") !== ""
        spacing: 10
        Image {
            visible: (view.check.cover || "") !== ""
            source: visible ? view.check.cover : ""
            Layout.preferredWidth: 64
            Layout.preferredHeight: 36
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: view.check.title || ""
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                textFormat: Text.PlainText
                text: view.check.author || ""
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }
    }
    Text {
        Layout.fillWidth: true
        visible: view.phase === "done" || view.phase === "network"
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        text: view.phase === "network" ? I18n.s.mediaNetworkError
            : ((view.check.typeKey ? I18n.s[view.check.typeKey] + " · " : "")
               + (I18n.s[view.check.statusKey] || "").replace("{provider}", view.check.providerName || ""))
        color: view.check.status === "ready" || view.check.status === "lookup" ? K.text : K.muted
        font.family: Theme.fontFamily
        font.pixelSize: 13
    }
    Flow {
        Layout.fillWidth: true
        visible: view.phase === "done"
        spacing: 6
        Repeater {
            model: view.phase === "done" ? (view.check.clients || []) : []
            delegate: Rectangle {
                required property var modelData
                radius: height / 2
                color: K.glass
                border.width: modelData.here ? 1 : 0
                border.color: K.muted
                implicitWidth: chip.implicitWidth + 16
                implicitHeight: chip.implicitHeight + 6
                Text {
                    id: chip
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: (I18n.s[modelData.labelKey] || "") + " · " + (I18n.s[modelData.supportKey] || "")
                    color: modelData.here ? K.text : K.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
            }
        }
    }
    // What the server read from an unreviewed page or a stream.
    Flow {
        Layout.fillWidth: true
        visible: view.phase === "done" && (view.check.facts || []).length > 0
        spacing: 4
        Text {
            textFormat: Text.PlainText
            text: (I18n.s[view.check.factsKey] || "") + ":"
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
        Repeater {
            model: view.phase === "done" ? (view.check.facts || []) : []
            delegate: Rectangle {
                required property var modelData
                radius: height / 2
                color: "transparent"
                border.width: 1
                border.color: K.glass
                implicitWidth: fact.implicitWidth + 12
                implicitHeight: fact.implicitHeight + 4
                Text {
                    id: fact
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: modelData.key ? (I18n.s[modelData.key] || "").replace("{n}", modelData.value || "").replace("{list}", modelData.value || "")
                                        : (modelData.text || "")
                    color: K.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
            }
        }
    }
    Repeater {
        model: view.phase === "done" ? (view.check.limits || []) : []
        delegate: Text {
            required property string modelData
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            text: I18n.s[modelData] || ""
            color: K.muted
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
    }
    // The room's player cannot show it: the other two ways, link filled in.
    Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 2
        visible: view.offerElsewhere && view.elsewhere !== ""
        implicitHeight: elsewhereColumn.implicitHeight + 24
        radius: 12
        color: Qt.alpha(Theme.c.accent, 0.08)
        border.width: 1
        border.color: Qt.alpha(Theme.c.accent, 0.28)
        ColumnLayout {
            id: elsewhereColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 12
            spacing: 6
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: I18n.s.roomUnsupportedTitle
                color: K.text
                font.family: Theme.fontFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: I18n.s.roomUnsupportedHint
                color: K.muted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            Flow {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 8
                KButton {
                    small: true
                    kind: "ghost"
                    iconName: "monitor"
                    text: I18n.s.roomUseScreen
                    onClicked: view.useScreen(view.elsewhere)
                }
                KButton {
                    small: true
                    kind: "ghost"
                    iconName: "globe"
                    text: I18n.s.roomUseBrowser
                    onClicked: view.useBrowser(view.elsewhere)
                }
            }
        }
    }
    RowLayout {
        spacing: 8
        visible: retryButton.visible || openButton.visible
        KButton {
            id: retryButton
            visible: view.phase === "network"
            kind: "ghost"
            small: true
            text: I18n.s.mediaRetry
            onClicked: view.retry()
        }
        KButton {
            id: openButton
            visible: view.phase === "done" && view.check.openSite === true
            kind: "ghost"
            small: true
            iconName: "link"
            text: I18n.s.mediaOpenSite
            onClicked: Qt.openUrlExternally(view.check.url)
        }
    }
}
