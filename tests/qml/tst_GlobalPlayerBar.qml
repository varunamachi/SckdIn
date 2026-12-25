import QtQuick
import QtTest
import "../../qml"

Item {
    width: 1200
    height: 160

    GlobalPlayerBar {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
    }

    SignalSpy {
        id: resumeSpy
        target: bar
        signalName: "resumeItemRequested"
    }

    TestCase {
        name: "GlobalPlayerBarUiTests"
        when: windowShown

        function initTestCase() {
            // Re-seed in case GlobalHistoryViewUiTests cleared shared history
            globalHistory.record("localaudio", "/music/pretender.flac", "The Pretender", "Foo Fighters");
        }

        function test_01_startupResumeBarShowsLastHistoryItem() {
            // globalHistory was seeded with Local Audio "The Pretender" as newest item
            compare(bar.hasStartedPlayback, false);
            compare(bar.showResumeBar, true);
            compare(bar.hasMedia, true);
            compare(bar.showLocalAudio, false);
            compare(bar.showAudioAddict, false);
            compare(bar.showYouTube, false);
            verify(bar.startupItem !== null);
            compare(bar.startupItem.title, "The Pretender");
            compare(bar.startupItem.serviceId, "localaudio");
        }

        function test_02_menuStateTogglingAndCloseAll() {
            bar.closeAllMenus();
            compare(bar.anyMenuOpen, false);

            bar.eqMenuOpen = true;
            compare(bar.anyMenuOpen, true);

            bar.castMenuOpen = true;
            compare(bar.anyMenuOpen, true);

            bar.closeAllMenus();
            compare(bar.anyMenuOpen, false);
            compare(bar.eqMenuOpen, false);
            compare(bar.castMenuOpen, false);
        }

        function test_03_formatTimeHelper() {
            compare(bar.formatTime(0), "00:00");
            compare(bar.formatTime(65), "01:05");
            compare(bar.formatTime(3723), "1:02:03");
            compare(bar.formatTime(-5), "00:00");
        }

        function test_04_resumeSignalOnPlay() {
            resumeSpy.clear();
            bar.resumeItemRequested(bar.startupItem, 42.0);
            compare(resumeSpy.count, 1);
            compare(resumeSpy.signalArguments[0][0].title, "The Pretender");
            compare(resumeSpy.signalArguments[0][1], 42.0);
        }
    }
}
