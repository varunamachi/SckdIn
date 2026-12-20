import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    title: "Add Followed Channel"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 540
    height: 620
    standardButtons: Dialog.NoButton
    padding: 0

    property var selectedTags: []

    function parsedInitialTags() {
        var result = selectedTags.slice();
        var raw = tagInput.text.trim();
        if (raw.length > 0) {
            var parts = raw.split(",");
            for (var i = 0; i < parts.length; i++) {
                var t = parts[i].trim();
                if (t.length === 0) continue;
                var exists = false;
                for (var j = 0; j < result.length; j++) {
                    if (result[j].toLowerCase() === t.toLowerCase()) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) result.push(t);
            }
        }
        return result;
    }

    function toggleTag(tag) {
        var updated = [];
        var found = false;
        for (var i = 0; i < selectedTags.length; i++) {
            if (selectedTags[i].toLowerCase() === tag.toLowerCase()) {
                found = true;
            } else {
                updated.push(selectedTags[i]);
            }
        }
        if (!found) updated.push(tag);
        selectedTags = updated;
    }

    background: Rectangle {
        color: "#0f172a"
        border.color: "#334155"
        border.width: 1
        radius: 12
    }

    onOpened: {
        searchField.forceActiveFocus();
    }

    onClosed: {
        searchField.text = "";
        tagInput.text = "";
        selectedTags = [];
        playerController.clearChannelSearch();
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        // Header
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Search & Follow Channels"
                color: "#f8fafc"
                font.pixelSize: 16
                font.bold: true
                Layout.fillWidth: true
            }
            Button {
                text: "✕"
                implicitWidth: 28
                implicitHeight: 28
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "transparent"
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: "#94a3b8"
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: dialog.close()
            }
        }

        // Search input row
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            TextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: "Search channel name, or paste link / @handle / UC... ID"
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                font.pixelSize: 13
                background: Rectangle {
                    color: "#1e293b"
                    border.color: searchField.activeFocus ? "#3b82f6" : "#334155"
                    border.width: 1
                    radius: 8
                }
                onAccepted: {
                    if (text.trim().length > 0) {
                        playerController.searchChannels(text);
                    }
                }
            }

            Button {
                text: playerController.channelSearchLoading ? "Searching..." : "Search"
                enabled: !playerController.channelSearchLoading && searchField.text.trim().length > 0
                implicitHeight: 36
                leftPadding: 14
                rightPadding: 14
                background: Rectangle {
                    color: parent.enabled ? (parent.hovered ? "#2563eb" : "#3b82f6") : "#1e293b"
                    radius: 8
                }
                contentItem: Text {
                    text: parent.text
                    color: parent.enabled ? "#ffffff" : "#64748b"
                    font.pixelSize: 13
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.searchChannels(searchField.text)
            }
        }

        // Optional initial tags for newly followed channels
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: "Tags (optional):"
                    color: "#94a3b8"
                    font.pixelSize: 11
                }
                TextField {
                    id: tagInput
                    Layout.fillWidth: true
                    placeholderText: "e.g. Tech, Music (comma-separated)"
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    implicitHeight: 30
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: tagInput.activeFocus ? "#3b82f6" : "#334155"
                        border.width: 1
                        radius: 6
                    }
                    onAccepted: {
                        var tags = dialog.parsedInitialTags();
                        dialog.selectedTags = tags;
                        tagInput.text = "";
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                visible: playerController.allTags.length > 0
                spacing: 5

                Repeater {
                    model: playerController.allTags
                    delegate: Rectangle {
                        property bool isPicked: {
                            for (var i = 0; i < dialog.selectedTags.length; i++) {
                                if (dialog.selectedTags[i].toLowerCase() === modelData.toLowerCase()) return true;
                            }
                            return false;
                        }
                        height: 22
                        implicitWidth: tChip.implicitWidth + 12
                        radius: 11
                        color: isPicked ? "#1e3a8a" : "#1e293b"
                        border.color: isPicked ? "#3b82f6" : "#334155"
                        border.width: 1
                        Text {
                            id: tChip
                            anchors.centerIn: parent
                            text: modelData
                            color: isPicked ? "#93c5fd" : "#cbd5e1"
                            font.pixelSize: 10
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dialog.toggleTag(modelData)
                        }
                    }
                }
            }
        }

        // Status / Empty state
        Text {
            visible: playerController.channelSearchLoading
            text: "Searching YouTube channels..."
            color: "#38bdf8"
            font.pixelSize: 12
        }

        Text {
            visible: !playerController.channelSearchLoading && playerController.channelSearchResults.length === 0
            text: searchField.text.trim().length > 0
                  ? "Press Search to find YouTube channels."
                  : "Type a channel name or ID above to search."
            color: "#64748b"
            font.pixelSize: 12
            Layout.fillWidth: true
        }

        // Results list
        ListView {
            id: resultsList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: playerController.channelSearchResults

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                width: 8
            }

            delegate: Rectangle {
                width: resultsList.width - 10
                height: 60
                radius: 8
                color: "#111827"
                border.color: "#1e293b"
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 10

                    Rectangle {
                        width: 40
                        height: 40
                        radius: 20
                        color: "#334155"
                        clip: true

                        Text {
                            anchors.centerIn: parent
                            text: modelData.title ? modelData.title.charAt(0).toUpperCase() : "?"
                            color: "#f8fafc"
                            font.bold: true
                            font.pixelSize: 15
                            visible: resAvatar.status !== Image.Ready
                        }

                        Image {
                            id: resAvatar
                            anchors.fill: parent
                            source: thumbnailCache.url(modelData.avatar || "")
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: modelData.title || ""
                            color: "#f8fafc"
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: modelData.subscribers || modelData.id || ""
                            color: "#94a3b8"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Button {
                        property bool followed: modelData.isFollowed === true
                        text: followed ? "Followed ✓" : "+ Follow"
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        background: Rectangle {
                            color: parent.followed
                                   ? (parent.hovered ? "#7f1d1d" : "#065f46")
                                   : (parent.hovered ? "#2563eb" : "#1e3a8a")
                            border.color: parent.followed
                                          ? (parent.hovered ? "#ef4444" : "#10b981")
                                          : "#3b82f6"
                            border.width: 1
                            radius: 6
                        }
                        contentItem: Text {
                            text: parent.followed && parent.hovered ? "Unfollow" : parent.text
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: {
                            if (followed) {
                                playerController.unfollowChannel(modelData.id);
                            } else {
                                var initTags = dialog.parsedInitialTags();
                                dialog.selectedTags = initTags;
                                tagInput.text = "";
                                playerController.followChannelWithTags(modelData, initTags);
                            }
                        }
                    }
                }
            }
        }
    }
}
