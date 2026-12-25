import QtQuick
import QtTest
import "../../qml"

Item {
    width: 1000
    height: 700

    DebugView {
        id: dbg
        anchors.fill: parent
    }

    TestCase {
        name: "DebugViewUiTests"
        when: windowShown

        function test_01_rendersWithDiagnosticsAndLogs() {
            verify(dbg.visible);
            verify(serviceRegistry.fullLogsText.indexOf("UI test boot") !== -1);
            compare(playerController.isTestMode, true);
            compare(thumbnailCache.hits >= 0, true);
            compare(thumbnailCache.misses >= 0, true);
        }
    }
}
