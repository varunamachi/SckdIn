import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "globalHistoryView"
    color: "#020617"
    radius: 12

    signal playItemRequested(var item)

    function relativeTime(epochSec) {
        if (!epochSec || epochSec <= 0)
            return "";
        var diff = Math.max(0, Math.floor(Date.now() / 1000) - epochSec);
        if (diff < 60)
            return "Just now";
        if (diff < 3600)
            return Math.floor(diff / 60) + "m ago";
        if (diff < 86400)
            return Math.floor(diff / 3600) + "h ago";
        if (diff < 86400 * 7)
            return Math.floor(diff / 86400) + "d ago";
        var d = new Date(epochSec * 1000);
        return d.toLocaleDateString();
    }

    function serviceLabel(sid) {
        if (sid === "youtube")
            return "YouTube";
        if (sid === "difm")
            return "AudioAddict";
        if (sid === "localaudio")
            return "Local Audio";
        return sid || "";
    }

    function serviceColor(sid) {
        if (sid === "youtube")
            return "#ef4444";
        if (sid === "difm")
            return "#2dd4bf";
        if (sid === "localaudio")
            return "#a78bfa";
        return "#94a3b8";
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
                        objectName: "historyCountLabel"
                        text: "Last 30 days • " + globalHistory.filteredModel.count + " item" + (globalHistory.filteredModel.count === 1 ? "" : "s")
                        color: "#64748b"
                        font.pixelSize: 10
                    }
                }

                Item {
                    Layout.fillWidth: true
                }

                // Service filter chips
                Repeater {
                    model: [
                        {
                            id: "all",
                            label: "All"
                        },
                        {
                            id: "youtube",
                            label: "YouTube"
                        },
                        {
                            id: "difm",
                            label: "AudioAddict"
                        },
                        {
                            id: "localaudio",
                            label: "Local Audio"
                        }
                    ]
                    delegate: Button {
                        objectName: "filterBtn_" + modelData.id
                        text: modelData.label
                        implicitHeight: 28
                        leftPadding: 10
                        rightPadding: 10
                        background: Rectangle {
                            radius: 14
                            property bool active: globalHistory.filteredModel.serviceFilter === modelData.id
                            color: active ? "#0c4a6e" : (parent.hovered ? "#1e293b" : "transparent")
                            border.color: active ? "#38bdf8" : "#334155"
                            border.width: 1
                        }
                        contentItem: Text {
                            text: parent.text
                            color: globalHistory.filteredModel.serviceFilter === modelData.id ? "#e0f2fe" : "#94a3b8"
                            font.pixelSize: 11
                            font.bold: globalHistory.filteredModel.serviceFilter === modelData.id
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: globalHistory.filteredModel.serviceFilter = modelData.id
                    }
                }

                TextField {
                    id: histSearch
                    objectName: "historySearchField"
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
                    onTextChanged: globalHistory.filteredModel.searchQuery = text
                }

                Button {
                    objectName: "clearHistoryBtn"
                    text: "Clear All"
                    enabled: globalHistory.count > 0
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    background: Rectangle {
                        color: parent.hovered ? "#991b1b" : "#7f1d1d"
                        border.color: "#ef4444"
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
                objectName: "emptyHistoryLabel"
                anchors.centerIn: parent
                visible: globalHistory.filteredModel.count === 0
                text: "No recently played items yet."
                color: "#64748b"
                font.pixelSize: 13
            }

            ListView {
                id: histList
                objectName: "historyListView"
                anchors.fill: parent
                anchors.margins: 10
                clip: true
                spacing: 5
                rightMargin: 12
                model: globalHistory.filteredModel
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 4000
                maximumFlickVelocity: 6000
                WheelHandler {
                    target: histList
                    onWheel: function (event) {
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
                    background: Rectangle {
                        color: "transparent"
                    }
                    contentItem: Rectangle {
                        implicitWidth: 7
                        radius: 3
                        color: parent.pressed ? "#38bdf8" : (parent.hovered ? "#64748b" : "#475569")
                    }
                }

                delegate: Rectangle {
                    objectName: "historyRow_" + index
                    width: Math.max(0, histList.width - 14)
                    height: 58
                    radius: 8
                    color: rowMouse.containsMouse ? "#1e293b" : "#111827"
                    border.color: rowMouse.containsMouse ? root.serviceColor(model.serviceId) : "#1e293b"
                    border.width: 1

                    MouseArea {
                        id: rowMouse
                        objectName: "historyRowMouse_" + index
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.playItemRequested(globalHistory.filteredModel.get(index))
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
                                source: model.thumbnailUrl || ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: !(model.thumbnailUrl && model.thumbnailUrl.length > 0)
                                text: model.serviceId === "youtube" ? "▶" : (model.serviceId === "difm" ? "◎" : "♫")
                                color: root.serviceColor(model.serviceId)
                                font.pixelSize: 16
                            }
                        }

                        // Title & Subtitle
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: model.title || model.itemKey || ""
                                color: "#f8fafc"
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: model.subtitle || ""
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
                            border.color: root.serviceColor(model.serviceId)
                            border.width: 1
                            Text {
                                id: svcTxt
                                anchors.centerIn: parent
                                text: root.serviceLabel(model.serviceId)
                                color: root.serviceColor(model.serviceId)
                                font.pixelSize: 10
                                font.bold: true
                            }
                        }

                        // Relative timestamp
                        Text {
                            Layout.preferredWidth: 74
                            text: root.relativeTime(model.playedAt)
                            color: "#64748b"
                            font.pixelSize: 10
                            horizontalAlignment: Text.AlignRight
                        }

                        // Remove entry
                        Button {
                            objectName: "removeHistoryBtn_" + index
                            text: "×"
                            implicitWidth: 26
                            implicitHeight: 26
                            background: Rectangle {
                                color: parent.hovered ? "#7f1d1d" : "transparent"
                                radius: 5
                            }
                            contentItem: Text {
                                text: "×"
                                color: parent.hovered ? "#fecaca" : "#64748b"
                                font.pixelSize: 14
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: globalHistory.removeItem(model.serviceId, model.itemKey)
                        }
                    }
                }
            }
        }
    }
}
