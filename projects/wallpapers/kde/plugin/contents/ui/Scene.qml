import QtQuick
import QtQuick.Window
import "scenes.js" as Scenes

// One scene on the GPU, a dot a pixel of a small canvas, shown as sharp squares. It draws
// only when something changes, so between two frames it costs nothing.
Item {
    id: root
    property string scene: "lake"
    property string params: ""
    property int wanted_dot: 0 // 0 fits the dot to the size
    property int frame_index: 0
    property int frames_per_loop: 120
    property int laps: number("laps")
    // On Wayland the screen's own ratio is a whole number, 2 for 125 %; the window's, from
    // Qt 6.11 on, is the true one.
    property real pixel_ratio: Window.window?.devicePixelRatio ?? Screen.devicePixelRatio

    readonly property int pixels_wide: Math.max(1, Math.round(width * pixel_ratio))
    readonly property int pixels_high: Math.max(1, Math.round(height * pixel_ratio))
    readonly property int dot: Scenes.dot(pixels_wide, pixels_high, wanted_dot)
    readonly property int dots_wide: Scenes.dots(pixels_wide, dot, pixel_ratio)
    readonly property int dots_high: Scenes.dots(pixels_high, dot, pixel_ratio)

    clip: true

    function number(name) { return Scenes.numbers(scene, params, name)[0]; }
    // 0 for a param the scene does not have, and so does not read.
    function color(name) {
        const [r, g = 0, b = 0] = Scenes.numbers(scene, params, name);
        return Qt.vector3d(r, g, b);
    }
    function place(name) {
        const [x, y = 0] = Scenes.numbers(scene, params, name);
        return Qt.vector2d(x, y);
    }

    // The properties are the params of the scenes' Pass blocks, by name; a scene takes its own.
    ShaderEffect {
        id: effect
        width: root.dots_wide
        height: root.dots_high
        blending: false
        fragmentShader: Qt.resolvedUrl("../shaders/" + Scenes.known(root.scene) + ".frag.qsb")

        property int frame_index: root.frame_index
        property int frames_per_loop: root.frames_per_loop
        property int laps: root.laps
        property vector2d canvas: Qt.vector2d(root.dots_wide, root.dots_high)
        property int seed: root.number("seed")
        property int colors: root.number("colors")
        property real shore: root.number("shore")
        property vector2d sun: root.place("sun")
        property real sun_radius: root.number("sun_radius")
        property real drift: root.number("drift")
        property vector3d core: root.color("core")
        property vector3d amber: root.color("amber")
        property vector3d ember: root.color("ember")
        property vector3d violet: root.color("violet")
        property vector3d night: root.color("night")
        property vector3d ink: root.color("ink")
        property vector3d lamp: root.color("lamp")
        property vector3d neon: root.color("neon")
        property vector3d gate: root.color("gate")
        property vector3d gate_shade: root.color("gate_shade")
        property vector3d spark: root.color("spark")
    }

    ShaderEffectSource {
        sourceItem: effect
        hideSource: true
        smooth: false
        textureSize: Qt.size(root.dots_wide, root.dots_high)
        // What whole dots are over the screen is cut evenly at the sides, and from the sky.
        width: root.dots_wide * root.dot / root.pixel_ratio
        height: root.dots_high * root.dot / root.pixel_ratio
        x: -Math.floor(Math.max(0, root.dots_wide * root.dot - root.pixels_wide) / 2) / root.pixel_ratio
        y: -Math.max(0, root.dots_high * root.dot - root.pixels_high) / root.pixel_ratio
    }
}
