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

    property bool showKeyBar: false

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
                            if (text.trim().length > 0) audioAddictService.setListenKey(text);
                        }
                    }

                    Button {
                        id: gateShowKey
                        checkable: true
                        text: checked ? "Hide" : "Show"
                        implicitHeight: 36
                        leftPadding: 10
                        rightPadding: 10
                        background: Rectangle { color: parent.hovered ? "#334155" : "#1e293b"; radius: 6 }
                        contentItem: Text { text: parent.text; color: "#cbd5e1"; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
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

                Image {
                    width: 24
                    height: 24
                    source: audioAddictService.activeNetworkLogoUrl
                    fillMode: Image.PreserveAspectFit
                    visible: source.toString().length > 0
                }

                Text {
                    text: audioAddictService.activeNetworkName
                    color: "#f8fafc"
                    font.pixelSize: 16
                    font.bold: true
                }

                TextField {
                    id: searchInput
                    visible: audioAddictService.selectedCategoryId !== "__liked_tracks__"
                    Layout.fillWidth: true
                    Layout.maximumWidth: 300
                    placeholderText: "Filter channels..."
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    implicitHeight: 32
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: searchInput.activeFocus ? "#38bdf8" : "#334155"
                        border.width: 1
                        radius: 6
                    }
                    onTextChanged: audioAddictService.setSearchFilter(text)
                }

                Item { Layout.fillWidth: true }

                ComboBox {
                    id: qualityCombo
                    implicitWidth: 132
                    implicitHeight: 32
                    model: [
                        { id: "premium_high", label: "320k MP3" },
                        { id: "premium", label: "128k AAC" },
                        { id: "premium_medium", label: "64k AAC-HE" }
                    ]
                    textRole: "label"
                    valueRole: "id"
                    currentIndex: {
                        for (var i = 0; i < model.length; i++) {
                            if (model[i].id === audioAddictService.quality) return i;
                        }
                        return 0;
                    }
                    onActivated: audioAddictService.setQuality(currentValue)
                    background: Rectangle { color: "#1e293b"; border.color: "#334155"; border.width: 1; radius: 6 }
                    contentItem: Text { leftPadding: 10; text: qualityCombo.displayText; color: "#e2e8f0"; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                }

                Button {
                    text: "🔑 Key"
                    implicitHeight: 32
                    leftPadding: 10
                    rightPadding: 10
                    background: Rectangle {
                        color: root.showKeyBar ? "#0c4a6e" : (parent.hovered ? "#334155" : "#1e293b")
                        border.color: "#475569"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text { text: parent.text; color: "#e2e8f0"; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: root.showKeyBar = !root.showKeyBar
                }

                Button {
                    text: audioAddictService.loading ? "..." : "↻"
                    enabled: !audioAddictService.loading
                    implicitWidth: 32
                    implicitHeight: 32
                    ToolTip.visible: hovered
                    ToolTip.text: "Refresh channels for " + audioAddictService.activeNetworkName
                    background: Rectangle { color: parent.hovered ? "#334155" : "#1e293b"; radius: 6 }
                    contentItem: Text { text: parent.text; color: "#e2e8f0"; font.pixelSize: 14; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: audioAddictService.refreshChannels()
                }
            }
        }

        // Collapsible Key Bar
        Rectangle {
            visible: root.showKeyBar
            Layout.fillWidth: true
            height: 54
            color: "#111827"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                Text { text: "Listen Key:"; color: "#cbd5e1"; font.pixelSize: 12; font.bold: true }

                TextField {
                    id: keyField
                    Layout.fillWidth: true
                    text: audioAddictService.listenKey
                    echoMode: showKeyBtn.checked ? TextInput.Normal : TextInput.Password
                    color: "#f8fafc"
                    font.pixelSize: 12
                    font.family: "Monospace"
                    implicitHeight: 32
                    background: Rectangle { color: "#1e293b"; border.color: keyField.activeFocus ? "#38bdf8" : "#334155"; border.width: 1; radius: 6 }
                    onAccepted: audioAddictService.setListenKey(text)
                }

                Button {
                    id: showKeyBtn
                    checkable: true
                    text: checked ? "Hide" : "Show"
                    implicitHeight: 32
                    leftPadding: 10
                    rightPadding: 10
                    background: Rectangle { color: parent.hovered ? "#334155" : "#1e293b"; radius: 6 }
                    contentItem: Text { text: parent.text; color: "#cbd5e1"; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }

                Button {
                    text: "Save"
                    implicitHeight: 32
                    leftPadding: 12
                    rightPadding: 12
                    background: Rectangle { color: parent.hovered ? "#0284c7" : "#0369a1"; radius: 6 }
                    contentItem: Text { text: parent.text; color: "#ffffff"; font.pixelSize: 12; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: { audioAddictService.setListenKey(keyField.text); root.showKeyBar = false; }
                }

                Button {
                    text: "Remove"
                    implicitHeight: 32
                    leftPadding: 12
                    rightPadding: 12
                    background: Rectangle { color: parent.hovered ? "#7f1d1d" : "#1e293b"; border.color: "#7f1d1d"; border.width: 1; radius: 6 }
                    contentItem: Text { text: parent.text; color: "#fca5a5"; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: { audioAddictService.setListenKey(""); root.showKeyBar = false; }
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

        Rectangle { Layout.fillWidth: true; height: 1; color: "#1e293b" }

        // Main Area: Networks Sidebar | Categories Sidebar | Channels / Liked Tracks
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // ---- Networks Sidebar (6 AudioAddict radio services) ----
            Rectangle {
                Layout.preferredWidth: 165
                Layout.fillHeight: true
                color: "#090f1d"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    Text {
                        text: "NETWORKS"
                        color: "#64748b"
                        font.pixelSize: 10
                        font.bold: true
                        Layout.leftMargin: 8
                        Layout.bottomMargin: 4
                    }

                    Repeater {
                        model: audioAddictService.networks
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            height: 40
                            radius: 8
                            property bool isActive: audioAddictService.activeNetworkKey === modelData.key
                            property bool isPlayingNet: audioAddictService.isPlaying && audioAddictService.currentChannelNetworkKey === modelData.key
                            color: isActive ? "#0c4a6e" : (netMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isActive ? "#38bdf8" : "transparent"
                            border.width: isActive ? 1 : 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 8

                                Rectangle {
                                    width: 24
                                    height: 24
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

                            MouseArea {
                                id: netMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: audioAddictService.selectNetwork(modelData.key)
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: "#1e293b" }

            // ---- Categories Sidebar ----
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

                        WheelHandler {
                            target: null
                            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                            onWheel: function(event) {
                                var maxY = Math.max(0, categoriesList.contentHeight - categoriesList.height);
                                if (maxY <= 0) return;
                                var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 90.0;
                                categoriesList.contentY = Math.max(0, Math.min(maxY, categoriesList.contentY - dy));
                                event.accepted = true;
                            }
                        }

                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                        delegate: Rectangle {
                            width: categoriesList.width - 6
                            height: 32
                            radius: 6
                            property bool isSelected: audioAddictService.selectedCategoryId === modelData.id
                            property bool isFavCat: modelData.id === "__favorites__"
                            property bool isLikedCat: modelData.id === "__liked_tracks__"
                            color: isSelected ? "#0c4a6e" : (catMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isSelected ? "#38bdf8" : "transparent"
                            border.width: isSelected ? 1 : 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 6

                                Text {
                                    text: isFavCat ? "★" : (isLikedCat ? "♥" : (modelData.id === "__all__" ? "♫" : ""))
                                    visible: text.length > 0
                                    color: isFavCat ? "#facc15" : (isLikedCat ? "#fb7185" : "#38bdf8")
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
                                onClicked: audioAddictService.selectCategory(modelData.id)
                            }
                        }
                    }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: "#1e293b" }

            // ---- Liked Tracks View ----
            Item {
                visible: audioAddictService.selectedCategoryId === "__liked_tracks__"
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
                                    source: thumbnailCache.url(modelData.art || "")
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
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
                                        if ((modelData.artist || "").length > 0) parts.push(modelData.artist);
                                        if ((modelData.channelName || "").length > 0) parts.push(modelData.channelName);
                                        if ((modelData.networkName || "").length > 0) parts.push(modelData.networkName);
                                        return parts.join(" • ");
                                    }
                                    color: "#94a3b8"
                                    font.pixelSize: 11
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

            // ---- Channels Grid ----
            Item {
                visible: audioAddictService.selectedCategoryId !== "__liked_tracks__"
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.centerIn: parent
                    visible: audioAddictService.loading && audioAddictService.channels.length === 0
                    text: "Loading " + audioAddictService.activeNetworkName + " channels..."
                    color: "#38bdf8"
                    font.pixelSize: 14
                }

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    visible: !audioAddictService.loading && audioAddictService.channels.length === 0
                    text: audioAddictService.selectedCategoryId === "__favorites__"
                          ? ("No followed " + audioAddictService.activeNetworkName + " channels yet. Click ☆ on any channel to follow it locally.")
                          : "No channels loaded. Click ↻ to fetch from api.audioaddict.com."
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

                    WheelHandler {
                        target: null
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: function(event) {
                            var maxY = Math.max(0, channelsGrid.contentHeight - channelsGrid.height);
                            if (maxY <= 0) return;
                            var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : (event.angleDelta.y / 120.0) * 130.0;
                            channelsGrid.contentY = Math.max(0, Math.min(maxY, channelsGrid.contentY - dy));
                            event.accepted = true;
                        }
                    }

                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 8 }

                    delegate: Item {
                        width: channelsGrid.cellWidth
                        height: channelsGrid.cellHeight

                        property bool isCurrent: audioAddictService.currentChannelNetworkKey === audioAddictService.activeNetworkKey
                                                 && audioAddictService.currentChannelKey === modelData.key
                        property bool isFollowed: {
                            var _dep = audioAddictService.favoritesCount;
                            return audioAddictService.isChannelFollowed(modelData.id);
                        }

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 4
                            radius: 10
                            color: isCurrent ? "#0c4a6e" : (chMouse.containsMouse || chFollowBtn.hovered ? "#1e293b" : "#111827")
                            border.color: isCurrent ? "#38bdf8" : (chMouse.containsMouse || chFollowBtn.hovered ? "#475569" : "#1e293b")
                            border.width: 1

                            MouseArea {
                                id: chMouse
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
                                        source: thumbnailCache.url(modelData.art || "")
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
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
                                    id: chFollowBtn
                                    visible: isFollowed || chMouse.containsMouse || chFollowBtn.hovered
                                    text: isFollowed ? "★" : "☆"
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    Layout.alignment: Qt.AlignTop
                                    ToolTip.visible: hovered
                                    ToolTip.text: isFollowed ? "Remove from Followed Channels" : "Add to Followed Channels"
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
                                    onClicked: audioAddictService.toggleFollowChannel(modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Bottom Now Playing Bar
        Rectangle {
            Layout.fillWidth: true
            height: 66
            color: "#0b1220"

            Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: "#1e293b" }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                Rectangle {
                    width: 44
                    height: 44
                    radius: 8
                    color: "#0b3a66"
                    clip: true
                    Image {
                        anchors.fill: parent
                        source: thumbnailCache.url(audioAddictService.currentChannelArt)
                        fillMode: Image.PreserveAspectCrop
                        visible: audioAddictService.currentChannelArt.length > 0
                    }
                    Text {
                        anchors.centerIn: parent
                        text: "♪"
                        color: "#38bdf8"
                        font.pixelSize: 18
                        visible: audioAddictService.currentChannelArt.length === 0
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: audioAddictService.currentTrackTitle.length > 0
                              ? (audioAddictService.currentTrackArtist.length > 0
                                 ? (audioAddictService.currentTrackArtist + " — " + audioAddictService.currentTrackTitle)
                                 : audioAddictService.currentTrackTitle)
                              : (audioAddictService.currentChannelName.length > 0
                                 ? audioAddictService.currentChannelName
                                 : "Select a channel to start listening")
                        color: "#f8fafc"
                        font.pixelSize: 13
                        font.bold: true
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        text: audioAddictService.currentChannelName.length > 0
                              ? (audioAddictService.currentChannelNetworkName + " • " + audioAddictService.currentChannelName + (audioAddictService.isPlaying ? " • Live" : " • Paused"))
                              : audioAddictService.statusMessage
                        color: "#94a3b8"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                Button {
                    enabled: audioAddictService.currentTrackTitle.length > 0
                    text: "👍"
                    implicitWidth: 34
                    implicitHeight: 34
                    ToolTip.visible: hovered
                    ToolTip.text: audioAddictService.currentTrackLiked ? "Remove Like" : "Like track"
                    background: Rectangle {
                        color: audioAddictService.currentTrackLiked ? "#065f46" : (parent.enabled && parent.hovered ? "#334155" : "#1e293b")
                        border.color: audioAddictService.currentTrackLiked ? "#10b981" : "transparent"
                        border.width: 1
                        radius: 17
                    }
                    contentItem: Text { text: parent.text; font.pixelSize: 14; opacity: parent.enabled ? 1.0 : 0.4; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: audioAddictService.likeCurrentTrack()
                }

                Button {
                    enabled: audioAddictService.currentTrackTitle.length > 0
                    text: "👎"
                    implicitWidth: 34
                    implicitHeight: 34
                    ToolTip.visible: hovered
                    ToolTip.text: audioAddictService.currentTrackDisliked ? "Undo Dislike" : "Dislike track"
                    background: Rectangle {
                        color: audioAddictService.currentTrackDisliked ? "#7f1d1d" : (parent.enabled && parent.hovered ? "#334155" : "#1e293b")
                        border.color: audioAddictService.currentTrackDisliked ? "#ef4444" : "transparent"
                        border.width: 1
                        radius: 17
                    }
                    contentItem: Text { text: parent.text; font.pixelSize: 14; opacity: parent.enabled ? 1.0 : 0.4; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: audioAddictService.dislikeCurrentTrack()
                }

                Button {
                    enabled: audioAddictService.currentChannelKey.length > 0
                    text: audioAddictService.isPlaying ? "⏸" : "▶"
                    implicitWidth: 38
                    implicitHeight: 38
                    background: Rectangle { color: parent.enabled ? (parent.hovered ? "#0284c7" : "#0369a1") : "#1e293b"; radius: 19 }
                    contentItem: Text { text: parent.text; color: parent.enabled ? "#ffffff" : "#475569"; font.pixelSize: 15; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: audioAddictService.togglePlayPause()
                }

                Button {
                    enabled: audioAddictService.channels.length > 0
                    text: "⏭"
                    implicitWidth: 34
                    implicitHeight: 34
                    ToolTip.visible: hovered
                    ToolTip.text: "Next"
                    background: Rectangle { color: parent.enabled && parent.hovered ? "#334155" : "#1e293b"; radius: 17 }
                    contentItem: Text { text: parent.text; color: parent.enabled ? "#e2e8f0" : "#475569"; font.pixelSize: 14; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: audioAddictService.nextTrack()
                }

                Button {
                    enabled: audioAddictService.isPlaying || audioAddictService.currentChannelKey.length > 0
                    text: "■"
                    implicitWidth: 34
                    implicitHeight: 34
                    background: Rectangle { color: parent.enabled && parent.hovered ? "#334155" : "#1e293b"; radius: 17 }
                    contentItem: Text { text: parent.text; color: parent.enabled ? "#cbd5e1" : "#475569"; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: audioAddictService.stop()
                }

                Text { text: "🔊"; font.pixelSize: 13; color: "#94a3b8" }

                Slider {
                    Layout.preferredWidth: 100
                    from: 0
                    to: 100
                    value: audioAddictService.volume
                    onMoved: audioAddictService.setVolume(Math.round(value))
                }
            }
        }
    }
}
