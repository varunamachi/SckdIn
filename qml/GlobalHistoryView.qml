import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#020617"
    radius: 12

    property string serviceFilter: "all" // "all" | "youtube" | "difm" | "localaudio"
    property string searchQuery: ""

    signal playItemRequested(var item)

    function relativeTime(epochSec) {
        if (!epochSec || epochSec <= 0) return "";
        var diff = Math.max(0, Math.floor(Date.now() / 1000) - epochSec);
        if (diff < 60) return "Just now";
        if (diff < 3600) return Math.floor(diff / 60) + "m ago";
        if (diff < 86400) return Math.floor(diff / 3600) + "h ago";
        if (diff < 86400 * 7) return Math.floor(diff / 86400) + "d ago";
        var d = new Date(epochSec * 1000);
        return d.toLocaleDateString();
    }

    function serviceLabel(sid) {
        if (sid === "youtube") return "YouTube";
        if (sid === "difm") return "AudioAddict";
        if (sid === "localaudio") return "Local Audio";
        return sid || "";
    }

    function serviceColor(sid) {
        if (sid === "youtube") return "#ef4444";
        if (sid === "difm") return "#2dd4bf";
        if (sid === "localaudio") return "#a78bfa";
        return "#94a3b8";
    }

    function filteredItems() {
        var src = globalHistory.items || [];
        var q = root.searchQuery.trim().toLowerCase();
        var out = [];
        for (var i = 0; i < src.length; i++) {
            var it = src[i];
            if (root.serviceFilter !== "all" && it.serviceId !== root.serviceFilter) continue;
            if (q.length > 0) {
                var hay = ((it.title || "") + " " + (it.subtitle || "")).toLowerCase();
                if (hay.indexOf(q) === -1) continue;
            }
            out.push(it);
        }
        return out;
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        // Header bar
        Rectangle {
            Layout.fillWidth: true
            height: 54
            radius: 12
            color: "#0f172a"
            border.color: "#1e293b"
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10

                Text {
                    text: "◷"
                    color: "#38bdf8"
                    font.pixelSize: 18
                    font.bold: true
                }

                ColumnLayout {
                    spacing: 1
                    Text {
                        text: "Recently Played"
                        color: "#f8fafc"
                        font.pixelSize: 14
                        font.bold: true
                    }
                    Text {
                        text: "Last 30 days • " + root.filteredItems().length + " item" + (root.filteredItems().length === 1 ? "" : "s")
                        color: "#64748b"
                        font.pixelSize: 10
                    }
                }

                Item { Layout.fillWidth: true }

                // Service filter chips
                Repeater {
                    model: [
                        { id: "all", label: "All" },
                        { id: "youtube", label: "YouTube" },
                        { id: "difm", label: "AudioAddict" },
                        { id: "localaudio", label: "Local Audio" }
                    ]
                    delegate: Button {
                        text: modelData.label
                        implicitHeight: 28
                        leftPadding: 10
                        rightPadding: 10
                        background: Rectangle {
                            radius: 14
                            property bool active: root.serviceFilter === modelData.id
                            color: active ? "#0c4a6e" : (parent.hovered ? "#1e293b" : "transparent")
                            border.color: active ? "#38bdf8" : "#334155"
                            border.width: 1
                        }
                        contentItem: Text {
                            text: parent.text
                            color: root.serviceFilter === modelData.id ? "#e0f2fe" : "#94a3b8"
                            font.pixelSize: 11
                            font.bold: root.serviceFilter === modelData.id
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: root.serviceFilter = modelData.id
                    }
                }

                TextField {
                    id: histSearch
                    Layout.preferredWidth: 200
                    implicitHeight: 30
                    placeholderText: "Filter history..."
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: histSearch.activeFocus ? "#38bdf8" : "#334155"
                        border.width: 1
                        radius: 6
                    }
                    onTextChanged: root.searchQuery = text
                }

                Button {
                    text: "Clear All"
                    enabled: globalHistory.count > 0
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    background: Rectangle {
                        color: parent.hovered ? "#7f1d1d" : "#1e293b"
                        border.color: "#7f1d1d"
                        border.width: 1
                        radius: 6
                        opacity: parent.enabled ? 1 : 0.4
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#fca5a5"
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: globalHistory.clearAll()
                }
            }
        }

        // List container
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 12
            color: "#0f172a"
            border.color: "#1e293b"
            border.width: 1

            Text {
                anchors.centerIn: parent
                visible: root.filteredItems().length === 0
                text: "No recently played items yet."
                color: "#64748b"
                font.pixelSize: 13
            }

            ListView {
                id: histList
                anchors.fill: parent
                anchors.margins: 10
                clip: true
                spacing: 5
                rightMargin: 12
                model: root.filteredItems()
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 4000
                maximumFlickVelocity: 6000
                WheelHandler {
                    target: histList
                    onWheel: function(event) {
                        var maxY = Math.max(0, histList.contentHeight - histList.height);
                        histList.contentY = Math.max(0, Math.min(maxY, histList.contentY - event.angleDelta.y * 2.2));
                        event.accepted = true;
                    }
                }
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                    implicitWidth: 7
                    width: 7
                    padding: 0
                    background: Rectangle { color: "transparent" }
                    contentItem: Rectangle {
                        implicitWidth: 7
                        radius: 3
                        color: parent.pressed ? "#38bdf8" : (parent.hovered ? "#64748b" : "#475569")
                    }
                }

                delegate: Rectangle {
                    width: Math.max(0, histList.width - 14)
                    height: 58
                    radius: 8
                    color: rowMouse.containsMouse ? "#1e293b" : "#111827"
                    border.color: rowMouse.containsMouse ? root.serviceColor(modelData.serviceId) : "#1e293b"
                    border.width: 1

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.playItemRequested(modelData)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 10

                        // Thumbnail
                        Rectangle {
                            Layout.preferredWidth: 56
                            Layout.preferredHeight: 42
                            radius: 6
                            color: "#020617"
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: modelData.thumbnailUrl || ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: !(modelData.thumbnailUrl && modelData.thumbnailUrl.length > 0)
                                text: modelData.serviceId === "youtube" ? "▶" : (modelData.serviceId === "difm" ? "◎" : "♫")
                                color: root.serviceColor(modelData.serviceId)
                                font.pixelSize: 16
                            }
                        }

                        // Title & Subtitle
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: modelData.title || modelData.itemKey || ""
                                color: "#f8fafc"
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: modelData.subtitle || ""
                                visible: text.length > 0
                                color: "#94a3b8"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        // Service pill
                        Rectangle {
                            implicitHeight: 20
                            implicitWidth: svcTxt.implicitWidth + 12
                            radius: 10
                            color: "#0f172a"
                            border.color: root.serviceColor(modelData.serviceId)
                            border.width: 1
                            Text {
                                id: svcTxt
                                anchors.centerIn: parent
                                text: root.serviceLabel(modelData.serviceId)
                                color: root.serviceColor(modelData.serviceId)
                                font.pixelSize: 10
                                font.bold: true
                            }
                        }

                        // Relative timestamp
                        Text {
                            Layout.preferredWidth: 74
                            text: root.relativeTime(modelData.playedAt)
                            color: "#64748b"
                            font.pixelSize: 10
                            horizontalAlignment: Text.AlignRight
                        }

                        // Remove entry
                        Button {
                            text: "×"
                            implicitWidth: 26
                            implicitHeight: 26
                            background: Rectangle { color: parent.hovered ? "#7f1d1d" : "transparent"; radius: 5 }
                            contentItem: Text {
                                text: "×"
                                color: parent.hovered ? "#fecaca" : "#64748b"
                                font.pixelSize: 14
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: globalHistory.removeItem(modelData.serviceId, modelData.itemKey)
                        }
                    }
                }
            }
        }
    }
}
