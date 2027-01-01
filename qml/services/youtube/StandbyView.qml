import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: "#0f172a"
            }
            GradientStop {
                position: 1.0
                color: "#020617"
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 640)
        spacing: 16

        // Logo (centered)
        Item {
            Layout.alignment: Qt.AlignHCenter
            width: 88
            height: 88

            Rectangle {
                id: pulseCircle
                anchors.centerIn: parent
                width: 84
                height: 84
                radius: 42
                color: "#dc2626"
                opacity: 0.16

                SequentialAnimation on scale {
                    loops: Animation.Infinite
                    running: root.visible && root.Window.window !== null && root.Window.window.visibility !== Window.Minimized
                    NumberAnimation {
                        to: 1.32
                        duration: 1800
                        easing.type: Easing.InOutQuad
                    }
                    NumberAnimation {
                        to: 1.0
                        duration: 1800
                        easing.type: Easing.InOutQuad
                    }
                }
            }

            Image {
                anchors.centerIn: parent
                width: 76
                height: 76
                source: playerController.appIconUrl
                fillMode: Image.PreserveAspectFit
                visible: source.toString().length > 0
            }

            Rectangle {
                anchors.centerIn: parent
                width: 72
                height: 72
                radius: 18
                color: "#dc2626"
                visible: playerController.appIconUrl.length === 0
                Text {
                    anchors.centerIn: parent
                    text: "▶"
                    color: "#ffffff"
                    font.pixelSize: 34
                }
            }
        }

        // App name & tagline below the logo (centered)
        ColumnLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 4

            Text {
                Layout.alignment: Qt.AlignHCenter
                horizontalAlignment: Text.AlignHCenter
                text: playerController.deviceName
                color: "#f8fafc"
                font.pixelSize: 28
                font.bold: true
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                horizontalAlignment: Text.AlignHCenter
                text: "Get sucked into content blackhole!"
                color: "#94a3b8"
                font.pixelSize: 14
            }
        }

        Item {
            height: 6
        }

        // Standby prompt
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: "Select a video or search YouTube to start watching"
            color: "#e2e8f0"
            font.pixelSize: 16
            font.bold: true
        }

        // Connected Sender Banner (shown only while a phone is connected)
        Rectangle {
            visible: playerController.senderConnected
            Layout.alignment: Qt.AlignHCenter
            height: 36
            radius: 18
            color: "#064e3b"
            border.color: "#10b981"
            border.width: 1
            implicitWidth: senderRow.implicitWidth + 28

            RowLayout {
                id: senderRow
                anchors.centerIn: parent
                spacing: 10

                Text {
                    text: "Connected to " + (playerController.senderName || "Mobile Device")
                    color: "#6ee7b7"
                    font.pixelSize: 12
                    font.bold: true
                }

                Button {
                    visible: playerController.lastVideoId.length > 0
                    text: "Replay Last"
                    implicitHeight: 24
                    leftPadding: 10
                    rightPadding: 10
                    background: Rectangle {
                        color: parent.hovered ? "#047857" : "#065f46"
                        radius: 12
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#ffffff"
                        font.pixelSize: 11
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: playerController.manualCast(playerController.lastVideoId)
                }
            }
        }
    }
}
