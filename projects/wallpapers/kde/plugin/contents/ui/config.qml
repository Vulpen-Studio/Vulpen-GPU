import QtQuick
import QtQuick.Window
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import "scenes.js" as Scenes

// The settings. Plasma reads and writes the cfg_ properties, one an entry of main.xml.
ColumnLayout {
    id: root
    property var configDialog
    property var wallpaperConfiguration
    property bool cfg_live
    property string cfg_video
    property string cfg_scene
    property string cfg_params
    property int cfg_speed: 100
    property alias cfg_dot: dot.value
    property alias cfg_fps: fps.value
    property alias cfg_pause_covered: covered.checked
    property alias cfg_pause_on_battery: battery.checked

    readonly property string scene: Scenes.known(cfg_scene)
    readonly property real pixel_ratio: Window.window?.devicePixelRatio ?? Screen.devicePixelRatio
    readonly property int pixels_wide: Scenes.physical(Screen.width, pixel_ratio)
    readonly property int pixels_high: Scenes.physical(Screen.height, pixel_ratio)
    readonly property string render_script:
        decodeURIComponent(Qt.resolvedUrl("../render/render.sh").toString().replace(/^file:\/\//, ""))
    readonly property string command: "bash '" + render_script + "' " + scene + " --size " + size.editText
        + (cfg_params !== "" ? " --params '" + cfg_params + "'" : "")
        + (cfg_dot > 0 ? " --dot " + cfg_dot : "")
        + (cfg_fps !== 10 ? " --fps " + cfg_fps : "")
        + (cfg_speed !== 100 ? " --speed " + cfg_speed : "")

    function set_param(name, to) { cfg_params = Scenes.changed(scene, cfg_params, name, to); }

    component Original: QQC2.Button {
        required property string name
        icon.name: "edit-undo"
        text: "Original"
        enabled: name in Scenes.changes(root.cfg_params)
        onClicked: root.set_param(name, Scenes.own(root.scene, name))
    }

    Kirigami.FormLayout {
        Layout.fillWidth: true

        QQC2.ComboBox {
            Kirigami.FormData.label: "Show:"
            model: ["Live, drawn on the GPU", "A video"]
            implicitContentWidthPolicy: QQC2.ComboBox.WidestText
            currentIndex: root.cfg_live ? 0 : 1
            onActivated: index => root.cfg_live = index === 0
        }
        RowLayout {
            visible: !root.cfg_live
            Kirigami.FormData.label: "Video:"
            QQC2.TextField {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 18
                text: root.cfg_video
                onEditingFinished: root.cfg_video = text.startsWith("/") ? "file://" + encodeURI(text) : text
            }
            QQC2.Button { icon.name: "document-open"; text: "Choose…"; onClicked: videos.open() }
        }
        QQC2.ComboBox {
            visible: root.cfg_live
            Kirigami.FormData.label: "Scene:"
            model: Scenes.names
            currentIndex: Scenes.names.indexOf(root.scene)
            onActivated: index => { root.cfg_scene = Scenes.names[index]; root.cfg_params = ""; }
        }
        Scene {
            id: preview
            visible: root.cfg_live
            implicitWidth: Kirigami.Units.gridUnit * 20
            implicitHeight: implicitWidth * root.pixels_high / root.pixels_wide
            scene: root.scene
            params: root.cfg_params
            frames_per_loop: Scenes.frames_per_loop(fps.value, root.cfg_speed)
            Timer {
                interval: 1000 / fps.value
                repeat: true
                running: preview.visible
                onTriggered: ++preview.frame_index
            }
        }
        RowLayout {
            visible: root.cfg_live
            Kirigami.FormData.label: "Seed:"
            QQC2.SpinBox {
                from: 0; to: 9999
                value: Number(Scenes.value(root.scene, root.cfg_params, "seed"))
                onValueModified: root.set_param("seed", String(value))
            }
            QQC2.Button {
                icon.name: "roll"
                text: "Another"
                onClicked: root.set_param("seed", String(Math.floor(Math.random() * 10000)))
            }
            Original { name: "seed" }
        }
        RowLayout {
            visible: root.cfg_live
            Kirigami.FormData.label: "Colors:"
            Repeater {
                model: Scenes.colors(root.scene)
                QQC2.Button {
                    required property string modelData
                    readonly property color shown:
                        Qt.rgba(...Scenes.numbers(root.scene, root.cfg_params, modelData), 1)
                    implicitWidth: Kirigami.Units.gridUnit * 2
                    contentItem: Rectangle { color: parent.shown; radius: 2; border.color: Kirigami.Theme.textColor }
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.text: modelData
                    onClicked: { colors.name = modelData; colors.selectedColor = shown; colors.open(); }
                }
            }
            QQC2.Button {
                icon.name: "edit-undo"
                text: "Original"
                enabled: Scenes.colors(root.scene).some(name => name in Scenes.changes(root.cfg_params))
                onClicked: Scenes.colors(root.scene).forEach(name => root.set_param(name, Scenes.own(root.scene, name)))
            }
        }
        RowLayout {
            visible: root.cfg_live
            Kirigami.FormData.label: "Steps of color:"
            QQC2.SpinBox {
                from: 2; to: 64
                value: Number(Scenes.value(root.scene, root.cfg_params, "colors"))
                onValueModified: root.set_param("colors", String(value))
            }
            Original { name: "colors" }
        }
        RowLayout {
            visible: root.cfg_live
            Kirigami.FormData.label: "Dot:"
            QQC2.SpinBox {
                id: dot
                from: 0; to: 32
                textFromValue: value => value === 0 ? "Fit" : value + " px"
                valueFromText: text => parseInt(text) || 0
            }
            QQC2.Label {
                readonly property int fitted: Scenes.dot(root.pixels_wide, root.pixels_high, dot.value)
                text: "this screen, " + root.pixels_wide + " by " + root.pixels_high + ": " + fitted + " px, "
                    + Math.ceil(root.pixels_wide / fitted) + " by " + Math.ceil(root.pixels_high / fitted) + " dots"
            }
        }
        QQC2.SpinBox {
            id: fps
            visible: root.cfg_live
            Kirigami.FormData.label: "Frames a second:"
            from: 1; to: 60
        }
        RowLayout {
            Kirigami.FormData.label: "Speed:"
            QQC2.Slider {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 12
                from: 10; to: 400; stepSize: 10; snapMode: QQC2.Slider.SnapAlways
                value: root.cfg_speed
                onMoved: root.cfg_speed = Math.round(value)
            }
            QQC2.Label { text: root.cfg_speed + " %" }
            QQC2.Button {
                icon.name: "edit-undo"
                text: "Original"
                enabled: root.cfg_speed !== 100
                onClicked: root.cfg_speed = 100
            }
        }
        QQC2.CheckBox { id: covered; Kirigami.FormData.label: "Pause:"; text: "while a maximized window covers it" }
        QQC2.CheckBox { id: battery; text: "on battery" }

        QQC2.ComboBox {
            id: size
            visible: root.cfg_live
            Kirigami.FormData.label: "Render a video at:"
            editable: true
            validator: RegularExpressionValidator { regularExpression: /[1-9]\d{2,3}x[1-9]\d{2,3}/ }
            model: [...new Set([root.pixels_wide + "x" + root.pixels_high, "1280x720", "1920x1080", "1920x1200",
                                "2560x1440", "2560x1600", "3440x1440", "3840x2160", "1080x1920"])]
        }
        RowLayout {
            visible: root.cfg_live
            Kirigami.FormData.label: "with this line:"
            QQC2.TextField {
                id: line
                Layout.preferredWidth: Kirigami.Units.gridUnit * 18
                readOnly: true
                text: root.command
                onTextChanged: cursorPosition = 0
            }
            QQC2.Button {
                icon.name: "edit-copy"
                text: "Copy"
                onClicked: { line.selectAll(); line.copy(); line.deselect(); }
            }
        }
    }
    Item { Layout.fillHeight: true }

    FileDialog {
        id: videos
        nameFilters: ["Videos (*.mp4 *.webm *.mkv *.mov)", "All files (*)"]
        // A rendered video may hold a changed speed already.
        onAccepted: { root.cfg_video = selectedFile.toString(); root.cfg_speed = 100; }
    }
    ColorDialog {
        id: colors
        property string name
        onAccepted: root.set_param(name, [selectedColor.r, selectedColor.g, selectedColor.b]
            .map(part => part.toFixed(2)).join(","))
    }
}
