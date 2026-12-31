import QtQuick
import org.kde.taskmanager as TaskManager

// Whether a maximized or fullscreen window hides this screen's wallpaper.
Item {
    id: root
    property bool covered: false

    TaskManager.VirtualDesktopInfo { id: desktops }
    TaskManager.ActivityInfo { id: activities }
    TaskManager.TasksModel {
        id: tasks
        groupMode: TaskManager.TasksModel.GroupDisabled
        filterByScreen: true
        filterByVirtualDesktop: true
        filterByActivity: true
        filterMinimized: true
        screenGeometry: Qt.rect(Screen.virtualX, Screen.virtualY, Screen.width, Screen.height)
        virtualDesktop: desktops.currentDesktop
        activity: activities.currentActivity
        onDataChanged: later.restart()
        onCountChanged: later.restart()
    }
    Timer {
        id: later
        interval: 200
        running: true
        onTriggered: {
            let found = false;
            for (let i = 0; i < tasks.count && !found; ++i) {
                const at = tasks.makeModelIndex(i);
                found = !!(tasks.data(at, TaskManager.AbstractTasksModel.IsMaximized)
                           || tasks.data(at, TaskManager.AbstractTasksModel.IsFullScreen));
            }
            root.covered = found;
        }
    }
}
