import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import "services/youtube"
import "services/audioaddict"
import "services/localaudio"
import "services/podcasts"
import "services/radio"

ApplicationWindow {
    id: window
    objectName: "mainWindow"
    width: 1440
    height: 820
    minimumWidth: 960
    minimumHeight: 540
    visible: true
    title: playerController.deviceName + (playerController.isCasting ? " - Playing" : " - Standby") + ((typeof isDebugBuild !== "undefined" && isDebugBuild) ? " [DEBUG]" : "")
    flags: playerController.useNativeWindowFrame ? Qt.Window : (Qt.Window | Qt.FramelessWindowHint)
    color: playerController.useNativeWindowFrame ? "#020617" : "transparent"

    property string activeService: playerController.youtubeEnabled ? "youtube" : (playerController.difmEnabled ? "difm" : "settings")

    function playGlobalHistoryItem(item, startTime) {
        if (!item || !item.serviceId)
            return;
        var sid = item.serviceId || "";
        if (sid === "youtube") {
            window.activeService = "youtube";
            playerController.manualCast(item.itemKey);
        } else if (sid === "localaudio") {
            window.activeService = "localaudio";
            localAudioService.playTrack(item.itemKey);
        } else if (sid === "difm") {
            window.activeService = "difm";
            try {
                var meta = JSON.parse(item.metaJson || "{}");
                if (meta && meta.networkKey && meta.key) {
                    audioAddictService.selectNetwork(meta.networkKey);
                    audioAddictService.playChannel({
                        id: meta.id || 0,
                        key: meta.key,
                        name: meta.name || item.title || "",
                        art: meta.art || item.thumbnailUrl || ""
                    });
                }
            } catch (e) {}
        }
    }

    function goBackGlobalHistory() {
        var prev = globalHistory.goBack();
        if (prev && prev.serviceId) {
            window.playGlobalHistoryItem(prev);
        }
    }

    Shortcut {
        sequence: "Alt+Left"
        onActivated: window.goBackGlobalHistory()
    }

    function aaAccentColor(netKey) {
        if (netKey === "classicalradio")
            return "#facc15";
        if (netKey === "radiotunes")
            return "#60a5fa";
        if (netKey === "rockradio")
            return "#ef4444";
        if (netKey === "jazzradio")
            return "#fb923c";
        if (netKey === "zenradio")
            return "#2dd4bf";
        return "#38bdf8"; // di.fm
    }

    function aaBgColor(netKey) {
        if (netKey === "classicalradio")
            return "#3b2f0b";
        if (netKey === "radiotunes")
            return "#102a56";
        if (netKey === "rockradio")
            return "#450a0a";
        if (netKey === "jazzradio")
            return "#3d1e07";
        if (netKey === "zenradio")
            return "#0b3b39";
        return "#0b3a66"; // di.fm
    }

    Connections {
        target: playerController
        function onServiceSettingsChanged() {
            if (window.activeService === "youtube" && !playerController.youtubeEnabled) {
                window.activeService = playerController.difmEnabled ? "difm" : "settings";
            } else if (window.activeService === "difm" && !playerController.difmEnabled) {
                window.activeService = playerController.youtubeEnabled ? "youtube" : "settings";
            }
        }
        function onIsCastingChanged() {
            if (!playerController.isCasting && window.visibility === Window.FullScreen) {
                window.showNormal();
            }
        }
    }

    function toggleFullscreen() {
        if (window.visibility === Window.FullScreen) {
            window.showNormal();
        } else {
            window.showFullScreen();
        }
    }

    // Fullscreen toggle on F11 / F, Play/Pause on Space, Exit fullscreen / Stop on Escape
    Item {
        focus: true
        Keys.onPressed: function (event) {
            if (event.key === Qt.Key_F11 || (event.key === Qt.Key_F && playerController.isCasting)) {
                window.toggleFullscreen();
                event.accepted = true;
            } else if (event.key === Qt.Key_Space && playerController.isCasting) {
                playerController.togglePlay();
                event.accepted = true;
            } else if (event.key === Qt.Key_Escape) {
                if (window.visibility === Window.FullScreen) {
                    window.showNormal();
                    event.accepted = true;
                } else if (playerController.isCasting) {
                    playerController.stopCast();
                    event.accepted = true;
                }
            }
        }
    }

    readonly property bool useCustomFrame: !playerController.useNativeWindowFrame && window.visibility !== Window.FullScreen
    readonly property bool roundedFrame: window.useCustomFrame && window.visibility === Window.Windowed

    // Outer window surface (rounded when using custom frameless window, square when native/maximized/fullscreen)
    Rectangle {
        id: windowFrame
        anchors.fill: parent
        color: "#020617"
        radius: window.roundedFrame ? 12 : 0
        border.color: window.roundedFrame ? "#1e293b" : "transparent"
        border.width: window.roundedFrame ? 1 : 0
        clip: true

        // Main Layout: optional custom title bar + Content row + persistent global bottom player bar
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: window.roundedFrame ? 1 : 0
            spacing: 0

            // Custom Frameless Title Bar
            Rectangle {
                id: customTitleBar
                objectName: "customTitleBar"
                visible: window.useCustomFrame
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                color: "#0b1120"

                DragHandler {
                    onActiveChanged: {
                        if (active) {
                            window.startSystemMove();
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    onDoubleClicked: {
                        if (window.visibility === Window.Maximized) {
                            window.showNormal();
                        } else {
                            window.showMaximized();
                        }
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 6
                    spacing: 8

                    Text {
                        text: window.title
                        color: "#94a3b8"
                        font.pixelSize: 12
                        font.bold: true
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Button {
                        objectName: "winMinimizeBtn"
                        implicitWidth: 28
                        implicitHeight: 22
                        background: Rectangle {
                            color: parent.hovered ? "#1e293b" : "transparent"
                            radius: 5
                        }
                        contentItem: Text {
                            text: "—"
                            color: "#cbd5e1"
                            font.pixelSize: 11
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: window.showMinimized()
                    }

                    Button {
                        objectName: "winMaximizeBtn"
                        implicitWidth: 28
                        implicitHeight: 22
                        background: Rectangle {
                            color: parent.hovered ? "#1e293b" : "transparent"
                            radius: 5
                        }
                        contentItem: Text {
                            text: window.visibility === Window.Maximized ? "❐" : "□"
                            color: "#cbd5e1"
                            font.pixelSize: 12
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: {
                            if (window.visibility === Window.Maximized) {
                                window.showNormal();
                            } else {
                                window.showMaximized();
                            }
                        }
                    }

                    Button {
                        objectName: "winCloseBtn"
                        implicitWidth: 28
                        implicitHeight: 22
                        background: Rectangle {
                            color: parent.hovered ? "#dc2626" : "transparent"
                            radius: 5
                        }
                        contentItem: Text {
                            text: "✕"
                            color: parent.hovered ? "#ffffff" : "#cbd5e1"
                            font.pixelSize: 11
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: window.close()
                    }
                }
            }

            Rectangle {
                visible: window.useCustomFrame
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: "#1e293b"
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: (window.visibility !== Window.FullScreen) ? 10 : 0
                spacing: (window.visibility !== Window.FullScreen) ? 10 : 0

                // Services Sidebar (SS) — icon-only navigation rail
                Rectangle {
                    id: servicesSidebar
                    visible: window.visibility !== Window.FullScreen
                    Layout.preferredWidth: 52
                    Layout.fillHeight: true
                    radius: 12
                    color: "#0f172a"
                    border.color: "#1e293b"
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.topMargin: 10
                        anchors.bottomMargin: 10
                        spacing: 8

                        // App brand icon (packaging/flatpak/in.amachi.SckdIn.svg) — click to open About page
                        Item {
                            Layout.alignment: Qt.AlignHCenter
                            width: 34
                            height: 34

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: -3
                                radius: 10
                                color: window.activeService === "about" ? "#3b0764" : (brandMouse.containsMouse ? "#1e293b" : "transparent")
                                border.color: window.activeService === "about" ? "#a78bfa" : "transparent"
                                border.width: 1
                            }

                            Image {
                                anchors.fill: parent
                                source: playerController.appIconUrl
                                fillMode: Image.PreserveAspectFit
                                visible: source.toString().length > 0
                            }

                            Rectangle {
                                anchors.fill: parent
                                radius: 8
                                color: "#dc2626"
                                visible: playerController.appIconUrl.length === 0
                                SvgIcon {
                                    anchors.centerIn: parent
                                    iconName: "play-white"
                                    iconSize: 16
                                }
                            }

                            MouseArea {
                                id: brandMouse
                                objectName: "navAboutBtn"
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: window.activeService = "about"
                            }

                            ToolTip.visible: brandMouse.containsMouse
                            ToolTip.text: "About SckdIn"
                            ToolTip.delay: 700
                        }

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            width: 28
                            height: 1
                            color: "#1e293b"
                        }

                        // Individual Enabled Services (exact drag-and-drop order from Settings -> Services)
                        Repeater {
                            model: serviceRegistry.enabledExportedServices
                            delegate: Item {
                                id: railSvcItem
                                required property var modelData
                                readonly property string gid: modelData.groupId || ""
                                readonly property string stKey: modelData.key || ""
                                readonly property bool isAa: gid === "audioaddict"
                                readonly property bool isActive: isAa ? (window.activeService === "difm" && audioAddictService.activeNetworkKey === stKey) : (window.activeService === gid)
                                readonly property color accentCol: isAa ? window.aaAccentColor(stKey) : (gid === "youtube" ? "#ef4444" : (gid === "localaudio" ? "#a78bfa" : (gid === "radio" ? "#f59e0b" : "#10b981")))
                                readonly property color activeBg: isAa ? window.aaBgColor(stKey) : (gid === "youtube" ? "#450a0a" : (gid === "localaudio" ? "#3b0764" : (gid === "radio" ? "#78350f" : "#064e3b")))
                                readonly property string svgName: gid === "youtube" ? "youtube-play" : (gid === "localaudio" ? "local-audio" : (gid === "radio" ? "somafm" : "podcasts"))

                                Layout.alignment: Qt.AlignHCenter
                                width: 40
                                height: 38

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.leftMargin: -6
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: 20
                                    radius: 2
                                    color: railSvcItem.accentCol
                                    visible: railSvcItem.isActive
                                }

                                Button {
                                    objectName: "navServiceBtn_" + (railSvcItem.isAa ? railSvcItem.stKey : railSvcItem.gid)
                                    anchors.fill: parent
                                    ToolTip.visible: hovered
                                    ToolTip.text: railSvcItem.modelData.name || railSvcItem.gid
                                    ToolTip.delay: 900
                                    background: Rectangle {
                                        color: railSvcItem.isActive ? railSvcItem.activeBg : (parent.hovered ? "#1e293b" : "transparent")
                                        border.color: railSvcItem.isActive ? railSvcItem.accentCol : "transparent"
                                        border.width: 1
                                        radius: 9
                                    }
                                    contentItem: Item {
                                        Image {
                                            id: railAaIcon
                                            anchors.centerIn: parent
                                            width: 24
                                            height: 24
                                            source: (railSvcItem.isAa && (railSvcItem.modelData.iconUrl || "").length > 0) ? railSvcItem.modelData.iconUrl : ""
                                            fillMode: Image.PreserveAspectFit
                                            visible: railSvcItem.isAa && status === Image.Ready
                                        }
                                        Text {
                                            anchors.centerIn: parent
                                            visible: railSvcItem.isAa && railAaIcon.status !== Image.Ready
                                            text: "♪"
                                            color: railSvcItem.isActive ? "#7dd3fc" : "#94a3b8"
                                            font.pixelSize: 16
                                            font.bold: true
                                        }
                                        SvgIcon {
                                            anchors.centerIn: parent
                                            visible: !railSvcItem.isAa
                                            iconName: railSvcItem.svgName
                                            iconSize: 18
                                        }
                                    }
                                    onClicked: {
                                        if (railSvcItem.isAa) {
                                            audioAddictService.selectNetwork(railSvcItem.stKey);
                                            window.activeService = "difm";
                                        } else {
                                            window.activeService = railSvcItem.gid;
                                            if (railSvcItem.gid === "radio" && radioService.stations.length === 0) {
                                                radioService.loadSomaFmChannels();
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Item {
                            Layout.fillHeight: true
                        }

                        // Test mode indicator dot if active
                        Rectangle {
                            visible: playerController.isTestMode
                            Layout.alignment: Qt.AlignHCenter
                            width: 10
                            height: 10
                            radius: 5
                            color: "#facc15"
                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: window.activeService = "settings"
                                ToolTip.visible: containsMouse
                                ToolTip.text: "Test Mode active (temporary empty DB)"
                            }
                        }

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            width: 28
                            height: 1
                            color: "#1e293b"
                        }

                        // Global Back in History
                        Button {
                            Layout.alignment: Qt.AlignHCenter
                            width: 40
                            height: 34
                            enabled: globalHistory.canGoBack
                            ToolTip.visible: hovered
                            ToolTip.text: "Back in Global History (Alt+Left)"
                            ToolTip.delay: 700
                            background: Rectangle {
                                color: parent.hovered && parent.enabled ? "#1e293b" : "transparent"
                                radius: 9
                                opacity: parent.enabled ? 1 : 0.35
                            }
                            contentItem: Item {
                                SvgIcon {
                                    anchors.centerIn: parent
                                    iconName: parent.parent.enabled ? "back" : "back-muted"
                                    iconSize: 18
                                }
                            }
                            onClicked: window.goBackGlobalHistory()
                        }

                        // Mode: Recent / Global History
                        Item {
                            Layout.alignment: Qt.AlignHCenter
                            width: 40
                            height: 38

                            Rectangle {
                                anchors.left: parent.left
                                anchors.leftMargin: -6
                                anchors.verticalCenter: parent.verticalCenter
                                width: 3
                                height: 20
                                radius: 2
                                color: "#38bdf8"
                                visible: window.activeService === "history"
                            }

                            Button {
                                objectName: "navHistoryBtn"
                                anchors.fill: parent
                                ToolTip.visible: hovered
                                ToolTip.text: "Recently Played"
                                ToolTip.delay: 900
                                background: Rectangle {
                                    color: window.activeService === "history" ? "#0c4a6e" : (parent.hovered ? "#1e293b" : "transparent")
                                    border.color: window.activeService === "history" ? "#38bdf8" : "transparent"
                                    border.width: 1
                                    radius: 9
                                }
                                contentItem: Item {
                                    SvgIcon {
                                        anchors.centerIn: parent
                                        iconName: "history"
                                        iconSize: 18
                                    }
                                }
                                onClicked: window.activeService = "history"
                            }
                        }

                        // Mode: Settings
                        Item {
                            Layout.alignment: Qt.AlignHCenter
                            width: 40
                            height: 38

                            Rectangle {
                                anchors.left: parent.left
                                anchors.leftMargin: -6
                                anchors.verticalCenter: parent.verticalCenter
                                width: 3
                                height: 20
                                radius: 2
                                color: "#3b82f6"
                                visible: window.activeService === "settings"
                            }

                            Button {
                                objectName: "navSettingsBtn"
                                anchors.fill: parent
                                ToolTip.visible: hovered
                                ToolTip.text: "Settings"
                                ToolTip.delay: 900
                                background: Rectangle {
                                    color: window.activeService === "settings" ? "#1e3a8a" : (parent.hovered ? "#1e293b" : "transparent")
                                    border.color: window.activeService === "settings" ? "#3b82f6" : "transparent"
                                    border.width: 1
                                    radius: 9
                                }
                                contentItem: Item {
                                    SvgIcon {
                                        anchors.centerIn: parent
                                        iconName: "settings"
                                        iconSize: 18
                                    }
                                }
                                onClicked: window.activeService = "settings"
                            }
                        }
                    }
                }

                // YouTube Service Screen (FC list | Videos | Player or Main Screen)
                RowLayout {
                    visible: window.activeService === "youtube"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    SubscriptionsPane {
                        id: subscriptionsPane
                        visible: window.visibility !== Window.FullScreen
                        Layout.fillHeight: true
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: (window.visibility !== Window.FullScreen) ? 12 : 0
                        color: "#020617"
                        clip: true

                        StandbyView {
                            id: standbyView
                            anchors.fill: parent
                            visible: !playerController.isCasting
                        }

                        PlayerView {
                            id: playerView
                            anchors.fill: parent
                            visible: playerController.isCasting
                            isFullscreen: window.visibility === Window.FullScreen
                            onToggleFullscreenRequested: window.toggleFullscreen()
                        }
                    }
                }

                // AudioAddict Service Screen (native QML API player; lazy-loaded only when enabled)
                Loader {
                    visible: window.activeService === "difm" && playerController.difmEnabled
                    active: playerController.difmEnabled
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    sourceComponent: AudioAddictView {
                        onSearchInYouTubeRequested: function (query) {
                            window.activeService = "youtube";
                            playerController.selectChannel(playerController.searchChannelId);
                            playerController.searchVideos(query);
                        }
                    }
                }

                // Local Audio Service Screen (lazy-loaded when enabled)
                Loader {
                    visible: window.activeService === "localaudio" && localAudioService.enabled
                    active: localAudioService.enabled
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    sourceComponent: LocalAudioView {
                        onOpenSettingsRequested: {
                            settingsView.activeSection = "localaudio";
                            window.activeService = "settings";
                        }
                    }
                }

                // Podcasts Service Screen (lazy-loaded when enabled)
                Loader {
                    visible: window.activeService === "podcasts" && podcastService.enabled
                    active: podcastService.enabled
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    sourceComponent: PodcastsView {}
                }

                // Internet Radio Service Screen (lazy-loaded when enabled)
                Loader {
                    visible: window.activeService === "radio" && radioService.enabled
                    active: radioService.enabled
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    sourceComponent: InternetRadioView {}
                }

                // Global History Screen
                GlobalHistoryView {
                    visible: window.activeService === "history"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    onPlayItemRequested: function (item) {
                        window.playGlobalHistoryItem(item);
                    }
                }

                // About Screen
                AboutView {
                    objectName: "aboutView"
                    visible: window.activeService === "about"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }

                // Settings Screen
                SettingsView {
                    id: settingsView
                    visible: window.activeService === "settings"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
            }

            // Global Bottom Player Bar (visible across all pages whenever media is active)
            GlobalPlayerBar {
                Layout.fillWidth: true
                z: 30
                isFullscreen: window.visibility === Window.FullScreen
                visible: hasMedia && window.visibility !== Window.FullScreen
                onSwitchToServiceRequested: function (serviceId) {
                    window.activeService = serviceId;
                }
                onResumeItemRequested: function (item, startTime) {
                    window.playGlobalHistoryItem(item, startTime);
                }
                onToggleFullscreenRequested: window.toggleFullscreen()
            }
        }
    }

    // Frameless edge/corner resize handles
    Item {
        id: resizeHandles
        anchors.fill: parent
        visible: window.roundedFrame
        z: 90

        readonly property int edge: 6

        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: resizeHandles.edge
            cursorShape: Qt.SizeVerCursor
            onPressed: window.startSystemResize(Qt.TopEdge)
        }
        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: resizeHandles.edge
            cursorShape: Qt.SizeVerCursor
            onPressed: window.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: resizeHandles.edge
            cursorShape: Qt.SizeHorCursor
            onPressed: window.startSystemResize(Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: resizeHandles.edge
            cursorShape: Qt.SizeHorCursor
            onPressed: window.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            anchors.left: parent.left
            anchors.top: parent.top
            width: resizeHandles.edge * 2
            height: resizeHandles.edge * 2
            cursorShape: Qt.SizeFDiagCursor
            onPressed: window.startSystemResize(Qt.TopEdge | Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right
            anchors.top: parent.top
            width: resizeHandles.edge * 2
            height: resizeHandles.edge * 2
            cursorShape: Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(Qt.TopEdge | Qt.RightEdge)
        }
        MouseArea {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            width: resizeHandles.edge * 2
            height: resizeHandles.edge * 2
            cursorShape: Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: resizeHandles.edge * 2
            height: resizeHandles.edge * 2
            cursorShape: Qt.SizeFDiagCursor
            onPressed: window.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
        }
    }

    // Floating Toast Notification (used for YouTube progress sync feedback, etc.)
    Rectangle {
        id: globalToast
        property bool isError: false
        property string message: ""
        z: 100
        anchors.top: parent.top
        anchors.topMargin: 18
        anchors.horizontalCenter: parent.horizontalCenter
        implicitWidth: Math.min(parent.width - 48, globalToastRow.implicitWidth + 28)
        implicitHeight: 38
        radius: 19
        color: globalToast.isError ? "#e6450a0a" : "#e6064e3b"
        border.color: globalToast.isError ? "#ef4444" : "#10b981"
        border.width: 1
        opacity: visible ? 1.0 : 0.0
        visible: false
        Behavior on opacity {
            NumberAnimation {
                duration: 180
            }
        }

        RowLayout {
            id: globalToastRow
            anchors.centerIn: parent
            spacing: 8
            Text {
                text: globalToast.isError ? "⚠" : "✓"
                color: globalToast.isError ? "#fca5a5" : "#6ee7b7"
                font.pixelSize: 13
                font.bold: true
            }
            Text {
                text: globalToast.message
                color: "#f8fafc"
                font.pixelSize: 12
                font.bold: true
                elide: Text.ElideRight
            }
        }

        Timer {
            id: globalToastTimer
            interval: 3500
            repeat: false
            onTriggered: globalToast.visible = false
        }

        Connections {
            target: playerController
            function onToastRequested(msg, isErr) {
                globalToast.message = msg;
                globalToast.isError = isErr;
                globalToast.visible = true;
                globalToastTimer.restart();
            }
        }
    }
}
