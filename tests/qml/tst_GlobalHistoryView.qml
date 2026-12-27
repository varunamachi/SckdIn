import QtQuick
import QtTest
import "../../qml"

Item {
    width: 900
    height: 600

    GlobalHistoryView {
        id: view
        anchors.fill: parent
    }

    SignalSpy {
        id: playSpy
        target: view
        signalName: "playItemRequested"
    }

    TestCase {
        name: "GlobalHistoryViewUiTests"
        when: windowShown

        function test_01_initialItemsAndServiceFilter() {
            var list = findChild(view, "historyListView");
            verify(list !== null);
            compare(list.count, 3);

            // Click YouTube filter chip
            var ytBtn = findChild(view, "filterBtn_youtube");
            verify(ytBtn !== null);
            mouseClick(ytBtn);
            compare(list.count, 1);

            // Click Local Audio filter chip
            var laBtn = findChild(view, "filterBtn_localaudio");
            mouseClick(laBtn);
            compare(list.count, 1);

            // Reset to All
            var allBtn = findChild(view, "filterBtn_all");
            mouseClick(allBtn);
            compare(list.count, 3);
        }

        function test_02_searchAndPlaySignal() {
            var list = findChild(view, "historyListView");
            var search = findChild(view, "historySearchField");
            verify(search !== null);

            search.text = "Psy";
            compare(list.count, 1);

            // Click first row and verify playItemRequested fires with PsyChill
            playSpy.clear();
            tryVerify(function () {
                return findChild(view, "historyRowMouse_0") !== null;
            });
            var rowMouse = findChild(view, "historyRowMouse_0");
            mouseClick(rowMouse);
            compare(playSpy.count, 1);
            compare(playSpy.signalArguments[0][0].itemKey, "psychill");

            search.text = "";
            compare(list.count, 3);
        }

        function test_03_removeAndClearAll() {
            var list = findChild(view, "historyListView");
            tryVerify(function () {
                return findChild(view, "removeHistoryBtn_0") !== null;
            });
            var rmBtn = findChild(view, "removeHistoryBtn_0");
            mouseClick(rmBtn);
            compare(list.count, 2);

            var clearBtn = findChild(view, "clearHistoryBtn");
            verify(clearBtn !== null);
            mouseClick(clearBtn);
            compare(list.count, 0);
        }
    }
}
