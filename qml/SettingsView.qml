import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

RowLayout {
    id: root
    objectName: "settingsView"
    spacing: 12

    property string activeSection: "general" // "general" | "services" | "youtube"
    property string statusText: ""
    property bool statusIsError: false

    function setFeedback(msg) {
        statusText = msg;
        statusIsError = msg.indexOf("Failed") === 0 || msg.indexOf("Could not") === 0 || msg.indexOf("Invalid") === 0 || msg.indexOf("Please") === 0;
    }

    FileDialog {
        id: loadDbDialog
        title: "Load Existing SQLite Database"
        fileMode: FileDialog.OpenFile
        nameFilters: ["SQLite databases (*.db *.sqlite *.sqlite3)", "All files (*)"]
        onAccepted: root.setFeedback(playerController.changeDatabasePath(selectedFile.toString(), false))
    }

    FileDialog {
        id: saveDbDialog
        title: "Move / Save Current Database As"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "db"
        nameFilters: ["SQLite databases (*.db *.sqlite *.sqlite3)", "All files (*)"]
        onAccepted: root.setFeedback(playerController.changeDatabasePath(selectedFile.toString(), true))
    }

    property var pendingExportSections: []
    property var pendingImportSections: []
    property var importSectionItems: []
    property string pendingImportFileUrl: ""

    Dialog {
        id: exportSelectDialog
        modal: true
        anchors.centerIn: parent
        width: 460
        title: "Select Data to Export"
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onOpened: {
            var defs = playerController.exportSectionDefinitions();
            var list = [];
            for (var i = 0; i < defs.length; i++)
                list.push(defs[i].id);
            root.pendingExportSections = list;
        }
        onAccepted: exportJsonDialog.open()
        contentItem: ColumnLayout {
            spacing: 6
            Text {
                text: "Choose which sections to include in the JSON backup:"
                color: "#94a3b8"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            RowLayout {
                spacing: 8
                Button {
                    text: "Select All"
                    implicitHeight: 26
                    onClicked: {
                        var defs = playerController.exportSectionDefinitions();
                        var list = [];
                        for (var i = 0; i < defs.length; i++)
                            list.push(defs[i].id);
                        root.pendingExportSections = list;
                    }
                }
                Button {
                    text: "None"
                    implicitHeight: 26
                    onClicked: root.pendingExportSections = []
                }
            }
            Repeater {
                model: playerController.exportSectionDefinitions()
                delegate: CheckBox {
                    text: modelData.label
                    checked: root.pendingExportSections.indexOf(modelData.id) !== -1
                    onToggled: {
                        var arr = root.pendingExportSections.slice();
                        var idx = arr.indexOf(modelData.id);
                        if (checked && idx === -1)
                            arr.push(modelData.id);
                        if (!checked && idx !== -1)
                            arr.splice(idx, 1);
                        root.pendingExportSections = arr;
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#e2e8f0"
                        font.pixelSize: 12
                        leftPadding: parent.indicator.width + parent.spacing
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }

    Dialog {
        id: importSelectDialog
        modal: true
        anchors.centerIn: parent
        width: 480
        title: "Select Data to Import"
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle {
            color: "#0f172a"
            border.color: "#475569"
            border.width: 1
            radius: 10
        }
        onAccepted: {
            if (root.pendingImportFileUrl.length > 0 && root.pendingImportSections.length > 0) {
                root.setFeedback(playerController.importConfigJsonSelected(root.pendingImportFileUrl, root.pendingImportSections));
            } else {
                root.setFeedback("No sections selected for import.");
            }
        }
        contentItem: ColumnLayout {
            spacing: 6
            Text {
                text: "Only sections present in the selected JSON file can be imported. Local audio paths are verified on disk before importing."
                color: "#94a3b8"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Repeater {
                model: root.importSectionItems
                delegate: CheckBox {
                    enabled: modelData.available === true
                    text: modelData.label + (modelData.available ? "" : " (not in file)")
                    checked: modelData.available === true && root.pendingImportSections.indexOf(modelData.id) !== -1
                    onToggled: {
                        var arr = root.pendingImportSections.slice();
                        var idx = arr.indexOf(modelData.id);
                        if (checked && idx === -1)
                            arr.push(modelData.id);
                        if (!checked && idx !== -1)
                            arr.splice(idx, 1);
                        root.pendingImportSections = arr;
                    }
                    contentItem: Text {
                        text: parent.text
                        color: parent.enabled ? "#e2e8f0" : "#64748b"
                        font.pixelSize: 12
                        leftPadding: parent.indicator.width + parent.spacing
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }

    FileDialog {
        id: exportJsonDialog
        title: "Export Configuration to JSON"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["JSON files (*.json)", "All files (*)"]
        onAccepted: root.setFeedback(playerController.exportConfigJsonSelected(selectedFile.toString(), root.pendingExportSections))
    }

    FileDialog {
        id: importJsonDialog
        title: "Import Configuration from JSON"
        fileMode: FileDialog.OpenFile
        nameFilters: ["JSON files (*.json)", "All files (*)"]
        onAccepted: {
            var url = selectedFile.toString();
            var items = playerController.inspectImportJsonSections(url);
            var selected = [];
            for (var i = 0; i < items.length; i++) {
                if (items[i].available === true)
                    selected.push(items[i].id);
            }
            root.pendingImportFileUrl = url;
            root.importSectionItems = items;
            root.pendingImportSections = selected;
            importSelectDialog.open();
        }
    }

    FileDialog {
        id: importCookiesDialog
        title: "Import YouTube cookies.txt (Netscape format)"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Cookie files (*.txt)", "All files (*)"]
        onAccepted: root.setFeedback(playerController.importCookiesFromFile(selectedFile.toString()))
    }

    // Left Sub-Navigation Panel inside Settings
    Rectangle {
        Layout.preferredWidth: 210
        Layout.fillHeight: true
        radius: 12
        color: "#0f172a"
        border.color: "#1e293b"
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Layout.bottomMargin: 6
                Text {
                    text: "⚙"
                    color: "#cbd5e1"
                    font.pixelSize: 16
                }
                Text {
                    text: "Settings"
                    color: "#f8fafc"
                    font.pixelSize: 16
                    font.bold: true
                }
            }

            Repeater {
                model: {
                    var items = [
                        {
                            id: "general",
                            label: "General",
                            icon: "🗄"
                        },
                        {
                            id: "services",
                            label: "Services",
                            icon: "🧩"
                        },
                        {
                            id: "youtube",
                            label: "YouTube",
                            icon: "▶"
                        }
                    ];
                    if (playerController.difmEnabled) {
                        items.push({
                            id: "difm",
                            label: "AudioAddict",
                            icon: "♪"
                        });
                    }
                    if (localAudioService.enabled) {
                        items.push({
                            id: "localaudio",
                            label: "Local Audio",
                            icon: "♫"
                        });
                    }
                    if (playerController.debugPageEnabled) {
                        items.push({
                            id: "debug",
                            label: "Debug",
                            icon: "🛠"
                        });
                    }
                    return items;
                }

                delegate: Rectangle {
                    objectName: "settingsNav_" + modelData.id
                    Layout.fillWidth: true
                    height: 38
                    radius: 8
                    property bool isActive: root.activeSection === modelData.id
                    color: isActive ? (modelData.id === "youtube" ? "#450a0a" : (modelData.id === "difm" ? "#0c4a6e" : (modelData.id === "localaudio" ? "#3b0764" : (modelData.id === "debug" ? "#0c4a6e" : "#1e3a8a")))) : (navMouse.containsMouse ? "#1e293b" : "transparent")
                    border.color: isActive ? (modelData.id === "youtube" ? "#ef4444" : (modelData.id === "difm" ? "#38bdf8" : (modelData.id === "localaudio" ? "#a78bfa" : (modelData.id === "debug" ? "#38bdf8" : "#3b82f6")))) : "transparent"
                    border.width: isActive ? 1 : 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10
                        Text {
                            text: modelData.icon
                            color: modelData.id === "youtube" ? "#f87171" : (modelData.id === "difm" ? "#38bdf8" : (modelData.id === "localaudio" ? "#a78bfa" : (parent.parent.isActive ? "#ffffff" : "#cbd5e1")))
                            font.pixelSize: 14
                        }
                        Text {
                            text: modelData.label
                            color: parent.parent.isActive ? "#ffffff" : "#cbd5e1"
                            font.pixelSize: 13
                            font.bold: parent.parent.isActive
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: navMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.activeSection = modelData.id
                    }
                }
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }

    // Right Content Panel for Selected Settings Subsection
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        radius: 12
        color: "#0f172a"
        border.color: "#1e293b"
        border.width: 1

        ScrollView {
            anchors.fill: parent
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: Math.min(parent.width - 48, 760)
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 18

                Item {
                    height: 12
                }

                // ============ GENERAL SETTINGS PAGE ============
                ColumnLayout {
                    visible: root.activeSection === "general"
                    Layout.fillWidth: true
                    spacing: 18

                    ColumnLayout {
                        spacing: 2
                        Text {
                            text: "General Settings"
                            color: "#f8fafc"
                            font.pixelSize: 20
                            font.bold: true
                        }
                        Text {
                            text: "SQLite database path, Test Mode, and JSON backup/restore"
                            color: "#94a3b8"
                            font.pixelSize: 12
                        }
                    }

                    // Database Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: dbCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: playerController.isTestMode ? "#ca8a04" : "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: dbCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "SQLite Database"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                    Layout.fillWidth: true
                                }
                                Rectangle {
                                    visible: playerController.isTestMode
                                    height: 22
                                    radius: 11
                                    color: "#422006"
                                    border.color: "#eab308"
                                    border.width: 1
                                    implicitWidth: tmBadge.implicitWidth + 16
                                    Text {
                                        id: tmBadge
                                        anchors.centerIn: parent
                                        text: "TEST MODE"
                                        color: "#facc15"
                                        font.pixelSize: 10
                                        font.bold: true
                                    }
                                }
                            }

                            Text {
                                text: "Active Path:"
                                color: "#94a3b8"
                                font.pixelSize: 11
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 36
                                radius: 6
                                color: "#020617"
                                border.color: "#334155"
                                border.width: 1
                                Text {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    text: playerController.databasePath
                                    color: "#e2e8f0"
                                    font.pixelSize: 12
                                    font.family: "Monospace"
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideMiddle
                                }
                            }

                            RowLayout {
                                spacing: 10
                                Button {
                                    text: "Load DB..."
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#3b82f6" : "#2563eb"
                                        border.color: "#60a5fa"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#ffffff"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: loadDbDialog.open()
                                }
                                Button {
                                    text: "Move / Save DB As..."
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "#1e293b"
                                        border.color: "#475569"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#e2e8f0"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: saveDbDialog.open()
                                }
                            }

                            Text {
                                text: "Loading a database saves its path to ~/.config/SckdIn/device.json so it opens automatically next launch. Local playback progress is retained for the last 1000 videos."
                                color: "#64748b"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }

                    // Test Mode Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: tmCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: tmCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Text {
                                text: "Test Mode"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Text {
                                text: "Use a temporary empty database for testing without affecting your real database or saved config path. You can also launch with --test-mode."
                                color: "#94a3b8"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Button {
                                text: playerController.isTestMode ? "Exit Test Mode (Restore Saved DB)" : "Enter Test Mode (Temporary Empty DB)"
                                implicitHeight: 34
                                leftPadding: 14
                                rightPadding: 14
                                background: Rectangle {
                                    color: playerController.isTestMode ? (parent.hovered ? "#854d0e" : "#422006") : (parent.hovered ? "#334155" : "#1e293b")
                                    border.color: playerController.isTestMode ? "#eab308" : "#475569"
                                    border.width: 1
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: playerController.isTestMode ? "#fde047" : "#e2e8f0"
                                    font.pixelSize: 12
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: root.setFeedback(playerController.setTestMode(!playerController.isTestMode))
                            }
                        }
                    }

                    // Debug Page Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: dbgOptRow.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            id: dbgOptRow
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Debug Page"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Show the diagnostics and live logs section inside Settings (disabled by default)."
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            Switch {
                                checked: playerController.debugPageEnabled
                                onToggled: {
                                    playerController.setDebugPageEnabled(checked);
                                    if (!checked && root.activeSection === "debug") {
                                        root.activeSection = "general";
                                    }
                                }
                            }
                        }
                    }

                    // Window Frame Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: nativeFrameRow.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            id: nativeFrameRow
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Use Native Window Frame"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Use the system title bar and square window edges instead of SckdIn's custom rounded frame."
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            Switch {
                                objectName: "useNativeWindowFrameSwitch"
                                checked: playerController.useNativeWindowFrame
                                onToggled: playerController.setUseNativeWindowFrame(checked)
                            }
                        }
                    }

                    // Log Level Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: logLevelRow.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            id: logLevelRow
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Log Level"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Choose verbosity for console diagnostics. Info is enabled by default; Trace is only available in Debug builds."
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            ComboBox {
                                Layout.preferredWidth: 160
                                model: isDebugBuild ? [
                                    {
                                        id: "off",
                                        label: "Off"
                                    },
                                    {
                                        id: "error",
                                        label: "Error"
                                    },
                                    {
                                        id: "warn",
                                        label: "Warn"
                                    },
                                    {
                                        id: "info",
                                        label: "Info (Default)"
                                    },
                                    {
                                        id: "debug",
                                        label: "Debug"
                                    },
                                    {
                                        id: "trace",
                                        label: "Trace (Debug)"
                                    }
                                ] : [
                                    {
                                        id: "off",
                                        label: "Off"
                                    },
                                    {
                                        id: "error",
                                        label: "Error"
                                    },
                                    {
                                        id: "warn",
                                        label: "Warn"
                                    },
                                    {
                                        id: "info",
                                        label: "Info (Default)"
                                    },
                                    {
                                        id: "debug",
                                        label: "Debug"
                                    }
                                ]
                                textRole: "label"
                                valueRole: "id"
                                currentIndex: {
                                    var cur = playerController.logLevel;
                                    for (var i = 0; i < model.length; i++) {
                                        if (model[i].id === cur)
                                            return i;
                                    }
                                    return 3;
                                }
                                onActivated: playerController.setLogLevel(currentValue)
                            }
                        }
                    }

                    // Player Bar Resource Monitor Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: resOptRow.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            id: resOptRow
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Resource Usage Monitor"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Show live app CPU, memory (RAM), and GPU usage on the player bar. Also toggleable by right-clicking the player bar."
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            Switch {
                                checked: resourceMonitor.enabled
                                onToggled: resourceMonitor.setEnabled(checked)
                            }
                        }
                    }

                    // Spectrum Visualizer Card (Linux only)
                    Rectangle {
                        visible: spectrumMonitor.supported
                        Layout.fillWidth: true
                        implicitHeight: specOptRow.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            id: specOptRow
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Spectrum Visualizer"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Show a live audio frequency spectrum in the player bar (Linux only via PulseAudio/PipeWire monitor)."
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            Switch {
                                checked: spectrumMonitor.enabled
                                onToggled: spectrumMonitor.setEnabled(checked)
                            }
                        }
                    }

                    // JSON Backup Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: jsonCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: jsonCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Text {
                                text: "Backup & Restore (JSON)"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Text {
                                text: "Export or import followed channels, sort order, tags, exclude flags, and favourite videos."
                                color: "#94a3b8"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                spacing: 10
                                Button {
                                    text: "Export JSON..."
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "#1e293b"
                                        border.color: "#475569"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#e2e8f0"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: exportSelectDialog.open()
                                }
                                Button {
                                    text: "Import JSON..."
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "#1e293b"
                                        border.color: "#475569"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#e2e8f0"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: importJsonDialog.open()
                                }
                            }
                        }
                    }
                }

                // ============ SUPPORTED SERVICES PAGE ============
                ColumnLayout {
                    visible: root.activeSection === "services"
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        spacing: 2
                        Text {
                            text: "Services"
                            color: "#f8fafc"
                            font.pixelSize: 20
                            font.bold: true
                        }
                        Text {
                            text: "Enable, disable, configure, and drag-and-drop cards to reorder services in the sidebar"
                            color: "#94a3b8"
                            font.pixelSize: 12
                        }
                    }

                    // Unified drag-and-drop reorderable individual service cards
                    ColumnLayout {
                        id: serviceCardsList
                        Layout.fillWidth: true
                        spacing: 10
                        property int draggingIndex: -1
                        property int dropTargetIndex: -1

                        Repeater {
                            model: serviceRegistry.allExportedServices

                            delegate: Rectangle {
                                id: svcCard
                                required property var modelData
                                required property int index
                                readonly property string sid: modelData.id || ""
                                readonly property string gid: modelData.groupId || ""
                                readonly property string stKey: modelData.key || ""
                                readonly property bool svcEnabled: modelData.enabled === true
                                readonly property color accentCol: modelData.accentColor || "#38bdf8"
                                readonly property bool isDragging: serviceCardsList.draggingIndex === index
                                readonly property bool isDropTarget: serviceCardsList.dropTargetIndex === index && serviceCardsList.draggingIndex !== -1 && serviceCardsList.draggingIndex !== index

                                Layout.fillWidth: true
                                implicitHeight: svcCardRow.implicitHeight + 28
                                radius: 10
                                color: isDragging ? "#1e293b" : "#111827"
                                border.color: isDropTarget ? "#38bdf8" : (isDragging ? accentCol : "#1e293b")
                                border.width: isDropTarget ? 2 : 1
                                opacity: isDragging ? 0.8 : 1.0

                                RowLayout {
                                    id: svcCardRow
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 12

                                    // Drag handle
                                    Text {
                                        text: "⋮⋮"
                                        color: dragHandleArea.containsMouse || svcCard.isDragging ? "#e2e8f0" : "#64748b"
                                        font.pixelSize: 16
                                        font.bold: true
                                        Layout.preferredWidth: 18
                                        horizontalAlignment: Text.AlignHCenter

                                        MouseArea {
                                            id: dragHandleArea
                                            anchors.fill: parent
                                            anchors.margins: -6
                                            hoverEnabled: true
                                            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                                            onPressed: {
                                                serviceCardsList.draggingIndex = svcCard.index;
                                                serviceCardsList.dropTargetIndex = svcCard.index;
                                            }
                                            onPositionChanged: function (mouse) {
                                                if (serviceCardsList.draggingIndex === -1)
                                                    return;
                                                var p = dragHandleArea.mapToItem(serviceCardsList, mouse.x, mouse.y);
                                                var target = serviceCardsList.draggingIndex;
                                                for (var i = 0; i < serviceCardsList.children.length; i++) {
                                                    var ch = serviceCardsList.children[i];
                                                    if (ch && ch.sid !== undefined) {
                                                        if (p.y >= ch.y && p.y <= ch.y + ch.height) {
                                                            target = ch.index;
                                                            break;
                                                        }
                                                    }
                                                }
                                                serviceCardsList.dropTargetIndex = target;
                                            }
                                            onReleased: {
                                                var fromIdx = serviceCardsList.draggingIndex;
                                                var toIdx = serviceCardsList.dropTargetIndex;
                                                serviceCardsList.draggingIndex = -1;
                                                serviceCardsList.dropTargetIndex = -1;
                                                if (fromIdx >= 0 && toIdx >= 0 && fromIdx !== toIdx) {
                                                    serviceRegistry.moveExportedService(fromIdx, toIdx);
                                                }
                                            }
                                            onCanceled: {
                                                serviceCardsList.draggingIndex = -1;
                                                serviceCardsList.dropTargetIndex = -1;
                                            }
                                        }
                                    }

                                    // Service icon
                                    Rectangle {
                                        Layout.preferredWidth: 42
                                        Layout.preferredHeight: 42
                                        radius: 10
                                        opacity: svcCard.svcEnabled ? 1.0 : 0.45
                                        color: svcCard.gid === "youtube" ? "#450a0a" : (svcCard.gid === "localaudio" ? "#3b0764" : (svcCard.gid === "audioaddict" ? "#0b3a66" : (svcCard.gid === "radio" ? "#78350f" : "#064e3b")))
                                        border.color: svcCard.svcEnabled ? svcCard.accentCol : "#334155"
                                        border.width: 1
                                        clip: true

                                        Image {
                                            id: aaIconImg
                                            anchors.fill: parent
                                            anchors.margins: 4
                                            source: (svcCard.gid === "audioaddict" && (svcCard.modelData.iconUrl || "").length > 0) ? svcCard.modelData.iconUrl : ""
                                            fillMode: Image.PreserveAspectFit
                                            visible: svcCard.gid === "audioaddict" && status === Image.Ready
                                        }
                                        SvgIcon {
                                            anchors.centerIn: parent
                                            visible: svcCard.gid !== "audioaddict"
                                            iconName: svcCard.gid === "youtube" ? "youtube-play" : (svcCard.gid === "localaudio" ? "local-audio" : (svcCard.gid === "radio" ? "somafm" : "podcasts"))
                                            iconSize: 20
                                        }
                                        Text {
                                            anchors.centerIn: parent
                                            visible: svcCard.gid === "audioaddict" && aaIconImg.status !== Image.Ready
                                            text: "♪"
                                            color: "#7dd3fc"
                                            font.pixelSize: 18
                                            font.bold: true
                                        }
                                    }

                                    // Title & description
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        opacity: svcCard.svcEnabled ? 1.0 : 0.45
                                        spacing: 2
                                        Text {
                                            text: svcCard.modelData.name || svcCard.sid
                                            color: "#f8fafc"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }
                                        Text {
                                            text: (svcCard.gid === "audioaddict" ? "AudioAddict • " : "") + (svcCard.modelData.description || "")
                                            color: "#94a3b8"
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                            Layout.fillWidth: true
                                        }
                                    }

                                    // Enable checkbox
                                    CheckBox {
                                        checked: svcCard.svcEnabled
                                        text: ""
                                        onToggled: serviceRegistry.setExportedServiceEnabled(svcCard.sid, checked)
                                    }

                                    // Configure button (where applicable)
                                    Button {
                                        visible: svcCard.gid === "youtube" || svcCard.gid === "audioaddict" || svcCard.gid === "localaudio"
                                        text: "Configure →"
                                        implicitHeight: 32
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
                                            font.pixelSize: 12
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        onClicked: root.activeSection = (svcCard.gid === "audioaddict" ? "difm" : svcCard.gid)
                                    }
                                }
                            }
                        }
                    }
                }

                // ============ YOUTUBE SETTINGS PAGE ============
                ColumnLayout {
                    visible: root.activeSection === "youtube"
                    Layout.fillWidth: true
                    spacing: 18

                    ColumnLayout {
                        spacing: 2
                        Text {
                            text: "YouTube Settings"
                            color: "#f8fafc"
                            font.pixelSize: 20
                            font.bold: true
                        }
                        Text {
                            text: "Account session for progress sync and browser history FC discovery"
                            color: "#94a3b8"
                            font.pixelSize: 12
                        }
                    }

                    // YouTube Account Login Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: ytAccCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: ytAccCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Text {
                                text: "YouTube Account"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }

                            Text {
                                text: playerController.isSignedIn ? "Signed in via imported YouTube cookies. Saved locally for subscriptions, progress checks, and yt-dlp." : "Sign in using your system default browser, then click \"Import from Browser\" (uses yt-dlp) or import a Netscape cookies.txt file."
                                color: "#94a3b8"
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 10
                                Button {
                                    visible: !playerController.isSignedIn
                                    text: "Sign in in Browser"
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#3b82f6" : "#2563eb"
                                        border.color: "#60a5fa"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#ffffff"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        playerController.openBrowserLogin();
                                        root.setFeedback("Opened YouTube login in your default browser. After signing in, click \"Import from Browser\".");
                                    }
                                }

                                Button {
                                    visible: !playerController.isSignedIn
                                    text: "Import from Browser"
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#334155" : "#1e293b"
                                        border.color: "#475569"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#ecfdf5"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: root.setFeedback(playerController.importCookiesFromBrowser(""))
                                }

                                Button {
                                    visible: !playerController.isSignedIn
                                    text: "Import cookies.txt"
                                    implicitHeight: 34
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
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: importCookiesDialog.open()
                                }

                                Rectangle {
                                    visible: playerController.isSignedIn
                                    height: 30
                                    radius: 15
                                    color: "#064e3b"
                                    border.color: "#10b981"
                                    border.width: 1
                                    implicitWidth: siRow.implicitWidth + 20
                                    RowLayout {
                                        id: siRow
                                        anchors.centerIn: parent
                                        spacing: 6
                                        Text {
                                            text: "✓"
                                            color: "#6ee7b7"
                                            font.bold: true
                                        }
                                        Text {
                                            text: "Signed In"
                                            color: "#6ee7b7"
                                            font.pixelSize: 12
                                            font.bold: true
                                        }
                                    }
                                }

                                Button {
                                    visible: playerController.isSignedIn
                                    text: "Sign Out"
                                    implicitHeight: 32
                                    leftPadding: 12
                                    rightPadding: 12
                                    background: Rectangle {
                                        color: parent.hovered ? "#991b1b" : "#7f1d1d"
                                        border.color: "#ef4444"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#fca5a5"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: playerController.signOut()
                                }
                            }
                        }
                    }

                    // yt-dlp Updater Card (works in dev, Flatpak, and AppImage via writable AppDataLocation)
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: ytdlpCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: ytdlpCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Text {
                                text: "yt-dlp Engine"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }

                            Text {
                                text: "Active version: " + (playerController.ytdlpVersion || "checking...") + (playerController.ytdlpPath.length > 0 ? "  (" + playerController.ytdlpPath + ")" : "")
                                color: "#94a3b8"
                                font.pixelSize: 12
                                wrapMode: Text.WrapAnywhere
                                Layout.fillWidth: true
                            }

                            Text {
                                text: "Updates download to your writable app data directory so it works reliably on dev builds, Flatpak, and AppImage."
                                color: "#64748b"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            Button {
                                enabled: !playerController.ytdlpUpdating
                                text: playerController.ytdlpUpdating ? "Updating yt-dlp..." : "Check / Update yt-dlp"
                                implicitHeight: 34
                                leftPadding: 14
                                rightPadding: 14
                                background: Rectangle {
                                    color: parent.enabled ? (parent.hovered ? "#3b82f6" : "#2563eb") : "#1e293b"
                                    border.color: parent.enabled ? "#60a5fa" : "#334155"
                                    border.width: 1
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: parent.enabled ? "#ffffff" : "#64748b"
                                    font.pixelSize: 12
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    playerController.checkAndUpdateYtdlp(false);
                                    root.setFeedback("Checking GitHub for the latest yt-dlp release...");
                                }
                            }
                        }
                    }

                    // Playback Jump Step Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: seekCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: seekCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Text {
                                text: "Player Seek Step"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }

                            RowLayout {
                                spacing: 10
                                Text {
                                    text: "Jump forward / backward step (seconds):"
                                    color: "#cbd5e1"
                                    font.pixelSize: 12
                                }
                                SpinBox {
                                    from: 1
                                    to: 300
                                    value: playerController.seekStepSeconds
                                    onValueModified: playerController.setSeekStepSeconds(value)
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Text {
                                    text: "Default video quality:"
                                    color: "#cbd5e1"
                                    font.pixelSize: 12
                                }
                                ComboBox {
                                    id: maxQualityCombo
                                    implicitWidth: 190
                                    model: [
                                        {
                                            id: "auto",
                                            label: "Auto (No Limit)"
                                        },
                                        {
                                            id: "hd2160",
                                            label: "2160p (4K)"
                                        },
                                        {
                                            id: "hd1440",
                                            label: "1440p (2K)"
                                        },
                                        {
                                            id: "hd1080",
                                            label: "1080p HD"
                                        },
                                        {
                                            id: "hd720",
                                            label: "720p HD"
                                        },
                                        {
                                            id: "large",
                                            label: "480p"
                                        },
                                        {
                                            id: "medium",
                                            label: "360p"
                                        },
                                        {
                                            id: "small",
                                            label: "240p"
                                        }
                                    ]
                                    textRole: "label"
                                    valueRole: "id"
                                    currentIndex: {
                                        var q = playerController.maxVideoQuality;
                                        for (var i = 0; i < model.length; i++) {
                                            if (model[i].id === q)
                                                return i;
                                        }
                                        return 0;
                                    }
                                    onActivated: playerController.setMaxVideoQuality(currentValue)
                                }
                            }
                        }
                    }

                    // Recent Videos Window (Days) Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: latestDaysRow.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            id: latestDaysRow
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Recent Videos Window (Days)"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Number of previous days to load by default in Latest Videos (1–30). Clicking More reveals 2 additional days."
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            SpinBox {
                                from: 1
                                to: 30
                                value: playerController.latestVideosDays
                                editable: true
                                onValueModified: playerController.setLatestVideosDays(value)
                            }
                        }
                    }

                    // YouTube Spectrum Visualizer Override (Linux only)
                    Rectangle {
                        visible: spectrumMonitor.supported
                        Layout.fillWidth: true
                        implicitHeight: ytSpecRow.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        RowLayout {
                            id: ytSpecRow
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Spectrum Visualizer (YouTube)"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Override whether the player bar spectrum shows during YouTube playback. Requires the global Spectrum Visualizer switch to be on."
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            Switch {
                                enabled: spectrumMonitor.enabled
                                checked: spectrumMonitor.youtubeEnabled
                                onToggled: spectrumMonitor.setYoutubeEnabled(checked)
                            }
                        }
                    }

                    // Browser History FC Discovery Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: histCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: histCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            Text {
                                text: "Add Followed Channels from Browser History & Bookmarks"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            Text {
                                text: "Scans a temporary read-only copy of your Firefox and/or Chrome/Chromium/Brave/Edge history (for the selected number of days) and bookmarks to discover YouTube channels."
                                color: "#94a3b8"
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: "History window:"
                                    color: "#cbd5e1"
                                    font.pixelSize: 12
                                }

                                ComboBox {
                                    id: historyDaysCombo
                                    implicitWidth: 118
                                    implicitHeight: 32
                                    model: [
                                        {
                                            days: 7,
                                            label: "Last 7 days"
                                        },
                                        {
                                            days: 14,
                                            label: "Last 14 days"
                                        },
                                        {
                                            days: 30,
                                            label: "Last 30 days"
                                        },
                                        {
                                            days: 60,
                                            label: "Last 60 days"
                                        },
                                        {
                                            days: 90,
                                            label: "Last 90 days"
                                        },
                                        {
                                            days: 180,
                                            label: "Last 6 months"
                                        },
                                        {
                                            days: 365,
                                            label: "Last 1 year"
                                        }
                                    ]
                                    textRole: "label"
                                    valueRole: "days"
                                    currentIndex: 2
                                    background: Rectangle {
                                        color: "#1e293b"
                                        border.color: "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: TextInput {
                                        leftPadding: 10
                                        rightPadding: 24
                                        text: historyDaysCombo.displayText
                                        color: "#e2e8f0"
                                        font.pixelSize: 12
                                        verticalAlignment: TextInput.AlignVCenter
                                        readOnly: true
                                        enabled: false
                                        selectByMouse: false
                                        clip: true
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Button {
                                    text: playerController.browserHistoryLoading ? "Scanning..." : "Scan Firefox & Chrome"
                                    enabled: !playerController.browserHistoryLoading
                                    implicitHeight: 34
                                    leftPadding: 12
                                    rightPadding: 12
                                    background: Rectangle {
                                        color: parent.enabled ? (parent.hovered ? "#3b82f6" : "#2563eb") : "#1e293b"
                                        border.color: parent.enabled ? "#60a5fa" : "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#ffffff" : "#64748b"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: playerController.scanBrowserHistory("all", historyDaysCombo.currentValue)
                                }

                                Button {
                                    text: "Firefox Only"
                                    enabled: !playerController.browserHistoryLoading
                                    implicitHeight: 34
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
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: playerController.scanBrowserHistory("firefox", historyDaysCombo.currentValue)
                                }

                                Button {
                                    text: "Chrome Only"
                                    enabled: !playerController.browserHistoryLoading
                                    implicitHeight: 34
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
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: playerController.scanBrowserHistory("chrome", historyDaysCombo.currentValue)
                                }

                                Item {
                                    Layout.fillWidth: true
                                }

                                Button {
                                    visible: playerController.browserHistoryResults.length > 0
                                    text: "Follow All New"
                                    implicitHeight: 32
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
                                        color: "#ecfdf5"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        var list = playerController.browserHistoryResults;
                                        for (var i = 0; i < list.length; i++) {
                                            if (list[i].isFollowed !== true) {
                                                playerController.followChannel(list[i]);
                                            }
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: playerController.browserHistoryStatus.length > 0
                                text: playerController.browserHistoryStatus
                                color: playerController.browserHistoryLoading ? "#38bdf8" : "#94a3b8"
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                visible: playerController.browserHistoryResults.length > 0

                                Repeater {
                                    model: playerController.browserHistoryResults
                                    delegate: Rectangle {
                                        Layout.fillWidth: true
                                        height: 46
                                        radius: 8
                                        color: "#0f172a"
                                        border.color: "#1e293b"
                                        border.width: 1

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 10
                                            spacing: 10

                                            Rectangle {
                                                width: 30
                                                height: 30
                                                radius: 15
                                                color: "#334155"
                                                clip: true
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: modelData.title ? modelData.title.charAt(0).toUpperCase() : "?"
                                                    color: "#f8fafc"
                                                    font.bold: true
                                                    font.pixelSize: 12
                                                    visible: hAvatar.status !== Image.Ready
                                                }
                                                Image {
                                                    id: hAvatar
                                                    anchors.fill: parent
                                                    source: modelData.avatar || ""
                                                    fillMode: Image.PreserveAspectCrop
                                                    asynchronous: true
                                                }
                                            }

                                            Text {
                                                text: modelData.title || modelData.id
                                                color: "#f8fafc"
                                                font.pixelSize: 12
                                                font.bold: true
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }

                                            Button {
                                                property bool followed: modelData.isFollowed === true
                                                text: followed ? "Followed ✓" : "+ Follow"
                                                enabled: !followed
                                                implicitHeight: 26
                                                leftPadding: 10
                                                rightPadding: 10
                                                background: Rectangle {
                                                    color: parent.followed ? "#065f46" : (parent.hovered ? "#3b82f6" : "#2563eb")
                                                    border.color: parent.followed ? "#10b981" : "#60a5fa"
                                                    border.width: 1
                                                    radius: 6
                                                }
                                                contentItem: Text {
                                                    text: parent.text
                                                    color: "#f8fafc"
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                                onClicked: playerController.followChannel(modelData)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ============ DI.FM SETTINGS PAGE (only shown when DI.FM is enabled) ============
                ColumnLayout {
                    visible: root.activeSection === "difm" && playerController.difmEnabled
                    Layout.fillWidth: true
                    spacing: 18

                    ColumnLayout {
                        spacing: 2
                        Text {
                            text: "AudioAddict Settings"
                            color: "#f8fafc"
                            font.pixelSize: 20
                            font.bold: true
                        }
                        Text {
                            text: "Configure your AudioAddict Listen Key for DI.fm, RadioTunes, JazzRadio, ROCKRADIO.COM, Classical Radio, and Zen Radio"
                            color: "#94a3b8"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: difmCfgCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: difmCfgCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            Text {
                                text: "Listen Key"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }

                            Text {
                                text: "Find your personal 32-character Listen Key at https://www.di.fm/settings. Used to authenticate direct Icecast streams."
                                color: "#94a3b8"
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                TextField {
                                    id: settingsDifmKeyField
                                    Layout.fillWidth: true
                                    text: audioAddictService.listenKey
                                    echoMode: settingsShowDifmKey.checked ? TextInput.Normal : TextInput.Password
                                    placeholderText: "Paste your AudioAddict listen key"
                                    color: "#f8fafc"
                                    placeholderTextColor: "#64748b"
                                    font.pixelSize: 12
                                    font.family: "Monospace"
                                    background: Rectangle {
                                        color: "#1e293b"
                                        border.color: settingsDifmKeyField.activeFocus ? "#38bdf8" : "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                }
                                Button {
                                    id: settingsShowDifmKey
                                    checkable: true
                                    text: checked ? "Hide" : "Show"
                                    implicitHeight: 34
                                    leftPadding: 10
                                    rightPadding: 10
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
                                }
                                Button {
                                    text: "Save Key"
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#3b82f6" : "#2563eb"
                                        border.color: "#60a5fa"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#ffffff"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        audioAddictService.setListenKey(settingsDifmKeyField.text);
                                        root.setFeedback("AudioAddict Listen Key saved.");
                                    }
                                }
                                Button {
                                    visible: audioAddictService.hasListenKey
                                    text: "Remove Key"
                                    implicitHeight: 34
                                    leftPadding: 12
                                    rightPadding: 12
                                    background: Rectangle {
                                        color: parent.hovered ? "#991b1b" : "#7f1d1d"
                                        border.color: "#ef4444"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#fca5a5"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        audioAddictService.setListenKey("");
                                        settingsDifmKeyField.text = "";
                                        root.setFeedback("AudioAddict Listen Key removed.");
                                    }
                                }
                            }
                        }
                    }

                    // AudioAddict Thumbnail Cache Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: aaCacheCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: aaCacheCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Text {
                                text: "Thumbnail Cache"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }

                            Text {
                                text: "AudioAddict channel thumbnails are cached permanently in memory and on disk so they don't need to be re-downloaded. Clear the cache to force fresh downloads."
                                color: "#94a3b8"
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            Button {
                                text: "Invalidate AA Thumbnail Cache"
                                implicitHeight: 34
                                leftPadding: 14
                                rightPadding: 14
                                background: Rectangle {
                                    color: parent.hovered ? "#991b1b" : "#7f1d1d"
                                    border.color: "#ef4444"
                                    border.width: 1
                                    radius: 6
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: "#fca5a5"
                                    font.pixelSize: 12
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    var removed = thumbnailCache.clearAudioAddictCache();
                                    root.setFeedback("Cleared AudioAddict thumbnail cache (" + removed + " disk file(s) removed).");
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: false
                        Layout.fillWidth: true
                        implicitHeight: 0
                    }
                }

                // ============ LOCAL AUDIO SETTINGS PAGE ============
                ColumnLayout {
                    visible: root.activeSection === "localaudio"
                    Layout.fillWidth: true
                    spacing: 18

                    FolderDialog {
                        id: localAudioFolderDialog
                        title: "Add Music Directory"
                        onAccepted: {
                            localAudioService.addDirectory(selectedFolder.toString());
                            root.setFeedback("Queued directory for background scanning.");
                        }
                    }

                    ColumnLayout {
                        spacing: 2
                        Text {
                            text: "Local Audio Settings"
                            color: "#f8fafc"
                            font.pixelSize: 20
                            font.bold: true
                        }
                        Text {
                            text: "Manage music directories to scan recursively for audio files and TagLib metadata."
                            color: "#94a3b8"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: laDirsCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: laDirsCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Text {
                                    text: "Saved Directories (" + localAudioService.savedDirectories.length + ")"
                                    color: "#f8fafc"
                                    font.pixelSize: 14
                                    font.bold: true
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: localAudioService.totalTrackCount + " tracks indexed"
                                    color: "#c4b5fd"
                                    font.pixelSize: 12
                                }
                            }

                            RowLayout {
                                spacing: 10
                                Button {
                                    text: localAudioService.scanning ? "Queue Directory..." : "Add Directory..."
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.enabled ? (parent.hovered ? "#3b82f6" : "#2563eb") : "#1e293b"
                                        border.color: parent.enabled ? "#60a5fa" : "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#ffffff" : "#64748b"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: localAudioFolderDialog.open()
                                }

                                Button {
                                    text: "Rescan All"
                                    enabled: localAudioService.savedDirectories.length > 0
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.enabled ? (parent.hovered ? "#334155" : "#1e293b") : "#0f172a"
                                        border.color: "#475569"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#e2e8f0" : "#64748b"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        localAudioService.rescanAllDirectories();
                                        root.setFeedback("Queued all saved Local Audio directories for rescan.");
                                    }
                                }

                                Button {
                                    text: localAudioService.optimizing ? "Optimizing..." : "Optimize Database"
                                    enabled: !localAudioService.optimizing && !localAudioService.scanning && localAudioService.totalTrackCount > 0
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.enabled ? (parent.hovered ? "#334155" : "#1e293b") : "#0f172a"
                                        border.color: parent.enabled ? "#475569" : "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#e2e8f0" : "#64748b"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: localAudioService.optimizeDatabase()
                                }

                                Button {
                                    text: localAudioService.fetchingArt ? "Stop Art Fetch" : "Fetch Missing Art"
                                    enabled: localAudioService.totalTrackCount > 0
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: localAudioService.fetchingArt ? (parent.hovered ? "#991b1b" : "#7f1d1d") : (parent.enabled ? (parent.hovered ? "#334155" : "#1e293b") : "#0f172a")
                                        border.color: localAudioService.fetchingArt ? "#ef4444" : (parent.enabled ? "#475569" : "#334155")
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: localAudioService.fetchingArt ? "#fecaca" : (parent.enabled ? "#e2e8f0" : "#64748b")
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        if (localAudioService.fetchingArt) {
                                            localAudioService.stopFetchAllMissingArt();
                                        } else {
                                            localAudioService.startFetchAllMissingArt();
                                        }
                                    }
                                }

                                Item {
                                    Layout.fillWidth: true
                                }

                                Button {
                                    text: "Reset All Progress"
                                    enabled: localAudioService.totalTrackCount > 0
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.enabled ? (parent.hovered ? "#334155" : "#1e293b") : "#0f172a"
                                        border.color: parent.enabled ? "#475569" : "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#e2e8f0" : "#64748b"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        localAudioService.resetAllTrackProgress();
                                        root.setFeedback("Reset saved playback progress for all Local Audio tracks.");
                                    }
                                }

                                Button {
                                    text: "Remove All Tracks"
                                    enabled: localAudioService.totalTrackCount > 0 || localAudioService.savedDirectories.length > 0 || localAudioService.scanning
                                    implicitHeight: 34
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.enabled ? (parent.hovered ? "#991b1b" : "#7f1d1d") : "#0f172a"
                                        border.color: parent.enabled ? "#ef4444" : "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#fecaca" : "#64748b"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        localAudioService.clearAllTracks();
                                        root.setFeedback("Removed all Local Audio tracks and saved directories.");
                                    }
                                }
                            }

                            Rectangle {
                                visible: localAudioService.artFetchStatus.length > 0
                                Layout.fillWidth: true
                                implicitHeight: artFetchCol.implicitHeight + 14
                                radius: 8
                                color: "#0b1220"
                                border.color: "#4338ca"
                                border.width: 1

                                ColumnLayout {
                                    id: artFetchCol
                                    anchors.fill: parent
                                    anchors.margins: 7
                                    spacing: 4

                                    Text {
                                        text: localAudioService.artFetchStatus
                                        color: "#c7d2fe"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    ProgressBar {
                                        visible: localAudioService.fetchingArt && localAudioService.artFetchTotal > 0
                                        Layout.fillWidth: true
                                        from: 0
                                        to: Math.max(1, localAudioService.artFetchTotal)
                                        value: localAudioService.artFetchCurrent
                                    }
                                }
                            }

                            Rectangle {
                                visible: localAudioService.optimizeSummary.length > 0
                                Layout.fillWidth: true
                                implicitHeight: optCol.implicitHeight + 16
                                radius: 8
                                color: "#0b1220"
                                border.color: "#115e59"
                                border.width: 1

                                ColumnLayout {
                                    id: optCol
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 6

                                    Text {
                                        text: localAudioService.optimizeSummary
                                        color: "#99f6e4"
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }

                                    RowLayout {
                                        visible: localAudioService.duplicateGroups.length > 0
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Text {
                                            text: "Exact Duplicate Groups (" + localAudioService.duplicateGroups.length + "):"
                                            color: "#e2e8f0"
                                            font.pixelSize: 11
                                            font.bold: true
                                            Layout.fillWidth: true
                                        }

                                        Button {
                                            text: "Remove All Extras from DB"
                                            implicitHeight: 24
                                            leftPadding: 10
                                            rightPadding: 10
                                            background: Rectangle {
                                                color: parent.hovered ? "#991b1b" : "#7f1d1d"
                                                border.color: "#ef4444"
                                                border.width: 1
                                                radius: 5
                                            }
                                            contentItem: Text {
                                                text: parent.text
                                                color: "#fecaca"
                                                font.pixelSize: 10
                                                font.bold: true
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            onClicked: localAudioService.removeAllDuplicatesFromDb()
                                        }
                                    }

                                    Repeater {
                                        model: localAudioService.duplicateGroups
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            implicitHeight: dupGrpCol.implicitHeight + 12
                                            radius: 6
                                            color: "#0f172a"
                                            border.color: "#334155"
                                            border.width: 1

                                            ColumnLayout {
                                                id: dupGrpCol
                                                anchors.fill: parent
                                                anchors.margins: 6
                                                spacing: 3

                                                Text {
                                                    text: modelData.sizeMb + " MB ×" + modelData.paths.length
                                                    color: "#fbbf24"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                }

                                                Repeater {
                                                    model: modelData.paths
                                                    delegate: RowLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 6
                                                        Text {
                                                            text: modelData
                                                            color: "#cbd5e1"
                                                            font.pixelSize: 10
                                                            elide: Text.ElideMiddle
                                                            Layout.fillWidth: true
                                                        }
                                                        Button {
                                                            text: "Remove DB"
                                                            implicitHeight: 22
                                                            onClicked: localAudioService.removeDuplicateFromDb(modelData)
                                                        }
                                                        Button {
                                                            text: "Delete File"
                                                            implicitHeight: 22
                                                            onClicked: localAudioService.deleteDuplicateFile(modelData)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                visible: localAudioService.scanning
                                Layout.fillWidth: true
                                implicitHeight: laSettingsScanCol.implicitHeight + 16
                                radius: 8
                                color: "#1e1b4b"
                                border.color: "#7c3aed"
                                border.width: 1

                                ColumnLayout {
                                    id: laSettingsScanCol
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 4

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Text {
                                            text: "Scanning: " + (localAudioService.scanCurrentDir || "...")
                                            color: "#f5f3ff"
                                            font.pixelSize: 11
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
                                            implicitHeight: 5
                                            radius: 3
                                            color: "#0f172a"
                                        }
                                        contentItem: Item {
                                            implicitHeight: 5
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

                            Text {
                                visible: localAudioService.savedDirectories.length === 0
                                text: "No directories added yet. Click \"Add Directory...\" to load your music library."
                                color: "#64748b"
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            Repeater {
                                model: localAudioService.savedDirectories
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    height: 44
                                    radius: 8
                                    color: "#0b1220"
                                    border.color: "#1e293b"
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            text: "📁"
                                            font.pixelSize: 13
                                        }

                                        Text {
                                            text: modelData
                                            color: "#e2e8f0"
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                            Layout.fillWidth: true
                                        }

                                        Button {
                                            text: "Rescan"
                                            implicitHeight: 28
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
                                                color: "#e9d5ff"
                                                font.pixelSize: 11
                                                font.bold: true
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            onClicked: {
                                                localAudioService.rescanDirectory(modelData);
                                                root.setFeedback("Queued rescan for " + modelData);
                                            }
                                        }

                                        Button {
                                            text: "Remove"
                                            implicitHeight: 28
                                            leftPadding: 10
                                            rightPadding: 10
                                            background: Rectangle {
                                                color: parent.hovered ? "#991b1b" : "#7f1d1d"
                                                border.color: "#ef4444"
                                                border.width: 1
                                                radius: 6
                                            }
                                            contentItem: Text {
                                                text: parent.text
                                                color: "#fca5a5"
                                                font.pixelSize: 11
                                                font.bold: true
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            onClicked: {
                                                localAudioService.removeDirectory(modelData);
                                                root.setFeedback("Removed " + modelData);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Genre Mapping Editor Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: genreMapCol.implicitHeight + 32
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: genreMapCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Text {
                                text: "Genre Mapping Editor"
                                color: "#f8fafc"
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Text {
                                text: "Group narrow genres from track tags into broad genres. Add custom broad genres or remap any narrow genre below."
                                color: "#94a3b8"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            // Live rename progress banner
                            Rectangle {
                                visible: localAudioService.genreRenameStatus.length > 0
                                Layout.fillWidth: true
                                implicitHeight: genreRenameStatusTxt.implicitHeight + 12
                                radius: 6
                                color: localAudioService.genreRenaming ? "#422006" : "#0b1220"
                                border.color: localAudioService.genreRenaming ? "#f59e0b" : "#334155"
                                border.width: 1
                                Text {
                                    id: genreRenameStatusTxt
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    text: localAudioService.genreRenameStatus
                                    color: localAudioService.genreRenaming ? "#fde68a" : "#94a3b8"
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                            }

                            // Narrow & Broad Genre Filters
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                TextField {
                                    id: narrowGenreFilterInput
                                    Layout.fillWidth: true
                                    implicitHeight: 30
                                    placeholderText: "Filter narrow genres..."
                                    color: "#f8fafc"
                                    placeholderTextColor: "#64748b"
                                    rightPadding: narrowGenreFilterInput.text.length > 0 ? 28 : 8
                                    background: Rectangle {
                                        color: "#1e293b"
                                        border.color: narrowGenreFilterInput.activeFocus ? "#60a5fa" : "#334155"
                                        border.width: 1
                                        radius: 6
                                    }
                                    Button {
                                        visible: narrowGenreFilterInput.text.length > 0
                                        anchors.right: parent.right
                                        anchors.rightMargin: 4
                                        anchors.verticalCenter: parent.verticalCenter
                                        implicitWidth: 20
                                        implicitHeight: 20
                                        text: "×"
                                        background: Rectangle {
                                            color: "transparent"
                                        }
                                        contentItem: Text {
                                            text: "×"
                                            color: "#94a3b8"
                                            font.pixelSize: 12
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        onClicked: narrowGenreFilterInput.text = ""
                                    }
                                }
                                Text {
                                    text: "Broad:"
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                }
                                ComboBox {
                                    id: broadGenreFilterCombo
                                    implicitWidth: 160
                                    implicitHeight: 30
                                    model: ["All"].concat(localAudioService.allBroadGenreNames)
                                }
                            }

                            ListView {
                                Layout.fillWidth: true
                                property var filteredMappings: {
                                    var nf = narrowGenreFilterInput.text.trim().toLowerCase();
                                    var bf = broadGenreFilterCombo.currentText || "All";
                                    var src = localAudioService.genreMappings || [];
                                    var out = [];
                                    for (var i = 0; i < src.length; i++) {
                                        var row = src[i];
                                        if (nf.length > 0 && (row.narrowGenre || "").toLowerCase().indexOf(nf) === -1)
                                            continue;
                                        if (bf !== "All" && (row.broadGenre || "").toLowerCase() !== bf.toLowerCase())
                                            continue;
                                        out.push(row);
                                    }
                                    return out;
                                }
                                Layout.preferredHeight: Math.min(280, Math.max(40, filteredMappings.length * 38))
                                clip: true
                                spacing: 4
                                model: filteredMappings
                                ScrollBar.vertical: ScrollBar {
                                    policy: ScrollBar.AsNeeded
                                    width: 6
                                }
                                delegate: Rectangle {
                                    width: Math.max(0, ListView.view.width - 8)
                                    height: 34
                                    radius: 6
                                    color: "#0b1220"
                                    border.color: "#1e293b"
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 6
                                        spacing: 6

                                        Text {
                                            text: modelData.narrowGenre || ""
                                            color: "#e2e8f0"
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        Button {
                                            text: "✎"
                                            enabled: !localAudioService.genreRenaming
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            background: Rectangle {
                                                color: parent.hovered ? "#334155" : "#1e293b"
                                                border.color: "#475569"
                                                border.width: 1
                                                radius: 4
                                            }
                                            contentItem: Text {
                                                text: "✎"
                                                color: "#e2e8f0"
                                                font.pixelSize: 11
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            ToolTip.visible: hovered
                                            ToolTip.text: "Rename narrow genre (updates DB & file tags)"
                                            onClicked: {
                                                settingsRenameGenreDialog.targetNarrow = modelData.narrowGenre || "";
                                                settingsRenameGenreDialog.targetCount = modelData.count || 0;
                                                settingsRenameGenreInput.text = modelData.narrowGenre || "";
                                                settingsRenameGenreDialog.open();
                                            }
                                        }
                                        Text {
                                            text: (modelData.count || 0) + " track(s)"
                                            color: "#64748b"
                                            font.pixelSize: 10
                                        }
                                        ComboBox {
                                            implicitWidth: 170
                                            implicitHeight: 26
                                            editable: true
                                            model: localAudioService.allBroadGenreNames
                                            currentIndex: model.indexOf(modelData.broadGenre || "Unknown")
                                            editText: modelData.broadGenre || "Unknown"
                                            onActivated: {
                                                localAudioService.setGenreMapping(modelData.narrowGenre, currentText);
                                                root.setFeedback("Mapped '" + modelData.narrowGenre + "' to '" + currentText + "'.");
                                            }
                                            onAccepted: {
                                                var bg = editText.trim();
                                                if (bg.length > 0) {
                                                    localAudioService.addBroadGenre(bg);
                                                    localAudioService.setGenreMapping(modelData.narrowGenre, bg);
                                                    root.setFeedback("Mapped '" + modelData.narrowGenre + "' to '" + bg + "'.");
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Item {
                                    Layout.fillWidth: true
                                }
                                Button {
                                    text: "Add Broad Genre"
                                    implicitHeight: 32
                                    leftPadding: 14
                                    rightPadding: 14
                                    background: Rectangle {
                                        color: parent.hovered ? "#3b82f6" : "#2563eb"
                                        border.color: "#60a5fa"
                                        border.width: 1
                                        radius: 6
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#eff6ff"
                                        font.pixelSize: 12
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: settingsAddBroadGenreDialog.open()
                                }
                            }
                        }
                    }
                }

                // Add Broad Genre Dialog
                Dialog {
                    id: settingsAddBroadGenreDialog
                    modal: true
                    anchors.centerIn: Overlay.overlay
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
                        settingsAddBroadGenreInput.text = "";
                        settingsAddBroadGenreInput.forceActiveFocus();
                    }
                    onAccepted: {
                        var g = settingsAddBroadGenreInput.text.trim();
                        if (g.length > 0) {
                            localAudioService.addBroadGenre(g);
                            root.setFeedback("Added broad genre '" + g + "'.");
                        }
                    }
                    contentItem: TextField {
                        id: settingsAddBroadGenreInput
                        placeholderText: "Broad genre name..."
                        color: "#f8fafc"
                        placeholderTextColor: "#64748b"
                        background: Rectangle {
                            color: "#1e293b"
                            border.color: settingsAddBroadGenreInput.activeFocus ? "#60a5fa" : "#334155"
                            border.width: 1
                            radius: 6
                        }
                        onAccepted: settingsAddBroadGenreDialog.accept()
                    }
                }

                // Rename/Merge Narrow Genre Warning Dialog
                Dialog {
                    id: settingsRenameGenreDialog
                    modal: true
                    anchors.centerIn: Overlay.overlay
                    width: 420
                    title: "Rename/Merge Genre"
                    standardButtons: Dialog.Ok | Dialog.Cancel
                    property string targetNarrow: ""
                    property int targetCount: 0
                    property var filteredSuggestions: {
                        var q = (settingsRenameGenreInput.text || "").trim().toLowerCase();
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
                        settingsRenameGenreInput.selectAll();
                        settingsRenameGenreInput.forceActiveFocus();
                    }
                    onAccepted: {
                        var ng = settingsRenameGenreInput.text.trim();
                        if (targetNarrow.length > 0 && ng.length > 0 && ng !== targetNarrow) {
                            localAudioService.renameNarrowGenre(targetNarrow, ng);
                            root.setFeedback("Started renaming/merging '" + targetNarrow + "' into '" + ng + "'...");
                        }
                    }
                    contentItem: ColumnLayout {
                        spacing: 10
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: warnRenameTxt.implicitHeight + 14
                            radius: 6
                            color: "#422006"
                            border.color: "#f59e0b"
                            border.width: 1
                            Text {
                                id: warnRenameTxt
                                anchors.fill: parent
                                anchors.margins: 7
                                text: "⚠ Updating/merging this genre across " + settingsRenameGenreDialog.targetCount + " track file(s) and the database may take some time. Please do not quit the app during the update."
                                color: "#fde68a"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }
                        }
                        TextField {
                            id: settingsRenameGenreInput
                            Layout.fillWidth: true
                            placeholderText: "New or existing genre name..."
                            color: "#f8fafc"
                            placeholderTextColor: "#64748b"
                            background: Rectangle {
                                color: "#1e293b"
                                border.color: settingsRenameGenreInput.activeFocus ? "#60a5fa" : "#334155"
                                border.width: 1
                                radius: 6
                            }
                            onAccepted: settingsRenameGenreDialog.accept()
                        }
                        Rectangle {
                            visible: settingsRenameGenreDialog.filteredSuggestions.length > 0
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(150, settingsRenameGenreDialog.filteredSuggestions.length * 30 + 6)
                            radius: 6
                            color: "#0b1220"
                            border.color: "#334155"
                            border.width: 1
                            clip: true

                            ListView {
                                anchors.fill: parent
                                anchors.margins: 3
                                spacing: 2
                                model: settingsRenameGenreDialog.filteredSuggestions
                                ScrollBar.vertical: ScrollBar {
                                    policy: ScrollBar.AsNeeded
                                    width: 6
                                }
                                delegate: Rectangle {
                                    width: Math.max(0, ListView.view.width - 8)
                                    height: 28
                                    radius: 4
                                    color: setNgSugMouse.containsMouse ? "#1d4ed8" : "transparent"
                                    Text {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        text: modelData
                                        color: setNgSugMouse.containsMouse ? "#f8fafc" : "#cbd5e1"
                                        font.pixelSize: 12
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }
                                    MouseArea {
                                        id: setNgSugMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            var val = modelData;
                                            settingsRenameGenreInput.forceActiveFocus();
                                            settingsRenameGenreInput.text = val;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ============ DEBUG & DIAGNOSTICS SECTION ============
                DebugView {
                    visible: playerController.debugPageEnabled && root.activeSection === "debug"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(640, root.height - 64)
                }

                // Global feedback message
                Text {
                    visible: root.statusText.length > 0
                    text: root.statusText
                    color: root.statusIsError ? "#f87171" : "#34d399"
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Item {
                    height: 24
                }
            }
        }
    }
}
