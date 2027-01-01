import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "podcastsView"
    color: "#0f172a"
    radius: 12
    border.color: "#1e293b"
    border.width: 1
    clip: true

    property string mode: "feeds" // "feeds" | "discover"

    Dialog {
        id: addFeedDialog
        title: "Subscribe to Podcast RSS Feed"
        modal: true
        anchors.centerIn: parent
        width: 460
        standardButtons: Dialog.Ok | Dialog.Cancel

        ColumnLayout {
            width: parent.width
            spacing: 10

            Text {
                text: "Enter the podcast RSS/Atom feed URL:"
                color: "#cbd5e1"
                font.pixelSize: 12
            }

            TextField {
                id: rssUrlField
                Layout.fillWidth: true
                placeholderText: "https://example.com/feed.xml"
                selectByMouse: true
            }
        }

        onAccepted: {
            var u = rssUrlField.text.trim();
            if (u.length > 0) {
                podcastService.subscribeFeed(u, "rss");
                root.mode = "feeds";
                rssUrlField.text = "";
            }
        }
    }

    Menu {
        id: feedContextMenu
        property string targetFeedUrl: ""

        MenuItem {
            text: "↻  Refresh Feed"
            enabled: feedContextMenu.targetFeedUrl.length > 0
            onTriggered: podcastService.refreshFeed(feedContextMenu.targetFeedUrl)
        }
        MenuItem {
            text: "✕  Unsubscribe"
            enabled: feedContextMenu.targetFeedUrl.length > 0
            onTriggered: podcastService.unsubscribeFeed(feedContextMenu.targetFeedUrl)
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Left Sidebar (consistent pseudo-entry + subscribed feeds layout)
        Rectangle {
            Layout.preferredWidth: 270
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
                        text: "Podcasts"
                        color: "#10b981"
                        font.pixelSize: 18
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    Button {
                        text: "+ RSS"
                        implicitHeight: 28
                        leftPadding: 10
                        rightPadding: 10
                        onClicked: addFeedDialog.open()
                    }
                }

                // Pseudo entry: Discover
                Rectangle {
                    Layout.fillWidth: true
                    height: 44
                    radius: 8
                    property bool isSel: root.mode === "discover"
                    color: isSel ? "#064e3b" : (discoverHover.hovered ? "#1e293b" : "#111827")
                    border.color: isSel ? "#10b981" : "#1e293b"
                    border.width: 1

                    HoverHandler {
                        id: discoverHover
                    }

                    MouseArea {
                        objectName: "podcastsDiscoverBtn"
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.mode = "discover";
                            podcastService.exitPreview();
                            if ((podcastService.searchResults || []).length === 0) {
                                podcastService.searchItunes("technology");
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10

                        Rectangle {
                            width: 28
                            height: 28
                            radius: 6
                            color: "#065f46"
                            Text {
                                anchors.centerIn: parent
                                text: "⌕"
                                color: "#6ee7b7"
                                font.pixelSize: 15
                                font.bold: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Text {
                                text: "Discover"
                                color: "#f8fafc"
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Text {
                                text: "Explore & preview podcasts"
                                color: "#94a3b8"
                                font.pixelSize: 10
                            }
                        }
                    }
                }

                // Subtle separator between pseudo entries and subscriptions
                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: "#1e293b"
                }

                // Subscribed Feeds List
                ListView {
                    id: feedsList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    model: podcastService.feeds

                    delegate: Rectangle {
                        required property var modelData
                        width: feedsList.width
                        height: 52
                        radius: 8
                        color: (root.mode === "feeds" && !podcastService.isPreviewing && podcastService.selectedFeedUrl === modelData.feedUrl) ? "#064e3b" : (feedHover.hovered ? "#1e293b" : "transparent")
                        border.color: (root.mode === "feeds" && !podcastService.isPreviewing && podcastService.selectedFeedUrl === modelData.feedUrl) ? "#10b981" : "transparent"
                        border.width: 1

                        HoverHandler {
                            id: feedHover
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.mode = "feeds";
                                podcastService.selectFeed(modelData.feedUrl);
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 8

                            Rectangle {
                                width: 34
                                height: 34
                                radius: 6
                                color: "#065f46"
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: (modelData.artworkUrl || "").length > 0 ? thumbnailCache.url(modelData.artworkUrl, "pod:" + modelData.feedUrl) : ""
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    text: modelData.title || modelData.feedUrl
                                    color: "#f8fafc"
                                    font.pixelSize: 12
                                    font.bold: true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: modelData.author || ""
                                    color: "#94a3b8"
                                    font.pixelSize: 10
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    visible: text.length > 0
                                }
                            }

                            Button {
                                id: feedMenuBtn
                                text: "⋮"
                                implicitWidth: 24
                                implicitHeight: 24
                                z: 2
                                onClicked: {
                                    feedContextMenu.targetFeedUrl = modelData.feedUrl || "";
                                    feedContextMenu.popup(feedMenuBtn, 0, feedMenuBtn.height);
                                }
                            }
                        }
                    }
                }
            }
        }

        // Main Area
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 16
            spacing: 12

            // Preview Header (when exploring a podcast before subscribing)
            Rectangle {
                visible: podcastService.isPreviewing
                Layout.fillWidth: true
                implicitHeight: previewRow.implicitHeight + 20
                radius: 10
                color: "#111827"
                border.color: "#10b981"
                border.width: 1

                RowLayout {
                    id: previewRow
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 12

                    Button {
                        text: "← Back"
                        onClicked: {
                            podcastService.exitPreview();
                            root.mode = "discover";
                        }
                    }

                    Rectangle {
                        width: 44
                        height: 44
                        radius: 7
                        color: "#065f46"
                        clip: true
                        Image {
                            anchors.fill: parent
                            source: podcastService.previewFeedArt.length > 0 ? thumbnailCache.url(podcastService.previewFeedArt, "pod:" + podcastService.previewFeedUrl) : ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            text: podcastService.previewFeedTitle
                            color: "#f8fafc"
                            font.pixelSize: 14
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            text: (podcastService.previewFeedAuthor.length > 0 ? (podcastService.previewFeedAuthor + " • ") : "") + "Previewing before subscribing"
                            color: "#34d399"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Button {
                        readonly property bool subbed: podcastService.isFeedSubscribed(podcastService.previewFeedUrl)
                        text: subbed ? "✓ Subscribed" : "+ Subscribe"
                        enabled: !subbed
                        onClicked: {
                            podcastService.subscribeFeed(podcastService.previewFeedUrl, "itunes");
                            root.mode = "feeds";
                        }
                    }
                }
            }

            // Discover Search Bar
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                visible: root.mode === "discover" && !podcastService.isPreviewing

                TextField {
                    id: itunesSearchField
                    objectName: "podcastsSearchField"
                    Layout.fillWidth: true
                    placeholderText: "Search podcasts..."
                    selectByMouse: true
                    onAccepted: podcastService.searchItunes(text)
                }

                Button {
                    text: "Search"
                    enabled: !podcastService.loading && itunesSearchField.text.trim().length > 0
                    onClicked: podcastService.searchItunes(itunesSearchField.text)
                }
            }

            // Episodes List (used for both subscribed feeds AND previewing!)
            ListView {
                id: episodesList
                visible: (root.mode === "feeds" || podcastService.isPreviewing)
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: podcastService.episodes

                delegate: Rectangle {
                    required property var modelData
                    width: episodesList.width - 8
                    height: 64
                    radius: 8
                    property bool isCurrent: podcastService.currentEpisodeTitle === modelData.title && podcastService.isPlaying
                    color: isCurrent ? "#064e3b" : (epHover.hovered ? "#1e293b" : "#111827")
                    border.color: isCurrent ? "#10b981" : "#1e293b"
                    border.width: 1

                    HoverHandler {
                        id: epHover
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: podcastService.playEpisode(modelData)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: modelData.title || ""
                                color: isCurrent ? "#6ee7b7" : (modelData.played ? "#64748b" : "#f8fafc")
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: (modelData.publishedLabel || "") + (modelData.durationSecs > 0 ? (" • " + Math.round(modelData.durationSecs / 60) + "m") : "") + ((modelData.positionSecs || 0) > 5 && !modelData.played ? (" • " + Math.round(modelData.positionSecs / 60) + "m played") : "")
                                color: "#94a3b8"
                                font.pixelSize: 11
                            }
                        }

                        Button {
                            visible: !podcastService.isPreviewing
                            text: modelData.played ? "✓" : "○"
                            implicitWidth: 30
                            implicitHeight: 28
                            z: 2
                            ToolTip.visible: hovered
                            ToolTip.text: modelData.played ? "Mark unplayed" : "Mark played"
                            onClicked: podcastService.togglePlayed(modelData.feedUrl, modelData.guid, !modelData.played)
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 3
                        radius: 1.5
                        color: "transparent"
                        visible: (modelData.positionSecs || 0) > 1 && (modelData.durationSecs || 0) > 0
                        Rectangle {
                            height: parent.height
                            width: Math.min(parent.width, parent.width * Math.max(0, Math.min(1, (modelData.positionSecs || 0) / Math.max(1, modelData.durationSecs || 1))))
                            radius: 1.5
                            color: "#10b981"
                        }
                    }
                }
            }

            // Discover Results List (click card to preview episodes & play before subscribing)
            ListView {
                id: searchList
                visible: root.mode === "discover" && !podcastService.isPreviewing
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: podcastService.searchResults

                delegate: Rectangle {
                    required property var modelData
                    readonly property bool subbed: podcastService.isFeedSubscribed(modelData.feedUrl)
                    width: searchList.width - 8
                    height: 64
                    radius: 8
                    color: srHover.hovered ? "#1e293b" : "#111827"
                    border.color: "#1e293b"
                    border.width: 1

                    HoverHandler {
                        id: srHover
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: podcastService.previewFeed(modelData.feedUrl, modelData.title || "", modelData.author || "", modelData.artworkUrl || "")
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        Rectangle {
                            width: 42
                            height: 42
                            radius: 6
                            color: "#065f46"
                            clip: true
                            Image {
                                anchors.fill: parent
                                source: (modelData.artworkUrl || "").length > 0 ? thumbnailCache.url(modelData.artworkUrl, "pod:" + modelData.feedUrl) : ""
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
                                text: (modelData.author || "") + ((modelData.genre || "").length > 0 ? (" • " + modelData.genre) : "")
                                color: "#94a3b8"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        Button {
                            text: subbed ? "✓ Subscribed" : "+ Subscribe"
                            enabled: !subbed
                            z: 2
                            onClicked: {
                                podcastService.subscribeFeed(modelData.feedUrl, "itunes");
                                root.mode = "feeds";
                            }
                        }
                    }
                }
            }
        }
    }
}
