import QtQuick
import QtTest
import "../../qml/services/localaudio"

Item {
    width: 1100
    height: 680

    LocalAudioView {
        id: laView
        anchors.fill: parent
    }

    TestCase {
        name: "LocalAudioViewUiTests"
        when: windowShown

        function test_01_libraryAndSearchFilter() {
            compare(localAudioService.totalTrackCount, 3);
            compare(localAudioService.trackModel.count, 3);

            // Filter via service search
            localAudioService.setSearchFilter("Pretender");
            compare(localAudioService.trackModel.count, 1);

            localAudioService.setSearchFilter("");
            compare(localAudioService.trackModel.count, 3);
        }

        function test_02_viewModeSwitchingAndQueue() {
            localAudioService.setViewMode("mostplayed");
            compare(localAudioService.viewMode, "mostplayed");
            compare(localAudioService.trackModel.count, 1);

            localAudioService.setViewMode("queue");
            compare(localAudioService.viewMode, "queue");
            compare(localAudioService.queueModel.count, 2);

            localAudioService.setViewMode("library");
            compare(localAudioService.viewMode, "library");
        }
    }
}
