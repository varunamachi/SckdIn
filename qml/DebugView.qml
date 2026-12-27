import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#0f172a"
    radius: 12
    border.color: "#1e293b"
    border.width: 1

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 20

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Text {
                text: "🛠"
                font.pixelSize: 22
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "Debug & Diagnostics"
                    color: "#f8fafc"
                    font.pixelSize: 20
                    font.bold: true
                }
                Text {
                    text: "Receiver endpoints, database status, and live activity logs"
                    color: "#94a3b8"
                    font.pixelSize: 12
                }
            }
        }

        // Info Grid Card
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: infoGrid.implicitHeight + 28
            radius: 10
            color: "#111827"
            border.color: "#1e293b"
            border.width: 1

            GridLayout {
                id: infoGrid
                anchors.fill: parent
                anchors.margins: 14
                columns: 2
                columnSpacing: 18
                rowSpacing: 8

                Text {
                    text: "Device Name:"
                    color: "#64748b"
                    font.pixelSize: 12
                }
                Text {
                    text: playerController.deviceName
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    font.bold: true
                }

                Text {
                    text: "Local Endpoint:"
                    color: "#64748b"
                    font.pixelSize: 12
                }
                Text {
                    text: "http://" + playerController.localIp + ":" + playerController.dialPort + "/dd.xml"
                    color: "#38bdf8"
                    font.pixelSize: 12
                    font.family: "Monospace"
                }

                Text {
                    text: "Sender Status:"
                    color: "#64748b"
                    font.pixelSize: 12
                }
                Text {
                    text: playerController.senderConnected ? ("Connected: " + (playerController.senderName || "Mobile App")) : "Idle (listening for DIAL / Lounge)"
                    color: playerController.senderConnected ? "#34d399" : "#cbd5e1"
                    font.pixelSize: 12
                }

                Text {
                    text: "YouTube Account:"
                    color: "#64748b"
                    font.pixelSize: 12
                }
                Text {
                    text: playerController.isSignedIn ? "Signed In (progress sync active)" : "Signed Out"
                    color: playerController.isSignedIn ? "#34d399" : "#cbd5e1"
                    font.pixelSize: 12
                }

                Text {
                    text: "Database Mode:"
                    color: "#64748b"
                    font.pixelSize: 12
                }
                Text {
                    text: playerController.isTestMode ? "TEST MODE (temporary empty DB)" : "Normal (persistent)"
                    color: playerController.isTestMode ? "#facc15" : "#cbd5e1"
                    font.pixelSize: 12
                    font.bold: playerController.isTestMode
                }

                Text {
                    text: "Active Database:"
                    color: "#64748b"
                    font.pixelSize: 12
                }
                Text {
                    text: playerController.databasePath
                    color: "#94a3b8"
                    font.pixelSize: 11
                    font.family: "Monospace"
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
            }
        }

        // AudioAddict Diagnostics Card
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: difmGrid.implicitHeight + 28
            radius: 10
            color: "#111827"
            border.color: "#1e293b"
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8

                Text {
                    text: "AudioAddict (AA) Diagnostics"
                    color: "#38bdf8"
                    font.pixelSize: 13
                    font.bold: true
                }

                GridLayout {
                    id: difmGrid
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 18
                    rowSpacing: 6

                    Text {
                        text: "Service State:"
                        color: "#64748b"
                        font.pixelSize: 12
                    }
                    Text {
                        text: playerController.difmEnabled ? "Enabled" : "Disabled"
                        color: playerController.difmEnabled ? "#34d399" : "#94a3b8"
                        font.pixelSize: 12
                    }

                    Text {
                        text: "Active Network:"
                        color: "#64748b"
                        font.pixelSize: 12
                    }
                    Text {
                        text: audioAddictService.activeNetworkName
                        color: "#cbd5e1"
                        font.pixelSize: 12
                    }

                    Text {
                        text: "Listen Key:"
                        color: "#64748b"
                        font.pixelSize: 12
                    }
                    Text {
                        text: audioAddictService.hasListenKey ? ("Configured (" + audioAddictService.listenKey.length + " chars)") : "Not configured"
                        color: audioAddictService.hasListenKey ? "#34d399" : "#facc15"
                        font.pixelSize: 12
                    }

                    Text {
                        text: "Stream Quality:"
                        color: "#64748b"
                        font.pixelSize: 12
                    }
                    Text {
                        text: audioAddictService.quality
                        color: "#cbd5e1"
                        font.pixelSize: 12
                        font.family: "Monospace"
                    }

                    Text {
                        text: "Catalog / Followed:"
                        color: "#64748b"
                        font.pixelSize: 12
                    }
                    Text {
                        text: audioAddictService.diagnostics.channelsLoaded + " channels • " + audioAddictService.diagnostics.categoriesCount + " categories • " + audioAddictService.favoritesCount + " followed • " + audioAddictService.likedTracksCount + " liked"
                        color: "#cbd5e1"
                        font.pixelSize: 12
                    }

                    Text {
                        text: "Active Playback:"
                        color: "#64748b"
                        font.pixelSize: 12
                    }
                    Text {
                        text: audioAddictService.currentChannelName.length > 0 ? (audioAddictService.currentChannelNetworkName + " — " + audioAddictService.currentChannelName + (audioAddictService.isPlaying ? " (Playing)" : " (Stopped)")) : "Idle"
                        color: audioAddictService.isPlaying ? "#38bdf8" : "#cbd5e1"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Text {
                        visible: audioAddictService.errorMessage.length > 0
                        text: "Last Error:"
                        color: "#f87171"
                        font.pixelSize: 12
                    }
                    Text {
                        visible: audioAddictService.errorMessage.length > 0
                        text: audioAddictService.errorMessage
                        color: "#fca5a5"
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "Thumbnail Cache:"
                        color: "#64748b"
                        font.pixelSize: 12
                    }
                    Text {
                        text: thumbnailCache.cachedCount + " images cached • " + thumbnailCache.hits + " hits / " + thumbnailCache.misses + " misses"
                        color: "#cbd5e1"
                        font.pixelSize: 12
                    }
                }
            }
        }

        // Activity Log Section
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: "Activity Log"
                color: "#f8fafc"
                font.pixelSize: 14
                font.bold: true
                Layout.fillWidth: true
            }

            Button {
                id: copyBtn
                text: "📋 Copy All"
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                background: Rectangle {
                    color: copyBtn.hovered ? "#334155" : "#1e293b"
                    radius: 6
                    border.color: "#475569"
                    border.width: 1
                }
                contentItem: Text {
                    text: copyBtn.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    debugLogArea.selectAll();
                    debugLogArea.copy();
                    debugLogArea.deselect();
                    copyBtn.text = "✓ Copied!";
                    copyResetTimer.restart();
                }

                Timer {
                    id: copyResetTimer
                    interval: 2000
                    onTriggered: copyBtn.text = "📋 Copy All"
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 10
            color: "#020617"
            border.color: "#1e293b"
            border.width: 1
            clip: true

            ScrollView {
                anchors.fill: parent
                anchors.margins: 10

                TextArea {
                    id: debugLogArea
                    text: serviceRegistry.fullLogsText
                    readOnly: true
                    selectByMouse: true
                    selectByKeyboard: true
                    color: "#94a3b8"
                    selectedTextColor: "#ffffff"
                    selectionColor: "#2563eb"
                    font.pixelSize: 12
                    font.family: "Monospace"
                    wrapMode: TextEdit.Wrap
                    background: null
                    onTextChanged: cursorPosition = text.length
                }
            }
        }
    }
}
