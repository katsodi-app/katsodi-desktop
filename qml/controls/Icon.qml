import QtQuick
import QtQuick.Shapes
import Katsodi.App
import Katsodi.Ui
import "phosphor.js" as Phosphor

// The app's icons: Phosphor Icons 2.1.1 (MIT), the set of the redesign,
// drawn natively as filled shapes in `color` (no image, no effect layer).
// Regular weight by default; Fill with `filled` (the rail, toggles) and for
// play, pause, next and previous. A name Phosphor lacks falls back to the
// former line drawing below (24-unit grid strokes).
Item {
    id: icon
    property string name: "home"
    property color color: Theme.c.foreground
    property real stroke: 1.8
    property int size: 20
    /** The solid (Fill) weight. */
    property bool filled: false
    readonly property bool solidShape: name === "play" || name === "pause" || name === "next" || name === "previous"
    readonly property string glyph: name === "discord" ? "" : (filled || solidShape ? Phosphor.fill[name] : Phosphor.regular[name]) || ""
    implicitWidth: size
    implicitHeight: size

    // Discord keeps its own mark (Simple Icons), as before the redesign.
    BrandMark {
        visible: icon.name === "discord"
        anchors.centerIn: parent
        name: "discord"
        size: icon.size
        tint: icon.color
    }

    // The former line icons: only for names without a Phosphor mark.
    readonly property var paths: ({
        home: "M3 10.5 L12 3 L21 10.5 M5.5 9 V20 H10 V14.5 H14 V20 H18.5 V9",
        rooms: "M9 11 A3.5 3.5 0 1 0 9 4 A3.5 3.5 0 1 0 9 11 M2.5 20 C2.5 15.5 5.5 13.5 9 13.5 C12.5 13.5 15.5 15.5 15.5 20 M16 4.5 A3 3 0 0 1 16 10.5 M18 13.8 C20.3 14.6 21.5 16.6 21.5 20",
        fandoms: "M12 2.5 L14.2 9.3 L21.5 12 L14.2 14.7 L12 21.5 L9.8 14.7 L2.5 12 L9.8 9.3 Z",
        library: "M6 3.5 H18 V21 L12 16.5 L6 21 Z",
        settings: "M4 6 H13 M17 6 H20 M4 12 H7 M11 12 H20 M4 18 H14 M18 18 H20 M15 4 V8 M9 10 V14 M16 16 V20",
        search: "M10.5 17.5 A7 7 0 1 0 10.5 3.5 A7 7 0 1 0 10.5 17.5 M15.5 15.5 L21 21",
        plus: "M12 5 V19 M5 12 H19",
        close: "M6 6 L18 18 M18 6 L6 18",
        minimize: "M5 12 H19",
        check: "M5 12.5 L10 17.5 L19 7",
        friends: "M9.5 11 A3.5 3.5 0 1 0 9.5 4 A3.5 3.5 0 1 0 9.5 11 M3 20 C3 15.8 5.9 13.5 9.5 13.5 C11.4 13.5 13 14.1 14.2 15.2 M18 13 V20 M14.5 16.5 H21.5",
        maximize: "M5.5 5.5 H18.5 V18.5 H5.5 Z",
        restore: "M8.5 8.5 H18.5 V18.5 H8.5 Z M5.5 15.5 V5.5 H15.5",
        monitor: "M3.5 4.5 H20.5 V16 H3.5 Z M9 20 H15 M12 16 V20",
        app: "M4 5 H20 V19 H4 Z M4 9 H20 M7 7 H7.5",
        back: "M15 5 L8 12 L15 19",
        chevron: "M9 5 L16 12 L9 19",
        mic: "M12 3 A3 3 0 0 1 15 6 V12 A3 3 0 0 1 9 12 V6 A3 3 0 0 1 12 3 M5.5 11 A6.5 6.5 0 0 0 18.5 11 M12 17.5 V21",
        micOff: "M3 3 L21 21 M15 9.5 V6 A3 3 0 0 0 9.2 4.9 M9 9 V12 A3 3 0 0 0 14.1 14.1 M18.5 11 A6.5 6.5 0 0 1 17.5 14.5 M5.5 11 A6.5 6.5 0 0 0 15.2 16.7 M12 17.5 V21",
        headphones: "M3.5 17 V12.5 A8.5 8.5 0 0 1 20.5 12.5 V17 M3.5 14 H7 V20 H5 A1.5 1.5 0 0 1 3.5 18.5 Z M20.5 14 H17 V20 H19 A1.5 1.5 0 0 0 20.5 18.5 Z",
        headphonesOff: "M3 3 L21 21 M3.5 17 V12.5 A8.5 8.5 0 0 1 6 6.5 M9.3 4.5 A8.5 8.5 0 0 1 20.5 12.5 V16 M3.5 14 H7 V20 H5 A1.5 1.5 0 0 1 3.5 18.5 Z",
        leave: "M10 4 H5 V20 H10 M15 8 L19 12 L15 16 M19 12 H9",
        bookmark: "M6 3.5 H18 V21 L12 16.5 L6 21 Z",
        star: "M12 3 L14.6 9 L21 9.6 L16.1 13.8 L17.6 20.2 L12 16.9 L6.4 20.2 L7.9 13.8 L3 9.6 L9.4 9 Z",
        shuffle: "M3 7 H7 C11 7 13 17 17 17 H21 M18 14 L21 17 L18 20 M3 17 H7 C8.6 17 9.8 15.4 10.8 13.6 M13.2 10.4 C14.2 8.6 15.4 7 17 7 H21 M18 4 L21 7 L18 10",
        repeat: "M4 11 V9.5 A3.5 3.5 0 0 1 7.5 6 H19 M16 3 L19 6 L16 9 M20 13 V14.5 A3.5 3.5 0 0 1 16.5 18 H5 M8 21 L5 18 L8 15",
        repeatOne: "M4 11 V9.5 A3.5 3.5 0 0 1 7.5 6 H19 M16 3 L19 6 L16 9 M20 13 V14.5 A3.5 3.5 0 0 1 16.5 18 H5 M8 21 L5 18 L8 15 M11 10.5 L12.5 9.5 V14.5",
        sort: "M4 6 H13 M4 12 H10 M4 18 H7 M17 5 V19 M14 16 L17 19 L20 16",
        next: "M6 5 L15 12 L6 19 Z M18 5 V19",
        previous: "M18 5 L9 12 L18 19 Z M6 5 V19",
        more: "M12 5.5 V5.6 M12 12 V12.1 M12 18.5 V18.6",
        volume: "M4 9.5 H7.5 L12 5.5 V18.5 L7.5 14.5 H4 Z M15.5 9 A4 4 0 0 1 15.5 15 M18 6.5 A7.5 7.5 0 0 1 18 17.5",
        volumeOff: "M4 9.5 H7.5 L12 5.5 V18.5 L7.5 14.5 H4 Z M16 9.5 L21 14.5 M21 9.5 L16 14.5",
        expand: "M14 4 H20 V10 M20 4 L13.5 10.5 M10 20 H4 V14 M4 20 L10.5 13.5",
        theater: "M3.5 5 H20.5 V19 H3.5 Z M15 5 V19",
        chat: "M4 5 H20 V16 H11 L7 20 V16 H4 Z",
        down: "M5 9 L12 16 L19 9",
        // The triangle sits on its centroid (x = 12): it looks centred in a disc.
        play: "M7.5 4.5 L21 12 L7.5 19.5 Z",
        pause: "M8 5 V19 M16 5 V19",
        queue: "M4 6 H20 M4 12 H20 M4 18 H13 M17 15.5 L21 18 L17 20.5 Z",
        link: "M10 14 A4.5 4.5 0 0 0 16.4 14 L19.5 10.9 A4.5 4.5 0 0 0 13.1 4.5 L11.5 6.1 M14 10 A4.5 4.5 0 0 0 7.6 10 L4.5 13.1 A4.5 4.5 0 0 0 10.9 19.5 L12.5 17.9",
        sliders: "M6 4 V20 M18 4 V20 M12 4 V20 M3.5 14 H8.5 M15.5 9 H20.5 M9.5 10 H14.5",
        trash: "M4 7 H20 M9 7 V4.5 H15 V7 M6.5 7 L7.5 20 H16.5 L17.5 7",
        // Drawing over a screen share.
        pen: "M4 20 L5 15.5 L15.5 5 A2.1 2.1 0 0 1 19 8.5 L8.5 19 Z M13.5 7 L17 10.5",
        highlighter: "M9 15 L4.5 19.5 H9.5 L11.5 17.5 M8 13.5 L15.5 4 L20 8.5 L10.5 16 Z",
        arrow: "M5 19 L19 5 M10 5 H19 V14",
        box: "M4.5 5.5 H19.5 V18.5 H4.5 Z",
        text: "M5 6.5 V4.5 H19 V6.5 M12 4.5 V19.5 M9 19.5 H15",
        hint: "M12 12 m-3 0 a3 3 0 1 0 6 0 a3 3 0 1 0 -6 0 M12 3 V5.5 M12 18.5 V21 M3 12 H5.5 M18.5 12 H21",
        pointer: "M5 3.5 L18.5 12 L12.5 13.5 L9.5 19 Z",
        undo: "M9 6 L4.5 10.5 L9 15 M5 10.5 H15 A4.5 4.5 0 0 1 15 19.5 H11",
        // Chat: a sticker (a smiling face) and a picture.
        sticker: "M12 21 A9 9 0 1 0 12 3 A9 9 0 1 0 12 21 M8.5 14 C10 16 14 16 15.5 14 M9 9.5 V10 M15 9.5 V10",
        image: "M4 5 H20 V19 H4 Z M4 16 L9 11 L13 15 L16 12 L20 16 M15.5 8.5 A1 1 0 1 0 15.5 8.6",
        stampCheck: "M5 12.5 L10 17.5 L19 7",
        stampCross: "M6 6 L18 18 M18 6 L6 18",
        stampQuestion: "M9 9 A3 3 0 1 1 13.5 11.6 C12.5 12.2 12 13 12 14.5 M12 18.5 V19",
        globe: "M12 21 A9 9 0 1 0 12 3 A9 9 0 1 0 12 21 M3.5 12 H20.5 M12 3 C9.5 6 9.5 18 12 21 M12 3 C14.5 6 14.5 18 12 21",
        wave: "M4 10 V14 M8 7 V17 M12 4 V20 M16 8 V16 M20 10 V14",
        music: "M9 18 V5.5 L20 3.5 V16 M9 18 A3 3 0 1 1 3 18 A3 3 0 1 1 9 18 M20 16 A3 3 0 1 1 14 16 A3 3 0 1 1 20 16",
        video: "M3.5 6 H15.5 V18 H3.5 Z M15.5 10 L20.5 7 V17 L15.5 14",
        lock: "M6 11 H18 V20 H6 Z M8.5 11 V8 A3.5 3.5 0 0 1 15.5 8 V11",
        flame: "M12 21 C7.5 21 5.5 17.5 6.5 14 C7.3 11.3 9.5 10 9.5 7 C11.5 8.2 12.5 10 12.3 11.8 C13.5 10.8 14 9 13.7 6.5 C16.8 8.5 18.5 11.8 17.8 15.2 C17.2 18.6 15 21 12 21",
        clock: "M12 21 A9 9 0 1 0 12 3 A9 9 0 1 0 12 21 M12 7 V12 L15.5 14"
    })

    Shape {
        visible: icon.glyph !== ""
        anchors.centerIn: parent
        width: 256
        height: 256
        scale: icon.size / 256
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: -1
            fillColor: icon.color
            fillRule: ShapePath.WindingFill
            PathSvg { path: icon.glyph }
        }
    }

    Shape {
        visible: icon.glyph === "" && icon.name !== "discord"
        anchors.centerIn: parent
        width: 24
        height: 24
        scale: icon.size / 24
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: icon.color
            strokeWidth: icon.stroke * 24 / icon.size
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: icon.paths[icon.name] || icon.paths.home }
        }
    }
}
