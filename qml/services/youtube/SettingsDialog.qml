import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Dialog {
    id: dialog
    title: "Settings"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 520
    implicitHeight: 370
    standardButtons: Dialog.NoButton
    padding: 0

    property string statusText: ""
    property bool statusIsError: false

    onOpened: {
        dbPathField.text = playerController.databasePath;
        moveDbCheckBox.checked = true;
        statusText = "";
        statusIsError = false;
    }

    FileDialog {
        id: dbBrowseDialog
        title: "Select Followed Channels SQLite Database"
        fileMode: FileDialog.SaveFile
        nameFilters: ["SQLite databases (*.db *.sqlite *.sqlite3)", "All files (*)"]
        onAccepted: {
            var p = selectedFile.toString();
            if (p.indexOf("file://") === 0)
                p = p.substring(7);
            dbPathField.text = p;
        }
    }

    FileDialog {
        id: exportJsonDialog
        title: "Export Configuration to JSON"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["JSON files (*.json)", "All files (*)"]
        onAccepted: {
            var msg = playerController.exportConfigJson(selectedFile.toString());
            dialog.statusText = msg;
            dialog.statusIsError = msg.indexOf("Could not") === 0 || msg.indexOf("Invalid") === 0 || msg.indexOf("Failed") === 0;
        }
    }

    FileDialog {
        id: importJsonDialog
        title: "Import Configuration from JSON"
        fileMode: FileDialog.OpenFile
        nameFilters: ["JSON files (*.json)", "All files (*)"]
        onAccepted: {
            var msg = playerController.importConfigJson(selectedFile.toString());
            dialog.statusText = msg;
            dialog.statusIsError = msg.indexOf("Could not") === 0 || msg.indexOf("Invalid") === 0 || msg.indexOf("Failed") === 0;
        }
    }

    background: Rectangle {
        color: "#0f172a"
        border.color: "#334155"
        border.width: 1
        radius: 12
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Database & Configuration"
                color: "#f8fafc"
                font.pixelSize: 16
                font.bold: true
                Layout.fillWidth: true
            }
            Button {
                text: "✕"
                implicitWidth: 28
                implicitHeight: 28
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "transparent"
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: "#94a3b8"
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: dialog.close()
            }
        }

        // Database Path section
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "SQLite Database Path"
                color: "#cbd5e1"
                font.pixelSize: 12
                font.bold: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                TextField {
                    id: dbPathField
                    Layout.fillWidth: true
                    color: "#f8fafc"
                    placeholderText: "/path/to/followed_channels.db"
                    placeholderTextColor: "#64748b"
                    font.pixelSize: 12
                    background: Rectangle {
                        color: "#1e293b"
                        border.color: dbPathField.activeFocus ? "#3b82f6" : "#334155"
                        border.width: 1
                        radius: 6
                    }
                }

                Button {
                    text: "Browse..."
                    implicitHeight: 34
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
                        color: "#e2e8f0"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: dbBrowseDialog.open()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                CheckBox {
                    id: moveDbCheckBox
                    checked: true
                    text: "Move existing database to new location"
                    Layout.fillWidth: true
                    contentItem: Text {
                        leftPadding: moveDbCheckBox.indicator.width + moveDbCheckBox.spacing
                        text: moveDbCheckBox.text
                        color: "#cbd5e1"
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                    }
                    indicator: Rectangle {
                        implicitWidth: 16
                        implicitHeight: 16
                        x: moveDbCheckBox.leftPadding
                        y: parent.height / 2 - height / 2
                        radius: 4
                        color: moveDbCheckBox.checked ? "#3b82f6" : "#1e293b"
                        border.color: moveDbCheckBox.checked ? "#60a5fa" : "#475569"
                        border.width: 1
                        Text {
                            anchors.centerIn: parent
                            text: "✓"
                            color: "#ffffff"
                            font.pixelSize: 11
                            font.bold: true
                            visible: moveDbCheckBox.checked
                        }
                    }
                }

                Button {
                    text: "Apply Path"
                    implicitHeight: 32
                    leftPadding: 12
                    rightPadding: 12
                    enabled: dbPathField.text.trim().length > 0
                    background: Rectangle {
                        color: parent.enabled ? (parent.hovered ? "#2563eb" : "#3b82f6") : "#1e293b"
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
                        var msg = playerController.changeDatabasePath(dbPathField.text, moveDbCheckBox.checked);
                        dialog.statusText = msg;
                        dialog.statusIsError = msg.indexOf("Failed") === 0 || msg.indexOf("Could not") === 0 || msg.indexOf("Please") === 0;
                        dbPathField.text = playerController.databasePath;
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#1e293b"
        }

        // Export / Import JSON section
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "Backup & Restore (JSON)"
                color: "#cbd5e1"
                font.pixelSize: 12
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
                Layout.fillWidth: true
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
                    onClicked: exportJsonDialog.open()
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

        Text {
            visible: dialog.statusText.length > 0
            text: dialog.statusText
            color: dialog.statusIsError ? "#f87171" : "#34d399"
            font.pixelSize: 11
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Item {
            Layout.fillHeight: true
        }

        RowLayout {
            Layout.fillWidth: true
            Item {
                Layout.fillWidth: true
            }
            Button {
                text: "Close"
                implicitHeight: 32
                leftPadding: 16
                rightPadding: 16
                background: Rectangle {
                    color: parent.hovered ? "#334155" : "#1e293b"
                    radius: 6
                }
                contentItem: Text {
                    text: parent.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: dialog.close()
            }
        }
    }
}
