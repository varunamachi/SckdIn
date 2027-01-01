import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#0f172a"
    radius: 12
    border.color: "#1e293b"
    border.width: 1
    clip: true

    signal searchInYouTubeRequested(string query)

    Menu {
        id: likedTrackContextMenu
        property string targetTrackKey: ""
        property string targetQuery: ""

        MenuItem {
            text: "⌕  Search on YouTube"
            enabled: likedTrackContextMenu.targetQuery.length > 0 && playerController.youtubeEnabled
            onTriggered: root.searchInYouTubeRequested(likedTrackContextMenu.targetQuery)
        }
        MenuItem {
            text: "✕  Remove from Liked Tracks"
            enabled: likedTrackContextMenu.targetTrackKey.length > 0
            onTriggered: audioAddictService.removeLikedTrack(likedTrackContextMenu.targetTrackKey)
        }
    }

    property color accentColor: {
        var nk = audioAddictService.activeNetworkKey;
        if (nk === "classicalradio")
            return "#facc15";
        if (nk === "radiotunes")
            return "#60a5fa";
        if (nk === "rockradio")
            return "#ef4444";
        if (nk === "jazzradio")
            return "#fb923c";
        if (nk === "zenradio")
            return "#2dd4bf";
        return "#38bdf8";
    }
    property color accentBg: {
        var nk = audioAddictService.activeNetworkKey;
        if (nk === "classicalradio")
            return "#3b2f0b";
        if (nk === "radiotunes")
            return "#102a56";
        if (nk === "rockradio")
            return "#450a0a";
        if (nk === "jazzradio")
            return "#3d1e07";
        if (nk === "zenradio")
            return "#0b3b39";
        return "#0b3a66";
    }

    Component.onCompleted: {
        if (audioAddictService.hasListenKey && audioAddictService.channels.length === 0 && !audioAddictService.loading) {
            audioAddictService.refreshChannels();
        }
    }

    // ======== NO LISTEN KEY GATE SCREEN ========
    Item {
        anchors.fill: parent
        visible: !audioAddictService.hasListenKey

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 48, 480)
            implicitHeight: gateCol.implicitHeight + 48
            radius: 14
            color: "#111827"
            border.color: "#1e293b"
            border.width: 1

            ColumnLayout {
                id: gateCol
                anchors.fill: parent
                anchors.margins: 24
                spacing: 14

                Image {
                    Layout.alignment: Qt.AlignHCenter
                    width: 56
                    height: 56
                    source: audioAddictService.iconUrl
                    fillMode: Image.PreserveAspectFit
                    visible: source.toString().length > 0
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "AudioAddict Listen Key Required"
                    color: "#f8fafc"
                    font.pixelSize: 20
                    font.bold: true
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: "Enter your AudioAddict Listen Key (from di.fm/settings) to stream DI.fm, RadioTunes, JazzRadio, ROCKRADIO.COM, Classical Radio, and Zen Radio."
                    color: "#94a3b8"
                    font.pixelSize: 13
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    TextField {
                        id: gateKeyField
                        Layout.fillWidth: true
                        echoMode: gateShowKey.checked ? TextInput.Normal : TextInput.Password
                        placeholderText: "Paste your AudioAddict listen key"
                        color: "#f8fafc"
                        placeholderTextColor: "#64748b"
                        font.pixelSize: 12
                        font.family: "Monospace"
                        implicitHeight: 36
                        background: Rectangle {
                            color: "#1e293b"
                            border.color: gateKeyField.activeFocus ? "#38bdf8" : "#334155"
                            border.width: 1
                            radius: 6
                        }
                        onAccepted: {
                            if (text.trim().length > 0)
                                audioAddictService.setListenKey(text);
                        }
                    }

                    Button {
                        id: gateShowKey
                        checkable: true
                        text: checked ? "Hide" : "Show"
                        implicitHeight: 36
                        leftPadding: 10
                        rightPadding: 10
                        background: Rectangle {
                            color: parent.hovered ? "#334155" : "#1e293b"
                            radius: 6
                        }
                        contentItem: Text {
                            text: parent.text
                            color: "#cbd5e1"
                            font.pixelSize: 12
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }

                Button {
                    Layout.alignment: Qt.AlignHCenter
                    enabled: gateKeyField.text.trim().length > 0
                    text: "Save Listen Key & Load Channels"
                    implicitHeight: 36
                    leftPadding: 18
                    rightPadding: 18
                    background: Rectangle {
                        color: parent.enabled ? (parent.hovered ? "#0284c7" : "#0369a1") : "#1e293b"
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
                    onClicked: audioAddictService.setListenKey(gateKeyField.text)
                }
            }
        }
    }

    // ======== MAIN AUDIOADDICT VIEW ========
    ColumnLayout {
        anchors.fill: parent
        visible: audioAddictService.hasListenKey
        spacing: 0

        // Top Bar
        Rectangle {
            Layout.fillWidth: true
            height: 54
            color: "#0b1220"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    radius: 7
                    color: "#0b3a66"
                    clip: true

                    Image {
                        id: headingNetLogo
                        anchors.fill: parent
                        source: audioAddictService.activeNetworkLogoUrl
                        fillMode: Image.PreserveAspectFit
                        visible: audioAddictService.activeNetworkLogoUrl.length > 0 && status === Image.Ready
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: headingNetLogo.status !== Image.Ready
                        text: audioAddictService.activeNetworkName ? audioAddictService.activeNetworkName.charAt(0).toUpperCase() : "A"
                        color: "#f8fafc"
                        font.pixelSize: 13
                        font.bold: true
                    }
                }

                Text {
                    text: audioAddictService.viewMode === "favorites" ? "Followed" : (audioAddictService.viewMode === "liked_tracks" ? "Liked Tracks" : audioAddictService.activeNetworkName)
                    color: "#f8fafc"
                    font.pixelSize: 16
                    font.bold: true
                }

                TextField {
                    id: searchInput
                    visible: audioAddictService.viewMode !== "liked_tracks"
                    Layout.fillWidth: true
                    Layout.maximumWidth: 300
                    placeholderText: "Filter channels..."
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    implicitHeight: 32
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: searchInput.activeFocus ? root.accentColor : "#334155"
                        border.width: 1
                        radius: 6
                    }
                    onTextChanged: audioAddictService.setSearchFilter(text)
                }

                Item {
                    Layout.fillWidth: true
                }

                Button {
                    text: audioAddictService.loading ? "..." : "↻"
                    enabled: !audioAddictService.loading
                    implicitWidth: 32
                    implicitHeight: 32
                    ToolTip.visible: hovered
                    ToolTip.text: "Refresh channels for " + audioAddictService.activeNetworkName
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "#1e293b"
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#e2e8f0"
                        font.pixelSize: 14
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: audioAddictService.refreshChannels()
                }
            }
        }

        // Error Banner
        Rectangle {
            visible: audioAddictService.errorMessage.length > 0
            Layout.fillWidth: true
            height: 32
            color: "#450a0a"
            Text {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                text: audioAddictService.errorMessage
                color: "#fca5a5"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#1e293b"
        }

        // Main Area: Networks Sidebar | Categories Sidebar | Channels / Liked Tracks
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // ---- Stations sidebar removed (each station is now a high-level service in Main.qml's rail) ----
            Rectangle {
                visible: false
                Layout.preferredWidth: 0
                Layout.fillHeight: true
                color: "#090f1d"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    Text {
                        text: "STATIONS"
                        color: "#64748b"
                        font.pixelSize: 10
                        font.bold: true
                        Layout.leftMargin: 8
                        Layout.bottomMargin: 4
                    }

                    // Pinned cross-station Followed Channels entry
                    Rectangle {
                        id: favNavItem
                        Layout.fillWidth: true
                        height: 36
                        radius: 8
                        property bool isActive: audioAddictService.viewMode === "favorites"
                        color: favNavItem.isActive ? "#422006" : (favViewMouse.containsMouse ? "#1e293b" : "transparent")
                        border.color: favNavItem.isActive ? "#eab308" : "transparent"
                        border.width: favNavItem.isActive ? 1 : 0

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 8
                            Text {
                                text: "★"
                                color: "#facc15"
                                font.pixelSize: 13
                            }
                            Text {
                                text: "Followed"
                                color: favNavItem.isActive ? "#fef08a" : "#e2e8f0"
                                font.pixelSize: 12
                                font.bold: favNavItem.isActive
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: audioAddictService.totalFavoritesCount
                                color: favNavItem.isActive ? "#fde047" : "#94a3b8"
                                font.pixelSize: 10
                            }
                        }

                        MouseArea {
                            id: favViewMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: audioAddictService.selectViewMode("favorites")
                        }
                    }

                    // Pinned cross-station Liked Tracks entry
                    Rectangle {
                        id: likedNavItem
                        Layout.fillWidth: true
                        height: 36
                        radius: 8
                        property bool isActive: audioAddictService.viewMode === "liked_tracks"
                        color: likedNavItem.isActive ? "#4c0519" : (likedViewMouse.containsMouse ? "#1e293b" : "transparent")
                        border.color: likedNavItem.isActive ? "#fb7185" : "transparent"
                        border.width: likedNavItem.isActive ? 1 : 0

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 8
                            Text {
                                text: "♥"
                                color: "#fb7185"
                                font.pixelSize: 13
                            }
                            Text {
                                text: "Liked Tracks"
                                color: likedNavItem.isActive ? "#fecdd3" : "#e2e8f0"
                                font.pixelSize: 12
                                font.bold: likedNavItem.isActive
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: audioAddictService.likedTracksCount
                                color: likedNavItem.isActive ? "#fda4af" : "#94a3b8"
                                font.pixelSize: 10
                            }
                        }

                        MouseArea {
                            id: likedViewMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: audioAddictService.selectViewMode("liked_tracks")
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: "#1e293b"
                        Layout.topMargin: 2
                        Layout.bottomMargin: 2
                    }

                    ListView {
                        id: networksList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        boundsBehavior: Flickable.StopAtBounds
                        flickDeceleration: 4000
                        maximumFlickVelocity: 6000
                        WheelHandler {
                            target: parent
                            onWheel: function (event) {
                                var lv = parent;
                                var maxY = Math.max(0, lv.contentHeight - lv.height);
                                var delta = event.angleDelta.y * 2.2;
                                lv.contentY = Math.max(0, Math.min(maxY, lv.contentY - delta));
                                event.accepted = true;
                            }
                        }
                        model: audioAddictService.networks

                        property string dragNetworkKey: ""
                        property string dragNetworkName: ""
                        property int dragFromIndex: -1
                        property int dragTargetIndex: -1
                        property real dragPointerY: 0

                        function updateDragTarget() {
                            if (dragNetworkKey.length === 0)
                                return;
                            var cy = Math.max(0, Math.min(networksList.contentHeight - 1, networksList.contentY + dragPointerY));
                            var idx = networksList.indexAt(10, cy);
                            if (idx >= 0 && idx < networksList.count) {
                                dragTargetIndex = idx;
                            }
                        }

                        function finishDrag() {
                            if (dragNetworkKey.length > 0 && dragTargetIndex >= 0 && dragTargetIndex !== dragFromIndex) {
                                audioAddictService.moveNetworkToIndex(dragNetworkKey, dragTargetIndex);
                            }
                            dragNetworkKey = "";
                            dragNetworkName = "";
                            dragFromIndex = -1;
                            dragTargetIndex = -1;
                        }

                        Rectangle {
                            visible: networksList.dragNetworkKey.length > 0
                            z: 20
                            x: 0
                            y: Math.max(0, Math.min(networksList.height - height, networksList.dragPointerY - height / 2))
                            width: networksList.width
                            height: 34
                            radius: 8
                            color: "#e60c4a6e"
                            border.color: root.accentColor
                            border.width: 1
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 6
                                Text {
                                    text: "⋮⋮"
                                    color: "#7dd3fc"
                                    font.pixelSize: 12
                                    font.bold: true
                                }
                                Text {
                                    text: networksList.dragNetworkName
                                    color: "#f8fafc"
                                    font.pixelSize: 12
                                    font.bold: true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        delegate: Rectangle {
                            width: networksList.width
                            height: 40
                            radius: 8
                            property bool isActive: audioAddictService.viewMode === "station" && audioAddictService.activeNetworkKey === modelData.key
                            property bool isPlayingNet: audioAddictService.isPlaying && audioAddictService.currentChannelNetworkKey === modelData.key
                            property bool isDraggingThis: networksList.dragNetworkKey === modelData.key
                            property bool isDropTarget: networksList.dragNetworkKey.length > 0 && networksList.dragTargetIndex === index && networksList.dragFromIndex !== index
                            opacity: isDraggingThis ? 0.35 : 1.0
                            color: isActive ? "#0c4a6e" : (netMouse.containsMouse || netDragMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isDropTarget ? "#38bdf8" : (isActive ? "#38bdf8" : "transparent")
                            border.width: isDropTarget ? 2 : (isActive ? 1 : 0)

                            MouseArea {
                                id: netMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: audioAddictService.selectNetwork(modelData.key)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 4
                                anchors.rightMargin: 6
                                spacing: 5

                                // Drag handle for reordering AudioAddict networks
                                Item {
                                    Layout.preferredWidth: 12
                                    Layout.fillHeight: true

                                    Text {
                                        anchors.centerIn: parent
                                        text: "⋮⋮"
                                        color: netDragMouse.containsMouse || isDraggingThis ? "#7dd3fc" : "#475569"
                                        font.pixelSize: 11
                                        font.bold: true
                                    }

                                    MouseArea {
                                        id: netDragMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        preventStealing: true
                                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                        onPressed: function (mouse) {
                                            networksList.dragNetworkKey = modelData.key;
                                            networksList.dragNetworkName = modelData.name || "";
                                            networksList.dragFromIndex = index;
                                            networksList.dragTargetIndex = index;
                                            var pt = mapToItem(networksList, mouse.x, mouse.y);
                                            networksList.dragPointerY = pt.y;
                                        }
                                        onPositionChanged: function (mouse) {
                                            if (!pressed)
                                                return;
                                            var pt = mapToItem(networksList, mouse.x, mouse.y);
                                            networksList.dragPointerY = pt.y;
                                            networksList.updateDragTarget();
                                        }
                                        onReleased: networksList.finishDrag()
                                        onCanceled: networksList.finishDrag()
                                    }
                                }

                                Rectangle {
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                    radius: 6
                                    color: "#0b3a66"
                                    clip: true

                                    Image {
                                        id: netLogo
                                        anchors.fill: parent
                                        source: modelData.logoUrl || ""
                                        fillMode: Image.PreserveAspectFit
                                        visible: (modelData.logoUrl || "").length > 0 && status === Image.Ready
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        visible: netLogo.status !== Image.Ready
                                        text: modelData.name ? modelData.name.charAt(0).toUpperCase() : "A"
                                        color: "#f8fafc"
                                        font.pixelSize: 11
                                        font.bold: true
                                    }
                                }

                                Text {
                                    text: (isPlayingNet ? "♪ " : "") + (modelData.name || "")
                                    color: isActive ? "#f0f9ff" : "#cbd5e1"
                                    font.pixelSize: 12
                                    font.bold: isActive
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: "#1e293b"
                visible: false
            }

            // ---- Categories Sidebar (includes service-level Followed & Liked Tracks) ----
            Rectangle {
                Layout.preferredWidth: 205
                Layout.fillHeight: true
                color: "#0b1220"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    Text {
                        text: "CATEGORIES"
                        color: "#64748b"
                        font.pixelSize: 10
                        font.bold: true
                        Layout.leftMargin: 8
                        Layout.bottomMargin: 2
                    }

                    ListView {
                        id: categoriesList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: audioAddictService.categories
                        boundsBehavior: Flickable.StopAtBounds
                        flickDeceleration: 4000
                        maximumFlickVelocity: 6000
                        WheelHandler {
                            target: parent
                            onWheel: function (event) {
                                var lv = parent;
                                var maxY = Math.max(0, lv.contentHeight - lv.height);
                                var delta = event.angleDelta.y * 2.2;
                                lv.contentY = Math.max(0, Math.min(maxY, lv.contentY - delta));
                                event.accepted = true;
                            }
                        }

                        WheelHandler {
                            target: null
                            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                            onWheel: function (event) {
                                var maxY = Math.max(0, categoriesList.contentHeight - categoriesList.height);
                                if (maxY <= 0)
                                    return;
                                var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 90.0;
                                categoriesList.contentY = Math.max(0, Math.min(maxY, categoriesList.contentY - dy));
                                event.accepted = true;
                            }
                        }

                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            width: 6
                        }

                        delegate: Rectangle {
                            width: categoriesList.width - 6
                            height: 32
                            radius: 6
                            property bool isSelected: audioAddictService.selectedCategoryId === modelData.id
                            property bool isFavCat: modelData.id === "__favorites__"
                            property bool isLikedCat: modelData.id === "__liked_tracks__"
                            color: isSelected ? root.accentBg : (catMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isSelected ? root.accentColor : "transparent"
                            border.width: isSelected ? 1 : 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 6

                                Text {
                                    text: isFavCat ? "★" : (isLikedCat ? "♥" : (modelData.id === "__all__" ? "♫" : ""))
                                    visible: text.length > 0
                                    color: isFavCat ? "#facc15" : (isLikedCat ? "#fb7185" : root.accentColor)
                                    font.pixelSize: 11
                                }

                                Text {
                                    text: modelData.name || ""
                                    color: isSelected ? "#f0f9ff" : "#cbd5e1"
                                    font.pixelSize: 12
                                    font.bold: isSelected || modelData.isPseudo === true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: modelData.count !== undefined ? modelData.count : ""
                                    color: isSelected ? "#7dd3fc" : "#64748b"
                                    font.pixelSize: 10
                                }
                            }

                            MouseArea {
                                id: catMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    audioAddictService.selectViewMode("station");
                                    audioAddictService.selectCategory(modelData.id);
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: "#1e293b"
            }

            // ---- Liked Tracks View ----
            Item {
                visible: audioAddictService.viewMode === "liked_tracks"
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.centerIn: parent
                    visible: audioAddictService.likedTracks.length === 0
                    text: "No liked tracks yet. Click 👍 in the player bar while listening."
                    color: "#64748b"
                    font.pixelSize: 13
                }

                ListView {
                    id: likedTracksList
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true
                    spacing: 6
                    model: audioAddictService.likedTracks
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Rectangle {
                        width: likedTracksList.width - 10
                        height: 60
                        radius: 8
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 12

                            Rectangle {
                                width: 42
                                height: 42
                                radius: 6
                                color: "#0b3a66"
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: (thumbnailCache.cacheEpoch >= 0) ? thumbnailCache.url(modelData.art || "", "aa:" + (modelData.networkName || "") + ":" + (modelData.channelName || "")) : ""
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: true
                                }
                                Text {
                                    anchors.centerIn: parent
                                    text: "♥"
                                    color: "#fb7185"
                                    font.pixelSize: 16
                                    visible: !(modelData.art || "").length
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
                                    text: {
                                        var parts = [];
                                        if ((modelData.artist || "").length > 0)
                                            parts.push(modelData.artist);
                                        if ((modelData.channelName || "").length > 0)
                                            parts.push(modelData.channelName);
                                        if ((modelData.networkName || "").length > 0)
                                            parts.push(modelData.networkName);
                                        return parts.join(" • ");
                                    }
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            Button {
                                id: likedMenuBtn
                                text: "⋮"
                                implicitWidth: 28
                                implicitHeight: 28
                                ToolTip.visible: hovered
                                ToolTip.text: "Track actions"
                                background: Rectangle {
                                    color: parent.hovered ? "#334155" : "#1e293b"
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: "#cbd5e1"
                                    font.pixelSize: 15
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    var artist = (modelData.artist || "").trim();
                                    var title = (modelData.title || "").trim();
                                    likedTrackContextMenu.targetTrackKey = modelData.trackKey || "";
                                    likedTrackContextMenu.targetQuery = (artist + " " + title).trim();
                                    likedTrackContextMenu.popup(likedMenuBtn, 0, likedMenuBtn.height);
                                }
                            }
                        }
                    }
                }
            }

            // ---- Grouped Followed Channels View (separate section per station) ----
            Item {
                visible: audioAddictService.viewMode === "favorites"
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    visible: audioAddictService.followedGroups.length === 0
                    text: "No followed channels yet across any station. Click ☆ on any channel to follow it locally."
                    color: "#94a3b8"
                    font.pixelSize: 13
                }

                ScrollView {
                    id: favGroupsScroll
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true
                    visible: audioAddictService.followedGroups.length > 0
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: Math.max(0, favGroupsScroll.availableWidth - 10)
                        spacing: 18

                        Repeater {
                            model: audioAddictService.followedGroups
                            delegate: ColumnLayout {
                                id: stationSection
                                Layout.fillWidth: true
                                spacing: 8
                                property string sectionNetKey: modelData.networkKey || ""
                                property string sectionNetName: modelData.networkName || ""
                                property var sectionChannels: modelData.channels || []

                                // Station section header
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Rectangle {
                                        Layout.preferredWidth: 24
                                        Layout.preferredHeight: 24
                                        radius: 6
                                        color: "#0b3a66"
                                        clip: true
                                        Image {
                                            id: secLogo
                                            anchors.fill: parent
                                            source: modelData.logoUrl || ""
                                            fillMode: Image.PreserveAspectFit
                                            visible: (modelData.logoUrl || "").length > 0 && status === Image.Ready
                                        }
                                        Text {
                                            anchors.centerIn: parent
                                            visible: secLogo.status !== Image.Ready
                                            text: stationSection.sectionNetName ? stationSection.sectionNetName.charAt(0).toUpperCase() : "A"
                                            color: "#f8fafc"
                                            font.pixelSize: 11
                                            font.bold: true
                                        }
                                    }

                                    Text {
                                        text: stationSection.sectionNetName
                                        color: "#f8fafc"
                                        font.pixelSize: 14
                                        font.bold: true
                                    }

                                    Text {
                                        text: "(" + stationSection.sectionChannels.length + ")"
                                        color: "#94a3b8"
                                        font.pixelSize: 12
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 1
                                        color: "#1e293b"
                                    }
                                }

                                // Cards for this station
                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: Math.max(1, Math.floor((favGroupsScroll.availableWidth - 16) / 230))
                                    columnSpacing: 8
                                    rowSpacing: 8

                                    Repeater {
                                        model: stationSection.sectionChannels
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 74
                                            radius: 10
                                            property bool isCurrent: audioAddictService.currentChannelNetworkKey === stationSection.sectionNetKey && audioAddictService.currentChannelKey === modelData.key
                                            color: isCurrent ? root.accentBg : (gfMouse.containsMouse || gfUnstarBtn.hovered ? "#1e293b" : "#111827")
                                            border.color: isCurrent ? root.accentColor : (gfMouse.containsMouse || gfUnstarBtn.hovered ? "#475569" : "#1e293b")
                                            border.width: 1

                                            MouseArea {
                                                id: gfMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: audioAddictService.playChannel(modelData)
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.margins: 8
                                                spacing: 10

                                                Rectangle {
                                                    Layout.preferredWidth: 52
                                                    Layout.preferredHeight: 52
                                                    radius: 8
                                                    color: "#0b3a66"
                                                    clip: true
                                                    Text {
                                                        anchors.centerIn: parent
                                                        text: modelData.name ? modelData.name.charAt(0).toUpperCase() : "A"
                                                        color: "#ffffff"
                                                        font.bold: true
                                                        font.pixelSize: 18
                                                        visible: gfArt.status !== Image.Ready
                                                    }
                                                    Image {
                                                        id: gfArt
                                                        anchors.fill: parent
                                                        source: (thumbnailCache.cacheEpoch >= 0) ? thumbnailCache.url(modelData.art || "", "aa:" + stationSection.sectionNetName + ":" + (modelData.name || "")) : ""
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
                                                    id: gfUnstarBtn
                                                    text: "★"
                                                    implicitWidth: 24
                                                    implicitHeight: 24
                                                    Layout.alignment: Qt.AlignTop
                                                    ToolTip.visible: hovered
                                                    ToolTip.text: "Remove from Followed"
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
                                                    onClicked: audioAddictService.toggleFollowScopedChannel(stationSection.sectionNetKey, modelData.id)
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

            // ---- Channels Grid ----
            Item {
                visible: audioAddictService.viewMode === "station"
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.centerIn: parent
                    visible: audioAddictService.loading && audioAddictService.channels.length === 0
                    text: "Loading " + audioAddictService.activeNetworkName + " channels..."
                    color: root.accentColor
                    font.pixelSize: 14
                }

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    visible: !audioAddictService.loading && audioAddictService.channels.length === 0
                    text: audioAddictService.viewMode === "favorites" ? "No followed channels yet across any station. Click ☆ on any channel to follow it locally." : "No channels loaded. Click ↻ to fetch from api.audioaddict.com."
                    color: "#64748b"
                    font.pixelSize: 13
                }

                GridView {
                    id: channelsGrid
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true
                    cellWidth: Math.max(200, Math.floor(width / Math.max(1, Math.floor(width / 230))))
                    cellHeight: 82
                    model: audioAddictService.channels
                    boundsBehavior: Flickable.StopAtBounds

                    property string dragChannelKey: ""
                    property string dragChannelName: ""
                    property int dragFromIndex: -1
                    property int dragTargetIndex: -1
                    property real dragPointerX: 0
                    property real dragPointerY: 0

                    function updateDragTarget() {
                        if (dragChannelKey.length === 0)
                            return;
                        var cx = Math.max(0, Math.min(channelsGrid.width - 1, dragPointerX));
                        var cy = Math.max(0, Math.min(channelsGrid.contentHeight - 1, channelsGrid.contentY + dragPointerY));
                        var idx = channelsGrid.indexAt(cx, cy);
                        if (idx >= 0 && idx < channelsGrid.count) {
                            dragTargetIndex = idx;
                        }
                    }

                    function finishDrag() {
                        if (dragChannelKey.length > 0 && dragTargetIndex >= 0 && dragTargetIndex !== dragFromIndex) {
                            audioAddictService.moveChannelToFilteredIndex(dragChannelKey, dragTargetIndex);
                        }
                        dragChannelKey = "";
                        dragChannelName = "";
                        dragFromIndex = -1;
                        dragTargetIndex = -1;
                    }

                    Timer {
                        id: aaDragAutoScrollTimer
                        interval: 16
                        repeat: true
                        running: channelsGrid.dragChannelKey.length > 0
                        onTriggered: {
                            var edgeZone = 44;
                            var maxScroll = Math.max(0, channelsGrid.contentHeight - channelsGrid.height);
                            if (maxScroll <= 0)
                                return;
                            var y = channelsGrid.dragPointerY;
                            if (y < edgeZone) {
                                var factorTop = Math.min(1.0, (edgeZone - y) / edgeZone);
                                channelsGrid.contentY = Math.max(0, channelsGrid.contentY - (2 + factorTop * 10));
                                channelsGrid.updateDragTarget();
                            } else if (y > channelsGrid.height - edgeZone) {
                                var factorBot = Math.min(1.0, (y - (channelsGrid.height - edgeZone)) / edgeZone);
                                channelsGrid.contentY = Math.min(maxScroll, channelsGrid.contentY + (2 + factorBot * 10));
                                channelsGrid.updateDragTarget();
                            }
                        }
                    }

                    Rectangle {
                        visible: channelsGrid.dragChannelKey.length > 0
                        z: 20
                        x: Math.max(0, Math.min(channelsGrid.width - width, channelsGrid.dragPointerX - width / 2))
                        y: Math.max(0, Math.min(channelsGrid.height - height, channelsGrid.dragPointerY - height / 2))
                        width: 190
                        height: 36
                        radius: 8
                        color: "#e60c4a6e"
                        border.color: root.accentColor
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            Text {
                                text: "⋮⋮"
                                color: "#7dd3fc"
                                font.pixelSize: 13
                                font.bold: true
                            }
                            Text {
                                text: channelsGrid.dragChannelName
                                color: "#f8fafc"
                                font.pixelSize: 12
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }

                    WheelHandler {
                        target: null
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: function (event) {
                            var maxY = Math.max(0, channelsGrid.contentHeight - channelsGrid.height);
                            if (maxY <= 0)
                                return;
                            var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 130.0;
                            channelsGrid.contentY = Math.max(0, Math.min(maxY, channelsGrid.contentY - dy));
                            event.accepted = true;
                        }
                    }

                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        width: 8
                    }

                    delegate: Item {
                        width: channelsGrid.cellWidth
                        height: channelsGrid.cellHeight

                        property bool isCurrent: audioAddictService.currentChannelNetworkKey === (modelData.networkKey || audioAddictService.activeNetworkKey) && audioAddictService.currentChannelKey === modelData.key
                        property bool isDraggingThis: channelsGrid.dragChannelKey === modelData.key
                        property bool isDropTarget: channelsGrid.dragChannelKey.length > 0 && channelsGrid.dragTargetIndex === index && channelsGrid.dragFromIndex !== index
                        property bool isFollowed: {
                            var _dep = audioAddictService.totalFavoritesCount;
                            return audioAddictService.isScopedChannelFollowed(modelData.networkKey || audioAddictService.activeNetworkKey, modelData.id);
                        }

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 4
                            radius: 10
                            opacity: isDraggingThis ? 0.35 : 1.0
                            color: isCurrent ? root.accentBg : (chMouse.containsMouse || chFollowBtn.hovered || aaDragHandleMouse.containsMouse ? "#1e293b" : "#111827")
                            border.color: isDropTarget ? root.accentColor : (isCurrent ? root.accentColor : (chMouse.containsMouse || chFollowBtn.hovered || aaDragHandleMouse.containsMouse ? "#475569" : "#1e293b"))
                            border.width: isDropTarget ? 2 : 1

                            MouseArea {
                                id: chMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: audioAddictService.playChannel(modelData)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 4
                                anchors.rightMargin: 8
                                anchors.topMargin: 8
                                anchors.bottomMargin: 8
                                spacing: 6

                                // Drag handle for reordering stations
                                Item {
                                    Layout.preferredWidth: 14
                                    Layout.fillHeight: true

                                    Text {
                                        anchors.centerIn: parent
                                        text: "⋮⋮"
                                        color: aaDragHandleMouse.containsMouse || isDraggingThis ? "#7dd3fc" : "#475569"
                                        font.pixelSize: 12
                                        font.bold: true
                                    }

                                    MouseArea {
                                        id: aaDragHandleMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        preventStealing: true
                                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                        onPressed: function (mouse) {
                                            channelsGrid.dragChannelKey = modelData.key;
                                            channelsGrid.dragChannelName = modelData.name || "";
                                            channelsGrid.dragFromIndex = index;
                                            channelsGrid.dragTargetIndex = index;
                                            var pt = mapToItem(channelsGrid, mouse.x, mouse.y);
                                            channelsGrid.dragPointerX = pt.x;
                                            channelsGrid.dragPointerY = pt.y;
                                        }
                                        onPositionChanged: function (mouse) {
                                            if (!pressed)
                                                return;
                                            var pt = mapToItem(channelsGrid, mouse.x, mouse.y);
                                            channelsGrid.dragPointerX = pt.x;
                                            channelsGrid.dragPointerY = pt.y;
                                            channelsGrid.updateDragTarget();
                                        }
                                        onReleased: channelsGrid.finishDrag()
                                        onCanceled: channelsGrid.finishDrag()
                                    }
                                }

                                Rectangle {
                                    width: 52
                                    height: 52
                                    radius: 8
                                    color: "#0b3a66"
                                    clip: true
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.name ? modelData.name.charAt(0).toUpperCase() : "A"
                                        color: "#ffffff"
                                        font.bold: true
                                        font.pixelSize: 18
                                        visible: artImg.status !== Image.Ready
                                    }
                                    Image {
                                        id: artImg
                                        anchors.fill: parent
                                        source: (thumbnailCache.cacheEpoch >= 0) ? thumbnailCache.url(modelData.art || "", "aa:" + audioAddictService.activeNetworkName + ":" + (modelData.name || "")) : ""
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
                                        text: audioAddictService.viewMode === "favorites" && (modelData.networkName || "").length > 0 ? (modelData.networkName + (modelData.description ? (" • " + modelData.description) : "")) : (modelData.description || "")
                                        color: "#94a3b8"
                                        font.pixelSize: 10
                                        maximumLineCount: 2
                                        wrapMode: Text.WordWrap
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                Button {
                                    id: chFollowBtn
                                    visible: isFollowed || chMouse.containsMouse || chFollowBtn.hovered
                                    text: isFollowed ? "★" : "☆"
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    Layout.alignment: Qt.AlignTop
                                    ToolTip.visible: hovered
                                    ToolTip.text: isFollowed ? "Remove from Followed" : "Add to Followed"
                                    background: Rectangle {
                                        color: isFollowed ? "#422006" : (parent.hovered ? "#334155" : "#1e293b")
                                        border.color: isFollowed ? "#eab308" : "#475569"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: isFollowed ? "#facc15" : "#cbd5e1"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: audioAddictService.toggleFollowScopedChannel(modelData.networkKey || audioAddictService.activeNetworkKey, modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
