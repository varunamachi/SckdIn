import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "globalPlayerBar"

    property bool youtubeActive: playerController.isCasting && playerController.videoId.length > 0
    property bool audioAddictActive: audioAddictService.currentChannelKey.length > 0
    property bool localAudioActive: localAudioService.currentTrackPath.length > 0
    property bool podcastsActive: podcastService.currentEpisodeTitle.length > 0
    property bool radioActive: radioService.currentStationName.length > 0
    property string lastActiveService: ""

    property int lastLocalVol: 80
    property int lastAaVol: 80
    property int lastYtVol: 80
    property int lastCastVol: 80
    property int lastPodVol: 85
    property int lastRadioVol: 85

    function toggleMute(target) {
        if (target === "chromecast") {
            var cv = Math.round(chromecastService.volume * 100);
            if (cv > 0) {
                root.lastCastVol = cv;
                chromecastService.setVolume(0);
            } else {
                chromecastService.setVolume((root.lastCastVol > 0 ? root.lastCastVol : 80) / 100.0);
            }
        } else if (target === "localaudio") {
            if (localAudioService.volume > 0) {
                root.lastLocalVol = localAudioService.volume;
                localAudioService.setVolume(0);
            } else {
                localAudioService.setVolume(root.lastLocalVol > 0 ? root.lastLocalVol : 80);
            }
        } else if (target === "difm") {
            if (audioAddictService.volume > 0) {
                root.lastAaVol = audioAddictService.volume;
                audioAddictService.setVolume(0);
            } else {
                audioAddictService.setVolume(root.lastAaVol > 0 ? root.lastAaVol : 80);
            }
        } else if (target === "youtube") {
            if (playerController.volume > 0) {
                root.lastYtVol = playerController.volume;
                playerController.setVolume(0);
            } else {
                playerController.setVolume(root.lastYtVol > 0 ? root.lastYtVol : 80);
            }
        } else if (target === "podcasts") {
            if (podcastService.volume > 0) {
                root.lastPodVol = podcastService.volume;
                podcastService.setVolume(0);
            } else {
                podcastService.setVolume(root.lastPodVol > 0 ? root.lastPodVol : 85);
            }
        } else if (target === "radio") {
            if (radioService.volume > 0) {
                root.lastRadioVol = radioService.volume;
                radioService.setVolume(0);
            } else {
                radioService.setVolume(root.lastRadioVol > 0 ? root.lastRadioVol : 85);
            }
        }
    }

    property bool hasStartedPlayback: false
    property var startupItem: (!hasStartedPlayback && globalHistory.items && globalHistory.items.length > 0) ? globalHistory.items[0] : null
    property var startupProgress: (startupItem && startupItem.serviceId) ? globalHistory.itemProgress(startupItem.serviceId, startupItem.itemKey) : ({})
    property bool showResumeBar: !hasStartedPlayback && startupItem !== null
    property bool showPodcasts: {
        if (!hasStartedPlayback || !podcastsActive)
            return false;
        if (podcastService.isPlaying && !playerController.isPlaying && !audioAddictService.isPlaying && !localAudioService.isPlaying && !radioService.isPlaying)
            return true;
        return lastActiveService === "podcasts";
    }
    property bool showRadio: {
        if (!hasStartedPlayback || !radioActive || showPodcasts)
            return false;
        if (radioService.isPlaying && !playerController.isPlaying && !audioAddictService.isPlaying && !localAudioService.isPlaying && !podcastService.isPlaying)
            return true;
        return lastActiveService === "radio";
    }
    property bool showLocalAudio: {
        if (!hasStartedPlayback || !localAudioActive || showPodcasts || showRadio)
            return false;
        if (localAudioService.isPlaying && !playerController.isPlaying && !audioAddictService.isPlaying)
            return true;
        if (lastActiveService === "localaudio" && !playerController.isPlaying && !audioAddictService.isPlaying)
            return true;
        return !audioAddictActive && !youtubeActive;
    }
    property bool showAudioAddict: {
        if (!hasStartedPlayback || showLocalAudio || showPodcasts || showRadio || !audioAddictActive)
            return false;
        if (audioAddictService.isPlaying && !playerController.isPlaying)
            return true;
        if (playerController.isPlaying && !audioAddictService.isPlaying)
            return false;
        if (lastActiveService === "difm")
            return true;
        if (lastActiveService === "youtube" && youtubeActive)
            return false;
        return true;
    }
    property bool showYouTube: hasStartedPlayback && youtubeActive && !showAudioAddict && !showLocalAudio && !showPodcasts && !showRadio
    property bool hasMedia: showResumeBar || showYouTube || showAudioAddict || showLocalAudio || showPodcasts || showRadio
    readonly property bool localPlaybackActive: !chromecastService.connected && (localAudioService.isPlaying || audioAddictService.isPlaying || (playerController.isPlaying && typeof spectrumMonitor !== "undefined" && spectrumMonitor && spectrumMonitor.youtubeEnabled) || podcastService.isPlaying || radioService.isPlaying)

    onLocalPlaybackActiveChanged: {
        if (typeof spectrumMonitor !== "undefined" && spectrumMonitor) {
            spectrumMonitor.setPlaybackActive(localPlaybackActive);
        }
    }

    Component.onCompleted: {
        if (typeof spectrumMonitor !== "undefined" && spectrumMonitor) {
            spectrumMonitor.setPlaybackActive(localPlaybackActive);
        }
    }

    signal resumeItemRequested(var item, real startTime)

    Connections {
        target: localAudioService
        function onIsPlayingChanged(playing) {
            if (playing) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "localaudio";
            }
        }
        function onCurrentTrackChanged() {
            if (root.hasStartedPlayback && localAudioService.currentTrackPath.length > 0) {
                root.lastActiveService = "localaudio";
            }
        }
    }

    Connections {
        target: audioAddictService
        function onIsPlayingChanged(playing) {
            if (playing) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "difm";
            }
        }
        function onCurrentChannelChanged() {
            if (root.hasStartedPlayback && audioAddictService.currentChannelKey.length > 0) {
                root.lastActiveService = "difm";
            }
        }
    }

    Connections {
        target: podcastService
        function onPlaybackStateChanged() {
            if (podcastService.isPlaying) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "podcasts";
            }
        }
        function onCurrentEpisodeChanged() {
            if (podcastService.currentEpisodeTitle.length > 0) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "podcasts";
            }
        }
    }

    Connections {
        target: radioService
        function onPlaybackStateChanged() {
            if (radioService.isPlaying) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "radio";
            }
        }
        function onCurrentStationChanged() {
            if (radioService.currentStationName.length > 0) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "radio";
            }
        }
    }

    Connections {
        target: playerController
        function onIsPlayingChanged(playing) {
            if (playing && playerController.isCasting && playerController.videoId.length > 0) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "youtube";
            }
        }
        function onVideoIdChanged(vid) {
            if (vid && vid.length > 0 && playerController.isCasting) {
                root.hasStartedPlayback = true;
                root.lastActiveService = "youtube";
            }
        }
    }

    property bool isFullscreen: false
    property bool isSeeking: false
    property bool chapterMenuOpen: false
    property bool qualityMenuOpen: false
    property bool captionMenuOpen: false
    property bool speedMenuOpen: false
    property bool aaQualityMenuOpen: false
    property bool eqMenuOpen: false
    property bool castMenuOpen: false
    readonly property bool anyMenuOpen: chapterMenuOpen || qualityMenuOpen || captionMenuOpen || speedMenuOpen || aaQualityMenuOpen || eqMenuOpen || castMenuOpen

    function closeAllMenus() {
        chapterMenuOpen = false;
        qualityMenuOpen = false;
        captionMenuOpen = false;
        speedMenuOpen = false;
        aaQualityMenuOpen = false;
        eqMenuOpen = false;
        castMenuOpen = false;
    }

    // Dismiss any open player-bar popup when the window loses focus
    Connections {
        target: root.Window.window
        ignoreUnknownSignals: true
        function onActiveChanged() {
            if (root.Window.window && !root.Window.window.active) {
                root.closeAllMenus();
            }
        }
    }

    // Transparent full-overlay click catcher to close popups on click outside
    Item {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: root.anyMenuOpen
        z: 40

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: function (mouse) {
                var inside = function (item) {
                    if (!item || !item.visible)
                        return false;
                    var lp = mapToItem(item, mouse.x, mouse.y);
                    return lp.x >= 0 && lp.x <= item.width && lp.y >= 0 && lp.y <= item.height;
                };
                var insideAny = inside(aaQualDrawer) || inside(speedDrawer) || inside(qualityDrawer) || inside(captionDrawer) || inside(chapterDrawer) || inside(eqDrawer) || inside(castDrawer) || (root.castMenuOpen && (inside(laCastBtn) || inside(aaCastBtn) || inside(ytCastBtn) || inside(podCastBtn) || inside(radioCastBtn))) || (root.aaQualityMenuOpen && inside(aaQualityBtn)) || (root.speedMenuOpen && inside(speedBtn)) || (root.qualityMenuOpen && inside(qualityBtn)) || (root.captionMenuOpen && inside(captionBtn)) || (root.chapterMenuOpen && inside(chapterBtn)) || (root.eqMenuOpen && (inside(aaEqBtn) || inside(ytEqBtn) || inside(laEqBtn) || inside(podEqBtn) || inside(radioEqBtn)));
                if (!insideAny) {
                    root.closeAllMenus();
                }
                mouse.accepted = false;
            }
        }
    }

    signal switchToServiceRequested(string serviceId)
    signal toggleFullscreenRequested

    property bool hasAaProgress: showAudioAddict && audioAddictService.currentTrackDuration > 0
    property int barHeight: 88

    visible: hasMedia
    implicitHeight: barHeight
    height: barHeight
    Layout.preferredHeight: barHeight
    Layout.minimumHeight: barHeight
    Layout.maximumHeight: barHeight
    topLeftRadius: 14
    topRightRadius: 14
    bottomLeftRadius: 0
    bottomRightRadius: 0
    color: "#141f35"
    border.color: root.showYouTube ? "#475569" : "#3b4e6b"
    border.width: 1

    // Right-click menu on the player bar to toggle optional CPU/RAM/GPU readout
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
        z: 0
        onClicked: function (mouse) {
            if (mouse.button === Qt.RightButton) {
                barContextMenu.popup();
            }
        }
    }

    Menu {
        id: barContextMenu
        MenuItem {
            text: "◔  Show CPU / RAM / GPU usage"
            checkable: true
            checked: resourceMonitor.enabled
            onTriggered: resourceMonitor.setEnabled(!resourceMonitor.enabled)
        }
    }

    // Subtle resource usage pill sitting just above the player bar when enabled (or on debug builds)
    Rectangle {
        id: resourcePill
        readonly property bool isDbg: typeof isDebugBuild !== "undefined" && isDebugBuild
        visible: resourceMonitor.enabled || isDbg
        anchors.bottom: parent.top
        anchors.bottomMargin: 4
        anchors.right: parent.right
        anchors.rightMargin: 14
        implicitWidth: resourceRow.implicitWidth + 16
        implicitHeight: 22
        radius: 11
        color: "#e60f172a"
        border.color: isDbg && !resourceMonitor.enabled ? "#f59e0b" : "#334155"
        border.width: 1
        z: 35

        RowLayout {
            id: resourceRow
            anchors.centerIn: parent
            spacing: 8

            Rectangle {
                visible: resourcePill.isDbg
                implicitWidth: dbgTxt.implicitWidth + 10
                implicitHeight: 15
                radius: 4
                color: "#451a03"
                border.color: "#f59e0b"
                border.width: 1

                Text {
                    id: dbgTxt
                    anchors.centerIn: parent
                    text: "DEBUG"
                    color: "#fbbf24"
                    font.pixelSize: 9
                    font.bold: true
                }
            }

            Text {
                id: resourceTxt
                visible: resourceMonitor.enabled
                text: resourceMonitor.summaryText
                color: "#94a3b8"
                font.pixelSize: 10
                font.family: "monospace"
            }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.RightButton | Qt.LeftButton
            cursorShape: Qt.PointingHandCursor
            onClicked: function (mouse) {
                if (mouse.button === Qt.RightButton) {
                    barContextMenu.popup();
                }
            }
        }
    }

    property color activeAccentHex: {
        if (root.showLocalAudio)
            return "#a78bfa";
        if (root.showYouTube)
            return "#ef4444";
        var nk = audioAddictService.currentChannelNetworkKey;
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
    property color activeAccentDarkBg: {
        if (root.showLocalAudio)
            return "#3b0764";
        if (root.showYouTube)
            return "#450a0a";
        var nk = audioAddictService.currentChannelNetworkKey;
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

    // Subtle multi-layer outer glow halo (service-tinted) + elevation shadow
    Rectangle {
        z: -3
        anchors.fill: parent
        anchors.margins: -8
        radius: parent.radius + 8
        color: Qt.rgba(root.activeAccentHex.r, root.activeAccentHex.g, root.activeAccentHex.b, 0.09)
        visible: true
    }

    Rectangle {
        z: -2
        anchors.fill: parent
        anchors.margins: -4
        radius: parent.radius + 4
        color: Qt.rgba(root.activeAccentHex.r, root.activeAccentHex.g, root.activeAccentHex.b, 0.14)
        visible: true
    }

    Rectangle {
        z: -1
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.bottomMargin: -4
        anchors.leftMargin: -1
        anchors.rightMargin: -1
        radius: parent.radius + 1
        color: "#66000000"
    }

    // Elevated background gradient + subtle top specular highlight
    Rectangle {
        z: 0
        anchors.fill: parent
        radius: parent.radius
        color: "transparent"
        clip: true

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: "#1c2a44"
                }
                GradientStop {
                    position: 1.0
                    color: "#11192b"
                }
            }
            border.color: Qt.rgba(root.activeAccentHex.r, root.activeAccentHex.g, root.activeAccentHex.b, 0.30)
            border.width: 1

            // Live audio frequency spectrum rendered over the gradient background and behind all controls (Linux only)
            Item {
                id: spectrumStrip
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                anchors.topMargin: 8
                anchors.bottomMargin: 4
                clip: true
                visible: typeof spectrumMonitor !== "undefined" && spectrumMonitor && spectrumMonitor.supported && spectrumMonitor.enabled && (!root.showYouTube || spectrumMonitor.youtubeEnabled) && root.hasMedia && !chromecastService.connected
                opacity: 0.30

                readonly property int barCount: 16
                readonly property real gap: 6
                readonly property real barWidth: Math.max(4, (width - (barCount - 1) * gap) / barCount)
                readonly property color barColor: root.showPodcasts ? "#10b981" : (root.showRadio ? "#f59e0b" : (root.showLocalAudio ? "#a78bfa" : (root.showYouTube ? "#ef4444" : (root.activeAccentHex || "#38bdf8"))))

                Repeater {
                    model: (typeof spectrumMonitor !== "undefined" && spectrumMonitor) ? spectrumMonitor.bars : []
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        x: index * (spectrumStrip.barWidth + spectrumStrip.gap)
                        width: spectrumStrip.barWidth
                        height: Math.max(3, Math.round(Number(modelData) * spectrumStrip.height))
                        y: spectrumStrip.height - height
                        radius: 3
                        color: spectrumStrip.barColor
                        Behavior on height {
                            NumberAnimation {
                                duration: 50
                            }
                        }
                    }
                }
            }

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: parent.radius
                anchors.rightMargin: parent.radius
                height: 1
                color: Qt.rgba(root.activeAccentHex.r, root.activeAccentHex.g, root.activeAccentHex.b, 0.38)
            }
        }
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
        if (hrs > 0)
            return hrs + ":" + m + ":" + s;
        return m + ":" + s;
    }

    onShowYouTubeChanged: {
        if (!showYouTube) {
            chapterMenuOpen = false;
            qualityMenuOpen = false;
            captionMenuOpen = false;
            speedMenuOpen = false;
        }
    }
    onShowAudioAddictChanged: {
        if (!showAudioAddict) {
            aaQualityMenuOpen = false;
        }
    }

    // ======== Startup Resume Bar (last played item, paused at saved progress) ========
    ColumnLayout {
        id: resumeBarCol
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 8
        anchors.bottomMargin: 6
        spacing: 2
        visible: root.showResumeBar
        clip: true

        property real resCur: (root.startupProgress && root.startupProgress.currentTime) ? root.startupProgress.currentTime : 0
        property real resDur: (root.startupProgress && root.startupProgress.duration) ? root.startupProgress.duration : 0
        property string resSid: root.startupItem ? (root.startupItem.serviceId || "") : ""
        property color resAccent: resSid === "youtube" ? "#ef4444" : (resSid === "difm" ? "#2dd4bf" : "#a78bfa")
        property string resLabel: resSid === "youtube" ? "YouTube" : (resSid === "difm" ? "AudioAddict" : "Local Audio")

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: resumeBarCol.resDur > 0 && resumeBarCol.resSid !== "difm"

            Text {
                text: root.formatTime(resumeBarCol.resCur)
                color: "#cbd5e1"
                font.pixelSize: 10
                font.family: "Monospace"
            }

            Rectangle {
                Layout.fillWidth: true
                height: 4
                radius: 2
                color: "#334155"
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    radius: 2
                    color: resumeBarCol.resAccent
                    width: Math.max(0, Math.min(parent.width, parent.width * (resumeBarCol.resCur / Math.max(1, resumeBarCol.resDur))))
                }
            }

            Text {
                text: root.formatTime(resumeBarCol.resDur)
                color: "#94a3b8"
                font.pixelSize: 10
                font.family: "Monospace"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            Button {
                text: "▶"
                implicitWidth: 38
                implicitHeight: 38
                background: Rectangle {
                    radius: 19
                    color: parent.hovered ? Qt.lighter(resumeBarCol.resAccent, 1.15) : resumeBarCol.resAccent
                }
                contentItem: Text {
                    text: "▶"
                    color: "#020617"
                    font.pixelSize: 14
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    if (root.startupItem) {
                        root.resumeItemRequested(root.startupItem, resumeBarCol.resCur);
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                RowLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, implicitWidth)
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
                        Layout.alignment: Qt.AlignVCenter
                        radius: 6
                        color: "#0f172a"
                        clip: true

                        Image {
                            anchors.fill: parent
                            source: root.startupItem ? (root.startupItem.thumbnailUrl || "") : ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: true
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: !(root.startupItem && root.startupItem.thumbnailUrl && root.startupItem.thumbnailUrl.length > 0)
                            text: resumeBarCol.resSid === "youtube" ? "▶" : (resumeBarCol.resSid === "difm" ? "◎" : "♫")
                            color: resumeBarCol.resAccent
                            font.pixelSize: 18
                        }
                    }

                    ColumnLayout {
                        Layout.alignment: Qt.AlignVCenter
                        Layout.maximumWidth: Math.max(80, parent.parent.width - 54)
                        spacing: 2
                        Text {
                            text: root.startupItem ? (root.startupItem.title || root.startupItem.itemKey || "") : ""
                            color: "#f8fafc"
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                        Text {
                            text: root.startupItem ? (root.startupItem.subtitle || "") : ""
                            visible: text.length > 0
                            color: "#94a3b8"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            Rectangle {
                implicitHeight: 22
                implicitWidth: resBadgeTxt.implicitWidth + 14
                radius: 11
                color: "#0f172a"
                border.color: resumeBarCol.resAccent
                border.width: 1
                Text {
                    id: resBadgeTxt
                    anchors.centerIn: parent
                    text: resumeBarCol.resLabel + " • Paused"
                    color: resumeBarCol.resAccent
                    font.pixelSize: 10
                    font.bold: true
                }
            }
        }
    }

    // ======== Local Audio Full Controls (with resized album art & progress bar) ========
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 8
        anchors.bottomMargin: 6
        spacing: 2
        visible: root.showLocalAudio
        clip: true

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: root.formatTime(laSeekSlider.pressed ? laSeekSlider.value : (chromecastService.connected ? chromecastService.currentTime : localAudioService.currentTime))
                color: "#cbd5e1"
                font.pixelSize: 10
                font.family: "Monospace"
            }

            Slider {
                id: laSeekSlider
                Layout.fillWidth: true
                implicitHeight: 18
                topPadding: 0
                bottomPadding: 0
                from: 0
                to: Math.max(1, chromecastService.connected && chromecastService.duration > 0 ? chromecastService.duration : localAudioService.duration)
                value: pressed ? value : (chromecastService.connected ? chromecastService.currentTime : localAudioService.currentTime)
                onMoved: {
                    if (chromecastService.connected)
                        chromecastService.seek(value);
                    else
                        localAudioService.seek(value);
                }

                background: Rectangle {
                    x: laSeekSlider.leftPadding
                    y: laSeekSlider.topPadding + laSeekSlider.availableHeight / 2 - height / 2
                    width: laSeekSlider.availableWidth
                    height: 4
                    radius: 2
                    color: "#334155"

                    Rectangle {
                        width: laSeekSlider.visualPosition * parent.width
                        height: parent.height
                        radius: 2
                        color: "#a78bfa"
                    }
                }

                handle: Rectangle {
                    x: laSeekSlider.leftPadding + laSeekSlider.visualPosition * (laSeekSlider.availableWidth - width)
                    y: laSeekSlider.topPadding + laSeekSlider.availableHeight / 2 - height / 2
                    width: laSeekSlider.pressed || laSeekSlider.hovered ? 14 : 12
                    height: width
                    radius: width / 2
                    color: laSeekSlider.pressed ? "#c4b5fd" : "#f5f3ff"
                    border.color: "#7c3aed"
                    border.width: 2
                }
            }

            Text {
                text: root.formatTime(chromecastService.connected && chromecastService.duration > 0 ? chromecastService.duration : localAudioService.duration)
                color: "#94a3b8"
                font.pixelSize: 10
                font.family: "Monospace"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // Service badge
            Rectangle {
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                radius: 16
                color: "#3b0764"
                border.color: "#a78bfa"
                border.width: 1
                Text {
                    anchors.centerIn: parent
                    text: "♫"
                    color: "#c4b5fd"
                    font.pixelSize: 15
                    font.bold: true
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.switchToServiceRequested("localaudio")
                }
            }

            Button {
                text: "⏮"
                implicitWidth: 30
                implicitHeight: 30
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    radius: 15
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: localAudioService.previousTrack()
            }

            Button {
                text: (chromecastService.connected ? chromecastService.isPlaying : localAudioService.isPlaying) ? "❚❚" : "▶"
                implicitWidth: 36
                implicitHeight: 36
                background: Rectangle {
                    color: parent.hovered ? "#8b5cf6" : "#7c3aed"
                    radius: 18
                }
                contentItem: Text {
                    text: parent.text
                    color: "#ffffff"
                    font.pixelSize: 14
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    if (chromecastService.connected)
                        chromecastService.togglePlayPause();
                    else
                        localAudioService.togglePlayPause();
                }
            }

            Button {
                text: "⏭"
                implicitWidth: 30
                implicitHeight: 30
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    radius: 15
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: localAudioService.nextTrack()
            }

            Button {
                text: "⇄"
                implicitWidth: 28
                implicitHeight: 28
                ToolTip.visible: hovered
                ToolTip.text: localAudioService.shuffleEnabled ? "Queue Order: Random (no repeats per cycle)" : "Queue Order: Linear"
                background: Rectangle {
                    color: localAudioService.shuffleEnabled ? "#4c1d95" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: localAudioService.shuffleEnabled ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: localAudioService.shuffleEnabled ? "#f5f3ff" : "#94a3b8"
                    font.pixelSize: 13
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: localAudioService.toggleShuffle()
            }

            Button {
                text: localAudioService.repeatMode === "one" ? "↻1" : "↻"
                implicitWidth: 30
                implicitHeight: 28
                ToolTip.visible: hovered
                ToolTip.text: localAudioService.repeatMode === "one" ? "Repeat: Current Track" : (localAudioService.repeatMode === "all" ? "Repeat: Entire Queue" : "Repeat: Off")
                background: Rectangle {
                    color: localAudioService.repeatMode !== "off" ? "#4c1d95" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: localAudioService.repeatMode !== "off" ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: localAudioService.repeatMode !== "off" ? "#f5f3ff" : "#94a3b8"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: localAudioService.cycleRepeatMode()
            }

            // Album Art (resized cleanly to fit player bar) + Track Info
            MouseArea {
                Layout.fillWidth: true
                Layout.fillHeight: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.switchToServiceRequested("localaudio")

                RowLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, implicitWidth)
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 42
                        Layout.preferredHeight: 42
                        Layout.alignment: Qt.AlignVCenter
                        radius: 6
                        color: "#1e1b4b"
                        border.color: "#4c1d95"
                        border.width: 1
                        clip: true

                        Image {
                            id: laBarArt
                            anchors.fill: parent
                            source: localAudioService.currentTrackArtUrl
                            sourceSize: Qt.size(84, 84)
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            smooth: true
                            cache: true
                        }
                        Text {
                            anchors.centerIn: parent
                            text: "♫"
                            color: "#a78bfa"
                            font.pixelSize: 16
                            visible: laBarArt.status !== Image.Ready
                        }
                    }

                    ColumnLayout {
                        Layout.alignment: Qt.AlignVCenter
                        Layout.maximumWidth: Math.max(80, parent.parent.width - 52)
                        spacing: 1
                        Text {
                            text: localAudioService.currentTrackTitle || "Local Audio"
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: true
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                        Text {
                            text: (localAudioService.currentTrackArtist || "Unknown Artist") + (localAudioService.currentTrackAlbum.length > 0 ? (" — " + localAudioService.currentTrackAlbum) : "")
                            color: "#94a3b8"
                            font.pixelSize: 10
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            Rectangle {
                visible: localAudioService.currentTrackFormat.length > 0 || localAudioService.currentTrackBitrate > 0
                height: 22
                radius: 6
                color: "#1e1b4b"
                border.color: "#4c1d95"
                border.width: 1
                implicitWidth: laFmtTxt.implicitWidth + 14

                Text {
                    id: laFmtTxt
                    anchors.centerIn: parent
                    text: {
                        var parts = [];
                        if (localAudioService.currentTrackFormat.length > 0)
                            parts.push(localAudioService.currentTrackFormat);
                        if (localAudioService.currentTrackBitrate > 0)
                            parts.push(localAudioService.currentTrackBitrate + " kbps");
                        return parts.join(" · ");
                    }
                    color: "#c4b5fd"
                    font.pixelSize: 10
                    font.bold: true
                    font.family: "Monospace"
                }
            }

            Button {
                id: laCastBtn
                text: chromecastService.connected ? "◉ Cast" : "Cast"
                implicitHeight: 28
                leftPadding: 8
                rightPadding: 8
                ToolTip.visible: hovered
                ToolTip.text: chromecastService.connected ? ("Casting to " + chromecastService.connectedDeviceName) : "Cast audio to Chromecast Audio"
                background: Rectangle {
                    color: (root.castMenuOpen || chromecastService.connected) ? "#0f766e" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: (root.castMenuOpen || chromecastService.connected) ? "#2dd4bf" : "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: chromecastService.connected ? "#ccfbf1" : "#e2e8f0"
                    font.pixelSize: 10
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.castMenuOpen;
                    root.closeAllMenus();
                    root.castMenuOpen = next;
                    if (next)
                        chromecastService.discoverDevices();
                }
            }

            Button {
                id: laEqBtn
                text: "EQ"
                implicitHeight: 28
                implicitWidth: 36
                ToolTip.visible: hovered
                ToolTip.text: "10-band Audio Equalizer"
                background: Rectangle {
                    color: (root.eqMenuOpen || equalizerController.enabled) ? "#4c1d95" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: (root.eqMenuOpen || equalizerController.enabled) ? "#a78bfa" : "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: equalizerController.enabled ? "#c4b5fd" : "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.eqMenuOpen;
                    root.closeAllMenus();
                    root.eqMenuOpen = next;
                }
            }

            Text {
                readonly property bool isMuted: (chromecastService.connected ? Math.round(chromecastService.volume * 100) : localAudioService.volume) <= 0
                text: isMuted ? "🔇" : "🔊"
                font.pixelSize: 13
                color: isMuted ? "#f87171" : "#94a3b8"
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    ToolTip.visible: containsMouse
                    ToolTip.text: parent.isMuted ? "Unmute" : "Mute"
                    onClicked: root.toggleMute(chromecastService.connected ? "chromecast" : "localaudio")
                }
            }
            Slider {
                Layout.preferredWidth: 92
                from: 0
                to: 100
                value: chromecastService.connected ? Math.round(chromecastService.volume * 100) : localAudioService.volume
                onMoved: {
                    if (chromecastService.connected)
                        chromecastService.setVolume(value / 100.0);
                    else
                        localAudioService.setVolume(Math.round(value));
                }
            }
        }
    }

    // ======== AudioAddict Full Controls (DI.fm-style layout with track progress & station badge) ========
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: root.hasAaProgress ? 6 : 0
        anchors.bottomMargin: root.hasAaProgress ? 6 : 0
        spacing: 4
        visible: root.showAudioAddict
        clip: true

        // Track Progress Bar (shown above controls when AudioAddict API provides started/duration)
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            visible: root.hasAaProgress

            Text {
                text: root.formatTime(audioAddictService.currentTrackElapsed)
                color: "#e2e8f0"
                font.pixelSize: 11
                font.bold: true
                font.family: "Monospace"
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 5
                radius: 2.5
                color: "#334155"

                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    color: root.activeAccentHex
                    width: parent.width * Math.min(1.0, audioAddictService.currentTrackDuration > 0 ? (audioAddictService.currentTrackElapsed / audioAddictService.currentTrackDuration) : 0)
                    Behavior on width {
                        NumberAnimation {
                            duration: 400
                        }
                    }
                }
            }

            Text {
                text: root.formatTime(audioAddictService.currentTrackDuration)
                color: "#94a3b8"
                font.pixelSize: 11
                font.family: "Monospace"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // Far-left: Active station service icon (falls back to ♪)
            Rectangle {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                radius: 8
                color: "#0b3a66"
                border.color: root.activeAccentHex
                border.width: 1
                clip: true
                ToolTip.visible: aaSvcHover.containsMouse
                ToolTip.text: audioAddictService.currentChannelNetworkName || "AudioAddict"

                Image {
                    id: aaBarSvcLogo
                    anchors.fill: parent
                    anchors.margins: 2
                    source: audioAddictService.currentChannelNetworkLogoUrl
                    fillMode: Image.PreserveAspectFit
                    visible: source.toString().length > 0 && status === Image.Ready
                }

                Text {
                    anchors.centerIn: parent
                    visible: aaBarSvcLogo.status !== Image.Ready
                    text: "♪"
                    color: root.activeAccentHex
                    font.pixelSize: 16
                    font.bold: true
                }

                MouseArea {
                    id: aaSvcHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.switchToServiceRequested("difm")
                }
            }

            // Left: Transport controls (Play/Pause, Skip, Stop)
            Button {
                text: (chromecastService.connected ? chromecastService.isPlaying : audioAddictService.isPlaying) ? "❚❚" : "▶"
                implicitWidth: 38
                implicitHeight: 38
                ToolTip.visible: hovered
                ToolTip.text: (chromecastService.connected ? chromecastService.isPlaying : audioAddictService.isPlaying) ? "Pause" : "Play"
                background: Rectangle {
                    color: parent.hovered ? Qt.darker(root.activeAccentHex, 1.15) : root.activeAccentHex
                    radius: 19
                }
                contentItem: Text {
                    text: parent.text
                    color: "#ffffff"
                    font.pixelSize: 15
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    if (chromecastService.connected)
                        chromecastService.togglePlayPause();
                    else
                        audioAddictService.togglePlayPause();
                }
            }

            Button {
                enabled: audioAddictService.channels.length > 0
                text: "⏭"
                implicitWidth: 32
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: "Next Channel"
                background: Rectangle {
                    color: parent.enabled && parent.hovered ? "#334155" : "transparent"
                    radius: 16
                }
                contentItem: Text {
                    text: parent.text
                    color: parent.enabled ? "#e2e8f0" : "#475569"
                    font.pixelSize: 14
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: audioAddictService.nextTrack()
            }

            Button {
                text: "■"
                implicitWidth: 30
                implicitHeight: 30
                ToolTip.visible: hovered
                ToolTip.text: "Stop"
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "transparent"
                    radius: 15
                }
                contentItem: Text {
                    text: parent.text
                    color: "#cbd5e1"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: audioAddictService.stop()
            }

            // Center: Square art + station icon badge + track/channel metadata (click to return to AA)
            MouseArea {
                Layout.fillWidth: true
                Layout.fillHeight: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.switchToServiceRequested("difm")

                RowLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, implicitWidth)
                    spacing: 10

                    Item {
                        Layout.preferredWidth: 42
                        Layout.preferredHeight: 42
                        Layout.alignment: Qt.AlignVCenter

                        Rectangle {
                            anchors.fill: parent
                            radius: 6
                            color: "#0b3a66"
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: thumbnailCache.url(audioAddictService.currentChannelArt, "aa:" + audioAddictService.currentChannelNetworkName + ":" + audioAddictService.currentChannelName)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                visible: audioAddictService.currentChannelArt.length > 0
                            }

                            Text {
                                anchors.centerIn: parent
                                text: "♪"
                                color: root.activeAccentHex
                                font.pixelSize: 18
                                visible: audioAddictService.currentChannelArt.length === 0
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.alignment: Qt.AlignVCenter
                        Layout.maximumWidth: Math.max(80, parent.parent.width - 52)
                        spacing: 2

                        Text {
                            text: audioAddictService.currentTrackTitle.length > 0 ? (audioAddictService.currentTrackArtist.length > 0 ? (audioAddictService.currentTrackArtist + " — " + audioAddictService.currentTrackTitle) : audioAddictService.currentTrackTitle) : audioAddictService.currentChannelName
                            color: "#f8fafc"
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }

                        Text {
                            text: audioAddictService.currentChannelNetworkName + " • " + audioAddictService.currentChannelName + (audioAddictService.isPlaying ? " • LIVE" : " • PAUSED")
                            color: "#94a3b8"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            // Right: Toggleable Star (Like/Unlike track), Quality badge, Volume
            Button {
                enabled: audioAddictService.currentTrackTitle.length > 0
                text: audioAddictService.currentTrackLiked ? "★" : "☆"
                implicitWidth: 32
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: audioAddictService.currentTrackLiked ? "Unlike track" : "Like track"
                background: Rectangle {
                    color: audioAddictService.currentTrackLiked ? (parent.hovered ? "#78350f" : "#451a03") : (parent.enabled && parent.hovered ? "#334155" : "#1e293b")
                    border.color: audioAddictService.currentTrackLiked ? "#f59e0b" : "#475569"
                    border.width: 1
                    radius: 16
                }
                contentItem: Text {
                    text: parent.text
                    color: audioAddictService.currentTrackLiked ? "#facc15" : "#e2e8f0"
                    font.pixelSize: 15
                    opacity: parent.enabled ? 1.0 : 0.4
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: audioAddictService.likeCurrentTrack()
            }

            // Clickable Quality Selector Button
            Button {
                id: aaQualityBtn
                text: audioAddictService.quality === "premium_high" ? "320k MP3 ▾" : (audioAddictService.quality === "premium" ? "128k AAC ▾" : "64k AAC ▾")
                implicitHeight: 28
                implicitWidth: aaQualLabel.implicitWidth + 18
                ToolTip.visible: hovered
                ToolTip.text: "Select stream quality"
                background: Rectangle {
                    color: root.aaQualityMenuOpen ? root.activeAccentDarkBg : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: root.aaQualityMenuOpen ? root.activeAccentHex : "#334155"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    id: aaQualLabel
                    text: parent.text
                    color: root.activeAccentHex
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: root.aaQualityMenuOpen = !root.aaQualityMenuOpen
            }

            Button {
                id: aaCastBtn
                text: chromecastService.connected ? "◉ Cast" : "Cast"
                implicitHeight: 28
                leftPadding: 8
                rightPadding: 8
                ToolTip.visible: hovered
                ToolTip.text: chromecastService.connected ? ("Casting to " + chromecastService.connectedDeviceName) : "Cast audio to Chromecast Audio"
                background: Rectangle {
                    color: (root.castMenuOpen || chromecastService.connected) ? "#0f766e" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: (root.castMenuOpen || chromecastService.connected) ? "#2dd4bf" : "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: chromecastService.connected ? "#ccfbf1" : "#e2e8f0"
                    font.pixelSize: 10
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.castMenuOpen;
                    root.closeAllMenus();
                    root.castMenuOpen = next;
                    if (next)
                        chromecastService.discoverDevices();
                }
            }

            Button {
                id: aaEqBtn
                text: "EQ"
                implicitHeight: 28
                implicitWidth: 36
                ToolTip.visible: hovered
                ToolTip.text: "10-band Audio Equalizer"
                background: Rectangle {
                    color: (root.eqMenuOpen || equalizerController.enabled) ? root.activeAccentDarkBg : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: (root.eqMenuOpen || equalizerController.enabled) ? root.activeAccentHex : "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: equalizerController.enabled ? root.activeAccentHex : "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.eqMenuOpen;
                    root.closeAllMenus();
                    root.eqMenuOpen = next;
                }
            }

            Text {
                readonly property bool isMuted: (chromecastService.connected ? Math.round(chromecastService.volume * 100) : audioAddictService.volume) <= 0
                text: isMuted ? "🔇" : "🔊"
                font.pixelSize: 13
                color: isMuted ? "#f87171" : "#94a3b8"
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    ToolTip.visible: containsMouse
                    ToolTip.text: parent.isMuted ? "Unmute" : "Mute"
                    onClicked: root.toggleMute(chromecastService.connected ? "chromecast" : "difm")
                }
            }

            Slider {
                Layout.preferredWidth: 92
                from: 0
                to: 100
                value: chromecastService.connected ? Math.round(chromecastService.volume * 100) : audioAddictService.volume
                onMoved: {
                    if (chromecastService.connected)
                        chromecastService.setVolume(value / 100.0);
                    else
                        audioAddictService.setVolume(Math.round(value));
                }
            }
        }
    }

    // ======== YouTube Full Controls ========
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 6
        anchors.bottomMargin: 8
        spacing: 4
        visible: root.showYouTube
        clip: true

        // Progress / Seek Bar with Chapter Markers & Hover Tooltip
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: root.formatTime(timeSlider.pressed ? timeSlider.value : (chromecastService.castingYouTube ? chromecastService.currentTime : playerController.currentTime))
                color: "#e2e8f0"
                font.pixelSize: 12
                font.bold: true
                font.family: "Monospace"
            }

            Item {
                id: sliderContainer
                Layout.fillWidth: true
                implicitHeight: 24

                property bool isHovering: false
                property real hoverX: 0
                property real previewTime: {
                    if (timeSlider.pressed)
                        return timeSlider.value;
                    if (timeSlider.availableWidth <= 0)
                        return 0;
                    var ratio = Math.max(0, Math.min(1, (hoverX - timeSlider.leftPadding) / timeSlider.availableWidth));
                    return ratio * Math.max(1, playerController.duration);
                }
                property string previewChapter: root.chapterAt(previewTime)

                // Floating Hover / Scrub Tooltip
                Rectangle {
                    visible: (sliderContainer.isHovering || timeSlider.pressed) && playerController.duration > 0
                    y: -height - 8
                    x: {
                        var targetX = timeSlider.pressed ? (timeSlider.leftPadding + timeSlider.visualPosition * timeSlider.availableWidth) : sliderContainer.hoverX;
                        return Math.max(0, Math.min(sliderContainer.width - width, targetX - width / 2));
                    }
                    implicitWidth: tooltipCol.implicitWidth + 20
                    implicitHeight: tooltipCol.implicitHeight + 12
                    radius: 8
                    color: "#e60f172a"
                    border.color: "#475569"
                    border.width: 1
                    z: 20

                    ColumnLayout {
                        id: tooltipCol
                        anchors.centerIn: parent
                        spacing: 2

                        Text {
                            visible: sliderContainer.previewChapter.length > 0
                            text: sliderContainer.previewChapter
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: true
                            Layout.maximumWidth: 260
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.alignment: Qt.AlignHCenter
                        }

                        Text {
                            text: root.formatTime(sliderContainer.previewTime)
                            color: "#94a3b8"
                            font.pixelSize: 11
                            font.family: "Monospace"
                            Layout.alignment: Qt.AlignHCenter
                        }
                    }
                }

                Slider {
                    id: timeSlider
                    anchors.fill: parent
                    from: 0
                    to: Math.max(1, chromecastService.castingYouTube && chromecastService.duration > 0 ? chromecastService.duration : playerController.duration)
                    value: chromecastService.castingYouTube ? chromecastService.currentTime : playerController.currentTime

                    onPressedChanged: {
                        if (pressed) {
                            root.isSeeking = true;
                        } else {
                            if (chromecastService.castingYouTube)
                                chromecastService.seek(value);
                            else
                                playerController.seek(value);
                            root.isSeeking = false;
                        }
                    }

                    background: Rectangle {
                        x: timeSlider.leftPadding
                        y: timeSlider.topPadding + timeSlider.availableHeight / 2 - height / 2
                        implicitWidth: 200
                        implicitHeight: (sliderContainer.isHovering || timeSlider.pressed) ? 7 : 5
                        width: timeSlider.availableWidth
                        height: implicitHeight
                        radius: height / 2
                        color: "#334155"
                        Behavior on implicitHeight {
                            NumberAnimation {
                                duration: 120
                            }
                        }

                        Rectangle {
                            width: timeSlider.visualPosition * parent.width
                            height: parent.height
                            color: "#ef4444"
                            radius: parent.radius
                        }

                        Repeater {
                            model: playerController.chapters
                            delegate: Rectangle {
                                visible: modelData.startTime > 0 && playerController.duration > 0 && modelData.startTime < playerController.duration
                                x: Math.max(0, Math.min(parent.width - width, (modelData.startTime / Math.max(1, playerController.duration)) * parent.width - width / 2))
                                y: -1
                                width: 3
                                height: parent.height + 2
                                color: "#020617"
                                z: 2
                            }
                        }
                    }

                    handle: Rectangle {
                        x: timeSlider.leftPadding + timeSlider.visualPosition * (timeSlider.availableWidth - width)
                        y: timeSlider.topPadding + timeSlider.availableHeight / 2 - height / 2
                        implicitWidth: (sliderContainer.isHovering || timeSlider.pressed) ? 16 : 12
                        implicitHeight: implicitWidth
                        radius: implicitWidth / 2
                        color: timeSlider.pressed ? "#dc2626" : "#ffffff"
                        Behavior on implicitWidth {
                            NumberAnimation {
                                duration: 120
                            }
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.NoButton
                    cursorShape: Qt.PointingHandCursor
                    onEntered: sliderContainer.isHovering = true
                    onExited: sliderContainer.isHovering = false
                    onPositionChanged: function (mouse) {
                        sliderContainer.hoverX = mouse.x;
                    }
                }
            }

            Text {
                text: root.formatTime(chromecastService.castingYouTube && chromecastService.duration > 0 ? chromecastService.duration : playerController.duration)
                color: "#94a3b8"
                font.pixelSize: 12
                font.family: "Monospace"
            }
        }

        // Playback Controls Row
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            clip: true

            // Far-left: Service indicator icon (YouTube)
            Rectangle {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                radius: 8
                color: "#450a0a"
                border.color: "#dc2626"
                border.width: 1
                ToolTip.visible: ytSvcHover.containsMouse
                ToolTip.text: "YouTube"

                Text {
                    anchors.centerIn: parent
                    text: "▶"
                    color: "#f87171"
                    font.pixelSize: 15
                }

                MouseArea {
                    id: ytSvcHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.switchToServiceRequested("youtube")
                }
            }

            // Rewind
            Button {
                text: "⟲"
                font.pixelSize: 16
                implicitWidth: 34
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: "Jump back " + playerController.seekStepSeconds + "s"
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.seek(Math.max(0, playerController.currentTime - playerController.seekStepSeconds))
            }

            // Play / Pause
            Button {
                text: (chromecastService.castingYouTube ? chromecastService.isPlaying : playerController.isPlaying) ? "❚❚" : "▶"
                font.pixelSize: 15
                font.bold: true
                implicitWidth: 38
                implicitHeight: 38
                background: Rectangle {
                    color: parent.hovered ? "#dc2626" : "#ef4444"
                    radius: 19
                }
                contentItem: Text {
                    text: parent.text
                    color: "#ffffff"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    if (chromecastService.castingYouTube)
                        chromecastService.togglePlayPause();
                    else
                        playerController.togglePlay();
                }
            }

            // Forward
            Button {
                text: "⟳"
                font.pixelSize: 16
                implicitWidth: 34
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: "Jump forward " + playerController.seekStepSeconds + "s"
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.seek(Math.min(playerController.duration, playerController.currentTime + playerController.seekStepSeconds))
            }

            // Thumbnail + Title / Subtitle (takes remaining middle space with padding, click to jump to YouTube view)
            MouseArea {
                Layout.fillWidth: true
                Layout.minimumWidth: 100
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                implicitHeight: 36
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.switchToServiceRequested("youtube")
                ToolTip.visible: containsMouse && (playerController.videoTitle || "").length > 0
                ToolTip.delay: 350
                ToolTip.text: playerController.videoTitle || ""

                RowLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, implicitWidth)
                    spacing: 8

                    Rectangle {
                        Layout.preferredWidth: 52
                        Layout.preferredHeight: 30
                        Layout.alignment: Qt.AlignVCenter
                        radius: 5
                        color: "#020617"
                        clip: true

                        Image {
                            id: ytBarThumb
                            anchors.fill: parent
                            source: playerController.videoId.length > 0 ? thumbnailCache.url("https://i.ytimg.com/vi/" + playerController.videoId + "/hqdefault.jpg") : ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: true
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "▶"
                            color: "#f87171"
                            font.pixelSize: 12
                            visible: ytBarThumb.status !== Image.Ready
                        }
                    }

                    ColumnLayout {
                        Layout.alignment: Qt.AlignVCenter
                        Layout.maximumWidth: Math.max(80, parent.parent.width - 60)
                        spacing: 1
                        Text {
                            text: playerController.videoTitle || "YouTube"
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: true
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                        Text {
                            text: "YouTube" + (playerController.isPlaying ? " • Playing" : " • Paused")
                            color: "#94a3b8"
                            font.pixelSize: 10
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            // Current Chapter Pill (right side)
            Button {
                id: chapterBtn
                visible: playerController.chapters.length > 0
                property string activeChapter: root.chapterAt(timeSlider.pressed ? timeSlider.value : playerController.currentTime)
                text: "• " + (activeChapter.length > 0 ? activeChapter : "Chapters (" + playerController.chapters.length + ")") + " ▾"
                implicitHeight: 30
                Layout.maximumWidth: 160
                implicitWidth: Math.min(160, chapterBtnText.implicitWidth + 18)
                background: Rectangle {
                    color: root.chapterMenuOpen ? "#334155" : (parent.hovered ? "#1e293b" : "#0f172a")
                    radius: 15
                    border.color: root.chapterMenuOpen ? "#64748b" : "#334155"
                    border.width: 1
                }
                contentItem: Text {
                    id: chapterBtnText
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    root.qualityMenuOpen = false;
                    root.captionMenuOpen = false;
                    root.speedMenuOpen = false;
                    root.chapterMenuOpen = !root.chapterMenuOpen;
                }
            }

            // Volume
            Text {
                readonly property bool isMuted: (chromecastService.castingYouTube ? Math.round(chromecastService.volume * 100) : playerController.volume) <= 0
                text: isMuted ? "🔇" : "🔊"
                font.pixelSize: 13
                color: isMuted ? "#f87171" : "#94a3b8"
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    ToolTip.visible: containsMouse
                    ToolTip.text: parent.isMuted ? "Unmute" : "Mute"
                    onClicked: root.toggleMute(chromecastService.castingYouTube ? "chromecast" : "youtube")
                }
            }
            Slider {
                Layout.preferredWidth: 72
                from: 0
                to: 100
                value: chromecastService.castingYouTube ? Math.round(chromecastService.volume * 100) : playerController.volume
                onMoved: {
                    if (chromecastService.castingYouTube)
                        chromecastService.setVolume(value / 100.0);
                    else
                        playerController.setVolume(Math.round(value));
                }
            }

            // Playback Speed Selector
            Button {
                id: speedBtn
                text: (playerController.playbackSpeed === 1.0 ? "1x" : (playerController.playbackSpeed + "x"))
                implicitHeight: 32
                implicitWidth: Math.max(42, speedBtnText.implicitWidth + 16)
                ToolTip.visible: hovered
                ToolTip.text: "Playback speed"
                background: Rectangle {
                    color: root.speedMenuOpen ? "#334155" : (playerController.playbackSpeed !== 1.0 ? "#1e3a8a" : (parent.hovered ? "#1e293b" : "#0f172a"))
                    radius: 8
                    border.color: root.speedMenuOpen ? "#64748b" : (playerController.playbackSpeed !== 1.0 ? "#3b82f6" : "#334155")
                    border.width: 1
                }
                contentItem: Text {
                    id: speedBtnText
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    root.chapterMenuOpen = false;
                    root.qualityMenuOpen = false;
                    root.captionMenuOpen = false;
                    root.speedMenuOpen = !root.speedMenuOpen;
                }
            }

            // Quality Selector
            Button {
                id: qualityBtn
                property string qualityLabel: {
                    var opts = playerController.availableQualities;
                    for (var i = 0; i < opts.length; i++) {
                        if (opts[i].id === playerController.selectedQuality)
                            return opts[i].label;
                    }
                    return "Auto";
                }
                text: "⚙ " + qualityLabel
                implicitHeight: 32
                implicitWidth: qualityBtnText.implicitWidth + 20
                background: Rectangle {
                    color: root.qualityMenuOpen ? "#334155" : (parent.hovered ? "#1e293b" : "#0f172a")
                    radius: 8
                    border.color: root.qualityMenuOpen ? "#64748b" : "#334155"
                    border.width: 1
                }
                contentItem: Text {
                    id: qualityBtnText
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    root.chapterMenuOpen = false;
                    root.captionMenuOpen = false;
                    root.speedMenuOpen = false;
                    root.qualityMenuOpen = !root.qualityMenuOpen;
                }
            }

            // Captions / Subtitles Selector
            Button {
                id: captionBtn
                property string captionLabel: {
                    if (playerController.selectedCaption === "off")
                        return "Off";
                    var opts = playerController.availableCaptions;
                    for (var i = 0; i < opts.length; i++) {
                        if (opts[i].id === playerController.selectedCaption)
                            return opts[i].label;
                    }
                    return playerController.selectedCaption;
                }
                text: "CC: " + captionLabel
                implicitHeight: 32
                implicitWidth: Math.min(130, captionBtnText.implicitWidth + 20)
                background: Rectangle {
                    color: root.captionMenuOpen ? "#334155" : (playerController.selectedCaption !== "off" ? "#1e3a8a" : (parent.hovered ? "#1e293b" : "#0f172a"))
                    radius: 8
                    border.color: root.captionMenuOpen ? "#64748b" : (playerController.selectedCaption !== "off" ? "#3b82f6" : "#334155")
                    border.width: 1
                }
                contentItem: Text {
                    id: captionBtnText
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    root.chapterMenuOpen = false;
                    root.qualityMenuOpen = false;
                    root.speedMenuOpen = false;
                    root.captionMenuOpen = !root.captionMenuOpen;
                }
            }

            // Favourite Toggle
            Button {
                text: playerController.currentVideoIsFavorite ? "★" : "☆"
                font.pixelSize: 15
                implicitWidth: 32
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: playerController.currentVideoIsFavorite ? "Remove from Favourites" : "Add to Favourites"
                background: Rectangle {
                    color: playerController.currentVideoIsFavorite ? (parent.hovered ? "#78350f" : "#451a03") : (parent.hovered ? "#1e293b" : "#0f172a")
                    radius: 8
                    border.color: playerController.currentVideoIsFavorite ? "#f59e0b" : "#334155"
                    border.width: 1
                }
                contentItem: Text {
                    text: parent.text
                    color: playerController.currentVideoIsFavorite ? "#facc15" : "#e2e8f0"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.toggleCurrentVideoFavorite()
            }

            // Equalizer Toggle
            Button {
                id: ytCastBtn
                text: chromecastService.connected ? "◉ Cast" : "Cast"
                implicitHeight: 28
                leftPadding: 8
                rightPadding: 8
                ToolTip.visible: hovered
                ToolTip.text: chromecastService.connected ? ("Casting to " + chromecastService.connectedDeviceName) : "Cast YouTube audio to Chromecast Audio"
                background: Rectangle {
                    color: (root.castMenuOpen || chromecastService.connected) ? "#0f766e" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: (root.castMenuOpen || chromecastService.connected) ? "#2dd4bf" : "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: chromecastService.connected ? "#ccfbf1" : "#e2e8f0"
                    font.pixelSize: 10
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.castMenuOpen;
                    root.closeAllMenus();
                    root.castMenuOpen = next;
                    if (next)
                        chromecastService.discoverDevices();
                }
            }

            Button {
                id: ytEqBtn
                text: "EQ"
                font.pixelSize: 11
                implicitWidth: 36
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: "10-band Audio Equalizer"
                background: Rectangle {
                    color: (root.eqMenuOpen || equalizerController.enabled) ? "#7f1d1d" : (parent.hovered ? "#1e293b" : "#0f172a")
                    radius: 8
                    border.color: (root.eqMenuOpen || equalizerController.enabled) ? "#ef4444" : "#334155"
                    border.width: 1
                }
                contentItem: Text {
                    text: parent.text
                    color: equalizerController.enabled ? "#fca5a5" : "#e2e8f0"
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.eqMenuOpen;
                    root.closeAllMenus();
                    root.eqMenuOpen = next;
                }
            }

            // Open in Browser
            Button {
                text: "↗"
                font.pixelSize: 14
                implicitWidth: 32
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: "Open video in browser"
                background: Rectangle {
                    color: parent.hovered ? "#1e293b" : "#0f172a"
                    radius: 8
                    border.color: "#334155"
                    border.width: 1
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.openCurrentVideoInBrowser()
            }

            // Fullscreen Toggle
            Button {
                text: root.isFullscreen ? "🗗" : "⛶"
                font.pixelSize: 15
                implicitWidth: 34
                implicitHeight: 32
                ToolTip.visible: hovered
                ToolTip.text: root.isFullscreen ? "Exit Fullscreen (F11 / F)" : "Fullscreen (F11 / F)"
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#0f172a"
                    radius: 8
                    border.color: "#334155"
                    border.width: 1
                }
                contentItem: Text {
                    text: parent.text
                    color: "#f8fafc"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: root.toggleFullscreenRequested()
            }
        }
    }

    // ======== Podcasts Mode (AudioAddict-style 2-row layout with seek bar) ========
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 6
        anchors.bottomMargin: 6
        spacing: 4
        visible: root.showPodcasts
        clip: true

        // Top Progress & Seek Row
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: root.formatTime(podcastService.position)
                color: "#e2e8f0"
                font.pixelSize: 11
                font.bold: true
                font.family: "Monospace"
            }

            Slider {
                id: podSeekSlider
                Layout.fillWidth: true
                implicitHeight: 16
                from: 0
                to: Math.max(1, podcastService.duration)
                value: pressed ? value : podcastService.position
                enabled: podcastService.duration > 0
                onMoved: podcastService.seekTo(value)
                background: Rectangle {
                    x: podSeekSlider.leftPadding
                    y: podSeekSlider.topPadding + podSeekSlider.availableHeight / 2 - height / 2
                    width: podSeekSlider.availableWidth
                    height: 5
                    radius: 2.5
                    color: "#334155"
                    Rectangle {
                        width: podSeekSlider.visualPosition * parent.width
                        height: parent.height
                        radius: 2.5
                        color: "#10b981"
                    }
                }
            }

            Text {
                text: root.formatTime(podcastService.duration)
                color: "#94a3b8"
                font.pixelSize: 11
                font.family: "Monospace"
            }
        }

        // Bottom Controls Row (playback controls on left, metadata centered, volume on right)
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            // Far-left: Podcasts service icon
            Rectangle {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                radius: 8
                color: "#064e3b"
                border.color: "#10b981"
                border.width: 1
                clip: true
                ToolTip.visible: podSvcHover.containsMouse
                ToolTip.text: "Podcasts"

                SvgIcon {
                    anchors.centerIn: parent
                    iconName: "podcasts"
                    iconSize: 18
                }

                MouseArea {
                    id: podSvcHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.switchToServiceRequested("podcasts")
                }
            }

            // Left: Transport controls (Play/Pause, Stop) matching AudioAddict style
            Button {
                text: (chromecastService.connected ? chromecastService.isPlaying : podcastService.isPlaying) ? "❚❚" : "▶"
                implicitWidth: 38
                implicitHeight: 38
                ToolTip.visible: hovered
                ToolTip.text: (chromecastService.connected ? chromecastService.isPlaying : podcastService.isPlaying) ? "Pause" : "Play"
                background: Rectangle {
                    color: parent.hovered ? Qt.darker("#10b981", 1.15) : "#10b981"
                    radius: 19
                }
                contentItem: Text {
                    text: parent.text
                    color: "#ffffff"
                    font.pixelSize: 15
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    if (chromecastService.connected)
                        chromecastService.togglePlayPause();
                    else
                        podcastService.togglePlayback();
                }
            }

            Button {
                text: "■"
                implicitWidth: 30
                implicitHeight: 30
                ToolTip.visible: hovered
                ToolTip.text: "Stop"
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "transparent"
                    radius: 15
                }
                contentItem: Text {
                    text: parent.text
                    color: "#cbd5e1"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: podcastService.stopPlayback()
            }

            Item {
                Layout.fillWidth: true
            }

            Rectangle {
                width: 44
                height: 44
                radius: 7
                color: "#064e3b"
                border.color: "#10b981"
                border.width: 1
                clip: true
                Image {
                    anchors.fill: parent
                    source: podcastService.currentEpisodeArt.length > 0 ? thumbnailCache.url(podcastService.currentEpisodeArt, "pod:bar") : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }

            ColumnLayout {
                Layout.maximumWidth: 340
                spacing: 1
                Text {
                    text: podcastService.currentEpisodeTitle
                    color: "#f8fafc"
                    font.pixelSize: 13
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: podcastService.currentFeedTitle || "Podcast"
                    color: "#34d399"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Item {
                Layout.fillWidth: true
            }

            Button {
                id: podCastBtn
                text: "Cast"
                implicitHeight: 28
                implicitWidth: 44
                ToolTip.visible: hovered
                ToolTip.text: chromecastService.connected ? ("Casting to " + chromecastService.connectedDeviceName) : "Cast to Chromecast Audio"
                background: Rectangle {
                    color: (root.castMenuOpen || chromecastService.connected) ? "#0f766e" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: (root.castMenuOpen || chromecastService.connected) ? "#2dd4bf" : "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: chromecastService.connected ? "#99f6e4" : "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.castMenuOpen;
                    root.closeAllMenus();
                    root.castMenuOpen = next;
                }
            }

            Button {
                id: podEqBtn
                text: "EQ"
                implicitHeight: 28
                implicitWidth: 36
                ToolTip.visible: hovered
                ToolTip.text: "10-band Audio Equalizer"
                background: Rectangle {
                    color: (root.eqMenuOpen || equalizerController.enabled) ? "#4c1d95" : (parent.hovered ? "#334155" : "#1e293b")
                    border.color: (root.eqMenuOpen || equalizerController.enabled) ? "#a78bfa" : "#475569"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: equalizerController.enabled ? "#c4b5fd" : "#e2e8f0"
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    var next = !root.eqMenuOpen;
                    root.closeAllMenus();
                    root.eqMenuOpen = next;
                }
            }

            Button {
                text: podcastService.volume === 0 ? "🔇" : "🔊"
                implicitWidth: 28
                implicitHeight: 28
                flat: true
                contentItem: Text {
                    text: parent.text
                    color: podcastService.volume === 0 ? "#f87171" : "#cbd5e1"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: root.toggleMute("podcasts")
            }

            Slider {
                Layout.preferredWidth: 90
                from: 0
                to: 100
                value: podcastService.volume
                onMoved: podcastService.setVolume(Math.round(value))
            }
        }
    }

    // ======== SomaFM Radio Mode ========
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 12
        visible: root.showRadio

        // Far-left: SomaFM service icon
        Rectangle {
            Layout.preferredWidth: 34
            Layout.preferredHeight: 34
            radius: 8
            color: "#78350f"
            border.color: "#f59e0b"
            border.width: 1
            clip: true
            ToolTip.visible: radioSvcHover.containsMouse
            ToolTip.text: "SomaFM"

            SvgIcon {
                anchors.centerIn: parent
                iconName: "somafm"
                iconSize: 18
            }

            MouseArea {
                id: radioSvcHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.switchToServiceRequested("radio")
            }
        }

        // Left: Transport controls (Play/Pause, Stop) matching AudioAddict style
        Button {
            text: (chromecastService.connected ? chromecastService.isPlaying : radioService.isPlaying) ? "❚❚" : "▶"
            implicitWidth: 38
            implicitHeight: 38
            ToolTip.visible: hovered
            ToolTip.text: (chromecastService.connected ? chromecastService.isPlaying : radioService.isPlaying) ? "Pause" : "Play"
            background: Rectangle {
                color: parent.hovered ? Qt.darker("#f59e0b", 1.15) : "#f59e0b"
                radius: 19
            }
            contentItem: Text {
                text: parent.text
                color: "#ffffff"
                font.pixelSize: 15
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: {
                if (chromecastService.connected)
                    chromecastService.togglePlayPause();
                else
                    radioService.togglePlayback();
            }
        }

        Button {
            text: "■"
            implicitWidth: 30
            implicitHeight: 30
            ToolTip.visible: hovered
            ToolTip.text: "Stop"
            background: Rectangle {
                color: parent.hovered ? "#334155" : "transparent"
                radius: 15
            }
            contentItem: Text {
                text: parent.text
                color: "#cbd5e1"
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: radioService.stopPlayback()
        }

        Item {
            Layout.fillWidth: true
        }

        Rectangle {
            width: 56
            height: 56
            radius: 8
            color: "#78350f"
            border.color: "#f59e0b"
            border.width: 1
            clip: true
            Image {
                anchors.fill: parent
                source: radioService.currentStationArt.length > 0 ? thumbnailCache.url(radioService.currentStationArt, "somafm:bar") : ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
        }

        ColumnLayout {
            Layout.maximumWidth: 380
            spacing: 2
            Text {
                text: radioService.currentTrackTitle.length > 0 ? radioService.currentTrackTitle : radioService.currentStationName
                color: "#f8fafc"
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                text: radioService.currentStationName + " • SomaFM"
                color: "#fbbf24"
                font.pixelSize: 11
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }

        Item {
            Layout.fillWidth: true
        }

        Rectangle {
            radius: 4
            color: "#78350f"
            border.color: "#f59e0b"
            border.width: 1
            implicitWidth: liveLabel.implicitWidth + 12
            implicitHeight: liveLabel.implicitHeight + 4
            Text {
                id: liveLabel
                anchors.centerIn: parent
                text: "LIVE"
                color: "#fcd34d"
                font.pixelSize: 10
                font.bold: true
            }
        }

        Button {
            id: radioCastBtn
            text: "Cast"
            implicitHeight: 28
            implicitWidth: 44
            ToolTip.visible: hovered
            ToolTip.text: chromecastService.connected ? ("Casting to " + chromecastService.connectedDeviceName) : "Cast to Chromecast Audio"
            background: Rectangle {
                color: (root.castMenuOpen || chromecastService.connected) ? "#0f766e" : (parent.hovered ? "#334155" : "#1e293b")
                border.color: (root.castMenuOpen || chromecastService.connected) ? "#2dd4bf" : "#475569"
                border.width: 1
                radius: 6
            }
            contentItem: Text {
                text: parent.text
                color: chromecastService.connected ? "#99f6e4" : "#e2e8f0"
                font.pixelSize: 11
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: {
                var next = !root.castMenuOpen;
                root.closeAllMenus();
                root.castMenuOpen = next;
            }
        }

        Button {
            id: radioEqBtn
            text: "EQ"
            implicitHeight: 28
            implicitWidth: 36
            ToolTip.visible: hovered
            ToolTip.text: "10-band Audio Equalizer"
            background: Rectangle {
                color: (root.eqMenuOpen || equalizerController.enabled) ? "#4c1d95" : (parent.hovered ? "#334155" : "#1e293b")
                border.color: (root.eqMenuOpen || equalizerController.enabled) ? "#a78bfa" : "#475569"
                border.width: 1
                radius: 6
            }
            contentItem: Text {
                text: parent.text
                color: equalizerController.enabled ? "#c4b5fd" : "#e2e8f0"
                font.pixelSize: 11
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: {
                var next = !root.eqMenuOpen;
                root.closeAllMenus();
                root.eqMenuOpen = next;
            }
        }

        Button {
            text: radioService.volume === 0 ? "🔇" : "🔊"
            implicitWidth: 30
            implicitHeight: 30
            flat: true
            contentItem: Text {
                text: parent.text
                color: radioService.volume === 0 ? "#f87171" : "#cbd5e1"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: root.toggleMute("radio")
        }

        Slider {
            Layout.preferredWidth: 100
            from: 0
            to: 100
            value: radioService.volume
            onMoved: radioService.setVolume(Math.round(value))
        }
    }

    // ======== AudioAddict Quality Drawer Popup ========
    Rectangle {
        id: aaQualDrawer
        visible: root.showAudioAddict && root.aaQualityMenuOpen
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        x: Math.max(8, Math.min(root.width - width - 8, aaQualityBtn.mapToItem(root, aaQualityBtn.width / 2, 0).x - width / 2))
        width: 170
        height: aaQualListView.contentHeight + 52
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 50

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Stream Quality"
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
                    onClicked: root.aaQualityMenuOpen = false
                }
            }

            ListView {
                id: aaQualListView
                Layout.fillWidth: true
                Layout.preferredHeight: contentHeight
                clip: true
                spacing: 4
                model: [
                    {
                        id: "premium_high",
                        label: "320k MP3"
                    },
                    {
                        id: "premium",
                        label: "128k AAC"
                    },
                    {
                        id: "premium_medium",
                        label: "64k AAC-HE"
                    }
                ]

                delegate: Rectangle {
                    width: aaQualListView.width
                    height: 30
                    radius: 6
                    property bool isSelected: audioAddictService.quality === modelData.id
                    color: aaqMouse.containsMouse ? "#334155" : (isSelected ? root.activeAccentDarkBg : "transparent")
                    border.color: isSelected ? root.activeAccentHex : "transparent"
                    border.width: isSelected ? 1 : 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8
                        Text {
                            text: isSelected ? "✓" : ""
                            color: root.activeAccentHex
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
                        id: aaqMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            audioAddictService.setQuality(modelData.id);
                            root.aaQualityMenuOpen = false;
                        }
                    }
                }
            }
        }
    }

    // ======== YouTube Speed Drawer Popup ========
    Rectangle {
        id: speedDrawer
        visible: root.showYouTube && root.speedMenuOpen
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        x: Math.max(8, Math.min(root.width - width - 8, speedBtn.mapToItem(root, speedBtn.width / 2, 0).x - width / 2))
        width: 140
        height: speedListView.contentHeight + 52
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 50

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Speed"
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
                    onClicked: root.speedMenuOpen = false
                }
            }

            ListView {
                id: speedListView
                Layout.fillWidth: true
                Layout.preferredHeight: contentHeight
                clip: true
                spacing: 4
                model: [0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0]

                delegate: Rectangle {
                    width: speedListView.width
                    height: 30
                    radius: 6
                    property bool isSelected: Math.abs(playerController.playbackSpeed - modelData) < 0.01
                    color: sMouse.containsMouse ? "#334155" : (isSelected ? "#1e293b" : "transparent")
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
                            text: modelData === 1.0 ? "1x (Normal)" : (modelData + "x")
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.bold: isSelected
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: sMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            playerController.setPlaybackSpeed(modelData);
                            root.speedMenuOpen = false;
                        }
                    }
                }
            }
        }
    }

    // ======== YouTube Quality Drawer Popup ========
    Rectangle {
        id: qualityDrawer
        visible: root.showYouTube && root.qualityMenuOpen
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        x: Math.max(8, Math.min(root.width - width - 8, qualityBtn.mapToItem(root, qualityBtn.width / 2, 0).x - width / 2))
        width: 210
        height: Math.min(280, qualityListView.contentHeight + 52)
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 50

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
                        }
                    }
                }
            }
        }
    }

    // ======== YouTube Captions Drawer Popup ========
    Rectangle {
        id: captionDrawer
        visible: root.showYouTube && root.captionMenuOpen
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        x: Math.max(8, Math.min(root.width - width - 8, captionBtn.mapToItem(root, captionBtn.width / 2, 0).x - width / 2))
        width: 240
        height: Math.min(280, captionListView.contentHeight + 52)
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 50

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
                        }
                    }
                }
            }
        }
    }

    // ======== YouTube Chapters Drawer Popup ========
    Rectangle {
        id: chapterDrawer
        visible: root.showYouTube && root.chapterMenuOpen && playerController.chapters.length > 0
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        x: Math.max(8, Math.min(root.width - width - 8, chapterBtn.mapToItem(root, chapterBtn.width / 2, 0).x - width / 2))
        width: Math.min(360, parent.width - 32)
        height: Math.min(300, chapterListView.contentHeight + 52)
        radius: 12
        color: "#ee0f172a"
        border.color: "#334155"
        border.width: 1
        z: 50

        // Absorb all wheel/click events over the drawer so they never propagate behind it
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: function (wheel) {
                wheel.accepted = true;
            }
        }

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
                boundsBehavior: Flickable.StopAtBounds
                model: playerController.chapters

                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function (event) {
                        var maxY = Math.max(0, chapterListView.contentHeight - chapterListView.height);
                        if (maxY > 0) {
                            var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 90.0;
                            chapterListView.contentY = Math.max(0, Math.min(maxY, chapterListView.contentY - dy));
                        }
                        event.accepted = true;
                    }
                }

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
                        }
                    }
                }
            }
        }
    }

    // ======== Shared 10-Band Audio Equalizer Popup ========
    Rectangle {
        id: eqDrawer
        visible: root.eqMenuOpen
        width: 660
        height: 316
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        z: 60
        radius: 12
        color: "#0f172a"
        border.color: equalizerController.enabled ? root.activeAccentHex : "#475569"
        border.width: 1

        property bool showSaveInput: false

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Text {
                    text: "Equalizer (10-Band)"
                    color: "#f8fafc"
                    font.pixelSize: 14
                    font.bold: true
                }

                CheckBox {
                    text: equalizerController.enabled ? "On" : "Off"
                    checked: equalizerController.enabled
                    onToggled: equalizerController.setEnabled(checked)
                    contentItem: Text {
                        leftPadding: parent.indicator.width + 6
                        text: parent.text
                        color: equalizerController.enabled ? "#6ee7b7" : "#94a3b8"
                        font.pixelSize: 12
                        font.bold: true
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Item {
                    Layout.fillWidth: true
                }

                ComboBox {
                    id: eqPresetCombo
                    implicitWidth: 146
                    implicitHeight: 30
                    model: equalizerController.presetNames
                    currentIndex: Math.max(0, model.indexOf(equalizerController.preset))
                    onActivated: equalizerController.applyPreset(currentText)
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: "#334155"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: TextInput {
                        leftPadding: 10
                        rightPadding: 24
                        text: eqPresetCombo.displayText
                        color: "#e2e8f0"
                        font.pixelSize: 12
                        verticalAlignment: TextInput.AlignVCenter
                        readOnly: true
                        enabled: false
                        selectByMouse: false
                        clip: true
                    }
                }

                Button {
                    text: "Save Preset"
                    implicitHeight: 30
                    leftPadding: 12
                    rightPadding: 12
                    background: Rectangle {
                        color: parent.hovered ? "#1d4ed8" : "#1e3a8a"
                        border.color: "#3b82f6"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#eff6ff"
                        font.pixelSize: 11
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: {
                        eqDrawer.showSaveInput = !eqDrawer.showSaveInput;
                        if (eqDrawer.showSaveInput)
                            eqPresetNameInput.forceActiveFocus();
                    }
                }

                Button {
                    visible: equalizerController.isCustomPreset(equalizerController.preset)
                    text: "Delete"
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    background: Rectangle {
                        color: parent.hovered ? "#991b1b" : "#450a0a"
                        border.color: "#ef4444"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#fecaca"
                        font.pixelSize: 11
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: equalizerController.deleteCustomPreset(equalizerController.preset)
                }

                Button {
                    text: "Reset"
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
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: equalizerController.reset()
                }
            }

            // Inline Save Custom Preset bar
            RowLayout {
                visible: eqDrawer.showSaveInput
                Layout.fillWidth: true
                spacing: 8

                TextField {
                    id: eqPresetNameInput
                    Layout.fillWidth: true
                    implicitHeight: 30
                    placeholderText: "Custom preset name (e.g. Late Night)"
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: "#3b82f6"
                        border.width: 1
                        radius: 6
                    }
                    onAccepted: savePresetConfirmBtn.clicked()
                }

                Button {
                    id: savePresetConfirmBtn
                    text: "Save"
                    implicitHeight: 30
                    leftPadding: 14
                    rightPadding: 14
                    background: Rectangle {
                        color: parent.hovered ? "#047857" : "#065f46"
                        border.color: "#10b981"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#ecfdf5"
                        font.pixelSize: 11
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: {
                        if (equalizerController.saveCustomPreset(eqPresetNameInput.text)) {
                            eqPresetNameInput.text = "";
                            eqDrawer.showSaveInput = false;
                        }
                    }
                }

                Button {
                    text: "Cancel"
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "#1e293b"
                        border.color: "#475569"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#cbd5e1"
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: {
                        eqPresetNameInput.text = "";
                        eqDrawer.showSaveInput = false;
                    }
                }
            }

            // Static 10-band model with equal-width columns so controls span full width and never jump
            Item {
                id: eqBandsContainer
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 4

                Row {
                    anchors.fill: parent
                    spacing: 0

                    Repeater {
                        model: 10
                        delegate: Item {
                            width: eqBandsContainer.width / 10
                            height: eqBandsContainer.height

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 8

                                Text {
                                    id: bandValText
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 48
                                    horizontalAlignment: Text.AlignHCenter
                                    property real currentGain: eqBandSlider.pressed ? eqBandSlider.value : equalizerController.gainAt(index)
                                    text: (currentGain > 0 ? "+" : "") + currentGain.toFixed(1)
                                    color: Math.abs(currentGain) < 0.05 ? "#64748b" : "#e2e8f0"
                                    font.pixelSize: 11
                                    font.family: "Monospace"
                                }

                                Slider {
                                    id: eqBandSlider
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.fillHeight: true
                                    orientation: Qt.Vertical
                                    from: -12
                                    to: 12
                                    stepSize: 0.5
                                    live: true
                                    value: equalizerController.gainAt(index)
                                    onMoved: equalizerController.setBandGain(index, value)

                                    Connections {
                                        target: equalizerController
                                        function onChanged() {
                                            if (!eqBandSlider.pressed) {
                                                eqBandSlider.value = equalizerController.gainAt(index);
                                            }
                                        }
                                    }
                                }

                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 40
                                    horizontalAlignment: Text.AlignHCenter
                                    text: equalizerController.bandLabel(index)
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    font.bold: true
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ======== Chromecast Audio Picker Drawer ========
    Rectangle {
        id: castDrawer
        visible: root.castMenuOpen
        width: 340
        implicitHeight: castCol.implicitHeight + 24
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        radius: 12
        color: "#0f172a"
        border.color: "#2dd4bf"
        border.width: 1
        z: 50

        ColumnLayout {
            id: castCol
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: "Chromecast Audio"
                    color: "#f8fafc"
                    font.pixelSize: 13
                    font.bold: true
                    Layout.fillWidth: true
                }
                Button {
                    text: chromecastService.discovering ? "Scanning..." : "Scan"
                    enabled: !chromecastService.discovering
                    implicitHeight: 24
                    leftPadding: 8
                    rightPadding: 8
                    onClicked: chromecastService.discoverDevices()
                }
            }

            Text {
                visible: chromecastService.statusText.length > 0
                text: chromecastService.statusText
                color: "#5eead4"
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            RowLayout {
                visible: chromecastService.connected
                Layout.fillWidth: true
                spacing: 6
                Text {
                    text: "Connected: " + chromecastService.connectedDeviceName
                    color: "#ccfbf1"
                    font.pixelSize: 11
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Button {
                    text: chromecastService.isPlaying ? "Pause" : "Play"
                    implicitHeight: 24
                    onClicked: chromecastService.togglePlayPause()
                }
                Button {
                    text: "Disconnect"
                    implicitHeight: 24
                    onClicked: chromecastService.disconnectFromDevice()
                }
            }

            Text {
                visible: chromecastService.devices.length === 0
                text: chromecastService.discovering ? "Looking for Chromecast devices on LAN..." : "No devices found yet. Try Scan or enter IP below."
                color: "#64748b"
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Repeater {
                model: chromecastService.devices
                delegate: Button {
                    Layout.fillWidth: true
                    implicitHeight: 32
                    text: modelData.name + (modelData.model ? (" · " + modelData.model) : "") + " (" + modelData.host + ")"
                    background: Rectangle {
                        color: chromecastService.connectedDeviceHost === modelData.host ? "#115e59" : (parent.hovered ? "#334155" : "#1e293b")
                        border.color: chromecastService.connectedDeviceHost === modelData.host ? "#2dd4bf" : "#334155"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#f8fafc"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 8
                    }
                    onClicked: chromecastService.connectAndCastCurrent(modelData.host, modelData.port || 8009, modelData.name)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                TextField {
                    id: manualCastIp
                    Layout.fillWidth: true
                    implicitHeight: 28
                    placeholderText: "Manual IP (e.g. 192.168.1.50)"
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 11
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: "#334155"
                        border.width: 1
                        radius: 5
                    }
                    onAccepted: {
                        if (text.trim().length > 0) {
                            chromecastService.addManualDevice(text.trim());
                            chromecastService.connectAndCastCurrent(text.trim());
                            text = "";
                        }
                    }
                }
                Button {
                    text: "Connect"
                    implicitHeight: 28
                    onClicked: {
                        var ip = manualCastIp.text.trim();
                        if (ip.length > 0) {
                            chromecastService.addManualDevice(ip);
                            chromecastService.connectAndCastCurrent(ip);
                            manualCastIp.text = "";
                        }
                    }
                }
            }
        }
    }
}
