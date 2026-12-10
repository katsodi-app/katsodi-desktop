import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Katsodi.App
import Katsodi.Ui

// Drawing over a screen share, the website's tools and protocol
// (src/lib/annotations.ts): marks are kept in 0..1 of the shared picture,
// each person in their own colour. Everyone sees the marks; drawing needs
// Demo.canDraw. While a tool is picked, the mouse draws instead of reaching
// the picture (a shared browser keeps its clicks otherwise).
Item {
    id: overlay
    /** The whole shared frame the marks lie on, in this item's coordinates. */
    property rect frame: Qt.rect(0, 0, 0, 0)
    /** "" (not drawing), pen, highlighter, arrow, box, text, hint, pointer, or stamp:<kind>. */
    property string tool: ""
    /** The tool bar folded away (a small pen button in the corner brings it back). */
    property bool toolsHidden: false
    onToolsHiddenChanged: if (toolsHidden) tool = ""
    readonly property rect area: frame
    readonly property bool drawing: tool !== "" && Demo.canDraw
    property var stroke: null      // the stroke being drawn: {id, tool, points}
    property real lastSent: 0
    property int serial: 0

    function newId(prefix) { return prefix + Date.now().toString(36) + (++serial).toString(36) }
    function unit(mouse) {
        return [Math.max(0, Math.min(1, (mouse.x - area.x) / Math.max(1, area.width))),
                Math.max(0, Math.min(1, (mouse.y - area.y) / Math.max(1, area.height)))]
    }
    function sendStroke() {
        if (stroke)
            Demo.draw({ t: "stroke", id: stroke.id, tool: stroke.tool, points: stroke.points })
        lastSent = Date.now()
    }
    // My newest mark, for undo.
    function undo() {
        const mine = Demo.marks.filter((m) => m.author === Room.viewerId)
        if (mine.length)
            Demo.draw({ t: "erase", ids: [mine[mine.length - 1].id] })
    }

    onToolChanged: if (tool !== "text") textBox.visible = false
    Connections {
        target: Demo
        function onMarksChanged() { canvas.requestPaint() }
        function onPointerMoved(author, x, y) { pointers.show(author, x, y) }
        function onChanged() { if (!Demo.canDraw) overlay.tool = "" }
    }
    onAreaChanged: canvas.requestPaint()

    // --- Everyone's marks -------------------------------------------------
    Canvas {
        id: canvas
        x: overlay.area.x
        y: overlay.area.y
        width: overlay.area.width
        height: overlay.area.height
        renderStrategy: Canvas.Cooperative
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const w = width, h = height
            const marks = Demo.marks.concat(overlay.stroke ? [{ kind: "stroke", author: Room.viewerId,
                                                                 tool: overlay.stroke.tool, points: overlay.stroke.points }] : [])
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            for (const m of marks) {
                const color = Demo.drawColor(m.author)
                ctx.strokeStyle = color
                ctx.fillStyle = color
                if (m.kind === "stroke") {
                    const p = m.points
                    ctx.globalAlpha = m.tool === "highlighter" ? 0.35 : 1
                    ctx.lineWidth = m.tool === "highlighter" ? 16 : 3.5
                    ctx.beginPath()
                    if (m.tool === "box") {
                        const a = p[0], b = p[p.length - 1]
                        ctx.rect(a[0] * w, a[1] * h, (b[0] - a[0]) * w, (b[1] - a[1]) * h)
                    } else if (m.tool === "arrow") {
                        const a = p[0], b = p[p.length - 1]
                        const ax = a[0] * w, ay = a[1] * h, bx = b[0] * w, by = b[1] * h
                        const angle = Math.atan2(by - ay, bx - ax)
                        ctx.moveTo(ax, ay)
                        ctx.lineTo(bx, by)
                        ctx.moveTo(bx - 16 * Math.cos(angle - 0.45), by - 16 * Math.sin(angle - 0.45))
                        ctx.lineTo(bx, by)
                        ctx.lineTo(bx - 16 * Math.cos(angle + 0.45), by - 16 * Math.sin(angle + 0.45))
                    } else {
                        ctx.moveTo(p[0][0] * w, p[0][1] * h)
                        for (let i = 1; i < p.length; ++i)
                            ctx.lineTo(p[i][0] * w, p[i][1] * h)
                        if (p.length === 1)
                            ctx.lineTo(p[0][0] * w + 0.1, p[0][1] * h)
                    }
                    ctx.stroke()
                    ctx.globalAlpha = 1
                } else if (m.kind === "hint") {
                    // "Click here": a ring with a dot.
                    ctx.lineWidth = 3
                    ctx.beginPath()
                    ctx.arc(m.x * w, m.y * h, 18, 0, Math.PI * 2)
                    ctx.stroke()
                    ctx.beginPath()
                    ctx.arc(m.x * w, m.y * h, 5, 0, Math.PI * 2)
                    ctx.fill()
                } else if (m.kind === "stamp") {
                    const glyph = { check: "✓", cross: "✕", star: "★", question: "?" }[m.stamp] || "★"
                    ctx.beginPath()
                    ctx.arc(m.x * w, m.y * h, 17, 0, Math.PI * 2)
                    ctx.fill()
                    ctx.fillStyle = "#11150e"
                    ctx.font = "bold 20px sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillText(glyph, m.x * w, m.y * h + 1)
                } else if (m.kind === "text") {
                    ctx.font = "600 16px sans-serif"
                    ctx.textAlign = "left"
                    ctx.textBaseline = "middle"
                    const tw = ctx.measureText(m.text).width
                    ctx.globalAlpha = 0.92
                    ctx.fillStyle = "#11150e"
                    ctx.fillRect(m.x * w - 4, m.y * h - 14, tw + 16, 28)
                    ctx.globalAlpha = 1
                    ctx.fillStyle = color
                    ctx.fillRect(m.x * w - 4, m.y * h - 14, 3, 28)
                    ctx.fillStyle = "#ffffff"
                    ctx.fillText(m.text, m.x * w + 6, m.y * h)
                }
            }
        }
    }

    // --- Live pointers (shown briefly, never stored) ----------------------
    Repeater {
        id: pointers
        model: ListModel { id: pointerModel }
        function show(author, x, y) {
            for (let i = 0; i < pointerModel.count; ++i)
                if (pointerModel.get(i).author === author) {
                    pointerModel.set(i, { author: author, px: x, py: y, at: Date.now() })
                    return
                }
            pointerModel.append({ author: author, px: x, py: y, at: Date.now() })
        }
        delegate: Rectangle {
            required property string author
            required property real px
            required property real py
            required property real at
            x: overlay.area.x + px * overlay.area.width - width / 2
            y: overlay.area.y + py * overlay.area.height - height / 2
            width: 26; height: 26; radius: 13
            color: Qt.alpha(Demo.drawColor(author), 0.45)
            border.width: 2
            border.color: Demo.drawColor(author)
            opacity: 1
            Behavior on opacity { NumberAnimation { duration: 300 } }
            onAtChanged: { opacity = 1; fade.restart() }
            Timer { id: fade; interval: 1500; running: true; onTriggered: parent.opacity = 0 }
        }
    }
    Timer {
        // Pointers of people who stopped pointing go away.
        interval: 5000; repeat: true; running: pointerModel.count > 0
        onTriggered: {
            for (let i = pointerModel.count - 1; i >= 0; --i)
                if (Date.now() - pointerModel.get(i).at > 5000)
                    pointerModel.remove(i)
        }
    }

    // --- Input while a tool is picked --------------------------------------
    MouseArea {
        anchors.fill: parent
        visible: overlay.drawing
        enabled: visible
        hoverEnabled: overlay.tool === "pointer"
        cursorShape: overlay.tool === "pointer" ? Qt.PointingHandCursor : Qt.CrossCursor
        onPressed: (mouse) => {
            const p = overlay.unit(mouse)
            const t = overlay.tool
            if (t === "pen" || t === "highlighter" || t === "arrow" || t === "box") {
                overlay.stroke = { id: overlay.newId("s"), tool: t, points: [p] }
                canvas.requestPaint()
            } else if (t === "hint") {
                Demo.draw({ t: "hint", id: overlay.newId("h"), x: p[0], y: p[1] })
            } else if (t.startsWith("stamp:")) {
                Demo.draw({ t: "stamp", id: overlay.newId("m"), stamp: t.slice(6), x: p[0], y: p[1] })
            } else if (t === "text") {
                textBox.at = p
                textBox.x = Math.min(mouse.x, overlay.width - textBox.width - 8)
                textBox.y = Math.min(mouse.y, overlay.height - textBox.height - 8)
                textBox.visible = true
                textField.text = ""
                textField.forceActiveFocus()
            }
        }
        onPositionChanged: (mouse) => {
            const p = overlay.unit(mouse)
            if (overlay.tool === "pointer") {
                if (Date.now() - overlay.lastSent > 50) {
                    Demo.draw({ t: "pointer", x: p[0], y: p[1] })
                    overlay.lastSent = Date.now()
                }
                return
            }
            if (!overlay.stroke || !pressed)
                return
            const s = overlay.stroke
            if (s.tool === "arrow" || s.tool === "box")
                s.points = [s.points[0], p]
            else if (s.points.length < 400)
                s.points.push(p)
            overlay.stroke = s
            canvas.requestPaint()
            // Others see the stroke grow, about ten times a second.
            if (Date.now() - overlay.lastSent > 100)
                overlay.sendStroke()
        }
        onReleased: {
            if (!overlay.stroke)
                return
            overlay.sendStroke()
            overlay.stroke = null
        }
    }

    // Text: typed where it was clicked.
    Rectangle {
        id: textBox
        property var at: [0, 0]
        visible: false
        width: 260; height: 44; radius: 12
        color: Theme.c.surfaceElevated
        border.width: 1
        border.color: K.strokeStrong
        TextField {
            id: textField
            anchors.fill: parent
            anchors.margins: 4
            maximumLength: 80
            placeholderText: I18n.s.drawTextPlaceholder
            color: K.text
            font.family: Theme.fontFamily
            background: Item {}
            onAccepted: {
                if (text.trim().length)
                    Demo.draw({ t: "text", id: overlay.newId("t"), text: text.trim(), x: textBox.at[0], y: textBox.at[1] })
                textBox.visible = false
            }
            Keys.onEscapePressed: textBox.visible = false
        }
    }

    /** Room the tool column takes at the left edge; 0 when it is folded. */
    readonly property real toolsWidth: tools.visible ? 12 + tools.width * tools.scale + 12 : 0

    // --- Tools -------------------------------------------------------------
    Rectangle {
        id: tools
        visible: Demo.canDraw && !overlay.toolsHidden
        // A column at the left edge, beside the picture rather than over it
        // (the stage keeps this room free: toolsWidth).
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 48
        height: toolRow.implicitHeight + 16
        radius: 16
        // Never taller than the stage: a low stage gets a smaller bar.
        scale: Math.min(1, (overlay.height - 24) / height)
        transformOrigin: Item.Left
        color: Qt.alpha(Theme.c.background, 0.88)
        border.width: 1
        border.color: K.stroke
        ColumnLayout {
            id: toolRow
            anchors.centerIn: parent
            spacing: 2
            Repeater {
                model: [
                    { tool: "pen", icon: "pen", tip: I18n.s.drawPen },
                    { tool: "highlighter", icon: "highlighter", tip: I18n.s.drawHighlighter },
                    { tool: "arrow", icon: "arrow", tip: I18n.s.drawArrow },
                    { tool: "box", icon: "box", tip: I18n.s.drawBox },
                    { tool: "text", icon: "text", tip: I18n.s.drawText },
                    { tool: "hint", icon: "hint", tip: I18n.s.drawHint },
                    { tool: "pointer", icon: "pointer", tip: I18n.s.drawPointer },
                    { tool: "stamp:check", icon: "stampCheck", tip: I18n.s.drawStamp },
                    { tool: "stamp:cross", icon: "stampCross", tip: I18n.s.drawStamp },
                    { tool: "stamp:star", icon: "star", tip: I18n.s.drawStamp },
                    { tool: "stamp:question", icon: "stampQuestion", tip: I18n.s.drawStamp }
                ]
                delegate: IconButton {
                    required property var modelData
                    flat: true
                    diameter: 36
                    iconName: modelData.icon
                    tipSide: "right"
                    active: overlay.tool === modelData.tool
                    tip: modelData.tip
                    // A second click puts the tool down: the picture gets the mouse back.
                    onClicked: overlay.tool = overlay.tool === modelData.tool ? "" : modelData.tool
                }
            }
            Rectangle { implicitWidth: 24; implicitHeight: 1; Layout.alignment: Qt.AlignHCenter; color: K.stroke }
            IconButton { flat: true; diameter: 36; tipSide: "right"; iconName: "undo"; tip: I18n.s.drawUndo; onClicked: overlay.undo() }
            IconButton {
                flat: true; diameter: 36; tipSide: "right"; iconName: "trash"; tip: I18n.s.drawClearMine
                onClicked: Demo.draw({ t: "clear", scope: "mine" })
            }
            IconButton {
                visible: Demo.canModerateDrawing
                flat: true; diameter: 36; tipSide: "right"; iconName: "close"; tip: I18n.s.drawClearAll
                onClicked: Demo.draw({ t: "clear", scope: "all" })
            }
            IconButton {
                visible: Demo.canModerateDrawing && Room.canControl
                diameter: 36
                flat: !Demo.drawingOpen
                active: Demo.drawingOpen
                tipSide: "right"
                iconName: "friends"
                tip: Demo.drawingOpen ? I18n.s.drawOpenOn : I18n.s.drawOpenOff
                onClicked: Demo.setDrawingOpen(!Demo.drawingOpen)
            }
            Rectangle { implicitWidth: 24; implicitHeight: 1; Layout.alignment: Qt.AlignHCenter; color: K.stroke }
            // Folds the bar away, so it covers nothing of the picture.
            IconButton {
                flat: true; diameter: 36; tipSide: "right"; iconName: "back"; tip: I18n.s.drawHideTools
                onClicked: overlay.toolsHidden = true
            }
        }
    }
    // The folded bar: one small button in the corner.
    IconButton {
        visible: Demo.canDraw && overlay.toolsHidden
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        diameter: 36
        tipSide: "right"
        iconScale: 0.5
        iconName: "pen"
        tip: I18n.s.drawShowTools
        opacity: hovered ? 1 : 0.6
        onClicked: overlay.toolsHidden = false
    }
}
