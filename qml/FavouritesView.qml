import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * Top-level Favourites pseudo-service (no configuration page).
 * Left sidebar lists Service Groups; right pane shows a section for each service
 * (YouTube favourite videos, each AudioAddict station's followed channels, and
 * AudioAddict liked tracks).
 */
RowLayout {
    id: root
    spacing: 12

    property string selectedGroupId: "all" // "all", "youtube", "audioaddict"
    signal openYouTubeVideoRequested(string videoId)
    signal openAudioAddictStationRequested(string stationKey)

    Component.onCompleted: {
        audioAddictService.fetchMissingFollowedNetworks();
    }

    // Left Sidebar: Service Groups
    Rectangle {
        Layout.preferredWidth: 210
        Layout.fillHeight: true
        radius: 12
        color: "#0f172a"
        border.color: "#1e293b"
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Layout.bottomMargin: 6
                Text { text: "★"; color: "#facc15"; font.pixelSize: 16 }
                Text {
                    text: "Favourites"
                    color: "#f8fafc"
                    font.pixelSize: 16
                    font.bold: true
                }
            }

            Text {
                text: "SERVICE GROUPS"
                color: "#64748b"
                font.pixelSize: 10
                font.bold: true
                Layout.leftMargin: 6
                Layout.bottomMargin: 2
            }

            // "All" entry
            Rectangle {
                id: allGroupItem
                Layout.fillWidth: true
                height: 36
                radius: 8
                property bool isActive: root.selectedGroupId === "all"
                color: allGroupItem.isActive ? "#422006" : (allGrpMouse.containsMouse ? "#1e293b" : "transparent")
                border.color: allGroupItem.isActive ? "#eab308" : "transparent"
                border.width: allGroupItem.isActive ? 1 : 0

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    Text { text: "★"; color: "#facc15"; font.pixelSize: 13 }
                    Text {
                        text: "All"
                        color: allGroupItem.isActive ? "#fef08a" : "#e2e8f0"
                        font.pixelSize: 13
                        font.bold: allGroupItem.isActive
                        Layout.fillWidth: true
                    }
                    Text {
                        text: playerController.favoriteVideosCount + audioAddictService.totalFavoritesCount + audioAddictService.likedTracksCount
                        color: allGroupItem.isActive ? "#fde047" : "#94a3b8"
                        font.pixelSize: 11
                    }
                }

                MouseArea {
                    id: allGrpMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.selectedGroupId = "all"
                }
            }

            // Dynamic Service Groups from ServiceRegistry
            Repeater {
                model: serviceRegistry.serviceGroups
                delegate: Rectangle {
                    id: grpNavItem
                    Layout.fillWidth: true
                    height: 36
                    radius: 8
                    property bool isActive: root.selectedGroupId === modelData.id
                    property int grpCount: {
                        if (modelData.id === "youtube") return playerController.favoriteVideosCount;
                        if (modelData.id === "audioaddict") return audioAddictService.totalFavoritesCount + audioAddictService.likedTracksCount;
                        return 0;
                    }
                    color: grpNavItem.isActive ? "#1e293b" : (grpMouse.containsMouse ? "#1e293b" : "transparent")
                    border.color: grpNavItem.isActive ? (modelData.accentColor || "#38bdf8") : "transparent"
                    border.width: grpNavItem.isActive ? 1 : 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8
                        Text {
                            text: modelData.iconText || "•"
                            color: modelData.accentColor || "#e2e8f0"
                            font.pixelSize: 14
                            font.bold: true
                        }
                        Text {
                            text: modelData.name || ""
                            color: grpNavItem.isActive ? "#f8fafc" : "#cbd5e1"
                            font.pixelSize: 13
                            font.bold: grpNavItem.isActive
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            text: grpNavItem.grpCount
                            color: "#94a3b8"
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        id: grpMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectedGroupId = modelData.id
                    }
                }
            }

            Item { Layout.fillHeight: true }
        }
    }

    // Main Area: Sections per Service
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        radius: 12
        color: "#0f172a"
        border.color: "#1e293b"
        border.width: 1
        clip: true

        ScrollView {
            id: favScroll
            anchors.fill: parent
            anchors.margins: 18
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: Math.max(0, favScroll.availableWidth - 10)
                spacing: 22

                // ======== YouTube Favourite Videos Section ========
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    visible: (root.selectedGroupId === "all" || root.selectedGroupId === "youtube")

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            radius: 6
                            color: "#450a0a"
                            border.color: "#dc2626"
                            border.width: 1
                            Text { anchors.centerIn: parent; text: "▶"; color: "#f87171"; font.pixelSize: 12 }
                        }
                        Text {
                            text: "YouTube Videos"
                            color: "#f8fafc"
                            font.pixelSize: 16
                            font.bold: true
                        }
                        Text {
                            text: "(" + playerController.favoriteVideosCount + ")"
                            color: "#94a3b8"
                            font.pixelSize: 12
                        }
                        Rectangle { Layout.fillWidth: true; height: 1; color: "#1e293b" }
                    }

                    Text {
                        visible: playerController.favoriteVideos.length === 0
                        text: "No favourite YouTube videos yet. Click ☆ on any video to save it here."
                        color: "#64748b"
                        font.pixelSize: 12
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        visible: playerController.favoriteVideos.length > 0
                        columns: Math.max(1, Math.floor((favScroll.availableWidth - 16) / 300))
                        columnSpacing: 10
                        rowSpacing: 10

                        Repeater {
                            model: playerController.favoriteVideos
                            delegate: Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 82
                                radius: 10
                                color: ytFavMouse.containsMouse || ytUnstarBtn.hovered ? "#1e293b" : "#111827"
                                border.color: ytFavMouse.containsMouse || ytUnstarBtn.hovered ? "#ef4444" : "#1e293b"
                                border.width: 1

                                MouseArea {
                                    id: ytFavMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        playerController.manualCast(modelData.videoId || "");
                                        root.openYouTubeVideoRequested(modelData.videoId || "");
                                    }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 10

                                    Rectangle {
                                        Layout.preferredWidth: 104
                                        Layout.preferredHeight: 62
                                        radius: 6
                                        color: "#020617"
                                        clip: true
                                        Image {
                                            anchors.fill: parent
                                            source: thumbnailCache.url(modelData.thumbnail || "")
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            cache: true
                                        }
                                        Rectangle {
                                            visible: (modelData.duration || "").length > 0
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            anchors.margins: 3
                                            height: 15
                                            implicitWidth: ytDurTxt.implicitWidth + 6
                                            radius: 3
                                            color: "#cc000000"
                                            Text {
                                                id: ytDurTxt
                                                anchors.centerIn: parent
                                                text: modelData.duration || ""
                                                color: "#ffffff"
                                                font.pixelSize: 9
                                                font.bold: true
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text {
                                            text: modelData.title || ""
                                            color: "#f8fafc"
                                            font.pixelSize: 12
                                            font.bold: true
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: modelData.channelTitle || ""
                                            color: "#93c5fd"
                                            font.pixelSize: 10
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Button {
                                        id: ytUnstarBtn
                                        text: "★"
                                        implicitWidth: 24
                                        implicitHeight: 24
                                        Layout.alignment: Qt.AlignTop
                                        ToolTip.visible: hovered
                                        ToolTip.text: "Remove from Favourites"
                                        background: Rectangle {
                                            color: parent.hovered ? "#78350f" : "#451a03"
                                            border.color: "#f59e0b"
                                            border.width: 1
                                            radius: 6
                                        }
                                        contentItem: Text {
                                            text: parent.text
                                            color: "#facc15"
                                            font.pixelSize: 12
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        onClicked: playerController.removeFavoriteVideo(modelData.videoId || "")
                                    }
                                }
                            }
                        }
                    }
                }

                // ======== AudioAddict Per-Station Followed Channels Sections ========
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 18
                    visible: (root.selectedGroupId === "all" || root.selectedGroupId === "audioaddict")

                    Text {
                        visible: audioAddictService.followedGroups.length === 0 && audioAddictService.likedTracks.length === 0
                        text: "No followed AudioAddict channels or liked tracks yet."
                        color: "#64748b"
                        font.pixelSize: 12
                    }

                    Repeater {
                        model: audioAddictService.followedGroups
                        delegate: ColumnLayout {
                            id: favStationSec
                            Layout.fillWidth: true
                            spacing: 10
                            property string secNetKey: modelData.networkKey || ""
                            property string secNetName: modelData.networkName || ""
                            property var secChannels: modelData.channels || []

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle {
                                    Layout.preferredWidth: 26
                                    Layout.preferredHeight: 26
                                    radius: 6
                                    color: "#0b3a66"
                                    clip: true
                                    Image {
                                        id: favSecLogo
                                        anchors.fill: parent
                                        source: modelData.logoUrl || ""
                                        fillMode: Image.PreserveAspectFit
                                        visible: (modelData.logoUrl || "").length > 0 && status === Image.Ready
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        visible: favSecLogo.status !== Image.Ready
                                        text: "♪"
                                        color: "#7dd3fc"
                                        font.pixelSize: 12
                                    }
                                }
                                Text {
                                    text: favStationSec.secNetName
                                    color: "#f8fafc"
                                    font.pixelSize: 16
                                    font.bold: true
                                }
                                Text {
                                    text: "(" + favStationSec.secChannels.length + ")"
                                    color: "#94a3b8"
                                    font.pixelSize: 12
                                }
                                Rectangle { Layout.fillWidth: true; height: 1; color: "#1e293b" }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: Math.max(1, Math.floor((favScroll.availableWidth - 16) / 230))
                                columnSpacing: 8
                                rowSpacing: 8

                                Repeater {
                                    model: favStationSec.secChannels
                                    delegate: Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 72
                                        radius: 10
                                        property bool isCurrent: audioAddictService.currentChannelNetworkKey === favStationSec.secNetKey
                                                                 && audioAddictService.currentChannelKey === modelData.key
                                        color: isCurrent ? "#0c4a6e" : (aaChMouse.containsMouse || aaUnstarBtn.hovered ? "#1e293b" : "#111827")
                                        border.color: isCurrent ? "#38bdf8" : (aaChMouse.containsMouse || aaUnstarBtn.hovered ? "#475569" : "#1e293b")
                                        border.width: 1

                                        MouseArea {
                                            id: aaChMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                audioAddictService.playChannel(modelData);
                                                root.openAudioAddictStationRequested(favStationSec.secNetKey);
                                            }
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            spacing: 10

                                            Rectangle {
                                                Layout.preferredWidth: 50
                                                Layout.preferredHeight: 50
                                                radius: 8
                                                color: "#0b3a66"
                                                clip: true
                                                Image {
                                                    anchors.fill: parent
                                                    source: thumbnailCache.url(modelData.art || "", "aa:" + favStationSec.secNetName + ":" + (modelData.name || ""))
                                                    fillMode: Image.PreserveAspectCrop
                                                    asynchronous: true
                                                    cache: true
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Text {
                                                    text: (isCurrent && audioAddictService.isPlaying ? "♪ " : "") + (modelData.name || "")
                                                    color: isCurrent ? "#7dd3fc" : "#f8fafc"
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                                Text {
                                                    text: modelData.description || ""
                                                    color: "#94a3b8"
                                                    font.pixelSize: 10
                                                    maximumLineCount: 2
                                                    wrapMode: Text.WordWrap
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            Button {
                                                id: aaUnstarBtn
                                                text: "★"
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                Layout.alignment: Qt.AlignTop
                                                ToolTip.visible: hovered
                                                ToolTip.text: "Remove from Favourites"
                                                background: Rectangle {
                                                    color: parent.hovered ? "#78350f" : "#422006"
                                                    border.color: "#eab308"
                                                    border.width: 1
                                                    radius: 6
                                                }
                                                contentItem: Text {
                                                    text: parent.text
                                                    color: "#facc15"
                                                    font.pixelSize: 12
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                                onClicked: audioAddictService.toggleFollowScopedChannel(favStationSec.secNetKey, modelData.id)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // AudioAddict Liked Tracks Section
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        visible: audioAddictService.likedTracks.length > 0

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text { text: "♥"; color: "#fb7185"; font.pixelSize: 16 }
                            Text {
                                text: "AudioAddict Liked Tracks"
                                color: "#f8fafc"
                                font.pixelSize: 16
                                font.bold: true
                            }
                            Text {
                                text: "(" + audioAddictService.likedTracks.length + ")"
                                color: "#94a3b8"
                                font.pixelSize: 12
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: "#1e293b" }
                        }

                        Repeater {
                            model: audioAddictService.likedTracks
                            delegate: Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 54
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
                                        Layout.preferredWidth: 38
                                        Layout.preferredHeight: 38
                                        radius: 6
                                        color: "#0b3a66"
                                        clip: true
                                        Image {
                                            anchors.fill: parent
                                            source: thumbnailCache.url(modelData.art || "", "aa:" + (modelData.networkName || "") + ":" + (modelData.channelName || ""))
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            cache: true
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text {
                                            text: modelData.title || ""
                                            color: "#f8fafc"
                                            font.pixelSize: 12
                                            font.bold: true
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: [modelData.artist, modelData.channelName, modelData.networkName].filter(Boolean).join(" • ")
                                            color: "#94a3b8"
                                            font.pixelSize: 10
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Button {
                                        text: "×"
                                        implicitWidth: 26
                                        implicitHeight: 26
                                        ToolTip.visible: hovered
                                        ToolTip.text: "Remove from Liked Tracks"
                                        background: Rectangle { color: parent.hovered ? "#7f1d1d" : "#1e293b"; radius: 6 }
                                        contentItem: Text { text: parent.text; color: "#fca5a5"; font.pixelSize: 14; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        onClicked: audioAddictService.removeLikedTrack(modelData.trackKey)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
