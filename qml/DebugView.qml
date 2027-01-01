import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "debugView"
    color: "#0f172a"
    radius: 12
    border.color: "#1e293b"
    border.width: 1

    function toneColor(tone) {
        if (tone === "ok")
            return "#34d399";
        if (tone === "warn")
            return "#facc15";
        if (tone === "error")
            return "#f87171";
        if (tone === "accent")
            return "#38bdf8";
        return "#cbd5e1";
    }

    function statusColor(status) {
        if (status === "ok")
            return "#34d399";
        if (status === "warn")
            return "#facc15";
        if (status === "error")
            return "#f87171";
        return "#64748b";
    }

    TextEdit {
        id: hiddenReportBuffer
        visible: false
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16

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
                    text: "Modular runtime, subsystem, and service plugin diagnostics"
                    color: "#94a3b8"
                    font.pixelSize: 12
                }
            }

            Button {
                id: selfTestBtn
                objectName: "debugRunSelfTestBtn"
                text: "✓ Run Self-Test"
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                background: Rectangle {
                    color: selfTestBtn.hovered ? "#047857" : "#065f46"
                    radius: 6
                    border.color: "#10b981"
                    border.width: 1
                }
                contentItem: Text {
                    text: selfTestBtn.text
                    color: "#ecfdf5"
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: serviceRegistry.runSelfTest()
            }

            Button {
                id: refreshDiagBtn
                objectName: "debugRefreshBtn"
                text: "↻ Refresh"
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                background: Rectangle {
                    color: refreshDiagBtn.hovered ? "#334155" : "#1e293b"
                    radius: 6
                    border.color: "#475569"
                    border.width: 1
                }
                contentItem: Text {
                    text: refreshDiagBtn.text
                    color: "#e2e8f0"
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: serviceRegistry.refreshDiagnostics()
            }

            Button {
                id: copyReportBtn
                objectName: "debugCopyReportBtn"
                text: "📋 Copy Report"
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                background: Rectangle {
                    color: copyReportBtn.hovered ? "#1d4ed8" : "#1e3a8a"
                    radius: 6
                    border.color: "#3b82f6"
                    border.width: 1
                }
                contentItem: Text {
                    text: copyReportBtn.text
                    color: "#f8fafc"
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    hiddenReportBuffer.text = serviceRegistry.formatDiagnosticsReport();
                    hiddenReportBuffer.selectAll();
                    hiddenReportBuffer.copy();
                    hiddenReportBuffer.deselect();
                    copyReportBtn.text = "✓ Report Copied!";
                    reportResetTimer.restart();
                }

                Timer {
                    id: reportResetTimer
                    interval: 2000
                    onTriggered: copyReportBtn.text = "📋 Copy Report"
                }
            }
        }

        // In-App Self-Test Results Card
        Rectangle {
            visible: serviceRegistry.selfTestResults.length > 0
            Layout.fillWidth: true
            implicitHeight: selfTestCol.implicitHeight + 24
            radius: 10
            color: "#111827"
            border.color: "#10b981"
            border.width: 1

            ColumnLayout {
                id: selfTestCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6

                Text {
                    text: "Self-Test Results"
                    color: "#34d399"
                    font.pixelSize: 13
                    font.bold: true
                }

                Repeater {
                    model: serviceRegistry.selfTestResults
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            text: modelData.status === "ok" ? "✓" : (modelData.status === "warn" ? "!" : "✕")
                            color: root.statusColor(modelData.status)
                            font.pixelSize: 12
                            font.bold: true
                            Layout.preferredWidth: 16
                            horizontalAlignment: Text.AlignHCenter
                        }
                        Text {
                            text: modelData.name + ":"
                            color: "#e2e8f0"
                            font.pixelSize: 11
                            font.bold: true
                            Layout.preferredWidth: 170
                        }
                        Text {
                            text: modelData.detail
                            color: "#94a3b8"
                            font.pixelSize: 11
                            font.family: "Monospace"
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }

        // Modular Diagnostic Cards
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 360
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: Math.max(0, parent.width - 12)
                spacing: 12

                Repeater {
                    model: serviceRegistry.diagnosticSections

                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: cardCol.implicitHeight + 24
                        radius: 10
                        color: "#111827"
                        border.color: "#1e293b"
                        border.width: 1

                        ColumnLayout {
                            id: cardCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Rectangle {
                                    width: 8
                                    height: 8
                                    radius: 4
                                    color: root.statusColor(modelData.status)
                                }

                                Text {
                                    text: modelData.title
                                    color: modelData.accentColor || "#38bdf8"
                                    font.pixelSize: 13
                                    font.bold: true
                                    Layout.fillWidth: true
                                }

                                Rectangle {
                                    radius: 4
                                    color: "#1e293b"
                                    implicitWidth: catLabel.implicitWidth + 12
                                    implicitHeight: catLabel.implicitHeight + 4

                                    Text {
                                        id: catLabel
                                        anchors.centerIn: parent
                                        text: (modelData.category || "plugin").toUpperCase()
                                        color: "#94a3b8"
                                        font.pixelSize: 9
                                        font.bold: true
                                    }
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 18
                                rowSpacing: 5

                                Repeater {
                                    model: modelData.entries

                                    delegate: Item {
                                        required property var modelData
                                        Layout.columnSpan: 2
                                        Layout.fillWidth: true
                                        implicitHeight: entryRow.implicitHeight

                                        RowLayout {
                                            id: entryRow
                                            anchors.fill: parent
                                            spacing: 12

                                            Text {
                                                Layout.preferredWidth: 160
                                                text: modelData.label + ":"
                                                color: "#64748b"
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData.value
                                                color: root.toneColor(modelData.tone)
                                                font.pixelSize: 11
                                                font.family: modelData.mono ? "Monospace" : ""
                                                wrapMode: Text.WrapAnywhere
                                            }
                                        }
                                    }
                                }
                            }
                        }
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
                text: "📋 Copy Logs"
                implicitHeight: 28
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
                    font.pixelSize: 11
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
                    onTriggered: copyBtn.text = "📋 Copy Logs"
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 170
            Layout.minimumHeight: 110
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
                    font.pixelSize: 11
                    font.family: "Monospace"
                    wrapMode: TextEdit.Wrap
                    background: null
                    onTextChanged: cursorPosition = text.length
                }
            }
        }
    }
}
