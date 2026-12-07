// Linux only (LINUX_APP_SPEC 9.7): the provider page of one player, drawn in
// the scene. Created and placed by WebPlayerChannel (C++), which holds every
// rule; this file only wires Qt WebEngine's signals to it. Never loaded on
// Windows, where the WebView2 helper draws its own window.
import QtQuick
import QtQuick.Effects
import QtWebEngine

Item {
    id: root

    /** The C++ channel (WebPlayerChannel). */
    property QtObject host
    property WebEngineProfile profile
    /** Scripts that run when a document is created: [{name, source, subFrames}]. */
    property var scripts: []
    /** Corner radius of the stage frame (rounded like the frame around it). */
    property int radius: 0
    property url startUrl
    readonly property alias view: loader.item

    clip: false

    // Plays without a click (the room starts it), as the helper's
    // --autoplay-policy flag does; sound continues while hidden.
    Component {
        id: viewComponent

        WebEngineView {
            id: view
            anchors.fill: parent
            // Bound at creation, before the page exists (a later change is refused).
            profile: root.profile
            backgroundColor: "black"
            settings.javascriptCanOpenWindows: true // turned into "external" below, never a window
            settings.javascriptCanAccessClipboard: false
            settings.javascriptCanPaste: false
            settings.localContentCanAccessFileUrls: false
            settings.localContentCanAccessRemoteUrls: false
            settings.localStorageEnabled: true
            settings.pluginsEnabled: false
            settings.pdfViewerEnabled: false
            settings.screenCaptureEnabled: false
            settings.webRTCPublicInterfacesOnly: true
            settings.errorPageEnabled: false
            settings.fullScreenSupportEnabled: true
            settings.playbackRequiresUserGesture: false
            settings.focusOnNavigationEnabled: false
            settings.navigateOnDropEnabled: false
            settings.allowWindowActivationFromJavaScript: false

            onNavigationRequested: (request) => {
                if (!root.host || !root.host.allowNavigation(request.url, request.isMainFrame))
                    request.reject()
            }
            // Not opened here: the channel decides ("external" or, in service
            // mode, the same view). An unanswered request opens nothing.
            onNewWindowRequested: (request) => {
                if (root.host)
                    root.host.newWindow(request.requestedUrl, request.userInitiated)
            }
            onPermissionRequested: (permission) => permission.deny()
            onFeaturePermissionRequested: (origin, feature) => view.grantFeaturePermission(origin, feature, false)
            onCertificateError: (error) => error.rejectCertificate()
            onJavaScriptDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
            onContextMenuRequested: (request) => { request.accepted = true }
            onFileDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
            onColorDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
            onAuthenticationDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
            onFullScreenRequested: (request) => {
                request.accept()
                if (root.host)
                    root.host.fullScreen(request.toggleOn)
            }
            onLoadingChanged: (info) => {
                if (!root.host || info.status === WebEngineView.LoadStartedStatus)
                    return
                root.host.loadFinished(info.status === WebEngineView.LoadSucceededStatus,
                                       info.status === WebEngineView.LoadStoppedStatus, info.errorCode)
            }
            onRenderProcessTerminated: (status, code) => {
                if (root.host)
                    root.host.rendererGone(status)
            }
        }
    }

    Loader {
        id: loader
        anchors.fill: parent
        active: false
        sourceComponent: viewComponent
        // The profile and scripts are in place before the page exists.
        onLoaded: {
            const list = []
            for (const s of root.scripts)
                list.push({ name: s.name, sourceCode: s.source, injectionPoint: WebEngineScript.DocumentCreation,
                            worldId: WebEngineScript.MainWorld, runsOnSubFrames: s.subFrames })
            item.userScripts.collection = list
            if (root.startUrl.toString() !== "")
                item.url = root.startUrl
        }
    }

    /** Creates the page (after the channel has set profile, scripts and start address). */
    function begin() {
        loader.active = true
    }

    /** Runs a script in the page's main world; the result goes back to the channel. */
    function run(id, code) {
        if (!loader.item)
            return
        loader.item.runJavaScript(code, (result) => { if (root.host) root.host.scriptResult(id, result) })
    }

    function navigate(address) {
        if (loader.item)
            loader.item.url = address
    }

    function goBack() {
        if (loader.item && loader.item.canGoBack)
            loader.item.goBack()
    }

    function goForward() {
        if (loader.item && loader.item.canGoForward)
            loader.item.goForward()
    }

    function currentUrl() { return loader.item ? loader.item.url.toString() : "" }
    function currentTitle() { return loader.item ? loader.item.title : "" }

    // Rounded corners like the stage frame (A-6): a mask, only when needed.
    layer.enabled: root.radius > 0 && root.visible && root.width > 0
    layer.effect: MultiEffect {
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }
    Rectangle {
        id: mask
        width: root.width
        height: root.height
        radius: root.radius
        visible: false
        layer.enabled: true
    }
}
