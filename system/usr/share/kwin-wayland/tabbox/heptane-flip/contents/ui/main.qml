import QtQuick
import QtQuick.Window
import org.kde.kwin as KWin

KWin.TabBoxSwitcher {
    id: box
    currentIndex: stack.currentIndex

    Window {
        id: scene
        x: box.screenGeometry.x; y: box.screenGeometry.y
        width: box.screenGeometry.width; height: box.screenGeometry.height
        flags: Qt.Popup | Qt.BypassWindowManagerHint | Qt.FramelessWindowHint
        color: "black"
        visible: box.visible
        onSceneGraphError: () => {}

        KWin.DesktopBackground {
            anchors.fill: parent
            desktop: KWin.Workspace.currentDesktop
            outputName: scene.screen.name
        }
        Rectangle {
            anchors.fill: parent
            color: "#60000810"
        }

        PathView {
            id: stack
            readonly property int shown: Math.min(count, 10)
            readonly property real room: .58
            anchors.fill: parent
            focus: true
            model: box.model
            pathItemCount: 10
            highlightRangeMode: PathView.StrictlyEnforceRange
            preferredHighlightBegin: 1 / (shown + 1)
            preferredHighlightEnd: preferredHighlightBegin
            highlightMoveDuration: 220
            Keys.onLeftPressed: decrementCurrentIndex()
            Keys.onUpPressed: decrementCurrentIndex()
            Keys.onRightPressed: incrementCurrentIndex()
            Keys.onDownPressed: incrementCurrentIndex()

            path: Path {
                startX: stack.width * .74; startY: stack.height * .78
                PathAttribute { name: "size"; value: 1.12 }
                PathAttribute { name: "near"; value: 1 }
                PathLine { x: stack.width * .22; y: stack.height * .24 }
                PathAttribute { name: "size"; value: .5 }
                PathAttribute { name: "near"; value: 0 }
            }

            delegate: Item {
                id: sheet
                readonly property real near: PathView.near ?? 0
                readonly property real fit: Math.min(1, scene.width * stack.room / shot.implicitWidth, scene.height * stack.room / shot.implicitHeight)
                width: Math.round(shot.implicitWidth * fit); height: Math.round(shot.implicitHeight * fit)
                scale: PathView.onPath ? PathView.size : 0
                z: near * 100
                opacity: Math.min(1, (1 - near) * (stack.shown + 1), near * 8 + .4)
                transform: Rotation {
                    origin { x: sheet.width / 2; y: sheet.height / 2 }
                    axis { x: 0; y: 1; z: 0 }
                    angle: 32
                }
                KWin.WindowThumbnail {
                    id: shot
                    anchors.fill: parent
                    wId: windowId
                }
                TapHandler { onTapped: box.model.activate(index) }
            }
        }
    }

    onCurrentIndexChanged: {
        if (currentIndex === stack.currentIndex) return;
        const last = stack.count - 1;
        stack.movementDirection = (currentIndex > stack.currentIndex && !(currentIndex === last && stack.currentIndex === 0)) || (currentIndex === 0 && stack.currentIndex === last) ? PathView.Positive : PathView.Negative;
        stack.currentIndex = currentIndex;
    }
}
