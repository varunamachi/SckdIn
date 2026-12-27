import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SckdIn.Media 1.0

Item {
    id: root

    property bool osdVisible: true
    property real localCurrentTime: playerController.currentTime
    property real localDuration: playerController.duration
    property bool isSeeking: false
    property string errorMessage: ""
    property bool hasPlaybackError: false
    property bool castToastVisible: false
    property bool chapterMenuOpen: false
    property bool qualityMenuOpen: false
    property bool captionMenuOpen: false
    property bool isFullscreen: false

    signal toggleFullscreenRequested

    Timer {
        id: castToastTimer
        interval: 3500
        repeat: false
        onTriggered: root.castToastVisible = false
    }

    function chapterAt(seconds) {
        var list = playerController.chapters;
        if (!list || list.length === 0)
            return "";
        var title = "";
        for (var i = 0; i < list.length; i++) {
            if (seconds >= list[i].startTime) {
                title = list[i].title;
            } else {
                break;
            }
        }
        return title;
    }

    function formatTime(totalSeconds) {
        if (!totalSeconds || isNaN(totalSeconds) || totalSeconds < 0)
            return "00:00";
        var sec = Math.floor(totalSeconds % 60);
        var min = Math.floor((totalSeconds / 60) % 60);
        var hrs = Math.floor(totalSeconds / 3600);
        var s = (sec < 10 ? "0" : "") + sec;
        var m = (min < 10 ? "0" : "") + min;
        if (hrs > 0) {
            return hrs + ":" + m + ":" + s;
        }
        return m + ":" + s;
    }

    function showOsdTemporarily() {
        osdVisible = true;
        osdHideTimer.restart();
    }

    Timer {
        id: osdHideTimer
        interval: 4000
        repeat: false
        running: false
        onTriggered: {
            if (playerController.isPlaying && !isSeeking && !root.chapterMenuOpen && !root.qualityMenuOpen && !root.captionMenuOpen) {
                root.osdVisible = false;
            }
        }
    }

    // Black background
    Rectangle {
        anchors.fill: parent
        color: "#000000"
    }

    // Native libmpv + yt-dlp Video Player (hidden while casting audio; re-enabled when casting stops)
    MpvVideoItem {
        id: mpvPlayer
        anchors.fill: parent
        visible: !playerController.tvCastMode && mpvAvailable && !chromecastService.castingYouTube
        audioFilter: equalizerController.filterString

        onPlaybackStateChanged: function (isPlay, cur, dur) {
            if (!root.isSeeking) {
                playerController.updatePlaybackState(isPlay, cur, dur);
            }
        }
        onQualityInfoChanged: function (current, available) {
            playerController.updateQualityInfo(current || "auto", available || []);
        }
        onCaptionInfoChanged: function (current, available) {
            playerController.updateCaptionInfo(current || "off", available || []);
        }
        onVideoEnded: {
            playerController.stopCast();
        }
        onErrorOccurred: function (msg) {
            playerController.logFromQml("mpv: " + msg);
            playerController.setStatus(msg);
            root.errorMessage = msg;
            root.hasPlaybackError = true;
        }
    }

    // Audio-casting screen shown while YouTube audio is cast to Chromecast Audio (video disabled)
    Rectangle {
        anchors.fill: parent
        color: "#020617"
        visible: chromecastService.castingYouTube
        z: 10

        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - 64, 460)
            spacing: 12

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                width: 240
                height: 135
                radius: 10
                color: "#0f172a"
                border.color: "#2dd4bf"
                border.width: 1
                clip: true

                Image {
                    anchors.fill: parent
                    source: playerController.videoId.length > 0 ? ("https://i.ytimg.com/vi/" + playerController.videoId + "/hqdefault.jpg") : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }

            Text {
                text: "◉ Audio is being cast to " + chromecastService.connectedDeviceName
                color: "#5eead4"
                font.pixelSize: 13
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
            }

            Text {
                text: playerController.videoTitle
                color: "#f8fafc"
                font.pixelSize: 15
                font.bold: true
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
            }

            Button {
                Layout.alignment: Qt.AlignHCenter
                text: "Stop Casting"
                implicitHeight: 32
                leftPadding: 18
                rightPadding: 18
                background: Rectangle {
                    color: parent.hovered ? "#991b1b" : "#7f1d1d"
                    border.color: "#ef4444"
                    border.width: 1
                    radius: 8
                }
                contentItem: Text {
                    text: parent.text
                    color: "#fecaca"
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: chromecastService.disconnectFromDevice()
            }
        }
    }

    // Notice shown when libmpv isn't compiled in on the host
    Rectangle {
        anchors.fill: parent
        color: "#020617"
        visible: !mpvPlayer.mpvAvailable || playerController.tvCastMode
        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - 64, 520)
            spacing: 10
            Text {
                text: playerController.tvCastMode ? "Waiting for video..." : "libmpv playback backend not compiled in"
                color: "#f8fafc"
                font.pixelSize: 18
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Text {
                text: playerController.tvCastMode ? "Select a video from your channels or search to start playback." : "Install libmpv development headers (Fedora: sudo dnf install mpv-devel, Debian/Ubuntu: sudo apt install libmpv-dev) and rebuild SckdIn."
                color: "#94a3b8"
                font.pixelSize: 13
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
        }
    }

    // Delay single-click play/pause slightly so double-click fullscreen cancels it
    Timer {
        id: singleClickTimer
        interval: 220
        repeat: false
        onTriggered: {
            playerController.togglePlay();
            root.showOsdTemporarily();
        }
    }

    // Mouse area to handle video click (play/pause), double-click (fullscreen), and OSD hover
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        onPositionChanged: root.showOsdTemporarily()
        onClicked: {
            if (root.chapterMenuOpen || root.qualityMenuOpen || root.captionMenuOpen) {
                singleClickTimer.stop();
                root.chapterMenuOpen = false;
                root.qualityMenuOpen = false;
                root.captionMenuOpen = false;
                root.showOsdTemporarily();
                return;
            }
            singleClickTimer.restart();
        }
        onDoubleClicked: {
            singleClickTimer.stop();
            root.toggleFullscreenRequested();
            root.showOsdTemporarily();
        }
    }

    // Connect Qt signals from playerController
    Connections {
        target: playerController

        function onLoadVideoRequested(videoId, startTime) {
            root.hasPlaybackError = false;
            root.errorMessage = "";
            root.chapterMenuOpen = false;
            root.qualityMenuOpen = false;
            root.captionMenuOpen = false;
            root.castToastVisible = playerController.isRemoteCast;
            if (root.castToastVisible)
                castToastTimer.restart();
            mpvPlayer.loadVideo(videoId, startTime, playerController.selectedQuality, playerController.selectedCaption, playerController.cookiesFilePath);
            root.showOsdTemporarily();
        }

        function onPlayRequested() {
            mpvPlayer.play();
            root.showOsdTemporarily();
        }

        function onPauseRequested() {
            mpvPlayer.pause();
            root.showOsdTemporarily();
        }

        function onSeekRequested(seconds) {
            mpvPlayer.seekTo(seconds);
            root.showOsdTemporarily();
        }

        function onSetVolumeRequested(vol) {
            mpvPlayer.setVolume(vol);
        }

        function onSetPlaybackSpeedRequested(rate) {
            mpvPlayer.setPlaybackSpeed(rate);
        }

        function onSetQualityRequested(quality) {
            mpvPlayer.setQuality(quality);
            root.showOsdTemporarily();
        }

        function onSetCaptionRequested(captionId) {
            mpvPlayer.setCaption(captionId);
            root.showOsdTemporarily();
        }

        function onLaunchTvCastRequested(url) {
            root.hasPlaybackError = false;
            root.errorMessage = "";
            root.chapterMenuOpen = false;
            root.qualityMenuOpen = false;
            root.captionMenuOpen = false;
            root.castToastVisible = playerController.isRemoteCast;
            if (root.castToastVisible)
                castToastTimer.restart();
            mpvPlayer.pause();
            playerController.logFromQml("TV Leanback launch ignored (WebView removed): " + url);
            root.showOsdTemporarily();
        }

        function onStopRequested() {
            mpvPlayer.stop();
        }
    }

    // ---- On-Screen Display (OSD) Overlay ----

    // Top Bar
    Rectangle {
        id: topBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 70
        opacity: root.osdVisible ? 1.0 : 0.0
        Behavior on opacity {
            NumberAnimation {
                duration: 250
            }
        }

        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: "#d0000000"
            }
            GradientStop {
                position: 1.0
                color: "#00000000"
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            spacing: 16

            Button {
                text: "◀ Disconnect"
                font.bold: true
                implicitHeight: 38
                implicitWidth: 120
                background: Rectangle {
                    color: parent.hovered ? "#475569" : "#1e293b"
                    radius: 8
                    border.color: "#64748b"
                    border.width: 1
                }
                contentItem: Text {
                    text: parent.text
                    color: "#ffffff"
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.stopCast()
            }

            Text {
                text: playerController.videoTitle
                color: "#ffffff"
                font.pixelSize: 16
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Rectangle {
                visible: playerController.isSignedIn && playerController.currentVideoWatchedPercent > 0
                height: 26
                radius: 13
                color: playerController.currentVideoWatchedPercent >= 90 ? "#064e3b" : "#1e293b"
                border.color: playerController.currentVideoWatchedPercent >= 90 ? "#10b981" : "#475569"
                border.width: 1
                implicitWidth: watchedBadgeTxt.implicitWidth + 18

                Text {
                    id: watchedBadgeTxt
                    anchors.centerIn: parent
                    text: playerController.currentVideoWatchedPercent >= 90 ? "✓ Watched" : ("Watched " + playerController.currentVideoWatchedPercent + "%")
                    color: playerController.currentVideoWatchedPercent >= 90 ? "#6ee7b7" : "#cbd5e1"
                    font.pixelSize: 11
                    font.bold: true
                }
            }

            Button {
                visible: playerController.tvCastMode
                text: root.isFullscreen ? "🗗" : "⛶"
                font.pixelSize: 16
                implicitWidth: 38
                implicitHeight: 34
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#990f172a"
                    radius: 8
                    border.color: "#334155"
                    border.width: 1
                }
                contentItem: Text {
                    text: parent.text
                    color: "#f8fafc"
                    font.pixelSize: 16
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    root.toggleFullscreenRequested();
                    root.showOsdTemporarily();
                }
            }
        }
    }

    // Bottom controls and chapter/quality/caption drawers are now hosted in the shared GlobalPlayerBar.
    Rectangle {
        id: bottomBar
        visible: false
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 0
    }

    // Quality Selector Drawer Popup
    Rectangle {
        id: qualityDrawer
        visible: root.qualityMenuOpen && root.osdVisible
        anchors.bottom: bottomBar.top
        anchors.bottomMargin: 8
        anchors.right: parent.right
        anchors.rightMargin: 24
        width: 210
        height: Math.min(280, qualityListView.contentHeight + 52)
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 15

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Video Quality"
                    color: "#f8fafc"
                    font.pixelSize: 13
                    font.bold: true
                    Layout.fillWidth: true
                }
                Button {
                    text: "✕"
                    implicitWidth: 26
                    implicitHeight: 26
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "transparent"
                        radius: 13
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#94a3b8"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: root.qualityMenuOpen = false
                }
            }

            ListView {
                id: qualityListView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: playerController.availableQualities

                delegate: Rectangle {
                    width: qualityListView.width
                    height: 32
                    radius: 6
                    property bool isSelected: playerController.selectedQuality === modelData.id
                    color: qMouse.containsMouse ? "#334155" : (isSelected ? "#1e293b" : "transparent")
                    border.color: isSelected ? "#ef4444" : "transparent"
                    border.width: isSelected ? 1 : 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        Text {
                            text: isSelected ? "✓" : ""
                            color: "#f87171"
                            font.pixelSize: 12
                            font.bold: true
                            Layout.preferredWidth: 14
                        }

                        Text {
                            text: modelData.label
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: isSelected
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: qMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            playerController.setQuality(modelData.id);
                            root.qualityMenuOpen = false;
                            root.showOsdTemporarily();
                        }
                    }
                }
            }
        }
    }

    // Captions Selector Drawer Popup
    Rectangle {
        id: captionDrawer
        visible: root.captionMenuOpen && root.osdVisible
        anchors.bottom: bottomBar.top
        anchors.bottomMargin: 8
        anchors.right: parent.right
        anchors.rightMargin: 24
        width: 240
        height: Math.min(280, captionListView.contentHeight + 52)
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 15

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Subtitles / CC"
                    color: "#f8fafc"
                    font.pixelSize: 13
                    font.bold: true
                    Layout.fillWidth: true
                }
                Button {
                    text: "✕"
                    implicitWidth: 26
                    implicitHeight: 26
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "transparent"
                        radius: 13
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#94a3b8"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: root.captionMenuOpen = false
                }
            }

            ListView {
                id: captionListView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: playerController.availableCaptions

                delegate: Rectangle {
                    width: captionListView.width
                    height: 32
                    radius: 6
                    property bool isSelected: playerController.selectedCaption === modelData.id
                    color: cMouse.containsMouse ? "#334155" : (isSelected ? "#1e293b" : "transparent")
                    border.color: isSelected ? "#ef4444" : "transparent"
                    border.width: isSelected ? 1 : 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        Text {
                            text: isSelected ? "✓" : ""
                            color: "#f87171"
                            font.pixelSize: 12
                            font.bold: true
                            Layout.preferredWidth: 14
                        }

                        Text {
                            text: modelData.label
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: isSelected
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: cMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            playerController.setCaption(modelData.id);
                            root.captionMenuOpen = false;
                            root.showOsdTemporarily();
                        }
                    }
                }
            }
        }
    }

    // Chapter List Drawer Popup
    Rectangle {
        id: chapterDrawer
        visible: root.chapterMenuOpen && root.osdVisible && playerController.chapters.length > 0
        anchors.bottom: bottomBar.top
        anchors.bottomMargin: 8
        anchors.left: parent.left
        anchors.leftMargin: 24
        width: Math.min(360, parent.width - 48)
        height: Math.min(300, chapterListView.contentHeight + 52)
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 15

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Chapters (" + playerController.chapters.length + ")"
                    color: "#f8fafc"
                    font.pixelSize: 13
                    font.bold: true
                    Layout.fillWidth: true
                }
                Button {
                    text: "✕"
                    implicitWidth: 26
                    implicitHeight: 26
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "transparent"
                        radius: 13
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#94a3b8"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: root.chapterMenuOpen = false
                }
            }

            ListView {
                id: chapterListView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: playerController.chapters

                delegate: Rectangle {
                    width: chapterListView.width
                    height: 34
                    radius: 6
                    property bool isCurrent: {
                        var nextStart = (index + 1 < playerController.chapters.length) ? playerController.chapters[index + 1].startTime : 1e12;
                        return playerController.currentTime >= modelData.startTime && playerController.currentTime < nextStart;
                    }
                    color: chMouse.containsMouse ? "#334155" : (isCurrent ? "#1e293b" : "transparent")
                    border.color: isCurrent ? "#ef4444" : "transparent"
                    border.width: isCurrent ? 1 : 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10

                        Text {
                            text: modelData.timeLabel
                            color: isCurrent ? "#f87171" : "#38bdf8"
                            font.pixelSize: 12
                            font.family: "Monospace"
                            font.bold: true
                        }

                        Text {
                            text: modelData.title
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: isCurrent
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: chMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            playerController.seek(modelData.startTime);
                            root.chapterMenuOpen = false;
                            root.showOsdTemporarily();
                        }
                    }
                }
            }
        }
    }

    // Playback Error Overlay
    Rectangle {
        id: errorOverlay
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 40)
        implicitHeight: errorLayout.implicitHeight + 40
        radius: 16
        color: "#0f172a"
        border.color: "#ef4444"
        border.width: 1.5
        visible: root.hasPlaybackError

        ColumnLayout {
            id: errorLayout
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            RowLayout {
                spacing: 10
                Text {
                    text: "⚠️"
                    font.pixelSize: 22
                }
                Text {
                    text: "Playback Unavailable"
                    color: "#f87171"
                    font.pixelSize: 16
                    font.bold: true
                }
            }

            Text {
                text: root.errorMessage.length > 0 ? root.errorMessage : "Video could not be loaded."
                color: "#e2e8f0"
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Text {
                text: "The video may have embedding disabled by the creator, be region restricted, or be private."
                color: "#94a3b8"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Button {
                text: "Back to Standby"
                font.bold: true
                implicitHeight: 38
                Layout.fillWidth: true
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    radius: 8
                    border.color: "#64748b"
                }
                contentItem: Text {
                    text: parent.text
                    color: "#ffffff"
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.stopCast()
            }
        }
    }
}
