import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "radioView"
    color: "#0f172a"
    radius: 12
    border.color: "#1e293b"
    border.width: 1
    clip: true

    property string selectedCategory: "All"
    property string filterText: ""

    readonly property var categories: {
        var counts = {};
        var all = radioService.stations || [];
        // Use full stations list when not in favorites-only mode
        for (var i = 0; i < all.length; i++) {
            var rawTags = (all[i].tags || "");
            var parts = rawTags.split(",");
            for (var j = 0; j < parts.length; j++) {
                var g = parts[j].trim();
                if (g.length === 0)
                    continue;
                counts[g] = (counts[g] || 0) + 1;
            }
        }
        var names = Object.keys(counts).sort(function (a, b) {
            return a.toLowerCase().localeCompare(b.toLowerCase());
        });
        var out = [
            {
                name: "All",
                count: all.length
            },
            {
                name: "Favourites",
                count: (radioService.favorites || []).length
            }
        ];
        for (var k = 0; k < names.length; k++) {
            out.push({
                name: names[k],
                count: counts[names[k]]
            });
        }
        return out;
    }

    readonly property var filteredStations: {
        var q = filterText.trim().toLowerCase();
        var cat = selectedCategory;
        var src = (cat === "Favourites") ? (radioService.favorites || []) : (radioService.stations || []);
        var out = [];
        for (var i = 0; i < src.length; i++) {
            var s = src[i];
            if (cat !== "All" && cat !== "Favourites") {
                var rawTags = (s.tags || "").toLowerCase();
                var parts = rawTags.split(",");
                var matched = false;
                for (var j = 0; j < parts.length; j++) {
                    if (parts[j].trim() === cat.toLowerCase()) {
                        matched = true;
                        break;
                    }
                }
                if (!matched)
                    continue;
            }
            if (q.length > 0) {
                var hay = ((s.name || "") + " " + (s.tags || "") + " " + (s.description || "")).toLowerCase();
                if (hay.indexOf(q) < 0)
                    continue;
            }
            out.push(s);
        }
        return out;
    }

    Component.onCompleted: {
        if ((radioService.stations || []).length === 0) {
            radioService.setShowFavoritesOnly(false);
            radioService.loadSomaFmChannels();
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Left Genre / Category Sidebar
        Rectangle {
            Layout.preferredWidth: 220
            Layout.fillHeight: true
            color: "#0b1220"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: "SomaFM"
                        color: "#f59e0b"
                        font.pixelSize: 17
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    Button {
                        text: "↻"
                        implicitWidth: 28
                        implicitHeight: 28
                        enabled: !radioService.loading
                        ToolTip.visible: hovered
                        ToolTip.text: "Refresh channels"
                        onClicked: radioService.loadSomaFmChannels()
                    }
                }

                ListView {
                    id: catList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    model: root.categories

                    delegate: Rectangle {
                        required property var modelData
                        width: catList.width
                        height: 34
                        radius: 7
                        property bool isSel: root.selectedCategory === modelData.name
                        color: isSel ? "#78350f" : (catHover.hovered ? "#1e293b" : "transparent")
                        border.color: isSel ? "#f59e0b" : "transparent"
                        border.width: 1

                        HoverHandler {
                            id: catHover
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.selectedCategory = modelData.name
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 6

                            Text {
                                text: modelData.name === "Favourites" ? "★ Favourites" : modelData.name
                                color: isSel ? "#fef3c7" : "#cbd5e1"
                                font.pixelSize: 12
                                font.bold: isSel
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: modelData.count
                                color: isSel ? "#fcd34d" : "#64748b"
                                font.pixelSize: 11
                            }
                        }
                    }
                }
            }
        }

        // Stations List Area
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 16
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    text: root.selectedCategory
                    color: "#f8fafc"
                    font.pixelSize: 16
                    font.bold: true
                }

                Text {
                    text: root.filteredStations.length + " stations"
                    color: "#64748b"
                    font.pixelSize: 12
                }

                Item {
                    Layout.fillWidth: true
                }

                TextField {
                    id: filterField
                    objectName: "radioFilterField"
                    Layout.preferredWidth: 260
                    placeholderText: "Filter stations..."
                    selectByMouse: true
                    onTextChanged: root.filterText = text
                }
            }

            ListView {
                id: stationList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: root.filteredStations

                delegate: Rectangle {
                    required property var modelData
                    width: stationList.width - 8
                    height: 64
                    radius: 8
                    property bool isCurrent: radioService.currentStationName === modelData.name && radioService.isPlaying
                    color: isCurrent ? "#451a03" : (stHover.hovered ? "#1e293b" : "#111827")
                    border.color: isCurrent ? "#f59e0b" : "#1e293b"
                    border.width: 1

                    HoverHandler {
                        id: stHover
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: radioService.playStation(modelData)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 12

                        Rectangle {
                            width: 44
                            height: 44
                            radius: 6
                            color: "#78350f"
                            clip: true
                            Image {
                                anchors.fill: parent
                                source: (modelData.artworkUrl || "").length > 0 ? thumbnailCache.url(modelData.artworkUrl, "somafm:" + modelData.stationId) : ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                text: modelData.name || ""
                                color: isCurrent ? "#fcd34d" : "#f8fafc"
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: (modelData.description || "") + ((modelData.tags || "").length > 0 ? (" • " + modelData.tags) : "")
                                color: "#94a3b8"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        Button {
                            text: modelData.isFavorite ? "★" : "☆"
                            implicitWidth: 32
                            implicitHeight: 30
                            z: 2
                            ToolTip.visible: hovered
                            ToolTip.text: modelData.isFavorite ? "Remove from favourites" : "Add to favourites"
                            onClicked: radioService.toggleFavorite(modelData)
                        }
                    }
                }
            }
        }
    }
}
