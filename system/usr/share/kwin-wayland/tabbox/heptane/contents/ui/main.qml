import QtQuick
import QtQuick.Window
import org.kde.kirigami.primitives as Primitives
import org.kde.kwin as KWin

KWin.TabBoxSwitcher {
    id: box

    Window {
        id: panel
        readonly property bool aero: KWin.Workspace.isEffectActive("glass")
        readonly property int columns: Math.max(1, Math.min(7, grid.count, Math.floor((box.screenGeometry.width - 60) / 145)))
        readonly property int rows: Math.min(3, Math.ceil(grid.count / columns))
        property rect glass: Qt.rect(0, 0, width, height)

        flags: Qt.Popup | Qt.BypassWindowManagerHint | Qt.FramelessWindowHint
        color: "transparent"
        visible: box.visible && grid.count > 0
        width: Math.max(columns * 145, 310) + 14
        height: rows * 80 + 58
        x: box.screenGeometry.x + Math.round((box.screenGeometry.width - width) / 2)
        y: box.screenGeometry.y + Math.round((box.screenGeometry.height - height) / 2)
        onSceneGraphError: () => {}

        Rectangle {
            anchors.fill: parent
            radius: 7
            color: panel.aero ? "#1cffffff" : "#f0b9d1ea"
            border.color: "#a0101820"
            Rectangle {
                anchors { fill: parent; margins: 1 }
                radius: 6
                color: "transparent"
                border.color: "#a0ffffff"
            }
            Rectangle {
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 2 }
                height: 24
                radius: 5
                gradient: Gradient {
                    GradientStop { position: 0; color: "#50ffffff" }
                    GradientStop { position: 1; color: "#10ffffff" }
                }
            }
        }

        Repeater {
            model: [[-1, 0], [1, 0], [0, -1], [0, 1], [-2, -1], [2, 1], [-1, 2], [1, -2]]
            Text {
                x: title.x + modelData[0]; y: title.y + modelData[1]
                width: title.width
                text: title.text; font: title.font; color: "#58ffffff"
                horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; textFormat: Text.PlainText
            }
        }
        Text {
            id: title
            x: 16; y: 14
            width: parent.width - 32
            text: grid.currentItem ? grid.currentItem.name : ""
            font { family: "Segoe UI"; pixelSize: 16 }
            horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; textFormat: Text.PlainText
        }

        GridView {
            id: grid
            x: Math.round((parent.width - panel.columns * 145) / 2); y: 48
            width: panel.columns * 145; height: panel.rows * 80
            cellWidth: 145; cellHeight: 80
            clip: true
            focus: true
            interactive: false
            model: box.model
            currentIndex: box.currentIndex
            highlightMoveDuration: 0
            Keys.onPressed: event => {
                const step = {[Qt.Key_Left]: -1, [Qt.Key_Right]: 1, [Qt.Key_Up]: -panel.columns, [Qt.Key_Down]: panel.columns}[event.key];
                if (step) box.currentIndex = (box.currentIndex + step + count) % count;
            }

            delegate: Item {
                readonly property string name: model.caption
                width: 145; height: 80
                Rectangle {
                    anchors { fill: parent; margins: 2 }
                    radius: 3
                    visible: GridView.isCurrentItem || index === grid.currentIndex
                    border.color: "#b0ffffff"
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#80ffffff" }
                        GradientStop { position: .5; color: "#50e8f6ff" }
                        GradientStop { position: 1; color: "#70b8e4ff" }
                    }
                    Rectangle { anchors { fill: parent; margins: -1 } radius: 4; color: "transparent"; border.color: "#60103050" }
                }
                KWin.WindowThumbnail {
                    visible: panel.aero
                    anchors { fill: parent; margins: 8 }
                    wId: windowId
                }
                Primitives.Icon {
                    source: model.icon
                    width: panel.aero ? 32 : 48; height: width
                    x: panel.aero ? parent.width - width - 6 : (parent.width - width) / 2
                    y: panel.aero ? parent.height - height - 4 : (parent.height - height) / 2
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: box.model.activate(index)
                }
            }
        }
    }
}
