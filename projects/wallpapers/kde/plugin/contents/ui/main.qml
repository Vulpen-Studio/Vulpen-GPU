import QtQuick
import org.kde.plasma.plasmoid

WallpaperItem {
    id: wallpaper
    readonly property var settings: wallpaper.configuration
    readonly property bool paused: (settings.pause_covered && covered.item !== null && covered.item.covered)
        || (settings.pause_on_battery && battery.item !== null && battery.item.on_battery)

    Rectangle { anchors.fill: parent; color: "black" }

    Loader {
        anchors.fill: parent
        source: wallpaper.settings.live || wallpaper.settings.video === "" ? "Live.qml" : "Video.qml"
        onLoaded: {
            item.settings = Qt.binding(() => wallpaper.settings);
            item.paused = Qt.binding(() => wallpaper.paused);
        }
    }
    // Loaders, as not every system has what these import: there, nothing pauses.
    Loader { id: covered; source: "Covered.qml"; active: wallpaper.settings.pause_covered }
    Loader { id: battery; source: "Battery.qml"; active: wallpaper.settings.pause_on_battery }
}
