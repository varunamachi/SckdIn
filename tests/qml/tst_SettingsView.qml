import QtQuick
import QtTest
import "../../qml"

Item {
    width: 1200
    height: 800

    SettingsView {
        id: settings
        anchors.fill: parent
    }

    TestCase {
        name: "SettingsViewUiTests"
        when: windowShown

        function test_01_sectionsAndIndividualServiceReordering() {
            verify(settings.visible);
            settings.activeSection = "services";
            compare(settings.activeSection, "services");

            var before = serviceRegistry.allExportedServices;
            verify(before.length >= 4);
            var firstId = before[0].id;
            var secondId = before[1].id;

            serviceRegistry.moveExportedService(0, 1);
            var after = serviceRegistry.allExportedServices;
            compare(after[0].id, secondId);
            compare(after[1].id, firstId);

            // Restore original order
            serviceRegistry.moveExportedService(0, 1);
        }

        function test_02_debugSectionToggleAndSettingsSwitch() {
            playerController.setDebugPageEnabled(true);
            verify(playerController.debugPageEnabled);
            settings.activeSection = "debug";
            compare(settings.activeSection, "debug");
            playerController.setDebugPageEnabled(false);
            compare(playerController.debugPageEnabled, false);
        }
    }
}
