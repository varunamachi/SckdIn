import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#020617"
    radius: 12
    clip: true

    readonly property bool animating: visible && Window.window !== null && Window.window.visibility !== Window.Minimized

    // Subtle deep-space ambient glow
    Rectangle {
        anchors.centerIn: parent
        width: 560
        height: 560
        radius: 280
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: "#283b0764"
            }
            GradientStop {
                position: 0.42
                color: "#181e3a8a"
            }
            GradientStop {
                position: 1.0
                color: "transparent"
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 18

        // Gravitational Lensing Stage
        Item {
            id: stage
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 340
            Layout.preferredHeight: 300

            property real phase: 0.0
            onPhaseChanged: lensCanvas.requestPaint()

            NumberAnimation on phase {
                from: 0.0
                to: Math.PI * 2
                duration: 14000
                loops: Animation.Infinite
                running: root.animating
            }

            // Canvas rendering warped starfield, Einstein ring arcs, and Gargantua-style lensed disk
            Canvas {
                id: lensCanvas
                anchors.fill: parent
                antialiasing: true
                renderStrategy: Canvas.Cooperative

                property var stars: {
                    var arr = [];
                    // Deterministic background star positions
                    for (var i = 0; i < 42; i++) {
                        var ang = (i * 2.39996); // golden angle
                        var rad = 68 + ((i * 29) % 98);
                        arr.push({
                            baseAngle: ang,
                            baseRadius: rad,
                            speed: 0.35 + ((i % 7) * 0.14),
                            size: 1.0 + (i % 3) * 0.65,
                            hue: i % 3
                        });
                    }
                    return arr;
                }

                onPaint: {
                    var ctx = getContext("2d");
                    var w = width;
                    var h = height;
                    var cx = w / 2;
                    var cy = h / 2;
                    var t = stage.phase;
                    var rs = 60; // Einstein / photon sphere radius

                    ctx.clearRect(0, 0, w, h);

                    // 1. Faint outer gravitational lensing halo
                    var halo = ctx.createRadialGradient(cx, cy, rs * 0.85, cx, cy, 148);
                    halo.addColorStop(0.0, "rgba(0, 0, 0, 0.95)");
                    halo.addColorStop(0.32, "rgba(167, 139, 250, 0.18)");
                    halo.addColorStop(0.55, "rgba(56, 189, 248, 0.08)");
                    halo.addColorStop(1.0, "rgba(2, 6, 23, 0.0)");
                    ctx.fillStyle = halo;
                    ctx.beginPath();
                    ctx.arc(cx, cy, 148, 0, Math.PI * 2);
                    ctx.fill();

                    // 2. Lensed upper & lower Einstein arcs (light bent over & under the blackhole)
                    for (var a = 0; a < 3; a++) {
                        var arcR = rs + 12 + a * 10;
                        var drift = t * (a % 2 === 0 ? 1 : -1) + a * 1.4;
                        var alphaTop = 0.38 - a * 0.10;

                        ctx.save();
                        ctx.lineWidth = 2.6 - a * 0.6;
                        ctx.lineCap = "round";

                        // Upper warped arc
                        var gTop = ctx.createLinearGradient(cx - arcR, cy, cx + arcR, cy);
                        gTop.addColorStop(0.0, "rgba(56, 189, 248, 0)");
                        gTop.addColorStop(0.35, "rgba(167, 139, 250, " + alphaTop + ")");
                        gTop.addColorStop(0.65, "rgba(248, 113, 113, " + (alphaTop * 0.9) + ")");
                        gTop.addColorStop(1.0, "rgba(56, 189, 248, 0)");
                        ctx.strokeStyle = gTop;
                        ctx.beginPath();
                        var topStart = -Math.PI * 0.88 + Math.sin(drift) * 0.10;
                        var topEnd = -Math.PI * 0.12 + Math.sin(drift) * 0.10;
                        ctx.arc(cx, cy + 4, arcR, topStart, topEnd);
                        ctx.stroke();

                        // Lower warped arc (mirror image from lensing)
                        ctx.beginPath();
                        var botStart = Math.PI * 0.14 - Math.sin(drift) * 0.10;
                        var botEnd = Math.PI * 0.86 - Math.sin(drift) * 0.10;
                        ctx.arc(cx, cy - 4, arcR * 0.96, botStart, botEnd);
                        ctx.stroke();
                        ctx.restore();
                    }

                    // 3. Warped equatorial accretion ring (elliptical perspective)
                    ctx.save();
                    ctx.translate(cx, cy);
                    ctx.rotate(-0.14);
                    var diskGrad = ctx.createLinearGradient(-150, 0, 150, 0);
                    diskGrad.addColorStop(0.0, "rgba(56, 189, 248, 0.0)");
                    diskGrad.addColorStop(0.22, "rgba(56, 189, 248, 0.45)");
                    diskGrad.addColorStop(0.45, "rgba(167, 139, 250, 0.65)");
                    diskGrad.addColorStop(0.55, "rgba(248, 113, 113, 0.65)");
                    diskGrad.addColorStop(0.78, "rgba(251, 146, 60, 0.35)");
                    diskGrad.addColorStop(1.0, "rgba(251, 146, 60, 0.0)");

                    ctx.strokeStyle = diskGrad;
                    ctx.lineWidth = 3.2;
                    ctx.beginPath();
                    ctx.ellipse(-148, -28, 296, 56);
                    ctx.stroke();

                    ctx.lineWidth = 1.4;
                    ctx.globalAlpha = 0.55;
                    ctx.beginPath();
                    ctx.ellipse(-122, -20, 244, 40);
                    ctx.stroke();
                    ctx.restore();

                    // 4. Gravitationally lensed stars (deflected tangentially near event horizon)
                    for (var i = 0; i < stars.length; i++) {
                        var s = stars[i];
                        var ang = s.baseAngle + t * s.speed;
                        // Pull-in cycle: smoothly drifts inward from outer field to photon sphere
                        var cycle = ((t * 0.45 + i / stars.length) % 1.0);
                        var rRaw = s.baseRadius + (1.0 - cycle) * 48 - cycle * 42;
                        if (rRaw < rs - 6)
                            continue;

                        // Einstein deflection approximation: push apparent radius outward slightly
                        var rApp = Math.sqrt(rRaw * rRaw + (rs * rs * 0.52));
                        var x = cx + Math.cos(ang) * rApp;
                        var y = cy + Math.sin(ang) * rApp * 0.88;

                        // Tangential smear stronger closer to event horizon
                        var near = Math.max(0, 1.0 - (rRaw - rs) / 60.0);
                        var smearLen = 2.0 + near * 12.0;
                        var tx = -Math.sin(ang);
                        var ty = Math.cos(ang) * 0.88;

                        var op = Math.min(1.0, Math.sin(cycle * Math.PI) * 1.15);
                        var col = (s.hue === 0) ? "167, 139, 250" : ((s.hue === 1) ? "56, 189, 248" : "248, 113, 113");
                        ctx.strokeStyle = "rgba(" + col + ", " + (op * 0.85) + ")";
                        ctx.lineWidth = s.size;
                        ctx.lineCap = "round";
                        ctx.beginPath();
                        ctx.moveTo(x - tx * smearLen * 0.5, y - ty * smearLen * 0.5);
                        ctx.lineTo(x + tx * smearLen * 0.5, y + ty * smearLen * 0.5);
                        ctx.stroke();
                    }

                    // 5. Crisp photon ring & dark shadow disk behind the stationary icon
                    var shadow = ctx.createRadialGradient(cx, cy, rs * 0.62, cx, cy, rs + 4);
                    shadow.addColorStop(0.0, "rgba(2, 6, 23, 0.98)");
                    shadow.addColorStop(0.78, "rgba(2, 6, 23, 0.96)");
                    shadow.addColorStop(0.92, "rgba(167, 139, 250, 0.55)");
                    shadow.addColorStop(0.97, "rgba(248, 113, 113, 0.45)");
                    shadow.addColorStop(1.0, "rgba(56, 189, 248, 0.0)");
                    ctx.fillStyle = shadow;
                    ctx.beginPath();
                    ctx.arc(cx, cy, rs + 4, 0, Math.PI * 2);
                    ctx.fill();
                }

                Component.onCompleted: requestPaint()
            }

            // Stationary, upright SckdIn icon inside the event horizon
            Image {
                anchors.centerIn: parent
                width: 90
                height: 90
                source: playerController.appIconUrl
                sourceSize: Qt.size(180, 180)
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }
        }

        // Title & Tagline
        ColumnLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 6

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "SckdIn"
                color: "#f8fafc"
                font.pixelSize: 28
                font.bold: true
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "Get sucked into content blackhole!"
                color: "#a78bfa"
                font.pixelSize: 13
                font.italic: true
            }

            Rectangle {
                readonly property bool isDbg: typeof isDebugBuild !== "undefined" && isDebugBuild
                Layout.alignment: Qt.AlignHCenter
                implicitHeight: 22
                implicitWidth: buildBadgeTxt.implicitWidth + 18
                radius: 11
                color: isDbg ? "#451a03" : "#052e16"
                border.color: isDbg ? "#f59e0b" : "#22c55e"
                border.width: 1

                Text {
                    id: buildBadgeTxt
                    anchors.centerIn: parent
                    text: (typeof buildType !== "undefined" ? buildType : (parent.isDbg ? "Debug" : "Release")) + " Build"
                    color: parent.isDbg ? "#fbbf24" : "#86efac"
                    font.pixelSize: 10
                    font.bold: true
                }
            }
        }

        // Tech stack pill
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            implicitHeight: 28
            implicitWidth: stackTxt.implicitWidth + 24
            radius: 14
            color: "#0f172a"
            border.color: "#334155"
            border.width: 1

            Text {
                id: stackTxt
                anchors.centerIn: parent
                text: "Qt 6  •  libmpv  •  TagLib 2.0.2  •  Chromecast Audio"
                color: "#94a3b8"
                font.pixelSize: 11
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: 460
            text: "A unified desktop media player bringing together YouTube, AudioAddict radio networks, and your Local Audio library with a shared 10-band equalizer and global history."
            color: "#64748b"
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
    }
}
