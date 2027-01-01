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
            verify(serviceRegistry.diagnosticSections.length >= 2);
        }

        function test_02_runSelfTestReturnsResults() {
            var results = serviceRegistry.runSelfTest();
            verify(results.length >= 5);
            compare(serviceRegistry.selfTestResults.length, results.length);
            var hasDataDir = false;
            var hasPlugins = false;
            for (var i = 0; i < results.length; i++) {
                if (results[i].name === "App Data Directory")
                    hasDataDir = true;
                if (results[i].name === "Service Plugins")
                    hasPlugins = true;
            }
            verify(hasDataDir);
            verify(hasPlugins);
        }
    }
}
