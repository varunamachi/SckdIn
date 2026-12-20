import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    radius: 16
    color: "#1e222d"
    border.color: "#2f384a"
    border.width: 1

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Rectangle {
                width: 32
                height: 32
                radius: 16
                color: "#ff0000"
                Text {
                    anchors.centerIn: parent
                    text: "#"
                    color: "white"
                    font.bold: true
                    font.pixelSize: 16
                }
            }

            Text {
                text: "Link with TV Code"
                color: "#ffffff"
                font.pixelSize: 18
                font.bold: true
                Layout.fillWidth: true
            }

            Button {
                text: "↻"
                font.pixelSize: 18
                implicitWidth: 36
                implicitHeight: 36
                background: Rectangle {
                    color: parent.hovered ? "#374151" : "#262e3d"
                    radius: 18
                }
                contentItem: Text {
                    text: parent.text
                    color: "#9ca3af"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: playerController.refreshPairingCode()
            }
        }

        // 12-digit code display
        Rectangle {
            Layout.fillWidth: true
            height: 64
            radius: 12
            color: "#111827"
            border.color: "#3b82f6"
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: playerController.pairingCode
                color: "#60a5fa"
                font.pixelSize: 26
                font.bold: true
                font.family: "Monospace"
                font.letterSpacing: 2
            }
        }

        // Instructions
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                text: "To connect from your Android phone:"
                color: "#9ca3af"
                font.pixelSize: 13
            }

            Text {
                text: "1. Open the YouTube app"
                color: "#e5e7eb"
                font.pixelSize: 13
            }

            Text {
                text: "2. Tap Cast icon 📺 or Settings > 'Watch on TV'"
                color: "#e5e7eb"
                font.pixelSize: 13
            }

            Text {
                text: "3. Choose 'Link with TV code' and type this code"
                color: "#e5e7eb"
                font.pixelSize: 13
            }
        }
    }
}
