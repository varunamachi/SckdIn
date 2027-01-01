import QtQuick
import QtTest
import "../../qml/services/radio"

Item {
    width: 1100
    height: 720

    InternetRadioView {
        id: radioView
        anchors.fill: parent
    }

    TestCase {
        name: "InternetRadioViewUiTests"
        when: windowShown

        function test_01_rendersGenreSidebarAndFilter() {
            verify(radioView.visible);
            compare(radioView.selectedCategory, "All");
            verify(radioView.categories.length >= 2);
            compare(radioView.categories[0].name, "All");
            compare(radioView.categories[1].name, "Favourites");

            radioView.selectedCategory = "Favourites";
            compare(radioView.selectedCategory, "Favourites");
            radioView.selectedCategory = "All";
        }
    }
}
