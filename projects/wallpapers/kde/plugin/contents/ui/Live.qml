import QtQuick
import "scenes.js" as Scenes

Scene {
    id: live
    property var settings: ({})
    property bool paused: false
    readonly property int fps: Math.max(1, settings.fps || 10)

    scene: settings.scene || "lake"
    params: settings.params || ""
    wanted_dot: settings.dot || 0
    frames_per_loop: Scenes.frames_per_loop(fps, settings.speed || 100)
    laps: 3600 // no video to close, so half a day until the city's traffic comes again

    Timer {
        interval: 1000 / live.fps
        repeat: true
        running: !live.paused && live.visible
        triggeredOnStart: true
        // By the clock, so every screen shows the same frame.
        onTriggered: live.frame_index =
            Math.floor(Date.now() * live.fps / 1000) % (live.frames_per_loop * live.laps)
    }
}
