import QtQuick
import org.kde.plasma.private.battery

// Whether the computer runs on its battery, as Plasma's own battery widget knows it.
Item {
    readonly property bool on_battery: power.hasBatteries && !power.pluggedIn
    BatteryControlModel { id: power }
}
