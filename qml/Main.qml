import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtWebEngine
import "services/youtube"
import "services/audioaddict"

ApplicationWindow {
    id: window
    width: 1440
    height: 820
    minimumWidth: 960
    minimumHeight: 540
    visible: true
    title: playerController.deviceName + (playerController.isCasting ? " - Playing" : " - Standby")
    color: "#020617"

    // Qt 6.9+ recommended disk-backed WebEngineProfile creation
    property var sharedWebProfile: null
    property var sharedTvProfile: null
    property string activeService: playerController.youtubeEnabled ? "youtube" : (playerController.difmEnabled ? "difm" : "settings")

    Connections {
        target: playerController
        function onServiceSettingsChanged() {
            if (window.activeService === "youtube" && !playerController.youtubeEnabled) {
                window.activeService = playerController.difmEnabled ? "difm" : "settings";
            } else if (window.activeService === "difm" && !playerController.difmEnabled) {
                window.activeService = playerController.youtubeEnabled ? "youtube" : "settings";
            }
        }
    }

    WebEngineProfilePrototype {
        id: profileProto
        storageName: "SckdIn"
        persistentStoragePath: playerController.webProfilePath
        cachePath: playerController.webProfilePath + "/cache"
        httpCacheType: WebEngineProfile.DiskHttpCache
        persistentCookiesPolicy: WebEngineProfile.AllowPersistentCookies
        Component.onCompleted: {
            window.sharedWebProfile = profileProto.instance();
            playerController.attachWebProfile(window.sharedWebProfile);
        }
    }

    // Smart TV / Leanback profile for https://www.youtube.com/tv Android casting
    WebEngineProfilePrototype {
        id: tvProfileProto
        storageName: "SckdIn-tv"
        persistentStoragePath: playerController.webProfilePath + "-tv"
        cachePath: playerController.webProfilePath + "-tv/cache"
        httpCacheType: WebEngineProfile.DiskHttpCache
        persistentCookiesPolicy: WebEngineProfile.AllowPersistentCookies
        Component.onCompleted: {
            var tvProfile = tvProfileProto.instance();
            tvProfile.httpUserAgent = "Mozilla/5.0 (SMART-TV; Linux; Tizen 6.0) AppleWebKit/537.36 (KHTML, like Gecko) SamsungBrowser/4.0 Chrome/94.0.4606.104 TV Safari/537.36";
            window.sharedTvProfile = tvProfile;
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
        Keys.onPressed: function(event) {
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

    // Main Layout: Content row + persistent global bottom player bar
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: (window.visibility !== Window.FullScreen) ? 10 : 0
        spacing: (window.visibility !== Window.FullScreen) ? 10 : 0

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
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

                // App brand icon (flatpak/in.amachi.SckdIn.svg)
                Item {
                    Layout.alignment: Qt.AlignHCenter
                    width: 34
                    height: 34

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
                        Text {
                            anchors.centerIn: parent
                            text: "▶"
                            color: "#ffffff"
                            font.pixelSize: 16
                        }
                    }
                }

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    width: 28
                    height: 1
                    color: "#1e293b"
                }

                // Service: YouTube
                Item {
                    visible: playerController.youtubeEnabled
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
                        color: "#ef4444"
                        visible: window.activeService === "youtube"
                    }

                    Button {
                        anchors.fill: parent
                        text: "▶"
                        ToolTip.visible: hovered
                        ToolTip.text: "YouTube"
                        ToolTip.delay: 250
                        background: Rectangle {
                            color: window.activeService === "youtube"
                                   ? "#450a0a"
                                   : (parent.hovered ? "#1e293b" : "transparent")
                            border.color: window.activeService === "youtube" ? "#dc2626" : "transparent"
                            border.width: 1
                            radius: 9
                        }
                        contentItem: Text {
                            text: parent.text
                            color: window.activeService === "youtube" ? "#f87171" : "#94a3b8"
                            font.pixelSize: 16
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: window.activeService = "youtube"
                    }
                }

                // Service: AudioAddict (DI.fm, RadioTunes, JazzRadio, ROCKRADIO, Classical Radio, Zen Radio)
                Item {
                    visible: playerController.difmEnabled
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
                        visible: window.activeService === "difm"
                    }

                    Button {
                        anchors.fill: parent
                        ToolTip.visible: hovered
                        ToolTip.text: "AudioAddict"
                        ToolTip.delay: 250
                        background: Rectangle {
                            color: window.activeService === "difm"
                                   ? "#0c4a6e"
                                   : (parent.hovered ? "#1e293b" : "transparent")
                            border.color: window.activeService === "difm" ? "#38bdf8" : "transparent"
                            border.width: 1
                            radius: 9
                        }
                        contentItem: Text {
                            text: "♪"
                            color: window.activeService === "difm" ? "#7dd3fc" : "#94a3b8"
                            font.pixelSize: 18
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: window.activeService = "difm"
                    }
                }

                Item { Layout.fillHeight: true }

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

                // Mode: Debug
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
                        visible: window.activeService === "debug"
                    }

                    Button {
                        anchors.fill: parent
                        text: "🛠"
                        ToolTip.visible: hovered
                        ToolTip.text: "Debug"
                        ToolTip.delay: 250
                        background: Rectangle {
                            color: window.activeService === "debug"
                                   ? "#0c4a6e"
                                   : (parent.hovered ? "#1e293b" : "transparent")
                            border.color: window.activeService === "debug" ? "#38bdf8" : "transparent"
                            border.width: 1
                            radius: 9
                        }
                        contentItem: Text {
                            text: parent.text
                            color: window.activeService === "debug" ? "#bae6fd" : "#94a3b8"
                            font.pixelSize: 16
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: window.activeService = "debug"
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
                        anchors.fill: parent
                        text: "⚙"
                        ToolTip.visible: hovered
                        ToolTip.text: "Settings"
                        ToolTip.delay: 250
                        background: Rectangle {
                            color: window.activeService === "settings"
                                   ? "#1e3a8a"
                                   : (parent.hovered ? "#1e293b" : "transparent")
                            border.color: window.activeService === "settings" ? "#3b82f6" : "transparent"
                            border.width: 1
                            radius: 9
                        }
                        contentItem: Text {
                            text: parent.text
                            color: window.activeService === "settings" ? "#bfdbfe" : "#94a3b8"
                            font.pixelSize: 17
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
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
                webProfile: window.sharedWebProfile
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
                    webProfile: window.sharedWebProfile
                }

                PlayerView {
                    id: playerView
                    anchors.fill: parent
                    visible: playerController.isCasting
                    webProfile: window.sharedWebProfile
                    tvWebProfile: window.sharedTvProfile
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
            sourceComponent: AudioAddictView {}
        }

        // Settings Screen
        SettingsView {
            visible: window.activeService === "settings"
            Layout.fillWidth: true
            Layout.fillHeight: true
            webProfile: window.sharedWebProfile
        }

        // Debug Screen
        DebugView {
            visible: window.activeService === "debug"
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
            onSwitchToServiceRequested: function(serviceId) {
                window.activeService = serviceId;
            }
            onToggleFullscreenRequested: window.toggleFullscreen()
        }
    }
}
