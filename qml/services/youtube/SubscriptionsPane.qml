import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: root
    spacing: 12

    readonly property bool compactMode: playerController.fcCompactMode

    // Debounced video filter + shared video action menu (prevents Qt 6.8
    // QQuickMenu destruction crashes when filtering videosListView)
    property string videoFilterQuery: ""
    property var menuVideoData: null
    property bool menuVideoIsFav: false
    property int menuVideoWatchedPct: 0
    property int menuVideoRemoteWatchedPct: 0

    Timer {
        id: videoFilterTimer
        interval: 60
        repeat: false
        onTriggered: root.videoFilterQuery = (playerController.channelVideoFilter || "").trim().toLowerCase()
    }

    Connections {
        target: playerController
        function onChannelVideoFilterChanged() {
            videoFilterTimer.restart();
        }
    }

    Menu {
        id: videoActionContextMenu
        MenuItem {
            text: root.menuVideoIsFav ? "☆  Remove from Favourites" : "★  Add to Favourites"
            onTriggered: if (root.menuVideoData)
                playerController.toggleFavoriteVideo(root.menuVideoData)
        }
        MenuItem {
            property string chId: root.menuVideoData ? (root.menuVideoData.channelId || "") : ""
            property string chTitle: root.menuVideoData ? (root.menuVideoData.channelTitle || "channel") : "channel"
            property bool alreadyFollowed: chId.length > 0 && playerController.isChannelFollowed(chId)
            visible: chId.length > 0 && (playerController.selectedChannelId === playerController.searchChannelId || !alreadyFollowed)
            height: visible ? implicitHeight : 0
            text: alreadyFollowed ? ("✕  Unfollow " + chTitle) : ("＋  Follow " + chTitle)
            onTriggered: {
                if (alreadyFollowed) {
                    playerController.unfollowChannel(chId);
                } else {
                    playerController.followChannel({
                        id: chId,
                        title: chTitle,
                        url: "https://www.youtube.com/channel/" + chId,
                        avatar: ""
                    });
                }
            }
        }
        MenuItem {
            text: root.menuVideoRemoteWatchedPct > 0 ? ("↻  Sync to local (" + root.menuVideoRemoteWatchedPct + "%)") : "↻  Sync to local"
            enabled: playerController.isSignedIn
            onTriggered: {
                if (!root.menuVideoData)
                    return;
                videosListView.savedContentY = videosListView.contentY;
                videosListView.preserveScrollOnNextUpdate = true;
                playerController.syncVideoProgressFromAccount(root.menuVideoData.videoId || "");
            }
        }
        MenuSeparator {}
        MenuItem {
            text: "↺  Erase progress"
            enabled: root.menuVideoWatchedPct > 0
            onTriggered: {
                if (!root.menuVideoData)
                    return;
                videosListView.savedContentY = videosListView.contentY;
                videosListView.preserveScrollOnNextUpdate = true;
                playerController.eraseVideoProgress(root.menuVideoData.videoId || "");
            }
        }
        MenuItem {
            visible: playerController.selectedChannelId === playerController.historyChannelId
            height: visible ? implicitHeight : 0
            text: "✕  Remove from history"
            onTriggered: if (root.menuVideoData)
                playerController.removeFromHistory(root.menuVideoData.videoId || "")
        }
    }

    AddChannelDialog {
        id: addChannelDialog
    }

    TagChannelDialog {
        id: tagChannelDialog
    }

    SettingsDialog {
        id: settingsDialog
    }

    Menu {
        id: fcChannelContextMenu
        property var targetChannel: null

        background: Rectangle {
            implicitWidth: 180
            color: "#0f172a"
            border.color: "#334155"
            border.width: 1
            radius: 8
        }

        MenuItem {
            text: "⚙  Channel Settings..."
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#ffffff" : "#e2e8f0"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#7f1d1d" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (fcChannelContextMenu.targetChannel) {
                    tagChannelDialog.openForChannel(fcChannelContextMenu.targetChannel.id, fcChannelContextMenu.targetChannel.title, fcChannelContextMenu.targetChannel.tags || [], fcChannelContextMenu.targetChannel.excludeFromLatest === true);
                }
            }
        }
        MenuItem {
            text: "↻  Fetch Real Name & Thumbnail"
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#ffffff" : "#e2e8f0"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#7f1d1d" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (fcChannelContextMenu.targetChannel && fcChannelContextMenu.targetChannel.id) {
                    playerController.fetchChannelThumbnail(fcChannelContextMenu.targetChannel.id);
                }
            }
        }
        MenuItem {
            text: (fcChannelContextMenu.targetChannel && fcChannelContextMenu.targetChannel.highVolume === true) ? "◈  Remove from High Volume" : "◈  Mark as High Volume"
            contentItem: Text {
                text: parent.text
                color: "#f8fafc"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#7f1d1d" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (fcChannelContextMenu.targetChannel) {
                    playerController.setChannelHighVolume(fcChannelContextMenu.targetChannel.id, fcChannelContextMenu.targetChannel.highVolume !== true);
                }
            }
        }
    }

    // Left Pane: Followed Channels (stored in local SQLite DB, user-ordered, tag-filterable)
    Rectangle {
        Layout.preferredWidth: root.compactMode ? 90 : 270
        Layout.fillHeight: true
        radius: 12
        color: "#0f172a"
        border.color: "#1e293b"
        border.width: 1
        Behavior on Layout.preferredWidth {
            NumberAnimation {
                duration: 150
                easing.type: Easing.OutCubic
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: root.compactMode ? 10 : 10
            spacing: root.compactMode ? 10 : 8

            // Header (normal vs compact mode)
            RowLayout {
                visible: !root.compactMode
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "Followed (" + playerController.followedChannelCount + ")"
                    color: "#f8fafc"
                    font.pixelSize: 14
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Button {
                    text: "◧"
                    implicitWidth: 28
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Compact mode (thumbnails only)"
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "#1e293b"
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#e2e8f0"
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: playerController.setFcCompactMode(true)
                }

                Button {
                    id: fcMoreBtn
                    text: "⋮"
                    implicitWidth: 28
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Channel list actions"
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "#1e293b"
                        border.color: "#475569"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#f8fafc"
                        font.pixelSize: 15
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: fcActionMenu.popup(fcMoreBtn, 0, fcMoreBtn.height + 2)
                }
            }

            // Shared 3-dot Menu for channel list operations (normal & compact header)
            Menu {
                id: fcActionMenu
                MenuItem {
                    text: "＋  Add Channel"
                    onTriggered: addChannelDialog.open()
                }
                MenuItem {
                    text: playerController.subscriptionsLoading ? "↻  Refreshing..." : "↻  Refresh"
                    enabled: !playerController.subscriptionsLoading
                    onTriggered: playerController.refreshSubscriptions()
                }
                MenuItem {
                    visible: playerController.isSignedIn
                    height: visible ? implicitHeight : 0
                    enabled: !playerController.subscriptionsLoading
                    text: playerController.subscriptionsLoading ? "↻  Syncing..." : "⇄  Sync Subscriptions"
                    onTriggered: playerController.syncAccountSubscriptions()
                }
                MenuSeparator {}
                Menu {
                    id: tagFilterSubMenu
                    title: playerController.selectedTag.length > 0 ? ("Tag: " + playerController.selectedTag) : "Tag: All"

                    MenuItem {
                        text: "All"
                        checkable: true
                        checked: playerController.selectedTag.length === 0
                        onTriggered: playerController.setSelectedTag("")
                    }

                    Instantiator {
                        model: playerController.allTags
                        delegate: MenuItem {
                            text: modelData
                            checkable: true
                            checked: playerController.selectedTag.toLowerCase() === (modelData || "").toLowerCase()
                            onTriggered: playerController.setSelectedTag(modelData)
                        }
                        onObjectAdded: function (index, object) {
                            tagFilterSubMenu.insertItem(index + 1, object);
                        }
                        onObjectRemoved: function (index, object) {
                            tagFilterSubMenu.removeItem(object);
                        }
                    }
                }
            }

            // Compact header (Expand + 3-dot menu side-by-side)
            RowLayout {
                visible: root.compactMode
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignHCenter
                spacing: 6

                Button {
                    Layout.fillWidth: true
                    text: "◨"
                    implicitWidth: 32
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Expand channel list"
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "#1e293b"
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#e2e8f0"
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: playerController.setFcCompactMode(false)
                }

                Button {
                    id: fcCompactMoreBtn
                    Layout.fillWidth: true
                    text: "⋮"
                    implicitWidth: 32
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Channel list actions"
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "#1e293b"
                        border.color: "#475569"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#f8fafc"
                        font.pixelSize: 15
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: fcActionMenu.popup(fcCompactMoreBtn, 0, fcCompactMoreBtn.height + 2)
                }
            }

            ListView {
                id: channelsListView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 5
                rightMargin: root.compactMode ? 0 : 12
                model: playerController.followedChannels
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 4000
                maximumFlickVelocity: 6000
                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function (event) {
                        var minY = channelsListView.originY;
                        var maxY = minY + Math.max(0, channelsListView.contentHeight - channelsListView.height);
                        if (maxY <= minY)
                            return;
                        var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 110.0;
                        channelsListView.contentY = Math.max(minY, Math.min(maxY, channelsListView.contentY - dy));
                        event.accepted = true;
                    }
                }
                cacheBuffer: 400
                activeFocusOnTab: true

                function pageScroll(direction) {
                    var maxY = Math.max(0, channelsListView.contentHeight - channelsListView.height);
                    var step = Math.max(100, channelsListView.height * 0.9);
                    channelsListView.contentY = Math.max(0, Math.min(maxY, channelsListView.contentY + direction * step));
                }

                Keys.onPressed: function (event) {
                    if (event.key === Qt.Key_PageDown) {
                        channelsListView.pageScroll(1);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_PageUp) {
                        channelsListView.pageScroll(-1);
                        event.accepted = true;
                    }
                }

                property string dragChannelId: ""
                property string dragChannelTitle: ""
                property int dragFromIndex: -1
                property int dragTargetIndex: -1
                property real dragPointerY: 0

                function firstRealIndex() {
                    var list = playerController.followedChannels;
                    for (var i = 0; i < list.length; i++) {
                        if (list[i].isPseudo !== true)
                            return i;
                    }
                    return list.length;
                }

                function updateDragTarget() {
                    if (dragChannelId.length === 0)
                        return;
                    var minIdx = firstRealIndex();
                    var contentYPos = channelsListView.contentY + dragPointerY;
                    var maxY = Math.max(0, channelsListView.contentHeight - 1);
                    var sampleX = Math.max(16, channelsListView.width * 0.5);
                    var probeY = Math.max(0, Math.min(maxY, contentYPos));
                    var idx = channelsListView.indexAt(sampleX, probeY);
                    if (idx === -1)
                        idx = channelsListView.indexAt(sampleX, Math.max(0, probeY - 6));
                    if (idx === -1)
                        idx = channelsListView.indexAt(sampleX, Math.min(maxY, probeY + 6));
                    if (idx === -1) {
                        idx = (contentYPos < 96) ? minIdx : (channelsListView.count - 1);
                    }
                    if (idx < minIdx)
                        idx = minIdx;
                    if (idx >= channelsListView.count)
                        idx = channelsListView.count - 1;
                    dragTargetIndex = idx;
                }

                function finishDrag() {
                    if (dragChannelId.length > 0 && dragTargetIndex >= firstRealIndex() && dragTargetIndex !== dragFromIndex) {
                        playerController.moveFollowedChannelToFilteredIndex(dragChannelId, dragTargetIndex);
                    }
                    dragChannelId = "";
                    dragChannelTitle = "";
                    dragFromIndex = -1;
                    dragTargetIndex = -1;
                }

                // Auto-scroll when dragging near the top or bottom edge of the viewport
                Timer {
                    id: dragAutoScrollTimer
                    interval: 16
                    repeat: true
                    running: channelsListView.dragChannelId.length > 0
                    onTriggered: {
                        var edgeZone = 44;
                        var maxScroll = Math.max(0, channelsListView.contentHeight - channelsListView.height);
                        if (maxScroll <= 0)
                            return;
                        var y = channelsListView.dragPointerY;
                        if (y < edgeZone) {
                            var factorTop = Math.min(1.0, (edgeZone - y) / edgeZone);
                            var stepUp = 2 + factorTop * 10;
                            channelsListView.contentY = Math.max(0, channelsListView.contentY - stepUp);
                            channelsListView.updateDragTarget();
                        } else if (y > channelsListView.height - edgeZone) {
                            var factorBot = Math.min(1.0, (y - (channelsListView.height - edgeZone)) / edgeZone);
                            var stepDown = 2 + factorBot * 10;
                            channelsListView.contentY = Math.min(maxScroll, channelsListView.contentY + stepDown);
                            channelsListView.updateDragTarget();
                        }
                    }
                }

                // Floating preview label following the drag pointer
                Rectangle {
                    visible: channelsListView.dragChannelId.length > 0
                    z: 20
                    x: 4
                    y: Math.max(0, Math.min(channelsListView.height - height, channelsListView.dragPointerY - height / 2))
                    width: Math.max(0, channelsListView.width - 20)
                    height: 36
                    radius: 8
                    color: "#e61e3a8a"
                    border.color: "#60a5fa"
                    border.width: 1

                    RowLayout {
                        z: 1
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8
                        Text {
                            text: "⋮⋮"
                            color: "#93c5fd"
                            font.pixelSize: 13
                            font.bold: true
                        }
                        Text {
                            text: channelsListView.dragChannelTitle
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                ScrollBar.vertical: ScrollBar {
                    id: chScrollBar
                    visible: !root.compactMode
                    policy: root.compactMode ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded
                    active: hovered || pressed || channelsListView.moving
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    implicitWidth: 8
                    width: root.compactMode ? 0 : 8
                    padding: 0
                    z: 10
                    background: Rectangle {
                        color: "#1a1e293b"
                        radius: 4
                    }
                    contentItem: Rectangle {
                        implicitWidth: 6
                        radius: 3
                        color: chScrollBar.pressed ? "#60a5fa" : (chScrollBar.hovered ? "#94a3b8" : "#475569")
                        opacity: chScrollBar.active ? 0.95 : 0.6
                        Behavior on opacity {
                            NumberAnimation {
                                duration: 150
                            }
                        }
                        Behavior on color {
                            ColorAnimation {
                                duration: 120
                            }
                        }
                    }
                }

                delegate: Rectangle {
                    id: chDelegate
                    width: root.compactMode ? channelsListView.width : Math.max(0, channelsListView.width - 14)
                    property bool isPseudo: modelData.isPseudo === true
                    property bool isSelected: playerController.selectedChannelId === modelData.id
                    property bool isDraggingThis: channelsListView.dragChannelId === modelData.id
                    property bool isDropTarget: !isPseudo && channelsListView.dragChannelId.length > 0 && channelsListView.dragTargetIndex === index && channelsListView.dragFromIndex !== index
                    property bool isExcluded: modelData.excludeFromLatest === true
                    property bool isHighVolume: modelData.highVolume === true
                    property bool isFirstRealChannel: !isPseudo && index > 0 && channelsListView.model[index - 1] && channelsListView.model[index - 1].isPseudo === true
                    property var chTags: modelData.tags || []
                    property bool compactTooltipShown: false
                    height: root.compactMode ? (isPseudo ? 32 : 46) : Math.max(isPseudo ? 32 : (chTags.length > 0 ? 64 : 52), chInfoCol.implicitHeight + 12)
                    clip: true
                    radius: 8
                    opacity: isDraggingThis ? 0.35 : 1.0
                    color: isSelected ? (isPseudo ? "#450a0a" : "#7f1d1d") : (chRowMouse.containsMouse || editBtn.hovered || chMoreBtn.hovered || dragHandleMouse.containsMouse ? "#1e293b" : "transparent")
                    border.color: isDropTarget ? "#60a5fa" : (isSelected ? (isPseudo ? "#f87171" : "#ef4444") : "transparent")
                    border.width: (isDropTarget || isSelected) ? 1 : 0

                    // Thin separator between pseudo channels and actual channels
                    Rectangle {
                        visible: chDelegate.isFirstRealChannel
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.topMargin: -3
                        anchors.leftMargin: 6
                        anchors.rightMargin: 6
                        height: 1
                        color: "#334155"
                    }

                    // Drop position indicator bar
                    Rectangle {
                        visible: chDelegate.isDropTarget
                        z: 5
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: channelsListView.dragFromIndex > index ? parent.top : undefined
                        anchors.bottom: channelsListView.dragFromIndex < index ? parent.bottom : undefined
                        height: 3
                        radius: 2
                        color: "#ef4444"
                    }

                    Timer {
                        id: compactHoverTimer
                        interval: 30000
                        repeat: false
                        onTriggered: {
                            if (root.compactMode && chRowMouse.containsMouse) {
                                chDelegate.compactTooltipShown = true;
                            }
                        }
                    }

                    ToolTip.visible: root.compactMode && (isPseudo ? chRowMouse.containsMouse : chDelegate.compactTooltipShown)
                    ToolTip.delay: isPseudo ? 250 : 0
                    ToolTip.text: isPseudo ? ((modelData.title || "") + ((modelData.lastPublishedLabel || "").length > 0 ? ("\n" + modelData.lastPublishedLabel) : "")) : (modelData.title || "")

                    MouseArea {
                        id: chRowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onEntered: {
                            chDelegate.compactTooltipShown = false;
                            if (root.compactMode) {
                                compactHoverTimer.restart();
                            }
                        }
                        onPositionChanged: {
                            chDelegate.compactTooltipShown = false;
                            if (root.compactMode) {
                                compactHoverTimer.restart();
                            }
                        }
                        onExited: {
                            compactHoverTimer.stop();
                            chDelegate.compactTooltipShown = false;
                        }
                        onClicked: function (mouse) {
                            if (mouse.button === Qt.RightButton && !isPseudo) {
                                fcChannelContextMenu.targetChannel = modelData;
                                fcChannelContextMenu.popup();
                                return;
                            }
                            channelsListView.forceActiveFocus();
                            playerController.selectChannel(modelData.id);
                        }
                    }

                    RowLayout {
                        z: 1
                        anchors.fill: parent
                        anchors.leftMargin: root.compactMode ? 0 : (isPseudo ? 8 : 4)
                        anchors.rightMargin: root.compactMode ? 0 : 6
                        spacing: root.compactMode ? 0 : 6

                        // Drag handle for reordering real FCs
                        Item {
                            visible: !isPseudo && !root.compactMode
                            Layout.preferredWidth: 16
                            Layout.fillHeight: true

                            Text {
                                anchors.centerIn: parent
                                text: "⋮⋮"
                                color: dragHandleMouse.containsMouse || chDelegate.isDraggingThis ? "#93c5fd" : "#64748b"
                                font.pixelSize: 12
                                font.bold: true
                            }

                            MouseArea {
                                id: dragHandleMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                preventStealing: true
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                onPressed: function (mouse) {
                                    channelsListView.dragChannelId = modelData.id;
                                    channelsListView.dragChannelTitle = modelData.title || "";
                                    channelsListView.dragFromIndex = index;
                                    channelsListView.dragTargetIndex = index;
                                    var pt = mapToItem(channelsListView, mouse.x, mouse.y);
                                    channelsListView.dragPointerY = pt.y;
                                }
                                onPositionChanged: function (mouse) {
                                    if (!pressed)
                                        return;
                                    var pt = mapToItem(channelsListView, mouse.x, mouse.y);
                                    channelsListView.dragPointerY = pt.y;
                                    channelsListView.updateDragTarget();
                                }
                                onReleased: channelsListView.finishDrag()
                                onCanceled: channelsListView.finishDrag()
                            }
                        }

                        // Avatar or compact monochromatic Pseudo-channel icon
                        Rectangle {
                            property bool isFavPseudo: modelData.id === playerController.favoritesChannelId
                            property bool isHistPseudo: modelData.id === playerController.historyChannelId
                            property bool isSearchPseudo: modelData.id === playerController.searchChannelId
                            property bool isHighVolPseudo: modelData.id === playerController.highVolumeChannelId
                            Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
                            width: isPseudo ? 22 : 34
                            height: isPseudo ? 22 : 34
                            radius: isPseudo ? 6 : 17
                            color: isPseudo ? "transparent" : "#334155"
                            clip: true

                            Text {
                                anchors.centerIn: parent
                                text: parent.isFavPseudo ? "★" : (parent.isHistPseudo ? "↺" : (parent.isSearchPseudo ? "⌕" : (parent.isHighVolPseudo ? "≋" : (isPseudo ? "◷" : (modelData.title ? modelData.title.charAt(0).toUpperCase() : "?")))))
                                color: isPseudo ? (isSelected ? "#f8fafc" : "#94a3b8") : "#f8fafc"
                                font.bold: true
                                font.pixelSize: isPseudo ? (parent.isSearchPseudo ? 15 : 13) : 13
                                visible: isPseudo || avatarImg.status !== Image.Ready
                            }

                            Image {
                                id: avatarImg
                                anchors.fill: parent
                                visible: !isPseudo
                                source: isPseudo ? "" : thumbnailCache.url(modelData.avatar || "")
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }

                            Rectangle {
                                visible: !isPseudo && chDelegate.isHighVolume
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                width: 14
                                height: 14
                                radius: 7
                                color: "#0f172a"
                                border.color: "#f59e0b"
                                border.width: 1
                                z: 2
                                Text {
                                    anchors.centerIn: parent
                                    text: "≋"
                                    color: "#fbbf24"
                                    font.pixelSize: 9
                                    font.bold: true
                                }
                            }
                        }

                        ColumnLayout {
                            id: chInfoCol
                            visible: !root.compactMode
                            spacing: 2
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0

                            Text {
                                text: modelData.title || ""
                                color: chDelegate.isExcluded ? "#cbd5e1" : "#f8fafc"
                                font.pixelSize: 12
                                font.bold: isSelected || isPseudo
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                Layout.fillWidth: true
                            }

                            Text {
                                property string subMeta: {
                                    if (isPseudo)
                                        return "";
                                    var parts = [];
                                    var lp = modelData.lastPublishedLabel || "";
                                    if (lp.length > 0)
                                        parts.push("Last: " + lp);
                                    else if ((modelData.subscribers || "").length > 0)
                                        parts.push(modelData.subscribers);
                                    if (chDelegate.isHighVolume)
                                        parts.push("High Vol");
                                    if (chDelegate.isExcluded)
                                        parts.push("Muted from Latest");
                                    return parts.join(" • ");
                                }
                                visible: subMeta.length > 0
                                text: subMeta
                                color: isSelected ? "#93c5fd" : "#94a3b8"
                                font.pixelSize: 10
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                Layout.fillWidth: true
                            }

                            // Tags preview line
                            Text {
                                visible: !isPseudo && chDelegate.chTags.length > 0
                                text: "#" + chDelegate.chTags.join("  #")
                                color: isSelected ? "#a5b4fc" : "#60a5fa"
                                font.pixelSize: 9
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                Layout.fillWidth: true
                            }
                        }

                        // Hover Edit (pencil) + 3-dot menu button for real FCs
                        Row {
                            visible: !root.compactMode && !isPseudo && (chRowMouse.containsMouse || editBtn.hovered || chMoreBtn.hovered)
                            spacing: 3
                            Layout.alignment: Qt.AlignVCenter

                            Button {
                                id: editBtn
                                text: "✎"
                                implicitWidth: 22
                                implicitHeight: 22
                                ToolTip.visible: hovered
                                ToolTip.text: "Channel Settings"
                                background: Rectangle {
                                    color: parent.hovered ? "#334155" : "#1e293b"
                                    border.color: "#475569"
                                    border.width: 1
                                    radius: 5
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: "#e2e8f0"
                                    font.pixelSize: 12
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: tagChannelDialog.openForChannel(modelData.id, modelData.title, chDelegate.chTags, chDelegate.isExcluded)
                            }

                            Button {
                                id: chMoreBtn
                                text: "⋮"
                                implicitWidth: 22
                                implicitHeight: 22
                                ToolTip.visible: hovered
                                ToolTip.text: "Channel options"
                                background: Rectangle {
                                    color: parent.hovered ? "#334155" : "#1e293b"
                                    border.color: "#475569"
                                    border.width: 1
                                    radius: 5
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: "#e2e8f0"
                                    font.pixelSize: 13
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    fcChannelContextMenu.targetChannel = modelData;
                                    fcChannelContextMenu.popup();
                                }
                            }
                        }
                    }
                }
            }

            // Helpful hint when DB has no real channels yet
            Text {
                visible: !root.compactMode && playerController.followedChannelCount === 0
                text: "No followed channels yet. Click + to search and follow channels, or sign in to import your YouTube subscriptions."
                color: "#64748b"
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }

    // Middle Pane: Selected Channel Videos (horizontally resizable)
    Rectangle {
        id: videosPane
        Layout.preferredWidth: 340
        Layout.minimumWidth: 240
        Layout.maximumWidth: 640
        Layout.fillHeight: true
        radius: 12
        color: "#0f172a"
        border.color: "#1e293b"
        border.width: 1

        // Horizontal resize handle along the right edge (8px grab area, 2px thin visual line)
        Item {
            id: videosResizeHandle
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.rightMargin: -9
            width: 8
            z: 10

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.topMargin: 12
                anchors.bottomMargin: 12
                width: 2
                radius: 1
                color: resizeMouse.containsMouse || resizeMouse.pressed ? "#38bdf8" : "#1e293b"
                opacity: resizeMouse.containsMouse || resizeMouse.pressed ? 0.85 : 0.0
                Behavior on opacity {
                    NumberAnimation {
                        duration: 120
                    }
                }
            }

            MouseArea {
                id: resizeMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                property real startX: 0
                property real startW: 0
                onPressed: function (mouse) {
                    startX = mapToItem(root, mouse.x, mouse.y).x;
                    startW = videosPane.Layout.preferredWidth;
                }
                onPositionChanged: function (mouse) {
                    if (!pressed)
                        return;
                    var curX = mapToItem(root, mouse.x, mouse.y).x;
                    var nextW = startW + (curX - startX);
                    videosPane.Layout.preferredWidth = Math.max(240, Math.min(640, nextW));
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.topMargin: 10
            anchors.bottomMargin: 10
            anchors.rightMargin: 0
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Layout.rightMargin: 10
                property bool isSearchChannel: playerController.selectedChannelId === playerController.searchChannelId
                property string selectedTitle: {
                    if (isSearchChannel) {
                        return playerController.videoSearchActive ? ("Search: " + playerController.videoSearchQuery) : "YouTube Search";
                    }
                    var list = playerController.followedChannels;
                    for (var i = 0; i < list.length; i++) {
                        if (list[i].id === playerController.selectedChannelId) {
                            return list[i].title;
                        }
                    }
                    return "Channel Videos";
                }

                Text {
                    text: parent.selectedTitle
                    color: "#f8fafc"
                    font.pixelSize: 14
                    font.bold: true
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                Button {
                    visible: !parent.isSearchChannel
                    text: playerController.channelVideosLoading ? "..." : "↻"
                    enabled: !playerController.channelVideosLoading && playerController.selectedChannelId.length > 0
                    implicitWidth: 28
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Refresh Videos"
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
                    onClicked: playerController.refreshCurrentChannelVideos()
                }
            }

            RowLayout {
                id: ytSearchBarRow
                Layout.fillWidth: true
                Layout.rightMargin: 10
                spacing: 6
                readonly property bool isGlobalSearch: playerController.selectedChannelId === playerController.searchChannelId

                TextField {
                    id: videoSearchField
                    Layout.fillWidth: true
                    implicitHeight: 30
                    placeholderText: ytSearchBarRow.isGlobalSearch ? "Search all of YouTube..." : "Filter videos in this channel..."
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    background: Rectangle {
                        color: "#0f172a"
                        border.color: videoSearchField.activeFocus ? "#ef4444" : "#334155"
                        border.width: 1
                        radius: 6
                    }
                    onTextChanged: {
                        if (!ytSearchBarRow.isGlobalSearch) {
                            playerController.setChannelVideoFilter(text);
                        }
                    }
                    onAccepted: {
                        if (ytSearchBarRow.isGlobalSearch) {
                            if (text.trim().length > 0) {
                                playerController.searchVideos(text.trim());
                            } else {
                                playerController.clearVideoSearch();
                            }
                        } else {
                            playerController.setChannelVideoFilter(text);
                        }
                    }
                }

                Button {
                    visible: videoSearchField.text.length > 0 || (ytSearchBarRow.isGlobalSearch && playerController.videoSearchActive)
                    text: "✕"
                    implicitWidth: 28
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Clear"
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
                    onClicked: {
                        videoSearchField.text = "";
                        if (ytSearchBarRow.isGlobalSearch) {
                            playerController.clearVideoSearch();
                        } else {
                            playerController.setChannelVideoFilter("");
                        }
                    }
                }

                Button {
                    visible: ytSearchBarRow.isGlobalSearch
                    text: playerController.videoSearchLoading ? "..." : "⌕"
                    enabled: !playerController.videoSearchLoading && videoSearchField.text.trim().length > 0
                    implicitWidth: 28
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Search YouTube"
                    background: Rectangle {
                        color: parent.enabled ? (parent.hovered ? "#dc2626" : "#991b1b") : "#1e293b"
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: parent.enabled ? "#f8fafc" : "#64748b"
                        font.pixelSize: 14
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: playerController.searchVideos(videoSearchField.text.trim())
                }
            }

            Connections {
                target: playerController
                function onSelectedChannelIdChanged() {
                    if (playerController.selectedChannelId === playerController.searchChannelId) {
                        videoSearchField.text = playerController.videoSearchQuery;
                        playerController.setChannelVideoFilter("");
                    } else {
                        videoSearchField.text = "";
                        playerController.setChannelVideoFilter("");
                    }
                }
            }

            // Slim loading bar shown continuously from start until completion
            RowLayout {
                visible: !ytSearchBarRow.isGlobalSearch && playerController.channelVideosLoading
                Layout.fillWidth: true
                spacing: 8

                BusyIndicator {
                    running: parent.visible
                    implicitWidth: 16
                    implicitHeight: 16
                }

                Text {
                    text: playerController.channelVideos.length > 0 ? "Loading remaining channels..." : "Loading channels..."
                    color: "#94a3b8"
                    font.pixelSize: 11
                }
            }

            Text {
                visible: ytSearchBarRow.isGlobalSearch ? (playerController.videoSearchLoading && playerController.videoSearchResults.length === 0) : (playerController.channelVideosLoading && playerController.channelVideos.length === 0)
                text: ytSearchBarRow.isGlobalSearch ? "Searching YouTube..." : "Loading videos..."
                color: "#ef4444"
                font.pixelSize: 12
            }

            Text {
                visible: ytSearchBarRow.isGlobalSearch ? (!playerController.videoSearchLoading && playerController.videoSearchResults.length === 0) : (!playerController.channelVideosLoading && videosListView.count === 0)
                text: ytSearchBarRow.isGlobalSearch ? (playerController.videoSearchActive ? "No videos found." : "Type a query and press Enter to search YouTube.") : (playerController.followedChannelCount === 0 ? "Follow channels using the + button to see latest videos." : (playerController.selectedChannelId ? "No matching videos found." : "Select a channel on the left."))
                color: "#64748b"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ListView {
                id: videosListView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                rightMargin: 10
                model: {
                    if (ytSearchBarRow.isGlobalSearch) {
                        return playerController.videoSearchResults;
                    }
                    var list = playerController.channelVideos;
                    var q = root.videoFilterQuery;
                    if (q.length === 0)
                        return list;
                    var out = [];
                    for (var i = 0; i < list.length; i++) {
                        var item = list[i];
                        var t = (item.title || "").toLowerCase();
                        var ch = (item.channelTitle || "").toLowerCase();
                        if (t.indexOf(q) !== -1 || ch.indexOf(q) !== -1) {
                            out.push(item);
                        }
                    }
                    return out;
                }
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 4000
                maximumFlickVelocity: 6000
                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function (event) {
                        var minY = videosListView.originY;
                        var maxY = minY + Math.max(0, videosListView.contentHeight - videosListView.height);
                        if (maxY <= minY)
                            return;
                        var delta = event.pixelDelta.y !== 0 ? (event.pixelDelta.y * 1.8) : (event.angleDelta.y * 2.8);
                        videosListView.contentY = Math.max(minY, Math.min(maxY, videosListView.contentY - delta));
                        event.accepted = true;
                    }
                }
                cacheBuffer: 600
                activeFocusOnTab: true

                property bool preserveScrollOnNextUpdate: false
                property real savedContentY: 0

                function pageScroll(direction) {
                    var maxY = Math.max(0, videosListView.contentHeight - videosListView.height);
                    var step = Math.max(120, videosListView.height * 0.9);
                    videosListView.contentY = Math.max(0, Math.min(maxY, videosListView.contentY + direction * step));
                }

                Keys.onPressed: function (event) {
                    if (event.key === Qt.Key_PageDown) {
                        videosListView.pageScroll(1);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_PageUp) {
                        videosListView.pageScroll(-1);
                        event.accepted = true;
                    }
                }

                Connections {
                    target: playerController
                    function onSelectedChannelIdChanged() {
                        videosListView.preserveScrollOnNextUpdate = false;
                        videosListView.savedContentY = 0;
                    }
                    function onChannelVideosChanged() {
                        if (videosListView.preserveScrollOnNextUpdate) {
                            var targetY = videosListView.savedContentY;
                            videosListView.preserveScrollOnNextUpdate = false;
                            Qt.callLater(function () {
                                var maxY = Math.max(0, videosListView.contentHeight - videosListView.height);
                                videosListView.contentY = Math.max(0, Math.min(maxY, targetY));
                            });
                        }
                    }
                }

                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function (event) {
                        var maxY = Math.max(0, videosListView.contentHeight - videosListView.height);
                        if (maxY <= 0)
                            return;
                        var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 130.0;
                        videosListView.contentY = Math.max(0, Math.min(maxY, videosListView.contentY - dy));
                        event.accepted = true;
                    }
                }

                footer: Item {
                    width: Math.max(0, videosListView.width - 12)
                    height: playerController.hasMoreVideos ? 44 : 0
                    visible: playerController.hasMoreVideos

                    Button {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: !playerController.channelVideosLoading
                        text: playerController.channelVideosLoading ? "Loading more..." : (playerController.remainingVideosCount > 0 ? (playerController.selectedChannelId === playerController.allLatestChannelId ? ("More (+2 days, " + playerController.remainingVideosCount + " remaining)") : ("More (" + Math.min(20, playerController.remainingVideosCount) + " of " + playerController.remainingVideosCount + " remaining)")) : "Load more videos...")
                        implicitHeight: 32
                        leftPadding: 16
                        rightPadding: 16
                        background: Rectangle {
                            color: parent.hovered ? "#334155" : "#1e293b"
                            border.color: parent.hovered ? "#60a5fa" : "#475569"
                            border.width: 1
                            radius: 8
                        }
                        contentItem: Text {
                            text: parent.text
                            color: "#93c5fd"
                            font.pixelSize: 12
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: {
                            videosListView.savedContentY = videosListView.contentY;
                            videosListView.preserveScrollOnNextUpdate = true;
                            playerController.loadMoreVideos();
                        }
                    }
                }

                ScrollBar.vertical: ScrollBar {
                    id: vidScrollBar
                    policy: ScrollBar.AsNeeded
                    active: hovered || pressed || videosListView.moving
                    width: 7
                    padding: 1
                    background: Rectangle {
                        color: "#1a1e293b"
                        radius: 4
                    }
                    contentItem: Rectangle {
                        implicitWidth: 5
                        radius: 3
                        color: vidScrollBar.pressed ? "#60a5fa" : (vidScrollBar.hovered ? "#94a3b8" : "#475569")
                        opacity: vidScrollBar.active ? 0.95 : 0.45
                        Behavior on opacity {
                            NumberAnimation {
                                duration: 150
                            }
                        }
                        Behavior on color {
                            ColorAnimation {
                                duration: 120
                            }
                        }
                    }
                }

                delegate: Rectangle {
                    width: Math.max(0, videosListView.width - 9)
                    height: Math.max(92, infoCol.implicitHeight + 14)
                    radius: 8
                    clip: true
                    property bool isCurrentPlaying: playerController.isCasting && playerController.videoId === modelData.videoId
                    property int watchedPct: modelData.percentWatched || 0
                    property int remoteWatchedPct: modelData.remotePercentWatched || 0
                    property bool isFavVideo: {
                        var _dep = playerController.favoriteVideosCount;
                        return playerController.isFavoriteVideo(modelData.videoId || "");
                    }
                    color: isCurrentPlaying ? "#450a0a" : (vidMouse.containsMouse || thumbHover.hovered || vidMoreBtn.hovered ? "#1e293b" : "#111827")
                    border.color: isCurrentPlaying ? "#ef4444" : (vidMouse.containsMouse || thumbHover.hovered || vidMoreBtn.hovered ? "#f87171" : "#1e293b")
                    border.width: 1

                    MouseArea {
                        id: vidMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            videosListView.forceActiveFocus();
                            playerController.manualCast(modelData.videoId);
                        }
                    }

                    // 3-dot action menu at upper-right corner of the video item
                    Button {
                        id: vidMoreBtn
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 5
                        implicitWidth: 24
                        implicitHeight: 24
                        z: 10
                        visible: true
                        text: "⋮"
                        background: Rectangle {
                            color: parent.hovered ? "#334155" : "#0f172a"
                            border.color: parent.hovered ? "#64748b" : "#334155"
                            border.width: 1
                            radius: 6
                        }
                        contentItem: Text {
                            text: parent.text
                            color: "#f8fafc"
                            font.pixelSize: 14
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: {
                            root.menuVideoData = modelData;
                            root.menuVideoIsFav = isFavVideo;
                            root.menuVideoWatchedPct = watchedPct;
                            root.menuVideoRemoteWatchedPct = remoteWatchedPct;
                            videoActionContextMenu.popup(vidMoreBtn, -140, vidMoreBtn.height + 2);
                        }
                    }

                    RowLayout {
                        z: 1
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 10

                        // Thumbnail with Duration Badge & Watched Progress Bar
                        Rectangle {
                            id: thumbBox
                            Layout.preferredWidth: 124
                            Layout.preferredHeight: 72
                            Layout.alignment: Qt.AlignVCenter
                            radius: 6
                            color: "#020617"
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: thumbnailCache.url(modelData.thumbnail || "")
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }

                            HoverHandler {
                                id: thumbHover
                            }

                            // Duration Badge
                            Rectangle {
                                visible: (modelData.duration || "").length > 0
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.rightMargin: 4
                                anchors.bottomMargin: watchedPct > 0 ? 6 : 4
                                height: 16
                                implicitWidth: durTxt.implicitWidth + 8
                                radius: 4
                                color: "#cc000000"

                                Text {
                                    id: durTxt
                                    anchors.centerIn: parent
                                    text: modelData.duration || ""
                                    color: "#ffffff"
                                    font.pixelSize: 10
                                    font.bold: true
                                }
                            }

                            // Watched Progress Bar (Account Status)
                            Rectangle {
                                visible: watchedPct > 0
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 4
                                color: "#66000000"

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: parent.width * Math.min(1.0, watchedPct / 100.0)
                                    color: "#ef4444"
                                }
                            }
                        }

                        ColumnLayout {
                            id: infoCol
                            spacing: 3
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            Layout.rightMargin: 28

                            Text {
                                id: vidTitleText
                                text: modelData.title || ""
                                color: "#f8fafc"
                                font.pixelSize: 12
                                font.bold: true
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                Layout.fillWidth: true

                                MouseArea {
                                    id: vidTitleHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.NoButton
                                }

                                ToolTip.visible: vidTitleHover.containsMouse && (modelData.title || "").length > 0
                                ToolTip.delay: 350
                                ToolTip.text: modelData.title || ""
                            }

                            // Channel name (shown in "Latest from Followed" pseudo channel)
                            Text {
                                visible: (modelData.channelTitle || "").length > 0
                                text: modelData.channelTitle || ""
                                color: "#93c5fd"
                                font.pixelSize: 10
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                property string dateStr: modelData.published || ""
                                property string durStr: modelData.duration || ""
                                property string meta: {
                                    var parts = [];
                                    if (dateStr.length > 0)
                                        parts.push("📅 " + dateStr);
                                    if (durStr.length > 0)
                                        parts.push("⏱ " + durStr);
                                    return parts.join(" • ");
                                }
                                visible: meta.length > 0
                                text: meta
                                color: "#94a3b8"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                visible: watchedPct > 0 || isCurrentPlaying
                                text: isCurrentPlaying ? "▶ Playing now" : (watchedPct >= 90 ? "✓ Watched" : ("Watched " + watchedPct + "%"))
                                color: isCurrentPlaying ? "#60a5fa" : (watchedPct >= 90 ? "#10b981" : "#f87171")
                                font.pixelSize: 10
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }
    }
}
