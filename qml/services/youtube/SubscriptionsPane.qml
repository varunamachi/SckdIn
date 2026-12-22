import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine

RowLayout {
    id: root
    spacing: 12

    property var webProfile: null
    readonly property bool compactMode: playerController.fcCompactMode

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
            text: "✎  Edit Channel..."
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#ffffff" : "#e2e8f0"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#1e3a8a" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (fcChannelContextMenu.targetChannel) {
                    tagChannelDialog.openForChannel(
                        fcChannelContextMenu.targetChannel.id,
                        fcChannelContextMenu.targetChannel.title,
                        fcChannelContextMenu.targetChannel.tags || [],
                        fcChannelContextMenu.targetChannel.excludeFromLatest === true);
                }
            }
        }
    }

    Menu {
        id: latestVideoContextMenu
        property string targetChannelId: ""
        property string targetChannelTitle: ""
        property var targetVideo: null
        property bool isFavorite: false

        background: Rectangle {
            implicitWidth: 225
            color: "#0f172a"
            border.color: "#334155"
            border.width: 1
            radius: 8
        }

        MenuItem {
            text: latestVideoContextMenu.isFavorite ? "Remove from Favourites" : "Add to Favourites"
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#ffffff" : (latestVideoContextMenu.isFavorite ? "#fde68a" : "#facc15")
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#1e3a8a" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (latestVideoContextMenu.targetVideo) {
                    playerController.toggleFavoriteVideo(latestVideoContextMenu.targetVideo);
                }
            }
        }

        MenuItem {
            visible: playerController.isSignedIn
                     && latestVideoContextMenu.targetVideo !== null
                     && ((latestVideoContextMenu.targetVideo.remotePercentWatched || 0) > 0)
            height: visible ? implicitHeight : 0
            text: "Sync progress from account (" + ((latestVideoContextMenu.targetVideo && latestVideoContextMenu.targetVideo.remotePercentWatched) || 0) + "%)"
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#ffffff" : "#93c5fd"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#1e3a8a" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (latestVideoContextMenu.targetVideo && latestVideoContextMenu.targetVideo.videoId) {
                    videosListView.savedContentY = videosListView.contentY;
                    videosListView.preserveScrollOnNextUpdate = true;
                    playerController.syncVideoProgressFromAccount(latestVideoContextMenu.targetVideo.videoId);
                }
            }
        }

        MenuItem {
            visible: playerController.selectedChannelId === playerController.allLatestChannelId
                     && latestVideoContextMenu.targetChannelId.length > 0
            height: visible ? implicitHeight : 0
            text: "Go to " + latestVideoContextMenu.targetChannelTitle
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#ffffff" : "#e2e8f0"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#1e3a8a" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (latestVideoContextMenu.targetChannelId.length > 0) {
                    playerController.selectChannel(latestVideoContextMenu.targetChannelId);
                }
            }
        }

        MenuItem {
            visible: playerController.selectedChannelId === playerController.allLatestChannelId
                     && latestVideoContextMenu.targetChannelId.length > 0
            height: visible ? implicitHeight : 0
            text: "Exclude from Latest videos"
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#ffffff" : "#fca5a5"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                color: parent.highlighted ? "#7f1d1d" : "transparent"
                radius: 6
            }
            onTriggered: {
                if (latestVideoContextMenu.targetChannelId.length > 0) {
                    playerController.setChannelExcludeFromLatest(latestVideoContextMenu.targetChannelId, true);
                }
            }
        }
    }

    // Hidden muted WebEngineView sharing root.webProfile to let YouTube's real player
    // record watch history & resume progress when user clicks push (⇡).
    WebEngineView {
        id: historySyncWebView
        visible: false
        width: 1
        height: 1
        audioMuted: true
        settings.playbackRequiresUserGesture: false
        url: "about:blank"

        property string pendingVideoId: ""
        property real pendingSeconds: 0

        Binding on profile {
            value: root.webProfile
            when: root.webProfile !== null
        }

        Timer {
            id: historySyncFinishTimer
            interval: 4000
            repeat: false
            onTriggered: {
                historySyncTimeoutTimer.stop();
                var vid = historySyncWebView.pendingVideoId;
                var secs = historySyncWebView.pendingSeconds;
                historySyncWebView.pendingVideoId = "";
                historySyncWebView.url = "about:blank";
                if (vid.length > 0) {
                    playerController.onWatchHistoryPushFinished(vid, true, secs);
                }
            }
        }

        Timer {
            id: historySyncTimeoutTimer
            interval: 15000
            repeat: false
            onTriggered: {
                historySyncFinishTimer.stop();
                var vid = historySyncWebView.pendingVideoId;
                var secs = historySyncWebView.pendingSeconds;
                historySyncWebView.pendingVideoId = "";
                historySyncWebView.url = "about:blank";
                if (vid.length > 0) {
                    playerController.onWatchHistoryPushFinished(vid, false, secs);
                }
            }
        }

        Connections {
            target: playerController
            function onPushWatchHistoryRequested(videoId, startSeconds) {
                historySyncFinishTimer.stop();
                historySyncTimeoutTimer.stop();
                historySyncWebView.pendingVideoId = videoId;
                historySyncWebView.pendingSeconds = startSeconds;
                historySyncWebView.url = "https://www.youtube.com/watch?v=" + encodeURIComponent(videoId)
                                         + "&t=" + Math.max(0, Math.floor(startSeconds)) + "s";
                historySyncTimeoutTimer.start();
            }
        }

        onLoadingChanged: function(info) {
            if (info.status === WebEngineView.LoadSucceededStatus && historySyncWebView.pendingVideoId.length > 0) {
                var targetSec = Math.max(0, historySyncWebView.pendingSeconds);
                historySyncWebView.runJavaScript(
                    "(function() {" +
                    "  var v = document.querySelector('video');" +
                    "  if (v) { v.muted = true; if (" + targetSec + " > 0) v.currentTime = " + targetSec + "; v.play().catch(function(){}); }" +
                    "})()"
                );
                historySyncFinishTimer.restart();
            }
        }
    }

    // Hidden WebEngineView sharing root.webProfile to extract authenticated ytInitialData
    WebEngineView {
        id: subScraperWebView
        visible: false
        width: 1
        height: 1
        property string scrapeMode: "channels"
        property string scrapeChannelId: ""

        Binding on profile {
            value: root.webProfile
            when: root.webProfile !== null
        }

        Connections {
            target: playerController
            function onSubscriptionsFallbackRequested() {
                subScraperWebView.scrapeMode = "channels";
                subScraperWebView.url = "https://www.youtube.com/feed/channels?t=" + Date.now();
            }
            function onChannelVideosFallbackRequested(channelId, url) {
                subScraperWebView.scrapeMode = "videos";
                subScraperWebView.scrapeChannelId = channelId;
                subScraperWebView.url = url;
            }
        }

        onLoadingChanged: function(info) {
            if (info.status === WebEngineView.LoadSucceededStatus && playerController.isSignedIn) {
                var mode = subScraperWebView.scrapeMode;
                var chId = subScraperWebView.scrapeChannelId;
                subScraperWebView.runJavaScript("JSON.stringify(window.ytInitialData || {})", function(res) {
                    if (!res || res.length <= 10) return;
                    if (mode === "videos" && chId.length > 0) {
                        playerController.parseChannelVideosJson(chId, res);
                    } else {
                        playerController.parseSubscriptionsJson(res);
                    }
                });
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
        Behavior on Layout.preferredWidth { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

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
                    text: "+"
                    implicitWidth: 28
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Search & Add Channel"
                    background: Rectangle {
                        color: parent.hovered ? "#2563eb" : "#1e3a8a"
                        border.color: "#3b82f6"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#ffffff"
                        font.pixelSize: 15
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: addChannelDialog.open()
                }

                Button {
                    text: playerController.subscriptionsLoading ? "..." : "↻"
                    enabled: !playerController.subscriptionsLoading
                    implicitWidth: 28
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: playerController.isSignedIn
                                  ? "Import new subscriptions & refresh timestamps"
                                  : "Refresh channel timestamps"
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
                    onClicked: playerController.refreshSubscriptions()
                }
            }

            // Compact header (Expand + Add Channel side-by-side)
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
                    Layout.fillWidth: true
                    text: "+"
                    implicitWidth: 32
                    implicitHeight: 28
                    ToolTip.visible: hovered
                    ToolTip.text: "Search & Add Channel"
                    background: Rectangle {
                        color: parent.hovered ? "#2563eb" : "#1e3a8a"
                        border.color: "#3b82f6"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#ffffff"
                        font.pixelSize: 15
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: addChannelDialog.open()
                }
            }

            // Tag filter dropdown ("All" by default)
            ComboBox {
                id: tagFilterCombo
                visible: !root.compactMode
                Layout.fillWidth: true
                implicitHeight: 30
                model: ["All"].concat(playerController.allTags)
                currentIndex: {
                    var sel = playerController.selectedTag;
                    if (!sel || sel.length === 0) return 0;
                    for (var i = 0; i < playerController.allTags.length; i++) {
                        if (playerController.allTags[i].toLowerCase() === sel.toLowerCase()) {
                            return i + 1;
                        }
                    }
                    return 0;
                }
                onActivated: function(index) {
                    var val = (index <= 0) ? "" : model[index];
                    playerController.setSelectedTag(val);
                }

                background: Rectangle {
                    color: "#1e293b"
                    border.color: tagFilterCombo.activeFocus ? "#3b82f6" : "#334155"
                    border.width: 1
                    radius: 6
                }

                contentItem: Text {
                    leftPadding: 10
                    rightPadding: 24
                    text: tagFilterCombo.currentIndex === 0
                          ? "Tag: All"
                          : ("Tag: " + tagFilterCombo.displayText)
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }

                popup: Popup {
                    y: tagFilterCombo.height + 2
                    width: tagFilterCombo.width
                    implicitHeight: Math.min(contentItem.implicitHeight + 8, 260)
                    padding: 4
                    background: Rectangle {
                        color: "#0f172a"
                        border.color: "#334155"
                        border.width: 1
                        radius: 8
                    }
                    contentItem: ListView {
                        clip: true
                        implicitHeight: contentHeight
                        model: tagFilterCombo.popup.visible ? tagFilterCombo.delegateModel : null
                        currentIndex: tagFilterCombo.highlightedIndex
                    }
                }

                delegate: ItemDelegate {
                    width: tagFilterCombo.width - 8
                    height: 28
                    contentItem: Text {
                        text: modelData
                        color: highlighted ? "#ffffff" : "#e2e8f0"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    background: Rectangle {
                        color: highlighted ? "#1e3a8a" : "transparent"
                        radius: 5
                    }
                }
            }

            ListView {
                id: channelsListView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 5
                rightMargin: root.compactMode ? 0 : 10
                model: playerController.followedChannels
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 3000
                maximumFlickVelocity: 4000
                cacheBuffer: 400
                activeFocusOnTab: true

                function pageScroll(direction) {
                    var maxY = Math.max(0, channelsListView.contentHeight - channelsListView.height);
                    var step = Math.max(100, channelsListView.height * 0.9);
                    channelsListView.contentY = Math.max(0, Math.min(maxY, channelsListView.contentY + direction * step));
                }

                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_PageDown) {
                        channelsListView.pageScroll(1);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_PageUp) {
                        channelsListView.pageScroll(-1);
                        event.accepted = true;
                    }
                }

                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(event) {
                        var maxY = Math.max(0, channelsListView.contentHeight - channelsListView.height);
                        if (maxY <= 0) return;
                        var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 110.0;
                        channelsListView.contentY = Math.max(0, Math.min(maxY, channelsListView.contentY - dy));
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
                        if (list[i].isPseudo !== true) return i;
                    }
                    return list.length;
                }

                function updateDragTarget() {
                    if (dragChannelId.length === 0) return;
                    var minIdx = firstRealIndex();
                    var contentYPos = channelsListView.contentY + dragPointerY;
                    var idx = channelsListView.indexAt(10, Math.max(0, Math.min(channelsListView.contentHeight - 1, contentYPos)));
                    if (idx === -1) {
                        idx = (contentYPos < 96) ? minIdx : (channelsListView.count - 1);
                    }
                    if (idx < minIdx) idx = minIdx;
                    if (idx >= channelsListView.count) idx = channelsListView.count - 1;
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
                        if (maxScroll <= 0) return;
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
                    active: !root.compactMode
                    width: root.compactMode ? 0 : 8
                    contentItem: Rectangle {
                        implicitWidth: 6
                        radius: 3
                        color: chScrollBar.pressed ? "#60a5fa" : "#475569"
                    }
                }

                delegate: Rectangle {
                    id: chDelegate
                    width: root.compactMode ? channelsListView.width : Math.max(0, channelsListView.width - 12)
                    property bool isPseudo: modelData.isPseudo === true
                    property bool isSelected: playerController.selectedChannelId === modelData.id
                    property bool isDraggingThis: channelsListView.dragChannelId === modelData.id
                    property bool isDropTarget: !isPseudo
                                                && channelsListView.dragChannelId.length > 0
                                                && channelsListView.dragTargetIndex === index
                                                && channelsListView.dragFromIndex !== index
                    property bool isExcluded: modelData.excludeFromLatest === true
                    property var chTags: modelData.tags || []
                    height: root.compactMode ? 46 : (isPseudo ? 48 : (chTags.length > 0 ? 64 : 52))
                    radius: 8
                    opacity: isDraggingThis ? 0.35 : 1.0
                    color: isSelected
                           ? (isPseudo ? "#312e81" : "#1e3a8a")
                           : (chRowMouse.containsMouse || editBtn.hovered || dragHandleMouse.containsMouse
                              ? "#1e293b"
                              : (isPseudo ? "#172033" : "transparent"))
                    border.color: isDropTarget
                                  ? "#60a5fa"
                                  : (isSelected
                                     ? (isPseudo ? "#818cf8" : "#3b82f6")
                                     : (isPseudo ? "#334155" : "transparent"))
                    border.width: (isDropTarget || isSelected || isPseudo) ? 1 : 0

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
                        color: "#3b82f6"
                    }

                    MouseArea {
                        id: chRowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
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
                                color: dragHandleMouse.containsMouse || chDelegate.isDraggingThis
                                       ? "#93c5fd"
                                       : "#64748b"
                                font.pixelSize: 12
                                font.bold: true
                            }

                            MouseArea {
                                id: dragHandleMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                preventStealing: true
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                onPressed: function(mouse) {
                                    channelsListView.dragChannelId = modelData.id;
                                    channelsListView.dragChannelTitle = modelData.title || "";
                                    channelsListView.dragFromIndex = index;
                                    channelsListView.dragTargetIndex = index;
                                    var pt = mapToItem(channelsListView, mouse.x, mouse.y);
                                    channelsListView.dragPointerY = pt.y;
                                }
                                onPositionChanged: function(mouse) {
                                    if (!pressed) return;
                                    var pt = mapToItem(channelsListView, mouse.x, mouse.y);
                                    channelsListView.dragPointerY = pt.y;
                                    channelsListView.updateDragTarget();
                                }
                                onReleased: channelsListView.finishDrag()
                                onCanceled: channelsListView.finishDrag()
                            }
                        }

                        // Avatar or Pseudo-channel icon
                        Rectangle {
                            property bool isFavPseudo: modelData.id === playerController.favoritesChannelId
                            Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
                            width: 34
                            height: 34
                            radius: isPseudo ? 8 : 17
                            color: isFavPseudo ? "#854d0e" : (isPseudo ? "#4f46e5" : "#334155")
                            clip: true

                            Text {
                                anchors.centerIn: parent
                                text: parent.isFavPseudo ? "★" : (isPseudo ? "⚡" : (modelData.title ? modelData.title.charAt(0).toUpperCase() : "?"))
                                color: parent.isFavPseudo ? "#facc15" : "#f8fafc"
                                font.bold: true
                                font.pixelSize: isPseudo ? 16 : 13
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
                        }

                        ColumnLayout {
                            visible: !root.compactMode
                            spacing: 2
                            Layout.fillWidth: true

                            Text {
                                text: modelData.title || ""
                                color: chDelegate.isExcluded ? "#cbd5e1" : "#f8fafc"
                                font.pixelSize: 12
                                font.bold: isSelected || isPseudo
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                property string subMeta: {
                                    if (isPseudo) return modelData.lastPublishedLabel || "Latest uploads";
                                    var parts = [];
                                    var lp = modelData.lastPublishedLabel || "";
                                    if (lp.length > 0) parts.push("Last: " + lp);
                                    else if ((modelData.subscribers || "").length > 0) parts.push(modelData.subscribers);
                                    if (chDelegate.isExcluded) parts.push("Muted from Latest");
                                    return parts.join(" • ");
                                }
                                visible: subMeta.length > 0
                                text: subMeta
                                color: isSelected ? "#93c5fd" : "#94a3b8"
                                font.pixelSize: 10
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            // Tags preview line
                            Text {
                                visible: !isPseudo && chDelegate.chTags.length > 0
                                text: "#" + chDelegate.chTags.join("  #")
                                color: isSelected ? "#a5b4fc" : "#60a5fa"
                                font.pixelSize: 9
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        // Hover Edit (pencil icon) button for real FCs
                        Button {
                            id: editBtn
                            visible: !root.compactMode && !isPseudo && (chRowMouse.containsMouse || editBtn.hovered)
                            text: "✎"
                            implicitWidth: 24
                            implicitHeight: 24
                            Layout.alignment: Qt.AlignVCenter
                            ToolTip.visible: hovered
                            ToolTip.text: "Edit"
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
                            onClicked: tagChannelDialog.openForChannel(
                                           modelData.id,
                                           modelData.title,
                                           chDelegate.chTags,
                                           chDelegate.isExcluded)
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

        // Horizontal resize handle along the right edge
        Rectangle {
            id: videosResizeHandle
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.rightMargin: -9
            width: 8
            z: 10
            color: resizeMouse.containsMouse || resizeMouse.pressed ? "#38bdf8" : "transparent"
            opacity: resizeMouse.containsMouse || resizeMouse.pressed ? 0.45 : 0.0
            radius: 4

            MouseArea {
                id: resizeMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                property real startX: 0
                property real startW: 0
                onPressed: function(mouse) {
                    startX = mapToItem(root, mouse.x, mouse.y).x;
                    startW = videosPane.Layout.preferredWidth;
                }
                onPositionChanged: function(mouse) {
                    if (!pressed) return;
                    var curX = mapToItem(root, mouse.x, mouse.y).x;
                    var nextW = startW + (curX - startX);
                    videosPane.Layout.preferredWidth = Math.max(240, Math.min(640, nextW));
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                property string selectedTitle: {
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

            Text {
                visible: playerController.channelVideosLoading && playerController.channelVideos.length === 0
                text: "Loading videos..."
                color: "#38bdf8"
                font.pixelSize: 12
            }

            Text {
                visible: !playerController.channelVideosLoading && playerController.channelVideos.length === 0
                text: playerController.followedChannelCount === 0
                      ? "Follow channels using the + button to see latest videos."
                      : (playerController.selectedChannelId ? "No videos found." : "Select a channel on the left.")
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
                model: playerController.channelVideos
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 3000
                maximumFlickVelocity: 4000
                cacheBuffer: 600
                activeFocusOnTab: true

                property bool preserveScrollOnNextUpdate: false
                property real savedContentY: 0

                function pageScroll(direction) {
                    var maxY = Math.max(0, videosListView.contentHeight - videosListView.height);
                    var step = Math.max(120, videosListView.height * 0.9);
                    videosListView.contentY = Math.max(0, Math.min(maxY, videosListView.contentY + direction * step));
                }

                Keys.onPressed: function(event) {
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
                            Qt.callLater(function() {
                                var maxY = Math.max(0, videosListView.contentHeight - videosListView.height);
                                videosListView.contentY = Math.max(0, Math.min(maxY, targetY));
                            });
                        }
                    }
                }

                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(event) {
                        var maxY = Math.max(0, videosListView.contentHeight - videosListView.height);
                        if (maxY <= 0) return;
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
                        text: playerController.channelVideosLoading
                              ? "Loading more..."
                              : (playerController.remainingVideosCount > 0
                                 ? ("More (" + Math.min(20, playerController.remainingVideosCount) + " of " + playerController.remainingVideosCount + " remaining)")
                                 : "Load more videos...")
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
                    active: true
                    width: 8
                    contentItem: Rectangle {
                        implicitWidth: 6
                        radius: 3
                        color: vidScrollBar.pressed ? "#60a5fa" : "#475569"
                    }
                }

                delegate: Rectangle {
                    width: Math.max(0, videosListView.width - 12)
                    height: 92
                    radius: 8
                    property bool isCurrentPlaying: playerController.isCasting && playerController.videoId === modelData.videoId
                    property int watchedPct: modelData.percentWatched || 0
                    property int remoteWatchedPct: modelData.remotePercentWatched || 0
                    property bool isFavVideo: {
                        var _dep = playerController.favoriteVideosCount;
                        return playerController.isFavoriteVideo(modelData.videoId || "");
                    }
                    color: isCurrentPlaying ? "#1e3a8a" : (vidMouse.containsMouse || vidFavBtn.hovered || vidSyncBtn.hovered ? "#1e293b" : "#111827")
                    border.color: isCurrentPlaying ? "#ef4444" : (vidMouse.containsMouse || vidFavBtn.hovered || vidSyncBtn.hovered ? "#3b82f6" : "#1e293b")
                    border.width: 1

                    MouseArea {
                        id: vidMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton) {
                                latestVideoContextMenu.targetVideo = modelData;
                                latestVideoContextMenu.isFavorite = playerController.isFavoriteVideo(modelData.videoId || "");
                                latestVideoContextMenu.targetChannelId = modelData.channelId || "";
                                latestVideoContextMenu.targetChannelTitle = modelData.channelTitle || "Channel";
                                latestVideoContextMenu.popup();
                                return;
                            }
                            videosListView.forceActiveFocus();
                            playerController.manualCast(modelData.videoId);
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 10

                        // Thumbnail with Duration Badge & Watched Progress Bar
                        Rectangle {
                            width: 124
                            height: 72
                            radius: 6
                            color: "#020617"
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: thumbnailCache.url(modelData.thumbnail || "")
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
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
                            spacing: 3
                            Layout.fillWidth: true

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
                                    if (dateStr.length > 0) parts.push("📅 " + dateStr);
                                    if (durStr.length > 0) parts.push("⏱ " + durStr);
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
                            }
                        }

                        // Right-side action buttons: Sync from account (top), Push to account (below), Favourite toggle
                        ColumnLayout {
                            Layout.alignment: Qt.AlignTop
                            spacing: 4

                            Button {
                                id: vidSyncBtn
                                implicitWidth: 26
                                implicitHeight: 26
                                visible: playerController.isSignedIn && remoteWatchedPct > 0
                                text: "⇣"
                                ToolTip.visible: hovered
                                ToolTip.text: "Sync progress from account (" + remoteWatchedPct + "%)"
                                background: Rectangle {
                                    color: parent.hovered ? "#1e3a8a" : "#0f172a"
                                    border.color: remoteWatchedPct > watchedPct ? "#3b82f6" : "#475569"
                                    border.width: 1
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: remoteWatchedPct > watchedPct ? "#93c5fd" : "#cbd5e1"
                                    font.pixelSize: 14
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    videosListView.savedContentY = videosListView.contentY;
                                    videosListView.preserveScrollOnNextUpdate = true;
                                    playerController.syncVideoProgressFromAccount(modelData.videoId || "");
                                }
                            }

                            Button {
                                id: vidPushBtn
                                implicitWidth: 26
                                implicitHeight: 26
                                visible: playerController.isSignedIn && watchedPct > 0
                                text: "⇡"
                                ToolTip.visible: hovered
                                ToolTip.text: "Push local progress to account (" + watchedPct + "%)"
                                background: Rectangle {
                                    color: parent.hovered ? "#065f46" : "#0f172a"
                                    border.color: watchedPct > remoteWatchedPct ? "#10b981" : "#475569"
                                    border.width: 1
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: watchedPct > remoteWatchedPct ? "#6ee7b7" : "#cbd5e1"
                                    font.pixelSize: 14
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    videosListView.savedContentY = videosListView.contentY;
                                    videosListView.preserveScrollOnNextUpdate = true;
                                    playerController.syncVideoProgressToAccount(modelData.videoId || "");
                                }
                            }

                            Button {
                                id: vidFavBtn
                                visible: isFavVideo || vidMouse.containsMouse || vidFavBtn.hovered || vidSyncBtn.hovered || vidPushBtn.hovered
                                text: isFavVideo ? "★" : "☆"
                                implicitWidth: 26
                                implicitHeight: 26
                                ToolTip.visible: hovered
                                ToolTip.text: isFavVideo ? "Remove from Favourites" : "Add to Favourites"
                                background: Rectangle {
                                    color: isFavVideo
                                           ? (parent.hovered ? "#78350f" : "#451a03")
                                           : (parent.hovered ? "#334155" : "#1e293b")
                                    border.color: isFavVideo ? "#f59e0b" : "#475569"
                                    border.width: 1
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: isFavVideo ? "#facc15" : "#cbd5e1"
                                    font.pixelSize: 13
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: playerController.toggleFavoriteVideo(modelData)
                            }
                        }
                    }
                }
            }
        }
    }
}
