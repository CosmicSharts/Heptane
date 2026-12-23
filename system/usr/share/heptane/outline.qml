import QtQuick
import QtQuick.Window
import org.kde.kwin

Window {
    id: win
    readonly property bool aero: Workspace.isEffectActive("glass")
    property rect glass: Qt.rect(sheet.x, sheet.y, sheet.width, sheet.height)
    property bool moving: false

    function put(r) {
        sheet.x = r.x - outline.unifiedGeometry.x + 6;
        sheet.y = r.y - outline.unifiedGeometry.y + 6;
        sheet.width = Math.max(1, r.width - 12);
        sheet.height = Math.max(1, r.height - 12);
    }

    flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint
    color: "transparent"
    x: outline.unifiedGeometry.x; y: outline.unifiedGeometry.y
    width: outline.unifiedGeometry.width; height: outline.unifiedGeometry.height
    visible: outline.active
    onSceneGraphError: () => {}
    onVisibleChanged: {
        if (!visible) return;
        const c = Workspace.cursorPos;
        moving = false;
        put(Qt.rect(c.x - 40, c.y - 40, 80, 80));
        moving = true;
        put(outline.geometry);
    }

    Connections {
        target: outline
        function onGeometryChanged() { if (win.visible) win.put(outline.geometry); }
    }

    Rectangle {
        id: sheet
        radius: 7
        color: win.aero ? "#20ffffff" : "#5078aee0"
        border.color: "#90101820"
        Behavior on x { enabled: win.moving; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on y { enabled: win.moving; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on width { enabled: win.moving; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on height { enabled: win.moving; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Rectangle {
            anchors { fill: parent; margins: 1 }
            radius: 6
            color: "transparent"
            border.color: "#b0ffffff"
        }
    }
}
