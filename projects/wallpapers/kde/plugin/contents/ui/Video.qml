import QtQuick
import QtMultimedia

Item {
    id: video
    property var settings: ({})
    property bool paused: false
    function follow() { if (paused) player.pause(); else player.play(); }
    onPausedChanged: follow()

    MediaPlayer {
        id: player
        source: video.settings.video || ""
        videoOutput: output
        loops: MediaPlayer.Infinite
        playbackRate: (video.settings.speed || 100) / 100
        onSourceChanged: video.follow()
        onErrorOccurred: (error, text) => console.warn("Vulpen Wallpapers: cannot play", source, text)
    }
    VideoOutput { id: output; anchors.fill: parent; fillMode: VideoOutput.PreserveAspectCrop }
}
