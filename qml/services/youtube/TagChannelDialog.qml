import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 440
    implicitHeight: Math.max(480, contentCol.implicitHeight + 32)
    standardButtons: Dialog.NoButton
    padding: 0

    property string channelId: ""
    property string channelTitle: ""
    property var currentTags: []
    property bool excludeFromLatest: false

    function openForChannel(id, title, tags, excluded) {
        channelId = id;
        channelTitle = title || id;
        currentTags = tags ? tags.slice() : [];
        excludeFromLatest = excluded === true;
        excludeCheckBox.checked = excludeFromLatest;
        newTagField.text = "";
        open();
        newTagField.forceActiveFocus();
    }

    function addTagsFromInput() {
        var raw = newTagField.text.trim();
        if (raw.length === 0)
            return;
        var parts = raw.split(",");
        var updated = currentTags.slice();
        for (var i = 0; i < parts.length; i++) {
            var t = parts[i].trim();
            if (t.length === 0)
                continue;
            var exists = false;
            for (var j = 0; j < updated.length; j++) {
                if (updated[j].toLowerCase() === t.toLowerCase()) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                updated.push(t);
            }
        }
        currentTags = updated;
        newTagField.text = "";
    }

    function toggleExistingTag(tag) {
        var updated = [];
        var found = false;
        for (var i = 0; i < currentTags.length; i++) {
            if (currentTags[i].toLowerCase() === tag.toLowerCase()) {
                found = true;
            } else {
                updated.push(currentTags[i]);
            }
        }
        if (!found) {
            updated.push(tag);
        }
        currentTags = updated;
    }

    background: Rectangle {
        color: "#0f172a"
        border.color: "#334155"
        border.width: 1
        radius: 12
    }

    ColumnLayout {
        id: contentCol
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "Channel Settings"
                    color: "#f8fafc"
                    font.pixelSize: 16
                    font.bold: true
                }
                Text {
                    text: dialog.channelTitle
                    color: "#94a3b8"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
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

        // Refetch channel name & thumbnail
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "Name & Thumbnail"
                color: "#cbd5e1"
                font.pixelSize: 12
                Layout.fillWidth: true
            }
            Button {
                text: "↻ Fetch Name & Thumbnail"
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    border.color: "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.fetchChannelThumbnail(dialog.channelId)
            }
        }

        // Exclude from "Latest from Followed" option
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: excludeCheckBox.implicitHeight + 12
            radius: 8
            color: "#111827"
            border.color: "#1e293b"
            border.width: 1

            CheckBox {
                id: excludeCheckBox
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                checked: dialog.excludeFromLatest
                text: "Exclude from \"Latest from Followed\""
                onToggled: dialog.excludeFromLatest = checked
                contentItem: Text {
                    leftPadding: excludeCheckBox.indicator.width + excludeCheckBox.spacing
                    text: excludeCheckBox.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    verticalAlignment: Text.AlignVCenter
                }
                indicator: Rectangle {
                    implicitWidth: 18
                    implicitHeight: 18
                    x: excludeCheckBox.leftPadding
                    y: parent.height / 2 - height / 2
                    radius: 4
                    color: excludeCheckBox.checked ? "#3b82f6" : "#1e293b"
                    border.color: excludeCheckBox.checked ? "#60a5fa" : "#475569"
                    border.width: 1
                    Text {
                        anchors.centerIn: parent
                        text: "✓"
                        color: "#ffffff"
                        font.pixelSize: 12
                        font.bold: true
                        visible: excludeCheckBox.checked
                    }
                }
            }
        }

        // Current tags chips
        Text {
            text: "Assigned Tags"
            color: "#cbd5e1"
            font.pixelSize: 12
            font.bold: true
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(46, tagsFlow.implicitHeight + 16)
            color: "#111827"
            border.color: "#1e293b"
            border.width: 1
            radius: 8

            Text {
                anchors.centerIn: parent
                visible: dialog.currentTags.length === 0
                text: "No tags yet. Add one below."
                color: "#64748b"
                font.pixelSize: 12
            }

            Flow {
                id: tagsFlow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6

                Repeater {
                    model: dialog.currentTags
                    delegate: Rectangle {
                        height: 24
                        implicitWidth: chipRow.implicitWidth + 14
                        radius: 12
                        color: "#1e3a8a"
                        border.color: "#3b82f6"
                        border.width: 1

                        RowLayout {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 4
                            Text {
                                text: modelData
                                color: "#e0f2fe"
                                font.pixelSize: 11
                            }
                            Text {
                                text: "×"
                                color: "#93c5fd"
                                font.pixelSize: 12
                                font.bold: true
                                MouseArea {
                                    anchors.fill: parent
                                    anchors.margins: -3
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: dialog.toggleExistingTag(modelData)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Input row to add new tag(s)
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            TextField {
                id: newTagField
                Layout.fillWidth: true
                placeholderText: "Add tag(s), comma-separated (e.g. Tech, Music)"
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                font.pixelSize: 12
                background: Rectangle {
                    color: "#1e293b"
                    border.color: newTagField.activeFocus ? "#3b82f6" : "#334155"
                    border.width: 1
                    radius: 8
                }
                onAccepted: dialog.addTagsFromInput()
            }

            Button {
                text: "Add"
                implicitHeight: 34
                leftPadding: 12
                rightPadding: 12
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    border.color: "#475569"
                    border.width: 1
                    radius: 8
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: dialog.addTagsFromInput()
            }
        }

        // Quick pick existing tags
        ColumnLayout {
            Layout.fillWidth: true
            visible: playerController.allTags.length > 0
            spacing: 6

            Text {
                text: "Existing Tags (click to toggle)"
                color: "#94a3b8"
                font.pixelSize: 11
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: playerController.allTags
                    delegate: Rectangle {
                        property bool isAssigned: {
                            for (var i = 0; i < dialog.currentTags.length; i++) {
                                if (dialog.currentTags[i].toLowerCase() === modelData.toLowerCase()) {
                                    return true;
                                }
                            }
                            return false;
                        }
                        height: 22
                        implicitWidth: pickTxt.implicitWidth + 14
                        radius: 11
                        color: isAssigned ? "#1e3a8a" : "#1e293b"
                        border.color: isAssigned ? "#3b82f6" : "#334155"
                        border.width: 1

                        Text {
                            id: pickTxt
                            anchors.centerIn: parent
                            text: modelData
                            color: isAssigned ? "#93c5fd" : "#cbd5e1"
                            font.pixelSize: 11
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dialog.toggleExistingTag(modelData)
                        }
                    }
                }
            }
        }

        Item {
            Layout.fillHeight: true
        }

        // Footer buttons
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Button {
                text: "Unfollow"
                implicitHeight: 34
                leftPadding: 12
                rightPadding: 12
                background: Rectangle {
                    color: parent.hovered ? "#7f1d1d" : "transparent"
                    border.color: "#7f1d1d"
                    border.width: 1
                    radius: 8
                }
                contentItem: Text {
                    text: parent.text
                    color: "#fca5a5"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    playerController.unfollowChannel(dialog.channelId);
                    dialog.close();
                }
            }

            Item {
                Layout.fillWidth: true
            }

            Button {
                text: "Cancel"
                implicitHeight: 34
                leftPadding: 14
                rightPadding: 14
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    radius: 8
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: dialog.close()
            }

            Button {
                text: "Save"
                implicitHeight: 34
                leftPadding: 14
                rightPadding: 14
                background: Rectangle {
                    color: parent.hovered ? "#2563eb" : "#3b82f6"
                    radius: 8
                }
                contentItem: Text {
                    text: parent.text
                    color: "#ffffff"
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    dialog.addTagsFromInput();
                    playerController.setChannelTags(dialog.channelId, dialog.currentTags);
                    playerController.setChannelExcludeFromLatest(dialog.channelId, dialog.excludeFromLatest);
                    dialog.close();
                }
            }
        }
    }
}
