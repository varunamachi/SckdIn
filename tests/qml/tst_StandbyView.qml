import QtQuick
import QtTest
import "../../qml/services/youtube"

Item {
    width: 900
    height: 600

    StandbyView {
        id: standby
        anchors.fill: parent
    }

    TestCase {
        name: "StandbyViewUiTests"
        when: windowShown

        function test_01_rendersStandbyWithoutErrors() {
            verify(standby.visible);
            compare(playerController.deviceName, "SckdIn-Test");
            compare(playerController.senderConnected, false);
        }
    }
}
