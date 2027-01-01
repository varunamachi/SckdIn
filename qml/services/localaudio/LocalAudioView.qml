import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "localAudioView"
    color: "#020617"

    signal openSettingsRequested

    // Toast notification for quick feedback (e.g. double-click enqueue)
    property string toastMessage: ""

    function showToast(msg) {
        if (!msg || msg.length === 0)
            return;
        root.toastMessage = msg;
        toastHideTimer.restart();
    }

    Timer {
        id: toastHideTimer
        interval: 2600
        repeat: false
        onTriggered: root.toastMessage = ""
    }

    // Floating toast banner
    Rectangle {
        id: toastBanner
        visible: root.toastMessage.length > 0
        z: 100
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        implicitWidth: Math.min(parent.width - 40, toastTxt.implicitWidth + 32)
        implicitHeight: 36
        radius: 18
        color: "#f00f172a"
        border.color: "#a78bfa"
        border.width: 1

        Text {
            id: toastTxt
            anchors.centerIn: parent
            text: root.toastMessage
            color: "#f8fafc"
            font.pixelSize: 12
            font.bold: true
            elide: Text.ElideRight
            width: Math.min(implicitWidth, toastBanner.width - 28)
            horizontalAlignment: Text.AlignHCenter
        }
    }

    // Context target for "Add to Playlist" dialog
    property string pendingAddType: ""   // "track" | "album" | "artist"
    property string pendingAddFilePath: ""
    property string pendingAddArtist: ""
    property string pendingAddAlbum: ""

    // Debounced filter queries so ListView models are not replaced synchronously
    // inside TextField key event handlers (prevents Qt 6.8 DelegateModel SEGV)
    property string artistFilterQuery: ""
    property string albumFilterQuery: ""

    // Context targets for shared menus (kept outside ListView/Repeater
    // delegates to prevent Qt 6.8 QQuickMenu destruction crashes on filter)
    property string menuArtistName: ""
    property bool menuArtistFav: false
    property string menuAlbumArtist: ""
    property string menuAlbumName: ""
    property bool menuAlbumFav: false
    property string menuBroadGenreName: "All"
    property string menuNarrowGenreName: "All"
    property string menuNarrowGenreBroad: "Unknown"
    property int menuNarrowGenreCount: 0
    property var menuTrackData: null
    property bool menuTrackFav: false

    Menu {
        id: broadGenreContextMenu
        MenuItem {
            text: "▶  Play All (Replace Queue)"
            onTriggered: localAudioService.replaceQueueWithBroadGenre(root.menuBroadGenreName || "All")
        }
        MenuItem {
            text: "▶  Add to Queue & Play"
            onTriggered: localAudioService.playBroadGenreNow(root.menuBroadGenreName || "All")
        }
        MenuItem {
            text: "＋  Add All to Queue"
            onTriggered: localAudioService.enqueueBroadGenre(root.menuBroadGenreName || "All")
        }
        MenuSeparator {
            visible: (root.menuBroadGenreName || "All") !== "All"
            height: visible ? implicitHeight : 0
        }
        MenuItem {
            visible: (root.menuBroadGenreName || "All") !== "All"
            height: visible ? implicitHeight : 0
            text: "✎  Rename/Merge Genre..."
            onTriggered: {
                renameBroadGenreDialog.targetBroad = root.menuBroadGenreName || "";
                renameBroadGenreDialog.open();
            }
        }
    }

    Menu {
        id: narrowGenreContextMenu
        MenuItem {
            text: "▶  Play All (Replace Queue)"
            onTriggered: localAudioService.replaceQueueWithNarrowGenre(root.menuNarrowGenreName || "All")
        }
        MenuItem {
            text: "▶  Add to Queue & Play"
            onTriggered: localAudioService.playNarrowGenreNow(root.menuNarrowGenreName || "All")
        }
        MenuItem {
            text: "＋  Add All to Queue"
            onTriggered: localAudioService.enqueueNarrowGenre(root.menuNarrowGenreName || "All")
        }
        MenuSeparator {}
        MenuItem {
            text: "⇄  Move to Broad Genre..."
            onTriggered: {
                remapGenreDialog.targetNarrow = root.menuNarrowGenreName || "";
                remapGenreDialog.currentBroad = root.menuNarrowGenreBroad || "Unknown";
                remapGenreDialog.open();
            }
        }
        MenuItem {
            enabled: !localAudioService.genreRenaming
            text: "✎  Rename/Merge Genre..."
            onTriggered: {
                renameNarrowGenreDialog.targetNarrow = root.menuNarrowGenreName || "";
                renameNarrowGenreDialog.targetCount = root.menuNarrowGenreCount || 0;
                renameNarrowGenreInput.text = root.menuNarrowGenreName || "";
                renameNarrowGenreDialog.open();
            }
        }
    }

    Menu {
        id: favArtistContextMenu
        MenuItem {
            text: "＋  Add to Queue"
            onTriggered: localAudioService.enqueueArtist(root.menuArtistName)
        }
        MenuItem {
            text: "▶  Add to Queue & Play"
            onTriggered: localAudioService.playArtistNow(root.menuArtistName)
        }
        MenuItem {
            text: "▶  Replace Queue & Play"
            onTriggered: localAudioService.replaceQueueWithArtist(root.menuArtistName)
        }
        MenuItem {
            text: "✎  Edit Artist Name..."
            onTriggered: {
                editArtistDialog.targetArtist = root.menuArtistName;
                editArtistDialog.targetAlbum = "";
                editArtistDialog.open();
            }
        }
        MenuSeparator {}
        MenuItem {
            text: "☆  Unfavourite"
            onTriggered: localAudioService.toggleFavoriteArtist(root.menuArtistName)
        }
    }

    Menu {
        id: favAlbumContextMenu
        MenuItem {
            text: "＋  Add to Queue"
            onTriggered: localAudioService.enqueueAlbum(root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "▶  Add to Queue & Play"
            onTriggered: localAudioService.playAlbumNow(root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "▶  Replace Queue & Play"
            onTriggered: localAudioService.replaceQueueWithAlbum(root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "≡  Add to Playlist..."
            onTriggered: root.openAddToPlaylist("album", "", root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "◈  Assign Genre..."
            onTriggered: {
                assignGenreDialog.targetFilePath = "";
                assignGenreDialog.targetArtist = root.menuAlbumArtist;
                assignGenreDialog.targetAlbum = root.menuAlbumName;
                assignGenreDialog.currentGenre = "";
                assignGenreDialog.open();
            }
        }
        MenuItem {
            text: "✎  Edit Album Name..."
            onTriggered: {
                editAlbumDialog.targetArtist = root.menuAlbumArtist;
                editAlbumDialog.targetAlbum = root.menuAlbumName;
                editAlbumDialog.open();
            }
        }
        MenuItem {
            text: "⇄  Change Artist..."
            onTriggered: {
                editArtistDialog.targetArtist = root.menuAlbumArtist;
                editArtistDialog.targetAlbum = root.menuAlbumName;
                editArtistDialog.open();
            }
        }
        MenuItem {
            text: "✕  Remove Album Art"
            onTriggered: {
                var n = localAudioService.removeAlbumArt(root.menuAlbumArtist, root.menuAlbumName);
                if (n > 0) {
                    root.showToast("Removed album art for \"" + root.menuAlbumName + "\"");
                }
            }
        }
        MenuSeparator {}
        MenuItem {
            text: "☆  Unfavourite"
            onTriggered: localAudioService.toggleFavoriteAlbum(root.menuAlbumArtist, root.menuAlbumName)
        }
    }

    Menu {
        id: trackContextMenu
        MenuItem {
            text: "⏭  Play Next"
            onTriggered: if (root.menuTrackData)
                localAudioService.enqueueTrackNext(root.menuTrackData.filePath)
        }
        MenuItem {
            text: "＋  Add to Queue"
            onTriggered: if (root.menuTrackData)
                localAudioService.enqueueTrack(root.menuTrackData.filePath)
        }
        MenuItem {
            text: "≡  Add to Playlist..."
            onTriggered: if (root.menuTrackData)
                root.openAddToPlaylist("track", root.menuTrackData.filePath, root.menuTrackData.artist, root.menuTrackData.album)
        }
        MenuItem {
            visible: localAudioService.viewMode === "playlist" && localAudioService.selectedPlaylistId > 0
            text: "✕  Remove from Playlist"
            onTriggered: if (root.menuTrackData)
                localAudioService.removeTrackFromPlaylist(localAudioService.selectedPlaylistId, root.menuTrackData.filePath)
        }
        MenuItem {
            text: root.menuTrackFav ? "☆  Unfavourite Track" : "★  Favourite Track"
            onTriggered: if (root.menuTrackData)
                localAudioService.toggleFavoriteTrack(root.menuTrackData.filePath)
        }
        MenuItem {
            text: "↺  Reset Progress"
            visible: !!(root.menuTrackData && (root.menuTrackData.lastPosition || 0) > 0)
            onTriggered: if (root.menuTrackData)
                localAudioService.resetTrackProgress(root.menuTrackData.filePath)
        }
        MenuSeparator {}
        MenuItem {
            enabled: !!(root.menuTrackData && (root.menuTrackData.primaryArtist || root.menuTrackData.artist || "").length > 0)
            text: "↗  Go to Artist"
            onTriggered: if (root.menuTrackData)
                root.navigateToLibrary(root.menuTrackData.primaryArtist || root.menuTrackData.artist || "", "")
        }
        MenuItem {
            enabled: !!(root.menuTrackData && (root.menuTrackData.album || "").length > 0)
            text: "↗  Go to Album"
            onTriggered: if (root.menuTrackData)
                root.navigateToLibrary(root.menuTrackData.primaryArtist || root.menuTrackData.artist || "", root.menuTrackData.album || "")
        }
        MenuSeparator {}
        MenuItem {
            text: "◈  Assign Genre..."
            onTriggered: {
                if (!root.menuTrackData)
                    return;
                assignGenreDialog.targetArtist = "";
                assignGenreDialog.targetAlbum = "";
                assignGenreDialog.targetFilePath = root.menuTrackData.filePath;
                assignGenreDialog.currentGenre = root.menuTrackData.genre || "";
                assignGenreDialog.open();
            }
        }
        MenuItem {
            text: "✎  Edit Metadata..."
            onTriggered: {
                if (!root.menuTrackData)
                    return;
                editMetadataDialog.targetFilePath = root.menuTrackData.filePath;
                metaTitleInput.text = root.menuTrackData.title || "";
                metaArtistInput.text = root.menuTrackData.artist || "";
                metaAlbumInput.text = root.menuTrackData.album || "";
                metaGenreCombo.editText = root.menuTrackData.genre || "";
                metaYearInput.text = (root.menuTrackData.year && root.menuTrackData.year > 0) ? String(root.menuTrackData.year) : "";
                metaTrackNoInput.text = (root.menuTrackData.trackNumber && root.menuTrackData.trackNumber > 0) ? String(root.menuTrackData.trackNumber) : "";
                editMetadataDialog.open();
            }
        }
    }

    Timer {
        id: artistFilterTimer
        interval: 60
        repeat: false
        onTriggered: root.artistFilterQuery = artistFilterField.text.trim().toLowerCase()
    }

    Timer {
        id: albumFilterTimer
        interval: 60
        repeat: false
        onTriggered: root.albumFilterQuery = albumFilterField.text.trim().toLowerCase()
    }

    Menu {
        id: artistContextMenu
        MenuItem {
            text: "▶  Play Artist Now (Add to Queue)"
            onTriggered: localAudioService.playArtistNow(root.menuArtistName)
        }
        MenuItem {
            text: "▶  Replace Queue & Play"
            onTriggered: localAudioService.replaceQueueWithArtist(root.menuArtistName)
        }
        MenuItem {
            text: "＋  Add Artist to Queue"
            onTriggered: localAudioService.enqueueArtist(root.menuArtistName)
        }
        MenuItem {
            text: "≡  Add Artist to Playlist..."
            onTriggered: root.openAddToPlaylist("artist", "", root.menuArtistName, "")
        }
        MenuItem {
            text: "◈  Assign Genre..."
            onTriggered: {
                assignGenreDialog.targetFilePath = "";
                assignGenreDialog.targetAlbum = "";
                assignGenreDialog.targetArtist = root.menuArtistName;
                assignGenreDialog.currentGenre = "";
                assignGenreDialog.open();
            }
        }
        MenuItem {
            text: "✎  Edit Artist Name..."
            onTriggered: {
                editArtistDialog.targetArtist = root.menuArtistName;
                editArtistDialog.targetAlbum = "";
                editArtistDialog.open();
            }
        }
        MenuItem {
            text: root.menuArtistFav ? "☆  Unfavourite Artist" : "★  Favourite Artist"
            onTriggered: localAudioService.toggleFavoriteArtist(root.menuArtistName)
        }
    }

    Menu {
        id: albumContextMenu
        MenuItem {
            text: "▶  Play Album Now (Add to Queue)"
            onTriggered: localAudioService.playAlbumNow(root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "▶  Replace Queue & Play"
            onTriggered: localAudioService.replaceQueueWithAlbum(root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "＋  Add Album to Queue"
            onTriggered: localAudioService.enqueueAlbum(root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "≡  Add Album to Playlist..."
            onTriggered: root.openAddToPlaylist("album", "", root.menuAlbumArtist, root.menuAlbumName)
        }
        MenuItem {
            text: "◈  Assign Genre..."
            onTriggered: {
                assignGenreDialog.targetFilePath = "";
                assignGenreDialog.targetArtist = root.menuAlbumArtist;
                assignGenreDialog.targetAlbum = root.menuAlbumName;
                assignGenreDialog.currentGenre = "";
                assignGenreDialog.open();
            }
        }
        MenuItem {
            text: "✎  Edit Album Name..."
            onTriggered: {
                editAlbumDialog.targetArtist = root.menuAlbumArtist;
                editAlbumDialog.targetAlbum = root.menuAlbumName;
                editAlbumDialog.open();
            }
        }
        MenuItem {
            text: "⇄  Change Artist..."
            onTriggered: {
                editArtistDialog.targetArtist = root.menuAlbumArtist;
                editArtistDialog.targetAlbum = root.menuAlbumName;
                editArtistDialog.open();
            }
        }
        MenuItem {
            text: "✕  Remove Album Art"
            onTriggered: {
                var n = localAudioService.removeAlbumArt(root.menuAlbumArtist, root.menuAlbumName);
                if (n > 0) {
                    root.showToast("Removed album art for \"" + root.menuAlbumName + "\"");
                }
            }
        }
        MenuItem {
            text: root.menuAlbumFav ? "☆  Unfavourite Album" : "★  Favourite Album"
            onTriggered: localAudioService.toggleFavoriteAlbum(root.menuAlbumArtist, root.menuAlbumName)
        }
    }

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

    // Rename/Merge Narrow Genre Dialog (AutoComplete + warning)
    Dialog {
        id: renameNarrowGenreDialog
        modal: true
        anchors.centerIn: parent
        width: 420
        title: "Rename/Merge Genre"
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetNarrow: ""
        property int targetCount: 0
        property var filteredSuggestions: {
            var q = (renameNarrowGenreInput.text || "").trim().toLowerCase();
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
            renameNarrowGenreInput.text = targetNarrow;
            renameNarrowGenreInput.selectAll();
            renameNarrowGenreInput.forceActiveFocus();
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
                    text: "⚠ Updating/merging this genre across " + renameNarrowGenreDialog.targetCount + " track file(s) and the database may take some time. Please do not quit the app during the update."
                    color: "#fde68a"
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
            Text {
                text: "Type a new name or pick an existing genre to merge into:"
                color: "#94a3b8"
                font.pixelSize: 11
                Layout.fillWidth: true
            }
            TextField {
                id: renameNarrowGenreInput
                Layout.fillWidth: true
                placeholderText: "Start typing genre name..."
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
            Rectangle {
                visible: renameNarrowGenreDialog.filteredSuggestions.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(160, renameNarrowGenreDialog.filteredSuggestions.length * 30 + 6)
                radius: 6
                color: "#0b1220"
                border.color: "#334155"
                border.width: 1
                clip: true

                ListView {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 2
                    model: renameNarrowGenreDialog.filteredSuggestions
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        width: 6
                    }
                    delegate: Rectangle {
                        width: Math.max(0, ListView.view.width - 8)
                        height: 28
                        radius: 4
                        color: ngSugMouse.containsMouse ? "#4c1d95" : "transparent"
                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            text: modelData
                            color: ngSugMouse.containsMouse ? "#f8fafc" : "#cbd5e1"
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: ngSugMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                var val = modelData;
                                renameNarrowGenreInput.forceActiveFocus();
                                renameNarrowGenreInput.text = val;
                            }
                        }
                    }
                }
            }
        }
    }

    // Rename/Merge Broad Genre Dialog (AutoComplete)
    Dialog {
        id: renameBroadGenreDialog
        modal: true
        anchors.centerIn: parent
        width: 420
        title: "Rename/Merge Genre — " + targetBroad
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetBroad: ""
        property var filteredSuggestions: {
            var q = (renameBroadGenreInput.text || "").trim().toLowerCase();
            var src = localAudioService.allBroadGenreNames || [];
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
            renameBroadGenreInput.text = targetBroad;
            renameBroadGenreInput.selectAll();
            renameBroadGenreInput.forceActiveFocus();
        }
        onAccepted: {
            var bg = renameBroadGenreInput.text.trim();
            if (targetBroad.length > 0 && bg.length > 0 && bg !== targetBroad) {
                localAudioService.renameBroadGenre(targetBroad, bg);
                root.showToast("Renamed/merged \"" + targetBroad + "\" into \"" + bg + "\"");
            }
        }
        contentItem: ColumnLayout {
            spacing: 10
            Text {
                text: "Type a new broad genre name or pick an existing one to merge into:"
                color: "#94a3b8"
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            TextField {
                id: renameBroadGenreInput
                Layout.fillWidth: true
                placeholderText: "Start typing broad genre name..."
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: renameBroadGenreInput.activeFocus ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                onAccepted: renameBroadGenreDialog.accept()
            }
            Rectangle {
                visible: renameBroadGenreDialog.filteredSuggestions.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(160, renameBroadGenreDialog.filteredSuggestions.length * 30 + 6)
                radius: 6
                color: "#0b1220"
                border.color: "#334155"
                border.width: 1
                clip: true

                ListView {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 2
                    model: renameBroadGenreDialog.filteredSuggestions
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        width: 6
                    }
                    delegate: Rectangle {
                        width: Math.max(0, ListView.view.width - 8)
                        height: 28
                        radius: 4
                        color: bgSugMouse.containsMouse ? "#4c1d95" : "transparent"
                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            text: modelData
                            color: bgSugMouse.containsMouse ? "#f8fafc" : "#cbd5e1"
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: bgSugMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                var val = modelData;
                                renameBroadGenreInput.forceActiveFocus();
                                renameBroadGenreInput.text = val;
                            }
                        }
                    }
                }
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
                                var val = modelData;
                                assignGenreInput.forceActiveFocus();
                                assignGenreInput.text = val;
                            }
                        }
                    }
                }
            }
        }
    }

    // Edit Artist Name Dialog (AutoComplete; updates TagLib tags + DB)
    Dialog {
        id: editArtistDialog
        modal: true
        anchors.centerIn: parent
        width: 400
        title: targetAlbum.length > 0 ? ("Change Artist — " + targetAlbum) : ("Edit Artist Name — " + targetArtist)
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetArtist: ""
        property string targetAlbum: ""
        property var filteredSuggestions: {
            var q = (editArtistInput.text || "").trim().toLowerCase();
            var src = localAudioService.allArtistNames || [];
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
            editArtistInput.text = targetArtist;
            editArtistInput.selectAll();
            editArtistInput.forceActiveFocus();
        }
        onAccepted: {
            var nextName = editArtistInput.text.trim();
            if (nextName.length === 0)
                return;
            if (targetAlbum.length > 0) {
                localAudioService.changeAlbumArtist(targetArtist, targetAlbum, nextName);
            } else if (targetArtist.length > 0) {
                localAudioService.renameArtist(targetArtist, nextName);
            }
            targetArtist = "";
            targetAlbum = "";
        }
        contentItem: ColumnLayout {
            spacing: 8
            Text {
                text: editArtistDialog.targetAlbum.length > 0 ? "Type a new artist name or pick an existing one (updates file tags & DB for all tracks in this album):" : "Type a new artist name or pick an existing one (updates file tags & DB for all tracks by this artist):"
                color: "#94a3b8"
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            TextField {
                id: editArtistInput
                Layout.fillWidth: true
                placeholderText: "Start typing artist name..."
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: editArtistInput.activeFocus ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                onAccepted: editArtistDialog.accept()
            }
            Rectangle {
                visible: editArtistDialog.filteredSuggestions.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(180, editArtistDialog.filteredSuggestions.length * 30 + 6)
                radius: 6
                color: "#0b1220"
                border.color: "#334155"
                border.width: 1
                clip: true

                ListView {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 2
                    model: editArtistDialog.filteredSuggestions
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        width: 6
                    }
                    delegate: Rectangle {
                        width: Math.max(0, ListView.view.width - 8)
                        height: 28
                        radius: 4
                        color: artistSugMouse.containsMouse ? "#4c1d95" : "transparent"
                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            text: modelData
                            color: artistSugMouse.containsMouse ? "#f8fafc" : "#cbd5e1"
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: artistSugMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                var val = modelData;
                                editArtistInput.forceActiveFocus();
                                editArtistInput.text = val;
                            }
                        }
                    }
                }
            }
        }
    }

    // Edit Album Name Dialog (AutoComplete; updates TagLib tags + DB)
    Dialog {
        id: editAlbumDialog
        modal: true
        anchors.centerIn: parent
        width: 400
        title: "Edit Album Name — " + targetAlbum
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetArtist: ""
        property string targetAlbum: ""
        property var filteredSuggestions: {
            var q = (editAlbumInput.text || "").trim().toLowerCase();
            var src = localAudioService.allAlbumNames || [];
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
            editAlbumInput.text = targetAlbum;
            editAlbumInput.selectAll();
            editAlbumInput.forceActiveFocus();
        }
        onAccepted: {
            var nextName = editAlbumInput.text.trim();
            if (nextName.length === 0 || targetAlbum.length === 0)
                return;
            localAudioService.renameAlbum(targetArtist, targetAlbum, nextName);
            targetArtist = "";
            targetAlbum = "";
        }
        contentItem: ColumnLayout {
            spacing: 8
            Text {
                text: "Type a new album name or pick an existing one (updates file tags & DB for all tracks in this album):"
                color: "#94a3b8"
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            TextField {
                id: editAlbumInput
                Layout.fillWidth: true
                placeholderText: "Start typing album name..."
                color: "#f8fafc"
                placeholderTextColor: "#64748b"
                background: Rectangle {
                    color: "#1e293b"
                    border.color: editAlbumInput.activeFocus ? "#a78bfa" : "#334155"
                    border.width: 1
                    radius: 6
                }
                onAccepted: editAlbumDialog.accept()
            }
            Rectangle {
                visible: editAlbumDialog.filteredSuggestions.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(180, editAlbumDialog.filteredSuggestions.length * 30 + 6)
                radius: 6
                color: "#0b1220"
                border.color: "#334155"
                border.width: 1
                clip: true

                ListView {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 2
                    model: editAlbumDialog.filteredSuggestions
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        width: 6
                    }
                    delegate: Rectangle {
                        width: Math.max(0, ListView.view.width - 8)
                        height: 28
                        radius: 4
                        color: albumSugMouse.containsMouse ? "#4c1d95" : "transparent"
                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            text: modelData
                            color: albumSugMouse.containsMouse ? "#f8fafc" : "#cbd5e1"
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: albumSugMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                var val = modelData;
                                editAlbumInput.forceActiveFocus();
                                editAlbumInput.text = val;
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
                                onDoubleClicked: {
                                    localAudioService.enqueuePlaylist(modelData.id);
                                    root.showToast("Added playlist \"" + (modelData.name || "Playlist") + "\" to play queue");
                                }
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
                                    onClicked: {
                                        root.menuBroadGenreName = modelData.name || "All";
                                        broadGenreContextMenu.popup(parent);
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
                                onDoubleClicked: {
                                    var g = modelData.name || "All";
                                    localAudioService.enqueueBroadGenre(g);
                                    root.showToast("Added broad genre \"" + g + "\" to play queue");
                                }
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
                                    onClicked: {
                                        root.menuNarrowGenreName = modelData.name || "All";
                                        root.menuNarrowGenreBroad = modelData.broadGenre || "Unknown";
                                        root.menuNarrowGenreCount = modelData.count || 0;
                                        narrowGenreContextMenu.popup(parent);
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
                                onDoubleClicked: {
                                    var g = modelData.name || "All";
                                    localAudioService.enqueueNarrowGenre(g);
                                    root.showToast("Added narrow genre \"" + g + "\" to play queue");
                                }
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
                        onTextChanged: artistFilterTimer.restart()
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
                            var q = root.artistFilterQuery;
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
                                        root.menuArtistName = modelData.name || "";
                                        root.menuArtistFav = isFav;
                                        artistContextMenu.popup();
                                    } else {
                                        localAudioService.selectArtist(modelData.name);
                                    }
                                }
                                onDoubleClicked: function (mouse) {
                                    if (mouse.button !== Qt.LeftButton || modelData.isPseudo === true)
                                        return;
                                    var a = modelData.name || "";
                                    if (a.length > 0) {
                                        localAudioService.playArtistNow(a);
                                        root.showToast("Added artist \"" + a + "\" to play queue & playing");
                                    }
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
                                    onClicked: {
                                        root.menuArtistName = modelData.name || "";
                                        root.menuArtistFav = isFav;
                                        artistContextMenu.popup();
                                    }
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
                        onTextChanged: albumFilterTimer.restart()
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
                            var q = root.albumFilterQuery;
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
                                        root.menuAlbumArtist = localAudioService.selectedArtist;
                                        root.menuAlbumName = modelData.name || "";
                                        root.menuAlbumFav = isFav;
                                        albumContextMenu.popup();
                                    } else {
                                        localAudioService.selectAlbum(modelData.name);
                                    }
                                }
                                onDoubleClicked: function (mouse) {
                                    if (mouse.button !== Qt.LeftButton || modelData.isPseudo === true)
                                        return;
                                    var alb = modelData.name || "";
                                    if (alb.length > 0) {
                                        localAudioService.playAlbumNow(localAudioService.selectedArtist, alb);
                                        root.showToast("Added album \"" + alb + "\" to play queue & playing");
                                    }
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
                                    onClicked: {
                                        root.menuAlbumArtist = localAudioService.selectedArtist;
                                        root.menuAlbumName = modelData.name || "";
                                        root.menuAlbumFav = isFav;
                                        albumContextMenu.popup();
                                    }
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
                                                onClicked: {
                                                    root.menuArtistName = modelData.artist || "";
                                                    favArtistContextMenu.popup(parent);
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
                                                onClicked: {
                                                    root.menuAlbumArtist = modelData.artist || "";
                                                    root.menuAlbumName = modelData.album || "";
                                                    favAlbumContextMenu.popup(parent);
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
                                    onClicked: {
                                        root.menuTrackData = {
                                            filePath: model.filePath || "",
                                            title: model.title || "",
                                            artist: model.artist || "",
                                            primaryArtist: model.primaryArtist || "",
                                            album: model.album || "",
                                            genre: model.genre || "",
                                            year: model.year || 0,
                                            trackNumber: model.trackNumber || 0,
                                            lastPosition: model.lastPosition || 0
                                        };
                                        root.menuTrackFav = isFav;
                                        trackContextMenu.popup(parent);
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
