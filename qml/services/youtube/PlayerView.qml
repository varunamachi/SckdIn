import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine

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
    property var webProfile: null
    property var tvWebProfile: null

    signal toggleFullscreenRequested()

    Timer {
        id: castToastTimer
        interval: 3500
        repeat: false
        onTriggered: root.castToastVisible = false
    }

    function chapterAt(seconds) {
        var list = playerController.chapters;
        if (!list || list.length === 0) return "";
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
        if (!totalSeconds || isNaN(totalSeconds) || totalSeconds < 0) return "00:00";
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

    // WebEngine View running YouTube Iframe Player (for Subscriptions & Test Video)
    WebEngineView {
        id: webView
        anchors.fill: parent
        visible: !playerController.tvCastMode
        url: playerController.playerUrl

        Binding on profile {
            value: root.webProfile
            when: root.webProfile !== null
        }
        settings.localContentCanAccessRemoteUrls: true
        settings.localContentCanAccessFileUrls: true
        settings.playbackRequiresUserGesture: false
        settings.javascriptCanOpenWindows: false

        onLoadingChanged: function(loadingInfo) {
            if (loadingInfo.status === WebEngineView.LoadSucceededStatus) {
                if (playerController.videoId && playerController.isCasting) {
                    webView.runJavaScript("loadVideo('" + playerController.videoId + "', " + playerController.currentTime + ");");
                }
            }
        }

        onJavaScriptConsoleMessage: function(level, message, lineNumber, sourceID) {
            if (message.indexOf("YT_TICK:") === 0) {
                var parts = message.split(":");
                if (parts.length >= 4) {
                    var isPlay = (parts[1] === "true");
                    var cur = parseFloat(parts[2]) || 0;
                    var dur = parseFloat(parts[3]) || 0;
                    if (!root.isSeeking) {
                        playerController.updatePlaybackState(isPlay, cur, dur);
                    }
                }
            } else if (message.indexOf("YT_EVENT:STATE:") === 0) {
                var stateParts = message.split(":");
                if (stateParts.length >= 4) {
                    var st = stateParts[2];
                    var isPlaying = (st === "PLAYING");
                    var curTime = parseFloat(stateParts[3]) || 0;
                    var durTime = parseFloat(stateParts[4]) || 0;
                    playerController.updatePlaybackState(isPlaying, curTime, durTime);
                }
            } else if (message.indexOf("YT_EVENT:READY") === 0 || message.indexOf("YT_API_READY") === 0) {
                if (playerController.videoId && playerController.isCasting) {
                    webView.runJavaScript("loadVideo('" + playerController.videoId + "', " + playerController.currentTime + ");");
                }
            } else if (message.indexOf("YT_EVENT:QUALITIES:") === 0) {
                try {
                    var qPayload = JSON.parse(message.substring("YT_EVENT:QUALITIES:".length));
                    playerController.updateQualityInfo(qPayload.current || "auto", qPayload.available || []);
                } catch (e) {}
            } else if (message.indexOf("YT_EVENT:CAPTIONS:") === 0) {
                try {
                    var cPayload = JSON.parse(message.substring("YT_EVENT:CAPTIONS:".length));
                    playerController.updateCaptionInfo(cPayload.current || "off", cPayload.available || []);
                } catch (e) {}
            } else if (message.indexOf("YT_EVENT:ERROR:") === 0) {
                var errCode = message.substring("YT_EVENT:ERROR:".length);
                var errText = "Error " + errCode;
                if (errCode === "2") errText = "Invalid video parameter";
                else if (errCode === "5") errText = "HTML5 player error";
                else if (errCode === "100") errText = "Video not found or removed";
                else if (errCode === "101" || errCode === "150") errText = "Video embedding disallowed by owner";
                else if (errCode === "153") errText = "Video player configuration error (153)";
                playerController.logFromQml("YouTube Player Error " + errCode + ": " + errText);
                playerController.setStatus("Playback Error: " + errText);
                root.errorMessage = errText;
                root.hasPlaybackError = true;
            } else {
                // Forward all other browser console messages for debugging
                playerController.logFromQml("Web: " + message);
            }
        }
    }

    // YouTube TV Leanback WebEngineView (used only during pairingCode-only DIAL launches before a video ID arrives)
    WebEngineView {
        id: tvWebView
        anchors.fill: parent
        visible: playerController.tvCastMode
        url: "about:blank"

        Binding on profile {
            value: root.tvWebProfile
            when: root.tvWebProfile !== null
        }
        settings.playbackRequiresUserGesture: false
        settings.javascriptCanOpenWindows: false

        // When Leanback opens a video, hand off to the single shared webView player;
        // otherwise keep OSD playback state synced with its <video> element.
        Timer {
            interval: 700
            repeat: true
            running: playerController.tvCastMode
            onTriggered: {
                tvWebView.runJavaScript(
                    "(function(){" +
                    "  var href = window.location.href || '';" +
                    "  var m = href.match(/[?&#]v=([a-zA-Z0-9_-]{11})/);" +
                    "  var v = document.querySelector('video');" +
                    "  return JSON.stringify({" +
                    "    vid: m ? m[1] : ''," +
                    "    hasVideo: !!v," +
                    "    playing: v ? !v.paused : false," +
                    "    cur: v ? (v.currentTime || 0) : 0," +
                    "    dur: v ? (v.duration || 0) : 0" +
                    "  });" +
                    "})()",
                    function(res) {
                        if (!res || !playerController.tvCastMode) return;
                        try {
                            var info = JSON.parse(res);
                            if (info.vid && info.vid.length === 11) {
                                playerController.onLoungeVideo(info.vid, info.cur || 0, "");
                                return;
                            }
                            if (info.hasVideo && !root.isSeeking) {
                                playerController.updatePlaybackState(info.playing, info.cur, info.dur);
                            }
                        } catch (e) {}
                    }
                );
            }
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
                root.chapterMenuOpen = false;
                root.qualityMenuOpen = false;
                root.captionMenuOpen = false;
                root.showOsdTemporarily();
                return;
            }
            playerController.togglePlay();
            root.showOsdTemporarily();
        }
        onDoubleClicked: {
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
            if (root.castToastVisible) castToastTimer.restart();
            tvWebView.url = "about:blank";
            webView.runJavaScript("loadVideo('" + videoId + "', " + startTime + ");");
            root.showOsdTemporarily();
        }

        function onPlayRequested() {
            if (playerController.tvCastMode) {
                tvWebView.runJavaScript("var v=document.querySelector('video'); if(v) v.play();");
            } else {
                webView.runJavaScript("play();");
            }
            root.showOsdTemporarily();
        }

        function onPauseRequested() {
            if (playerController.tvCastMode) {
                tvWebView.runJavaScript("var v=document.querySelector('video'); if(v) v.pause();");
            } else {
                webView.runJavaScript("pause();");
            }
            root.showOsdTemporarily();
        }

        function onSeekRequested(seconds) {
            if (playerController.tvCastMode) {
                tvWebView.runJavaScript("var v=document.querySelector('video'); if(v) v.currentTime=" + seconds + ";");
            } else {
                webView.runJavaScript("seekTo(" + seconds + ");");
            }
            root.showOsdTemporarily();
        }

        function onSetVolumeRequested(vol) {
            if (playerController.tvCastMode) {
                tvWebView.runJavaScript("var v=document.querySelector('video'); if(v) v.volume=" + (vol / 100.0) + ";");
            } else {
                webView.runJavaScript("setVolume(" + vol + ");");
            }
        }

        function onSetPlaybackSpeedRequested(rate) {
            if (playerController.tvCastMode) {
                tvWebView.runJavaScript("var v=document.querySelector('video'); if(v) v.playbackRate=" + rate + ";");
            } else {
                webView.runJavaScript("setPlaybackSpeed(" + rate + ");");
            }
        }

        function onSetQualityRequested(quality) {
            webView.runJavaScript("setQuality('" + quality + "');");
            root.showOsdTemporarily();
        }

        function onSetCaptionRequested(captionId) {
            webView.runJavaScript("setCaption('" + captionId + "');");
            root.showOsdTemporarily();
        }

        function onLaunchTvCastRequested(url) {
            root.hasPlaybackError = false;
            root.errorMessage = "";
            root.chapterMenuOpen = false;
            root.qualityMenuOpen = false;
            root.captionMenuOpen = false;
            root.castToastVisible = playerController.isRemoteCast;
            if (root.castToastVisible) castToastTimer.restart();
            webView.runJavaScript("pause();");
            tvWebView.url = url;
            root.showOsdTemporarily();
        }

        function onStopRequested() {
            webView.runJavaScript("pause();");
            tvWebView.url = "about:blank";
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
        Behavior on opacity { NumberAnimation { duration: 250 } }

        gradient: Gradient {
            GradientStop { position: 0.0; color: "#d0000000" }
            GradientStop { position: 1.0; color: "#00000000" }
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

            Rectangle {
                height: 28
                radius: 14
                color: "#ff0000"
                implicitWidth: castBadgeRow.implicitWidth + 16

                RowLayout {
                    id: castBadgeRow
                    anchors.centerIn: parent
                    spacing: 6
                    Text { text: "📺"; font.pixelSize: 13 }
                    Text {
                        text: playerController.senderName ? ("Casting from " + playerController.senderName) : ("Casting to " + playerController.deviceName)
                        color: "white"
                        font.bold: true
                        font.pixelSize: 12
                    }
                }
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
                    text: playerController.currentVideoWatchedPercent >= 90
                          ? "✓ Watched"
                          : ("Watched " + playerController.currentVideoWatchedPercent + "%")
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
                    background: Rectangle { color: parent.hovered ? "#334155" : "transparent"; radius: 13 }
                    contentItem: Text { text: parent.text; color: "#94a3b8"; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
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
                    background: Rectangle { color: parent.hovered ? "#334155" : "transparent"; radius: 13 }
                    contentItem: Text { text: parent.text; color: "#94a3b8"; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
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
                    background: Rectangle { color: parent.hovered ? "#334155" : "transparent"; radius: 13 }
                    contentItem: Text { text: parent.text; color: "#94a3b8"; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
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

    // Casting Notification Toast
    Rectangle {
        anchors.top: parent.top
        anchors.topMargin: 80
        anchors.horizontalCenter: parent.horizontalCenter
        height: 44
        radius: 22
        color: "#d00f172a"
        border.color: "#3b82f6"
        border.width: 1
        visible: root.castToastVisible && playerController.isRemoteCast
        opacity: (root.castToastVisible && playerController.isRemoteCast) ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 300 } }
        implicitWidth: toastRow.implicitWidth + 32

        RowLayout {
            id: toastRow
            anchors.centerIn: parent
            spacing: 10
            Text { text: "▶"; color: "#38bdf8"; font.pixelSize: 14 }
            Text {
                text: "Casting started: " + playerController.videoId + (playerController.senderName ? (" from " + playerController.senderName) : "")
                color: "#f8fafc"
                font.bold: true
                font.pixelSize: 13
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
                Text { text: "⚠️"; font.pixelSize: 22 }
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
