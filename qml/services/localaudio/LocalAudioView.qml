import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#020617"

    signal openSettingsRequested

    // Context target for "Add to Playlist" dialog
    property string pendingAddType: ""   // "track" | "album" | "artist"
    property string pendingAddFilePath: ""
    property string pendingAddArtist: ""
    property string pendingAddAlbum: ""

    function formatDuration(sec) {
        if (!sec || isNaN(sec) || sec <= 0)
            return "";
        var s = Math.floor(sec % 60);
        var m = Math.floor((sec / 60) % 60);
        var h = Math.floor(sec / 3600);
        var ss = (s < 10 ? "0" : "") + s;
        var mm = (m < 10 ? "0" : "") + m;
        return h > 0 ? (h + ":" + mm + ":" + ss) : (m + ":" + ss);
    }

    function openAddToPlaylist(itemType, filePath, artist, album) {
        root.pendingAddType = itemType;
        root.pendingAddFilePath = filePath || "";
        root.pendingAddArtist = artist || "";
        root.pendingAddAlbum = album || "";
        addToPlaylistDialog.open();
    }

    function applyAddToPlaylist(playlistId) {
        if (playlistId <= 0)
            return;
        if (root.pendingAddType === "track") {
            localAudioService.addTrackToPlaylist(playlistId, root.pendingAddFilePath);
        } else if (root.pendingAddType === "album") {
            localAudioService.addAlbumToPlaylist(playlistId, root.pendingAddArtist, root.pendingAddAlbum);
        } else if (root.pendingAddType === "artist") {
            localAudioService.addArtistToPlaylist(playlistId, root.pendingAddArtist);
        }
    }

    function activePlaylistName() {
        for (var i = 0; i < localAudioService.playlists.length; i++) {
            var p = localAudioService.playlists[i];
            if (p.id === localAudioService.selectedPlaylistId)
                return p.name;
        }
        return "Playlist";
    }

    function navigateToLibrary(artistName, albumName) {
        var navArtist = artistName || "";
        var navAlbum = albumName || "";
        searchField.text = "";
        artistFilterField.text = "";
        albumFilterField.text = "";
        localAudioService.setSearchFilter("");
        localAudioService.setViewMode("library");
        if (navArtist.length > 0) {
            localAudioService.selectArtist(navArtist);
        }
        if (navAlbum.length > 0) {
            localAudioService.selectAlbum(navAlbum);
        }
        Qt.callLater(function () {
            var aKey = (localAudioService.selectedArtist || "").replace(/_/g, " ").trim().toLowerCase();
            var am = artistsList.model || [];
            for (var i = 0; i < am.length; i++) {
                if ((am[i].name || "").replace(/_/g, " ").trim().toLowerCase() === aKey) {
                    artistsList.positionViewAtIndex(i, ListView.Center);
                    break;
                }
            }
            if (navAlbum.length > 0) {
                var bKey = (localAudioService.selectedAlbum || "").replace(/_/g, " ").trim().toLowerCase();
                var bm = albumsList.model || [];
                for (var j = 0; j < bm.length; j++) {
                    if ((bm[j].name || "").replace(/_/g, " ").trim().toLowerCase() === bKey) {
                        albumsList.positionViewAtIndex(j, ListView.Center);
                        break;
                    }
                }
            }
        });
    }

    function favouritesPlaylistId() {
        for (var i = 0; i < localAudioService.playlists.length; i++) {
            var p = localAudioService.playlists[i];
            if (p.isSystem === true || (p.name || "").toLowerCase() === "favourites")
                return p.id;
        }
        return -1;
    }

    // Create Playlist Dialog
    Dialog {
        id: newPlaylistDialog
        modal: true
        anchors.centerIn: parent
        width: 340
        title: "New Playlist"
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onOpened: {
            newPlaylistInput.text = "";
            newPlaylistInput.forceActiveFocus();
        }
        onAccepted: {
            var name = newPlaylistInput.text.trim();
            if (name.length > 0) {
                var pid = localAudioService.createPlaylist(name);
                if (pid > 0 && root.pendingAddType.length > 0) {
                    root.applyAddToPlaylist(pid);
                    root.pendingAddType = "";
                }
            }
        }
        contentItem: TextField {
            id: newPlaylistInput
            placeholderText: "Playlist name..."
            color: "#f8fafc"
            placeholderTextColor: "#64748b"
            background: Rectangle {
                color: "#1e293b"
                border.color: newPlaylistInput.activeFocus ? "#a78bfa" : "#334155"
                border.width: 1
                radius: 6
            }
            onAccepted: newPlaylistDialog.accept()
        }
    }

    // Add Broad Genre Dialog
    Dialog {
        id: addBroadGenreDialog
        modal: true
        anchors.centerIn: parent
        width: 360
        title: "Add Broad Genre"
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onOpened: {
            newBroadGenreInput.text = "";
            newBroadGenreInput.forceActiveFocus();
        }
        onAccepted: {
            var bg = newBroadGenreInput.text.trim();
            if (bg.length > 0) {
                localAudioService.addBroadGenre(bg);
            }
        }
        contentItem: TextField {
            id: newBroadGenreInput
            placeholderText: "Broad genre name..."
            color: "#f8fafc"
            placeholderTextColor: "#64748b"
            background: Rectangle {
                color: "#1e293b"
                border.color: newBroadGenreInput.activeFocus ? "#a78bfa" : "#334155"
                border.width: 1
                radius: 6
            }
            onAccepted: addBroadGenreDialog.accept()
        }
    }

    // Rename Narrow Genre Dialog (with warning)
    Dialog {
        id: renameNarrowGenreDialog
        modal: true
        anchors.centerIn: parent
        width: 420
        title: "Rename Narrow Genre"
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetNarrow: ""
        property int targetCount: 0
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onAccepted: {
            var ng = renameNarrowGenreInput.text.trim();
            if (targetNarrow.length > 0 && ng.length > 0 && ng !== targetNarrow) {
                localAudioService.renameNarrowGenre(targetNarrow, ng);
            }
        }
        contentItem: ColumnLayout {
            spacing: 10
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: laWarnRenameTxt.implicitHeight + 14
                radius: 6
                color: "#422006"
                border.color: "#f59e0b"
                border.width: 1
                Text {
                    id: laWarnRenameTxt
                    anchors.fill: parent
                    anchors.margins: 7
                    text: "⚠ Updating this genre across " + renameNarrowGenreDialog.targetCount + " track file(s) and the database may take some time. Please do not quit the app during the update."
                    color: "#fde68a"
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
            TextField {
                id: renameNarrowGenreInput
                Layout.fillWidth: true
                placeholderText: "New narrow genre name..."
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: renameNarrowGenreInput.activeFocus ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                onAccepted: renameNarrowGenreDialog.accept()
            }
        }
    }

    // Remap Narrow Genre -> Broad Genre Dialog
    Dialog {
        id: remapGenreDialog
        modal: true
        anchors.centerIn: parent
        width: 380
        title: "Move Narrow Genre to Broad Genre"
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetNarrow: ""
        property string currentBroad: ""
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onOpened: {
            remapBroadInput.text = currentBroad;
            remapBroadInput.forceActiveFocus();
        }
        onAccepted: {
            var bg = remapBroadInput.text.trim();
            if (targetNarrow.length > 0 && bg.length > 0) {
                localAudioService.setGenreMapping(targetNarrow, bg);
            }
        }
        contentItem: ColumnLayout {
            spacing: 10
            Text {
                text: "Narrow genre: " + remapGenreDialog.targetNarrow
                color: "#cbd5e1"
                font.pixelSize: 12
                font.bold: true
            }
            ComboBox {
                Layout.fillWidth: true
                model: localAudioService.allBroadGenreNames
                onActivated: remapBroadInput.text = currentText
            }
            TextField {
                id: remapBroadInput
                Layout.fillWidth: true
                placeholderText: "Or enter a custom broad genre..."
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: remapBroadInput.activeFocus ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                onAccepted: remapGenreDialog.accept()
            }
        }
    }

    // Quick Assign Genre Dialog (updates TagLib tag + DB)
    Dialog {
        id: assignGenreDialog
        modal: true
        anchors.centerIn: parent
        width: 380
        title: targetAlbum.length > 0 ? ("Assign Genre — " + targetAlbum) : (targetArtist.length > 0 ? ("Assign Genre — " + targetArtist) : "Assign Genre")
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetFilePath: ""
        property string targetArtist: ""
        property string targetAlbum: ""
        property string currentGenre: ""
        property var filteredSuggestions: {
            var q = (assignGenreInput.text || "").trim().toLowerCase();
            var src = localAudioService.allNarrowGenreNames || [];
            if (q.length === 0)
                return src;
            var out = [];
            for (var i = 0; i < src.length; i++) {
                var item = src[i] || "";
                if (item.toLowerCase().indexOf(q) !== -1) {
                    out.push(item);
                }
            }
            return out;
        }
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onOpened: {
            assignGenreInput.text = currentGenre;
            assignGenreInput.selectAll();
            assignGenreInput.forceActiveFocus();
        }
        onAccepted: {
            var g = assignGenreInput.text.trim();
            if (g.length === 0)
                return;
            if (targetAlbum.length > 0) {
                localAudioService.assignGenreToAlbum(targetArtist, targetAlbum, g);
                targetArtist = "";
                targetAlbum = "";
            } else if (targetArtist.length > 0 && targetFilePath.length === 0) {
                localAudioService.assignGenreToArtist(targetArtist, g);
                targetArtist = "";
            } else if (targetFilePath.length > 0) {
                localAudioService.assignGenreToTrack(targetFilePath, g);
            }
        }
        contentItem: ColumnLayout {
            spacing: 8
            Text {
                text: "Type a genre name or click a suggestion below (updates file tag & DB):"
                color: "#94a3b8"
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            TextField {
                id: assignGenreInput
                Layout.fillWidth: true
                placeholderText: "Start typing genre name..."
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: assignGenreInput.activeFocus ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                onAccepted: assignGenreDialog.accept()
            }
            Rectangle {
                visible: assignGenreDialog.filteredSuggestions.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(180, assignGenreDialog.filteredSuggestions.length * 30 + 6)
                radius: 6
                color: "#0b1220"
                border.color: "#334155"
                border.width: 1
                clip: true

                ListView {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 2
                    model: assignGenreDialog.filteredSuggestions
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        width: 6
                    }
                    delegate: Rectangle {
                        width: Math.max(0, ListView.view.width - 8)
                        height: 28
                        radius: 4
                        color: sugMouse.containsMouse ? "#4c1d95" : "transparent"
                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            text: modelData
                            color: sugMouse.containsMouse ? "#f8fafc" : "#cbd5e1"
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: sugMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                assignGenreInput.text = modelData;
                                assignGenreInput.forceActiveFocus();
                            }
                        }
                    }
                }
            }
        }
    }

    // Edit Track Metadata Dialog (updates TagLib tags + DB)
    Dialog {
        id: editMetadataDialog
        modal: true
        anchors.centerIn: parent
        width: 440
        title: "Edit Track Metadata"
        standardButtons: Dialog.Save | Dialog.Cancel
        property string targetFilePath: ""
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onAccepted: {
            if (targetFilePath.length > 0) {
                localAudioService.updateTrackMetadata(targetFilePath, metaTitleInput.text, metaArtistInput.text, metaAlbumInput.text, metaGenreCombo.editText, parseInt(metaYearInput.text) || 0, parseInt(metaTrackNoInput.text) || 0);
            }
        }
        contentItem: GridLayout {
            columns: 2
            columnSpacing: 10
            rowSpacing: 8
            Text {
                text: "Title"
                color: "#94a3b8"
                font.pixelSize: 12
            }
            TextField {
                id: metaTitleInput
                Layout.fillWidth: true
                color: "#f8fafc"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: "#334155"
                    border.width: 1
                    radius: 6
                }
            }
            Text {
                text: "Artist"
                color: "#94a3b8"
                font.pixelSize: 12
            }
            TextField {
                id: metaArtistInput
                Layout.fillWidth: true
                color: "#f8fafc"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: "#334155"
                    border.width: 1
                    radius: 6
                }
            }
            Text {
                text: "Album"
                color: "#94a3b8"
                font.pixelSize: 12
            }
            TextField {
                id: metaAlbumInput
                Layout.fillWidth: true
                color: "#f8fafc"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: "#334155"
                    border.width: 1
                    radius: 6
                }
            }
            Text {
                text: "Genre"
                color: "#94a3b8"
                font.pixelSize: 12
            }
            ComboBox {
                id: metaGenreCombo
                Layout.fillWidth: true
                editable: true
                model: localAudioService.allNarrowGenreNames
            }
            Text {
                text: "Year"
                color: "#94a3b8"
                font.pixelSize: 12
            }
            TextField {
                id: metaYearInput
                Layout.fillWidth: true
                color: "#f8fafc"
                validator: IntValidator {
                    bottom: 0
                    top: 9999
                }
                background: Rectangle {
                    color: "#1e293b"
                    border.color: "#334155"
                    border.width: 1
                    radius: 6
                }
            }
            Text {
                text: "Track #"
                color: "#94a3b8"
                font.pixelSize: 12
            }
            TextField {
                id: metaTrackNoInput
                Layout.fillWidth: true
                color: "#f8fafc"
                validator: IntValidator {
                    bottom: 0
                    top: 9999
                }
                background: Rectangle {
                    color: "#1e293b"
                    border.color: "#334155"
                    border.width: 1
                    radius: 6
                }
            }
        }
    }

    // Add to Playlist Picker Dialog
    Dialog {
        id: addToPlaylistDialog
        modal: true
        anchors.centerIn: parent
        width: 360
        title: "Add to Playlist"
        standardButtons: Dialog.Cancel
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        contentItem: ColumnLayout {
            spacing: 8
            Button {
                Layout.fillWidth: true
                text: "+ Create New Playlist..."
                implicitHeight: 32
                background: Rectangle {
                    color: parent.hovered ? "#5b21b6" : "#3b0764"
                    border.color: "#a78bfa"
                    border.width: 1
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: "#f5f3ff"
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    addToPlaylistDialog.close();
                    newPlaylistDialog.open();
                }
            }
            Text {
                visible: localAudioService.playlists.length === 0
                text: "No playlists yet."
                color: "#64748b"
                font.pixelSize: 12
            }
            Repeater {
                model: localAudioService.playlists
                delegate: Button {
                    Layout.fillWidth: true
                    text: modelData.name + " (" + modelData.count + ")"
                    implicitHeight: 32
                    background: Rectangle {
                        color: parent.hovered ? "#334155" : "#1e293b"
                        border.color: "#334155"
                        border.width: 1
                        radius: 6
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#e2e8f0"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignLeft
                        leftPadding: 10
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: {
                        root.applyAddToPlaylist(modelData.id);
                        root.pendingAddType = "";
                        addToPlaylistDialog.close();
                    }
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        // Top Bar
        Rectangle {
            Layout.fillWidth: true
            height: 54
            radius: 12
            color: "#0f172a"
            border.color: "#1e293b"
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10

                Text {
                    text: "♫"
                    color: "#a78bfa"
                    font.pixelSize: 18
                    font.bold: true
                }

                ColumnLayout {
                    spacing: 1
                    Layout.maximumWidth: 260
                    Text {
                        text: "Local Audio"
                        color: "#f8fafc"
                        font.pixelSize: 14
                        font.bold: true
                    }
                    Text {
                        text: localAudioService.savedDirectories.length > 0 ? (localAudioService.savedDirectories.length + " folder" + (localAudioService.savedDirectories.length === 1 ? "" : "s") + " configured") : "No folders configured"
                        color: "#64748b"
                        font.pixelSize: 10
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }

                Item {
                    Layout.fillWidth: true
                }

                TextField {
                    id: searchField
                    Layout.preferredWidth: 280
                    implicitHeight: 32
                    rightPadding: searchField.text.length > 0 ? 28 : 8
                    placeholderText: "Search artist, album, track, genre..."
                    color: "#f8fafc"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: searchField.activeFocus ? "#a78bfa" : "#334155"
                        border.width: 1
                        radius: 6
                    }
                    onTextChanged: localAudioService.setSearchFilter(text)

                    Text {
                        visible: searchField.text.length > 0
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: "✕"
                        color: searchClearMouse.containsMouse ? "#f8fafc" : "#94a3b8"
                        font.pixelSize: 11
                        MouseArea {
                            id: searchClearMouse
                            anchors.fill: parent
                            anchors.margins: -4
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                searchField.text = "";
                                localAudioService.setSearchFilter("");
                            }
                        }
                    }
                }

                Text {
                    text: localAudioService.viewMode === "queue" ? (localAudioService.playQueue.length + " queued") : (localAudioService.tracks.length + " track" + (localAudioService.tracks.length === 1 ? "" : "s"))
                    color: "#94a3b8"
                    font.pixelSize: 11
                }
            }
        }

        // Main Split: Nav/Playlists | (Artists | Albums when in library) | Main Content
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // Sidebar 0: Views & Playlists
            Rectangle {
                Layout.preferredWidth: 190
                Layout.fillHeight: true
                radius: 12
                color: "#0f172a"
                border.color: "#1e293b"
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    Text {
                        text: "BROWSE"
                        color: "#64748b"
                        font.pixelSize: 10
                        font.bold: true
                        Layout.leftMargin: 6
                        Layout.topMargin: 2
                    }

                    Repeater {
                        model: [
                            {
                                mode: "library",
                                label: "Library",
                                icon: "♫",
                                count: localAudioService.totalTrackCount
                            },
                            {
                                mode: "genres",
                                label: "Genres",
                                icon: "◈",
                                count: localAudioService.broadGenresCount
                            },
                            {
                                mode: "mostplayed",
                                label: "Most Played",
                                icon: "▶",
                                count: localAudioService.mostPlayedCount
                            },
                            {
                                mode: "favorites",
                                label: "Favourites",
                                icon: "★",
                                count: localAudioService.favoritesCount
                            },
                            {
                                mode: "queue",
                                label: "Play Queue",
                                icon: "☰",
                                count: localAudioService.playQueue.length
                            },
                            {
                                mode: "cleanup",
                                label: "Needs Cleanup",
                                icon: "⚠",
                                count: localAudioService.cleanupIssues.length
                            }
                        ]
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            height: 32
                            radius: 6
                            property bool isActive: localAudioService.viewMode === modelData.mode
                            color: isActive ? "#4c1d95" : (navMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isActive ? "#a78bfa" : "transparent"
                            border.width: isActive ? 1 : 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 6
                                Text {
                                    text: modelData.icon
                                    color: isActive ? "#f5f3ff" : "#a78bfa"
                                    font.pixelSize: 12
                                }
                                Text {
                                    text: modelData.label
                                    color: isActive ? "#f5f3ff" : "#e2e8f0"
                                    font.pixelSize: 12
                                    font.bold: isActive
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: modelData.count
                                    color: isActive ? "#c4b5fd" : "#64748b"
                                    font.pixelSize: 10
                                }
                            }
                            MouseArea {
                                id: navMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: localAudioService.setViewMode(modelData.mode)
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: "#1e293b"
                        Layout.topMargin: 4
                        Layout.bottomMargin: 4
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 6
                        Text {
                            text: "PLAYLISTS"
                            color: "#64748b"
                            font.pixelSize: 10
                            font.bold: true
                            Layout.fillWidth: true
                        }
                        Button {
                            text: "+"
                            implicitWidth: 22
                            implicitHeight: 22
                            ToolTip.visible: hovered
                            ToolTip.text: "New Playlist"
                            background: Rectangle {
                                color: parent.hovered ? "#5b21b6" : "#1e293b"
                                radius: 5
                            }
                            contentItem: Text {
                                text: "+"
                                color: "#e9d5ff"
                                font.pixelSize: 13
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: {
                                root.pendingAddType = "";
                                newPlaylistDialog.open();
                            }
                        }
                    }

                    ListView {
                        id: playlistsList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: localAudioService.playlists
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

                        delegate: Rectangle {
                            width: playlistsList.width
                            height: 32
                            radius: 6
                            property bool isSelected: localAudioService.viewMode === "playlist" && localAudioService.selectedPlaylistId === modelData.id
                            color: isSelected ? "#4c1d95" : (plMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isSelected ? "#a78bfa" : "transparent"
                            border.width: isSelected ? 1 : 0

                            MouseArea {
                                id: plMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: localAudioService.selectPlaylist(modelData.id)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                spacing: 4
                                Text {
                                    id: plNameTxt
                                    text: modelData.name
                                    color: isSelected ? "#f5f3ff" : "#e2e8f0"
                                    font.pixelSize: 12
                                    font.bold: isSelected
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    ToolTip.visible: plNameTxt.truncated && plMouse.containsMouse
                                    ToolTip.delay: 400
                                    ToolTip.text: modelData.name || ""
                                }
                                Text {
                                    text: modelData.count
                                    color: isSelected ? "#c4b5fd" : "#64748b"
                                    font.pixelSize: 10
                                }
                                Button {
                                    text: "×"
                                    implicitWidth: 20
                                    implicitHeight: 20
                                    visible: modelData.isSystem !== true && (plMouse.containsMouse || isSelected)
                                    background: Rectangle {
                                        color: parent.hovered ? "#7f1d1d" : "transparent"
                                        radius: 4
                                    }
                                    contentItem: Text {
                                        text: "×"
                                        color: "#fca5a5"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: localAudioService.deletePlaylist(modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            // Sidebar 1: Broad Genres (Genres mode)
            Rectangle {
                visible: localAudioService.viewMode === "genres"
                Layout.preferredWidth: 200
                Layout.fillHeight: true
                radius: 12
                color: "#0f172a"
                border.color: "#1e293b"
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "BROAD GENRES"
                            color: "#64748b"
                            font.pixelSize: 10
                            font.bold: true
                            Layout.leftMargin: 4
                            Layout.fillWidth: true
                        }
                        Button {
                            text: "+"
                            implicitWidth: 22
                            implicitHeight: 22
                            background: Rectangle {
                                color: parent.hovered ? "#334155" : "#1e293b"
                                border.color: "#475569"
                                border.width: 1
                                radius: 5
                            }
                            contentItem: Text {
                                text: "+"
                                color: "#e2e8f0"
                                font.pixelSize: 13
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            ToolTip.visible: hovered
                            ToolTip.text: "Add Broad Genre"
                            onClicked: addBroadGenreDialog.open()
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: localAudioService.broadGenres
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            width: 6
                        }
                        delegate: Rectangle {
                            width: Math.max(0, ListView.view.width - 8)
                            height: 32
                            radius: 6
                            property bool isSelected: localAudioService.selectedBroadGenre.toLowerCase() === (modelData.name || "").toLowerCase()
                            color: isSelected ? "#4c1d95" : (bgMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isSelected ? "#a78bfa" : "transparent"
                            border.width: isSelected ? 1 : 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                spacing: 4
                                Text {
                                    text: modelData.name || ""
                                    color: isSelected ? "#f8fafc" : "#cbd5e1"
                                    font.pixelSize: 12
                                    font.bold: isSelected || modelData.isAll === true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: String(modelData.count || 0)
                                    color: isSelected ? "#ddd6fe" : "#64748b"
                                    font.pixelSize: 10
                                }
                                Button {
                                    text: "⋮"
                                    implicitWidth: 22
                                    implicitHeight: 22
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "transparent"
                                        radius: 4
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#cbd5e1"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: bgMenu.popup()
                                    Menu {
                                        id: bgMenu
                                        MenuItem {
                                            text: "Play All (Replace Queue)"
                                            onTriggered: localAudioService.replaceQueueWithBroadGenre(modelData.name || "All")
                                        }
                                        MenuItem {
                                            text: "Add All to Queue"
                                            onTriggered: localAudioService.enqueueBroadGenre(modelData.name || "All")
                                        }
                                    }
                                }
                            }
                            MouseArea {
                                id: bgMouse
                                anchors.fill: parent
                                anchors.rightMargin: 26
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: localAudioService.selectBroadGenre(modelData.name || "All")
                            }
                        }
                    }
                }
            }

            // Sidebar 2: Narrow Genres (Genres mode)
            Rectangle {
                visible: localAudioService.viewMode === "genres"
                Layout.preferredWidth: 220
                Layout.fillHeight: true
                radius: 12
                color: "#0f172a"
                border.color: "#1e293b"
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    Text {
                        text: "NARROW GENRES"
                        color: "#64748b"
                        font.pixelSize: 10
                        font.bold: true
                        Layout.leftMargin: 4
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: localAudioService.narrowGenres
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            width: 6
                        }
                        delegate: Rectangle {
                            width: Math.max(0, ListView.view.width - 8)
                            height: 32
                            radius: 6
                            property bool isSelected: localAudioService.selectedNarrowGenre.toLowerCase() === (modelData.name || "").toLowerCase()
                            color: isSelected ? "#4c1d95" : (ngMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isSelected ? "#a78bfa" : "transparent"
                            border.width: isSelected ? 1 : 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                spacing: 4
                                Text {
                                    text: modelData.name || ""
                                    color: isSelected ? "#f8fafc" : "#cbd5e1"
                                    font.pixelSize: 12
                                    font.bold: isSelected || modelData.isAll === true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: String(modelData.count || 0)
                                    color: isSelected ? "#ddd6fe" : "#64748b"
                                    font.pixelSize: 10
                                }
                                Button {
                                    visible: modelData.isAll !== true
                                    text: "⋮"
                                    implicitWidth: 22
                                    implicitHeight: 22
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "transparent"
                                        radius: 4
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#cbd5e1"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: ngMenu.popup()
                                    Menu {
                                        id: ngMenu
                                        MenuItem {
                                            text: "Play All (Replace Queue)"
                                            onTriggered: localAudioService.replaceQueueWithNarrowGenre(modelData.name || "All")
                                        }
                                        MenuItem {
                                            text: "Add All to Queue"
                                            onTriggered: localAudioService.enqueueNarrowGenre(modelData.name || "All")
                                        }
                                        MenuSeparator {}
                                        MenuItem {
                                            text: "Move to Broad Genre..."
                                            onTriggered: {
                                                remapGenreDialog.targetNarrow = modelData.name || "";
                                                remapGenreDialog.currentBroad = modelData.broadGenre || "Unknown";
                                                remapGenreDialog.open();
                                            }
                                        }
                                        MenuItem {
                                            enabled: !localAudioService.genreRenaming
                                            text: "Rename Narrow Genre..."
                                            onTriggered: {
                                                renameNarrowGenreDialog.targetNarrow = modelData.name || "";
                                                renameNarrowGenreDialog.targetCount = modelData.count || 0;
                                                renameNarrowGenreInput.text = modelData.name || "";
                                                renameNarrowGenreDialog.open();
                                            }
                                        }
                                    }
                                }
                            }
                            MouseArea {
                                id: ngMouse
                                anchors.fill: parent
                                anchors.rightMargin: modelData.isAll !== true ? 26 : 0
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: localAudioService.selectNarrowGenre(modelData.name || "All")
                            }
                        }
                    }
                }
            }

            // Sidebar 1: Artists (Library mode)
            Rectangle {
                visible: localAudioService.viewMode === "library"
                Layout.preferredWidth: 210
                Layout.fillHeight: true
                radius: 12
                color: "#0f172a"
                border.color: "#1e293b"
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            text: "ARTISTS"
                            color: "#64748b"
                            font.pixelSize: 10
                            font.bold: true
                            Layout.leftMargin: 6
                            Layout.fillWidth: true
                        }
                        Button {
                            text: localAudioService.artistSortField === "name" ? (localAudioService.artistSortAsc ? "A-Z" : "Z-A") : "A-Z"
                            implicitHeight: 20
                            leftPadding: 5
                            rightPadding: 5
                            ToolTip.visible: hovered
                            ToolTip.text: "Sort artists by name (toggle A-Z / Z-A)"
                            background: Rectangle {
                                color: localAudioService.artistSortField === "name" ? "#4c1d95" : "#1e293b"
                                border.color: localAudioService.artistSortField === "name" ? "#a78bfa" : "#334155"
                                border.width: 1
                                radius: 4
                            }
                            contentItem: Text {
                                text: parent.text
                                color: "#e9d5ff"
                                font.pixelSize: 9
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: {
                                var asc = (localAudioService.artistSortField === "name") ? !localAudioService.artistSortAsc : true;
                                localAudioService.setArtistSort("name", asc);
                            }
                        }
                        Button {
                            text: localAudioService.artistSortField === "count" ? (localAudioService.artistSortAsc ? "#↑" : "#↓") : "#"
                            implicitHeight: 20
                            leftPadding: 5
                            rightPadding: 5
                            ToolTip.visible: hovered
                            ToolTip.text: "Sort artists by track count (toggle asc / desc)"
                            background: Rectangle {
                                color: localAudioService.artistSortField === "count" ? "#4c1d95" : "#1e293b"
                                border.color: localAudioService.artistSortField === "count" ? "#a78bfa" : "#334155"
                                border.width: 1
                                radius: 4
                            }
                            contentItem: Text {
                                text: parent.text
                                color: "#e9d5ff"
                                font.pixelSize: 9
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: {
                                var asc = (localAudioService.artistSortField === "count") ? !localAudioService.artistSortAsc : false;
                                localAudioService.setArtistSort("count", asc);
                            }
                        }
                    }

                    TextField {
                        id: artistFilterField
                        Layout.fillWidth: true
                        implicitHeight: 26
                        rightPadding: artistFilterField.text.length > 0 ? 22 : 6
                        placeholderText: "Filter artists..."
                        color: "#f8fafc"
                        placeholderTextColor: "#64748b"
                        font.pixelSize: 11
                        background: Rectangle {
                            color: "#1e293b"
                            border.color: artistFilterField.activeFocus ? "#a78bfa" : "#334155"
                            border.width: 1
                            radius: 5
                        }

                        Text {
                            visible: artistFilterField.text.length > 0
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            text: "✕"
                            color: artistClearMouse.containsMouse ? "#f8fafc" : "#94a3b8"
                            font.pixelSize: 10
                            MouseArea {
                                id: artistClearMouse
                                anchors.fill: parent
                                anchors.margins: -3
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: artistFilterField.text = ""
                            }
                        }
                    }

                    ListView {
                        id: artistsList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        rightMargin: 10
                        model: {
                            var list = localAudioService.artists;
                            var q = artistFilterField.text.trim().toLowerCase();
                            if (q.length === 0)
                                return list;
                            var out = [];
                            for (var i = 0; i < list.length; i++) {
                                var item = list[i];
                                if (item.isPseudo === true || (item.name || "").toLowerCase().indexOf(q) !== -1) {
                                    out.push(item);
                                }
                            }
                            return out;
                        }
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

                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            implicitWidth: 6
                            width: 6
                            padding: 0
                            background: Rectangle {
                                color: "transparent"
                            }
                            contentItem: Rectangle {
                                implicitWidth: 6
                                radius: 3
                                color: parent.pressed ? "#a78bfa" : (parent.hovered ? "#64748b" : "#475569")
                            }
                        }

                        delegate: Rectangle {
                            width: Math.max(0, artistsList.width - 14)
                            height: 32
                            radius: 6
                            property bool isSelected: (localAudioService.selectedArtist || "").replace(/_/g, " ").trim().toLowerCase() === (modelData.name || "").replace(/_/g, " ").trim().toLowerCase()
                            property bool isFav: modelData.isPseudo !== true && localAudioService.isArtistFavorite(modelData.name)
                            color: isSelected ? "#4c1d95" : (artistMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isSelected ? "#a78bfa" : "transparent"
                            border.width: isSelected ? 1 : 0

                            MouseArea {
                                id: artistMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: function (mouse) {
                                    if (mouse.button === Qt.RightButton && modelData.isPseudo !== true) {
                                        artistMenu.popup();
                                    } else {
                                        localAudioService.selectArtist(modelData.name);
                                    }
                                }
                            }

                            Menu {
                                id: artistMenu
                                MenuItem {
                                    text: "Play Artist Now (Add to Queue)"
                                    onTriggered: localAudioService.playArtistNow(modelData.name)
                                }
                                MenuItem {
                                    text: "Replace Queue & Play"
                                    onTriggered: localAudioService.replaceQueueWithArtist(modelData.name)
                                }
                                MenuItem {
                                    text: "Add Artist to Queue"
                                    onTriggered: localAudioService.enqueueArtist(modelData.name)
                                }
                                MenuItem {
                                    text: "Add Artist to Playlist..."
                                    onTriggered: root.openAddToPlaylist("artist", "", modelData.name, "")
                                }
                                MenuItem {
                                    text: "Assign Genre..."
                                    onTriggered: {
                                        assignGenreDialog.targetFilePath = "";
                                        assignGenreDialog.targetAlbum = "";
                                        assignGenreDialog.targetArtist = modelData.name;
                                        assignGenreDialog.currentGenre = "";
                                        assignGenreDialog.open();
                                    }
                                }
                                MenuItem {
                                    text: isFav ? "Unfavourite Artist" : "Favourite Artist"
                                    onTriggered: localAudioService.toggleFavoriteArtist(modelData.name)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 6
                                spacing: 4
                                Text {
                                    id: artistNameTxt
                                    text: modelData.name
                                    color: isSelected ? "#f5f3ff" : "#e2e8f0"
                                    font.pixelSize: 12
                                    font.bold: isSelected || modelData.isPseudo === true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    ToolTip.visible: artistNameTxt.truncated && artistMouse.containsMouse
                                    ToolTip.delay: 400
                                    ToolTip.text: modelData.name || ""
                                }
                                Button {
                                    visible: modelData.isPseudo !== true && (artistMouse.containsMouse || hovered)
                                    text: "⋮"
                                    implicitWidth: 20
                                    implicitHeight: 20
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "transparent"
                                        radius: 4
                                    }
                                    contentItem: Text {
                                        text: "⋮"
                                        color: "#cbd5e1"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: artistMenu.popup()
                                }
                                Text {
                                    text: modelData.count
                                    color: isSelected ? "#c4b5fd" : "#64748b"
                                    font.pixelSize: 10
                                }
                            }
                        }
                    }
                }
            }

            // Sidebar 2: Albums (Library mode)
            Rectangle {
                visible: localAudioService.viewMode === "library"
                Layout.preferredWidth: 220
                Layout.fillHeight: true
                radius: 12
                color: "#0f172a"
                border.color: "#1e293b"
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            text: "ALBUMS"
                            color: "#64748b"
                            font.pixelSize: 10
                            font.bold: true
                            Layout.leftMargin: 6
                            Layout.fillWidth: true
                        }
                        Button {
                            text: localAudioService.albumSortField === "name" ? (localAudioService.albumSortAsc ? "A-Z" : "Z-A") : "A-Z"
                            implicitHeight: 20
                            leftPadding: 5
                            rightPadding: 5
                            ToolTip.visible: hovered
                            ToolTip.text: "Sort albums by name (toggle A-Z / Z-A)"
                            background: Rectangle {
                                color: localAudioService.albumSortField === "name" ? "#4c1d95" : "#1e293b"
                                border.color: localAudioService.albumSortField === "name" ? "#a78bfa" : "#334155"
                                border.width: 1
                                radius: 4
                            }
                            contentItem: Text {
                                text: parent.text
                                color: "#e9d5ff"
                                font.pixelSize: 9
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: {
                                var asc = (localAudioService.albumSortField === "name") ? !localAudioService.albumSortAsc : true;
                                localAudioService.setAlbumSort("name", asc);
                            }
                        }
                        Button {
                            text: localAudioService.albumSortField === "count" ? (localAudioService.albumSortAsc ? "#↑" : "#↓") : "#"
                            implicitHeight: 20
                            leftPadding: 5
                            rightPadding: 5
                            ToolTip.visible: hovered
                            ToolTip.text: "Sort albums by track count (toggle asc / desc)"
                            background: Rectangle {
                                color: localAudioService.albumSortField === "count" ? "#4c1d95" : "#1e293b"
                                border.color: localAudioService.albumSortField === "count" ? "#a78bfa" : "#334155"
                                border.width: 1
                                radius: 4
                            }
                            contentItem: Text {
                                text: parent.text
                                color: "#e9d5ff"
                                font.pixelSize: 9
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: {
                                var asc = (localAudioService.albumSortField === "count") ? !localAudioService.albumSortAsc : false;
                                localAudioService.setAlbumSort("count", asc);
                            }
                        }
                    }

                    TextField {
                        id: albumFilterField
                        Layout.fillWidth: true
                        implicitHeight: 26
                        rightPadding: albumFilterField.text.length > 0 ? 22 : 6
                        placeholderText: "Filter albums..."
                        color: "#f8fafc"
                        placeholderTextColor: "#64748b"
                        font.pixelSize: 11
                        background: Rectangle {
                            color: "#1e293b"
                            border.color: albumFilterField.activeFocus ? "#a78bfa" : "#334155"
                            border.width: 1
                            radius: 5
                        }
                        Connections {
                            target: localAudioService
                            function onSelectionChanged() {
                                if (albumFilterField.text.length > 0 && localAudioService.selectedAlbum === "All") {
                                    albumFilterField.text = "";
                                }
                            }
                        }

                        Text {
                            visible: albumFilterField.text.length > 0
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            text: "✕"
                            color: albumClearMouse.containsMouse ? "#f8fafc" : "#94a3b8"
                            font.pixelSize: 10
                            MouseArea {
                                id: albumClearMouse
                                anchors.fill: parent
                                anchors.margins: -3
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: albumFilterField.text = ""
                            }
                        }
                    }

                    ListView {
                        id: albumsList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        rightMargin: 10
                        model: {
                            var list = localAudioService.albums;
                            var q = albumFilterField.text.trim().toLowerCase();
                            if (q.length === 0)
                                return list;
                            var out = [];
                            for (var i = 0; i < list.length; i++) {
                                var item = list[i];
                                if (item.isPseudo === true || (item.name || "").toLowerCase().indexOf(q) !== -1) {
                                    out.push(item);
                                }
                            }
                            return out;
                        }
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

                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            implicitWidth: 6
                            width: 6
                            padding: 0
                            background: Rectangle {
                                color: "transparent"
                            }
                            contentItem: Rectangle {
                                implicitWidth: 6
                                radius: 3
                                color: parent.pressed ? "#a78bfa" : (parent.hovered ? "#64748b" : "#475569")
                            }
                        }

                        delegate: Rectangle {
                            width: Math.max(0, albumsList.width - 14)
                            height: modelData.isPseudo === true ? 32 : 38
                            radius: 6
                            property bool isSelected: (localAudioService.selectedAlbum || "").replace(/_/g, " ").trim().toLowerCase() === (modelData.name || "").replace(/_/g, " ").trim().toLowerCase()
                            property bool isFav: modelData.isPseudo !== true && localAudioService.isAlbumFavorite(localAudioService.selectedArtist, modelData.name)
                            color: isSelected ? "#4c1d95" : (albumMouse.containsMouse ? "#1e293b" : "transparent")
                            border.color: isSelected ? "#a78bfa" : "transparent"
                            border.width: isSelected ? 1 : 0

                            MouseArea {
                                id: albumMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: function (mouse) {
                                    if (mouse.button === Qt.RightButton && modelData.isPseudo !== true) {
                                        albumMenu.popup();
                                    } else {
                                        localAudioService.selectAlbum(modelData.name);
                                    }
                                }
                            }

                            Menu {
                                id: albumMenu
                                MenuItem {
                                    text: "Play Album Now (Add to Queue)"
                                    onTriggered: localAudioService.playAlbumNow(localAudioService.selectedArtist, modelData.name)
                                }
                                MenuItem {
                                    text: "Replace Queue & Play"
                                    onTriggered: localAudioService.replaceQueueWithAlbum(localAudioService.selectedArtist, modelData.name)
                                }
                                MenuItem {
                                    text: "Add Album to Queue"
                                    onTriggered: localAudioService.enqueueAlbum(localAudioService.selectedArtist, modelData.name)
                                }
                                MenuItem {
                                    text: "Add Album to Playlist..."
                                    onTriggered: root.openAddToPlaylist("album", "", localAudioService.selectedArtist, modelData.name)
                                }
                                MenuItem {
                                    text: "Assign Genre..."
                                    onTriggered: {
                                        assignGenreDialog.targetFilePath = "";
                                        assignGenreDialog.targetArtist = localAudioService.selectedArtist;
                                        assignGenreDialog.targetAlbum = modelData.name;
                                        assignGenreDialog.currentGenre = "";
                                        assignGenreDialog.open();
                                    }
                                }
                                MenuItem {
                                    text: isFav ? "Unfavourite Album" : "Favourite Album"
                                    onTriggered: localAudioService.toggleFavoriteAlbum(localAudioService.selectedArtist, modelData.name)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: modelData.isPseudo === true ? 8 : 6
                                anchors.rightMargin: 6
                                spacing: 6

                                Rectangle {
                                    visible: modelData.isPseudo !== true
                                    Layout.preferredWidth: 26
                                    Layout.preferredHeight: 26
                                    radius: 4
                                    color: "#1e1b4b"
                                    border.color: "#334155"
                                    border.width: 1
                                    clip: true

                                    Image {
                                        id: albArtImg
                                        anchors.fill: parent
                                        source: modelData.artUrl || ""
                                        sourceSize: Qt.size(52, 52)
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        smooth: true
                                        cache: true
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        text: "♫"
                                        color: "#a78bfa"
                                        font.pixelSize: 12
                                        visible: albArtImg.status !== Image.Ready
                                    }
                                }

                                Text {
                                    id: albumNameTxt
                                    text: modelData.name
                                    color: isSelected ? "#f5f3ff" : "#e2e8f0"
                                    font.pixelSize: 12
                                    font.bold: isSelected || modelData.isPseudo === true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    ToolTip.visible: albumNameTxt.truncated && albumMouse.containsMouse
                                    ToolTip.delay: 400
                                    ToolTip.text: modelData.name || ""
                                }
                                Button {
                                    visible: modelData.isPseudo !== true && (albumMouse.containsMouse || hovered)
                                    text: "⋮"
                                    implicitWidth: 20
                                    implicitHeight: 20
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "transparent"
                                        radius: 4
                                    }
                                    contentItem: Text {
                                        text: "⋮"
                                        color: "#cbd5e1"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: albumMenu.popup()
                                }
                                Text {
                                    text: modelData.count
                                    color: isSelected ? "#c4b5fd" : "#64748b"
                                    font.pixelSize: 10
                                }
                            }
                        }
                    }
                }
            }

            // Main Pane: Tracks / Playlist / Favourites / Queue
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 12
                color: "#0f172a"
                border.color: "#1e293b"
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            text: localAudioService.viewMode === "cleanup" ? "NEEDS CLEANUP" : (localAudioService.viewMode === "queue" ? "PLAY QUEUE" : (localAudioService.viewMode === "favorites" ? "FAVOURITES" : (localAudioService.viewMode === "mostplayed" ? "MOST PLAYED" : (localAudioService.viewMode === "genres" ? "GENRES" : (localAudioService.viewMode === "playlist" ? root.activePlaylistName().toUpperCase() : "TRACKS")))))
                            color: "#94a3b8"
                            font.pixelSize: 11
                            font.bold: true
                            Layout.leftMargin: 6
                            Layout.fillWidth: true
                        }
                        Button {
                            visible: localAudioService.viewMode === "cleanup" && localAudioService.cleanupIssues.length > 0
                            text: "Apply All Fixes"
                            implicitHeight: 26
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
                                leftPadding: 8
                                rightPadding: 8
                            }
                            onClicked: localAudioService.applyAllCleanupFixes()
                        }
                        Button {
                            visible: localAudioService.viewMode === "cleanup"
                            text: localAudioService.optimizing ? "Scanning..." : "Optimize DB"
                            enabled: !localAudioService.optimizing && !localAudioService.scanning
                            implicitHeight: 26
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
                                leftPadding: 8
                                rightPadding: 8
                            }
                            onClicked: localAudioService.optimizeDatabase()
                        }
                        Button {
                            visible: localAudioService.viewMode === "playlist" && localAudioService.selectedPlaylistId > 0
                            text: "Queue Playlist"
                            implicitHeight: 26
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
                                leftPadding: 8
                                rightPadding: 8
                            }
                            onClicked: localAudioService.enqueuePlaylist(localAudioService.selectedPlaylistId)
                        }
                        Button {
                            visible: localAudioService.viewMode === "queue" && localAudioService.playQueue.length > 0
                            text: "Clear Queue"
                            implicitHeight: 26
                            background: Rectangle {
                                color: parent.hovered ? "#991b1b" : "#7f1d1d"
                                border.color: "#ef4444"
                                border.width: 1
                                radius: 6
                            }
                            contentItem: Text {
                                text: parent.text
                                color: "#fecaca"
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                leftPadding: 8
                                rightPadding: 8
                            }
                            onClicked: localAudioService.clearQueue()
                        }
                    }

                    // Background scanning progress state
                    Rectangle {
                        visible: localAudioService.scanning
                        Layout.fillWidth: true
                        implicitHeight: laScanCol.implicitHeight + 20
                        radius: 8
                        color: "#1e1b4b"
                        border.color: "#7c3aed"
                        border.width: 1

                        ColumnLayout {
                            id: laScanCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Text {
                                    text: "Scanning: " + (localAudioService.scanCurrentDir || "...")
                                    color: "#f5f3ff"
                                    font.pixelSize: 12
                                    font.bold: true
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: localAudioService.scanProgressTotal > 0 ? (localAudioService.scanProgressCurrent + " / " + localAudioService.scanProgressTotal) : "Discovering..."
                                    color: "#c4b5fd"
                                    font.pixelSize: 11
                                    font.family: "Monospace"
                                }
                                Text {
                                    visible: localAudioService.scanQueueCount > 0
                                    text: "(+" + localAudioService.scanQueueCount + " queued)"
                                    color: "#a78bfa"
                                    font.pixelSize: 11
                                }
                            }

                            ProgressBar {
                                Layout.fillWidth: true
                                indeterminate: localAudioService.scanProgressTotal <= 0
                                from: 0
                                to: Math.max(1, localAudioService.scanProgressTotal)
                                value: localAudioService.scanProgressCurrent
                                background: Rectangle {
                                    implicitHeight: 6
                                    radius: 3
                                    color: "#0f172a"
                                }
                                contentItem: Item {
                                    implicitHeight: 6
                                    Rectangle {
                                        width: parent.width * (localAudioService.scanProgressTotal > 0 ? (localAudioService.scanProgressCurrent / localAudioService.scanProgressTotal) : 0.35)
                                        height: parent.height
                                        radius: 3
                                        color: "#a78bfa"
                                    }
                                }
                            }

                            Text {
                                text: localAudioService.scanCurrentFile || ""
                                color: "#94a3b8"
                                font.pixelSize: 10
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }
                    }

                    // Empty library state
                    Item {
                        visible: localAudioService.viewMode === "library" && localAudioService.totalTrackCount === 0 && !localAudioService.scanning
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 10
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: "♫"
                                color: "#4c1d95"
                                font.pixelSize: 42
                            }
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: "No local audio loaded"
                                color: "#e2e8f0"
                                font.pixelSize: 15
                                font.bold: true
                            }
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: "Add music directories in Settings → Local Audio to scan them recursively."
                                color: "#64748b"
                                font.pixelSize: 12
                            }
                            Button {
                                Layout.alignment: Qt.AlignHCenter
                                text: "Open Local Audio Settings"
                                implicitHeight: 34
                                leftPadding: 16
                                rightPadding: 16
                                background: Rectangle {
                                    color: parent.hovered ? "#7c3aed" : "#5b21b6"
                                    border.color: "#a78bfa"
                                    border.width: 1
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: "#f5f3ff"
                                    font.pixelSize: 12
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: root.openSettingsRequested()
                            }
                        }
                    }

                    // Favourites: Dedicated Favourite Artists & Favourite Albums sections
                    ColumnLayout {
                        visible: localAudioService.viewMode === "favorites" && (localAudioService.favoriteArtists.length > 0 || localAudioService.favoriteAlbums.length > 0)
                        Layout.fillWidth: true
                        spacing: 8

                        // Favourite Artists
                        ColumnLayout {
                            visible: localAudioService.favoriteArtists.length > 0
                            Layout.fillWidth: true
                            spacing: 4

                            Text {
                                text: "FAVOURITE ARTISTS"
                                color: "#64748b"
                                font.pixelSize: 10
                                font.bold: true
                                Layout.leftMargin: 4
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: localAudioService.favoriteArtists
                                    delegate: Rectangle {
                                        height: 28
                                        radius: 14
                                        color: "#1e1b4b"
                                        border.color: "#a78bfa"
                                        border.width: 1
                                        implicitWidth: favArtRow.implicitWidth + 16

                                        RowLayout {
                                            id: favArtRow
                                            anchors.centerIn: parent
                                            spacing: 5
                                            Text {
                                                text: "★"
                                                color: "#facc15"
                                                font.pixelSize: 11
                                            }
                                            Text {
                                                text: modelData.artist
                                                color: "#e9d5ff"
                                                font.pixelSize: 11
                                            }
                                            Button {
                                                text: "⋮"
                                                implicitWidth: 18
                                                implicitHeight: 18
                                                background: Rectangle {
                                                    color: parent.hovered ? "#4c1d95" : "transparent"
                                                    radius: 9
                                                }
                                                contentItem: Text {
                                                    text: "⋮"
                                                    color: "#e9d5ff"
                                                    font.pixelSize: 12
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                                onClicked: favArtistMenu.popup()
                                                Menu {
                                                    id: favArtistMenu
                                                    MenuItem {
                                                        text: "Add to Queue"
                                                        onTriggered: localAudioService.enqueueArtist(modelData.artist)
                                                    }
                                                    MenuItem {
                                                        text: "Add to Queue & Play"
                                                        onTriggered: localAudioService.playArtistNow(modelData.artist)
                                                    }
                                                    MenuItem {
                                                        text: "Replace Queue & Play"
                                                        onTriggered: localAudioService.replaceQueueWithArtist(modelData.artist)
                                                    }
                                                    MenuSeparator {}
                                                    MenuItem {
                                                        text: "Unfavourite"
                                                        onTriggered: localAudioService.toggleFavoriteArtist(modelData.artist)
                                                    }
                                                }
                                            }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            z: -1
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                searchField.text = "";
                                                localAudioService.setSearchFilter("");
                                                localAudioService.setViewMode("library");
                                                localAudioService.selectArtist(modelData.artist);
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Favourite Albums
                        ColumnLayout {
                            visible: localAudioService.favoriteAlbums.length > 0
                            Layout.fillWidth: true
                            spacing: 4

                            Text {
                                text: "FAVOURITE ALBUMS"
                                color: "#64748b"
                                font.pixelSize: 10
                                font.bold: true
                                Layout.leftMargin: 4
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: localAudioService.favoriteAlbums
                                    delegate: Rectangle {
                                        height: 28
                                        radius: 14
                                        color: "#0f172a"
                                        border.color: "#7c3aed"
                                        border.width: 1
                                        implicitWidth: favAlbRow.implicitWidth + 16

                                        RowLayout {
                                            id: favAlbRow
                                            anchors.centerIn: parent
                                            spacing: 5
                                            Text {
                                                text: "★"
                                                color: "#facc15"
                                                font.pixelSize: 11
                                            }
                                            Text {
                                                text: modelData.album + " (" + modelData.artist + ")"
                                                color: "#cbd5e1"
                                                font.pixelSize: 11
                                            }
                                            Button {
                                                text: "⋮"
                                                implicitWidth: 18
                                                implicitHeight: 18
                                                background: Rectangle {
                                                    color: parent.hovered ? "#334155" : "transparent"
                                                    radius: 9
                                                }
                                                contentItem: Text {
                                                    text: "⋮"
                                                    color: "#e2e8f0"
                                                    font.pixelSize: 12
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                                onClicked: favAlbumMenu.popup()
                                                Menu {
                                                    id: favAlbumMenu
                                                    MenuItem {
                                                        text: "Add to Queue"
                                                        onTriggered: localAudioService.enqueueAlbum(modelData.artist, modelData.album)
                                                    }
                                                    MenuItem {
                                                        text: "Add to Queue & Play"
                                                        onTriggered: localAudioService.playAlbumNow(modelData.artist, modelData.album)
                                                    }
                                                    MenuItem {
                                                        text: "Replace Queue & Play"
                                                        onTriggered: localAudioService.replaceQueueWithAlbum(modelData.artist, modelData.album)
                                                    }
                                                    MenuItem {
                                                        text: "Add to Playlist..."
                                                        onTriggered: root.openAddToPlaylist("album", "", modelData.artist, modelData.album)
                                                    }
                                                    MenuItem {
                                                        text: "Assign Genre..."
                                                        onTriggered: {
                                                            assignGenreDialog.targetFilePath = "";
                                                            assignGenreDialog.targetArtist = modelData.artist;
                                                            assignGenreDialog.targetAlbum = modelData.album;
                                                            assignGenreDialog.currentGenre = "";
                                                            assignGenreDialog.open();
                                                        }
                                                    }
                                                    MenuSeparator {}
                                                    MenuItem {
                                                        text: "Unfavourite"
                                                        onTriggered: localAudioService.toggleFavoriteAlbum(modelData.artist, modelData.album)
                                                    }
                                                }
                                            }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            z: -1
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                searchField.text = "";
                                                localAudioService.setSearchFilter("");
                                                localAudioService.setViewMode("library");
                                                localAudioService.selectArtist(modelData.artist);
                                                localAudioService.selectAlbum(modelData.album);
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Favourite Tracks (matching chip style linking to Favourites playlist)
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Text {
                                text: "FAVOURITE TRACKS"
                                color: "#64748b"
                                font.pixelSize: 10
                                font.bold: true
                                Layout.leftMargin: 4
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                Rectangle {
                                    height: 28
                                    radius: 14
                                    color: favTracksChipMouse.containsMouse ? "#4c1d95" : "#1e1b4b"
                                    border.color: "#a78bfa"
                                    border.width: 1
                                    implicitWidth: favTracksChipRow.implicitWidth + 18

                                    RowLayout {
                                        id: favTracksChipRow
                                        anchors.centerIn: parent
                                        spacing: 6
                                        Text {
                                            text: "★"
                                            color: "#facc15"
                                            font.pixelSize: 11
                                        }
                                        Text {
                                            text: "Favourites Playlist (" + localAudioService.favoriteTracks.length + ")"
                                            color: "#e9d5ff"
                                            font.pixelSize: 11
                                        }
                                        Text {
                                            text: "→"
                                            color: "#c4b5fd"
                                            font.pixelSize: 11
                                        }
                                    }

                                    MouseArea {
                                        id: favTracksChipMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            var pid = root.favouritesPlaylistId();
                                            if (pid > 0) {
                                                localAudioService.selectPlaylist(pid);
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Item {
                            Layout.fillHeight: true
                        }
                    }

                    // Needs Cleanup ListView
                    ListView {
                        visible: localAudioService.viewMode === "cleanup"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 6
                        model: localAudioService.cleanupIssues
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

                        delegate: Rectangle {
                            width: parent ? parent.width - 10 : 0
                            implicitHeight: issueRow.implicitHeight + 16
                            radius: 8
                            color: "#111827"
                            border.color: "#334155"
                            border.width: 1

                            RowLayout {
                                id: issueRow
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: (modelData.title || "") + " — " + modelData.reason
                                        color: "#fbbf24"
                                        font.pixelSize: 12
                                        font.bold: true
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: "Current: " + modelData.artist + " / " + modelData.album
                                        color: "#94a3b8"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: "Suggested: " + modelData.suggestedArtist + " / " + modelData.suggestedAlbum
                                        color: "#5eead4"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                Button {
                                    text: "Apply Fix"
                                    implicitHeight: 28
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
                                        leftPadding: 10
                                        rightPadding: 10
                                    }
                                    onClicked: localAudioService.applyCleanupFix(modelData.filePath, modelData.suggestedArtist, modelData.suggestedAlbum)
                                }
                            }
                        }
                    }

                    // Tracks / Playlist / Queue ListView (Favourite tracks are viewed via Favourites playlist)
                    ListView {
                        id: tracksList
                        visible: localAudioService.viewMode !== "cleanup" && localAudioService.viewMode !== "favorites" && (localAudioService.viewMode !== "library" || localAudioService.totalTrackCount > 0)
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: localAudioService.viewMode === "queue" ? localAudioService.queueModel : localAudioService.trackModel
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

                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            implicitWidth: 7
                            width: 7
                            padding: 0
                            background: Rectangle {
                                color: "transparent"
                            }
                            contentItem: Rectangle {
                                implicitWidth: 7
                                radius: 3
                                color: parent.pressed ? "#a78bfa" : (parent.hovered ? "#64748b" : "#475569")
                            }
                        }

                        rightMargin: 12

                        delegate: Rectangle {
                            width: Math.max(0, tracksList.width - 14)
                            height: 58
                            radius: 8
                            property bool isQueueMode: localAudioService.viewMode === "queue"
                            property bool isCurrent: isQueueMode ? (index === localAudioService.playQueueIndex) : (localAudioService.currentTrackPath === model.filePath)
                            property bool isFav: model.isFavorite || ((localAudioService.favoritesCount >= 0) && localAudioService.isTrackFavorite(model.filePath))
                            color: isCurrent ? "#3b0764" : (trackMouse.containsMouse ? "#1e293b" : "#111827")
                            border.color: isCurrent ? "#a78bfa" : "#1e293b"
                            border.width: 1

                            MouseArea {
                                id: trackMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (isQueueMode) {
                                        localAudioService.playTrackInQueue(index);
                                    } else {
                                        localAudioService.playTrack(model.filePath);
                                    }
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 7
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: 44
                                    Layout.preferredHeight: 44
                                    radius: 6
                                    color: "#1e1b4b"
                                    clip: true

                                    Image {
                                        anchors.fill: parent
                                        source: model.artUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: true
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        text: isCurrent && localAudioService.isPlaying ? "▶" : "♫"
                                        color: "#a78bfa"
                                        font.pixelSize: 16
                                        visible: !(model.artUrl && model.artUrl.length > 0)
                                    }
                                }

                                Text {
                                    Layout.preferredWidth: 26
                                    text: isQueueMode ? String(index + 1) : (model.trackNumber > 0 ? String(model.trackNumber) : "•")
                                    color: isCurrent ? "#c4b5fd" : "#64748b"
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        id: trkTitleTxt
                                        text: model.title || ""
                                        color: isCurrent ? "#f5f3ff" : "#f8fafc"
                                        font.pixelSize: 13
                                        font.bold: isCurrent || false
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                        ToolTip.visible: trkTitleTxt.truncated && trackMouse.containsMouse
                                        ToolTip.delay: 400
                                        ToolTip.text: model.title || ""
                                    }
                                    Text {
                                        text: (model.artist || "Unknown Artist") + " — " + (model.album || "Unknown Album") + (model.genre ? ("  [" + model.genre + "]") : "")
                                        color: "#94a3b8"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                // Star / Favourite
                                Button {
                                    text: isFav ? "★" : "☆"
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "transparent"
                                        radius: 5
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: isFav ? "#facc15" : "#64748b"
                                        font.pixelSize: 14
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: localAudioService.toggleFavoriteTrack(model.filePath)
                                }

                                // Play count badge
                                Rectangle {
                                    visible: (model.playCount || 0) > 0
                                    implicitHeight: 18
                                    implicitWidth: playCntTxt.implicitWidth + 10
                                    radius: 9
                                    color: localAudioService.viewMode === "mostplayed" ? "#4c1d95" : "#1e293b"
                                    border.color: localAudioService.viewMode === "mostplayed" ? "#a78bfa" : "#334155"
                                    border.width: 1
                                    Text {
                                        id: playCntTxt
                                        anchors.centerIn: parent
                                        text: (model.playCount || 0) + "×"
                                        color: localAudioService.viewMode === "mostplayed" ? "#e9d5ff" : "#94a3b8"
                                        font.pixelSize: 10
                                        font.family: "Monospace"
                                    }
                                }

                                // Format badge
                                Text {
                                    visible: (model.format || "").length > 0
                                    text: model.format || ""
                                    color: "#a78bfa"
                                    font.pixelSize: 10
                                    font.family: "Monospace"
                                }

                                Text {
                                    text: root.formatDuration(model.duration)
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    font.family: "Monospace"
                                }

                                // 3-dot Menu (or Remove from Queue)
                                Button {
                                    visible: isQueueMode
                                    text: "×"
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    background: Rectangle {
                                        color: parent.hovered ? "#7f1d1d" : "transparent"
                                        radius: 5
                                    }
                                    contentItem: Text {
                                        text: "×"
                                        color: "#fca5a5"
                                        font.pixelSize: 14
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: localAudioService.removeFromQueue(index)
                                }

                                Button {
                                    visible: true
                                    text: "⋮"
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "transparent"
                                        radius: 5
                                    }
                                    contentItem: Text {
                                        text: "⋮"
                                        color: "#cbd5e1"
                                        font.pixelSize: 14
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: trackMenu.popup()

                                    Menu {
                                        id: trackMenu
                                        MenuItem {
                                            text: "Play Next"
                                            onTriggered: localAudioService.enqueueTrackNext(model.filePath)
                                        }
                                        MenuItem {
                                            text: "Add to Queue"
                                            onTriggered: localAudioService.enqueueTrack(model.filePath)
                                        }
                                        MenuItem {
                                            text: "Add to Playlist..."
                                            onTriggered: root.openAddToPlaylist("track", model.filePath, model.artist, model.album)
                                        }
                                        MenuItem {
                                            visible: localAudioService.viewMode === "playlist" && localAudioService.selectedPlaylistId > 0
                                            text: "Remove from Playlist"
                                            onTriggered: localAudioService.removeTrackFromPlaylist(localAudioService.selectedPlaylistId, model.filePath)
                                        }
                                        MenuItem {
                                            text: isFav ? "Unfavourite Track" : "Favourite Track"
                                            onTriggered: localAudioService.toggleFavoriteTrack(model.filePath)
                                        }
                                        MenuItem {
                                            text: "Reset Progress"
                                            visible: (model.lastPosition || 0) > 0
                                            onTriggered: localAudioService.resetTrackProgress(model.filePath)
                                        }
                                        MenuSeparator {}
                                        MenuItem {
                                            enabled: (model.primaryArtist || model.artist || "").length > 0
                                            text: "Go to Artist"
                                            onTriggered: root.navigateToLibrary(model.primaryArtist || model.artist || "", "")
                                        }
                                        MenuItem {
                                            enabled: (model.album || "").length > 0
                                            text: "Go to Album"
                                            onTriggered: root.navigateToLibrary(model.primaryArtist || model.artist || "", model.album || "")
                                        }
                                        MenuSeparator {}
                                        MenuItem {
                                            text: "Assign Genre..."
                                            onTriggered: {
                                                assignGenreDialog.targetArtist = "";
                                                assignGenreDialog.targetAlbum = "";
                                                assignGenreDialog.targetFilePath = model.filePath;
                                                assignGenreDialog.currentGenre = model.genre || "";
                                                assignGenreDialog.open();
                                            }
                                        }
                                        MenuItem {
                                            text: "Edit Metadata..."
                                            onTriggered: {
                                                editMetadataDialog.targetFilePath = model.filePath;
                                                metaTitleInput.text = model.title || "";
                                                metaArtistInput.text = model.artist || "";
                                                metaAlbumInput.text = model.album || "";
                                                metaGenreCombo.editText = model.genre || "";
                                                metaYearInput.text = (model.year && model.year > 0) ? String(model.year) : "";
                                                metaTrackNoInput.text = (model.trackNumber && model.trackNumber > 0) ? String(model.trackNumber) : "";
                                                editMetadataDialog.open();
                                            }
                                        }
                                    }
                                }
                            }

                            // Subtle track progress indicator at bottom edge
                            Rectangle {
                                visible: (model.duration || 0) > 0 && ((isCurrent && localAudioService.currentTime > 0.5) || (model.lastPosition || 0) > 0.5)
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.leftMargin: 6
                                anchors.rightMargin: 6
                                height: 2
                                radius: 1
                                color: "#1e293b"
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    radius: 1
                                    color: "#a78bfa"
                                    property real pos: isCurrent ? localAudioService.currentTime : (model.lastPosition || 0)
                                    width: Math.max(0, Math.min(parent.width, parent.width * (pos / Math.max(1, model.duration))))
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
