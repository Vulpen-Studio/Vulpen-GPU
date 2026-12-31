import QtQuick
import QtQuick.Window
import "../ui"
import "../ui/scenes.js" as Scenes

// Draws every frame of a scene into --out, a PNG each, which render.sh joins. On a scaled
// screen a grab comes out larger by the scale: there it is asked for larger still, so that
// render.sh finds each dot whole when it takes them back to a pixel.
Window {
    id: window
    readonly property var given: {
        const all = {}, words = Qt.application.arguments;
        for (let i = 0; i < words.length - 1; ++i)
            if (words[i].startsWith("--")) all[words[i].slice(2)] = words[i + 1];
        return all;
    }
    readonly property int larger: (window.devicePixelRatio ?? Screen.devicePixelRatio) === 1 ? 1 : 4
    readonly property int frames: given.still === "1" ? 1 : scene.frames_per_loop * Math.max(1, scene.laps)
    width: Number(given.width)
    height: Number(given.height)
    visible: true
    title: "Rendering " + given.scene
    color: "black"

    Scene {
        id: scene
        width: window.width
        height: window.height
        pixel_ratio: 1
        wanted_dot: 1
        scene: window.given.scene
        params: window.given.params || ""
        frames_per_loop: Scenes.frames_per_loop(Number(window.given.fps), Number(window.given.speed))
    }
    function fail(why) { console.error(why); Qt.exit(1); }
    function draw() {
        if (scene.frame_index === frames) { Qt.exit(0); return; }
        const file = given.out + "/" + String(scene.frame_index).padStart(5, "0") + ".png";
        const asked = scene.grabToImage(result => {
            if (!result.saveToFile(file)) { fail("cannot write " + file); return; }
            ++scene.frame_index;
            draw();
        }, Qt.size(width * larger, height * larger));
        if (!asked) fail("cannot grab the picture");
    }
    Timer {
        interval: 300 // until the window is there to draw in
        running: true
        onTriggered: {
            const refused = Scenes.refused(window.given.scene, scene.params);
            if (refused !== "") window.fail(window.given.scene + " takes no such param: " + refused);
            else if (scene.GraphicsInfo.api === GraphicsInfo.Software) window.fail("no GPU to draw on");
            else window.draw();
        }
    }
}
