import QtQuick
import QtTest
import "../../qml/services/podcasts"

Item {
    width: 1100
    height: 720

    PodcastsView {
        id: podView
        anchors.fill: parent
    }

    TestCase {
        name: "PodcastsViewUiTests"
        when: windowShown

        function test_01_rendersWithFeedsAndDiscoverMode() {
            verify(podView.visible);
            compare(podView.mode, "feeds");
            compare(podcastService.isPreviewing, false);
            compare(podcastService.isFeedSubscribed("https://example.com/nope.xml"), false);

            podView.mode = "discover";
            compare(podView.mode, "discover");
            podView.mode = "feeds";
        }
    }
}
