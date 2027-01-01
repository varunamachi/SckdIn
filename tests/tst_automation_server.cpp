#include "../src/core/automationserver.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTcpSocket>
#include <QTemporaryFile>
#include <QtTest/QtTest>

class TestAutomationServer : public QObject {
    Q_OBJECT

private:
    QJsonObject sendCmd(quint16 port, const QJsonObject& cmd) {
        QTcpSocket sock;
        bool connected = false;
        QByteArray buf;
        QObject::connect(&sock, &QTcpSocket::connected, &sock, [&]() {
            connected = true;
        });
        QObject::connect(&sock, &QTcpSocket::readyRead, &sock, [&]() {
            buf += sock.readAll();
        });
        sock.connectToHost(QStringLiteral("127.0.0.1"), port);

        QElapsedTimer timer;
        timer.start();
        while (!connected && timer.elapsed() < 2000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        if (!connected) {
            return QJsonObject{
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("connect failed")}};
        }
        const QByteArray payload = QJsonDocument(cmd).toJson(
                                       QJsonDocument::Compact)
            + '\n';
        sock.write(payload);
        sock.flush();

        while (!buf.contains('\n') && timer.elapsed() < 3000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        const int nl = buf.indexOf('\n');
        if (nl < 0) {
            return QJsonObject{{QStringLiteral("ok"), false},
                               {QStringLiteral("error"),
                                QStringLiteral("timeout waiting for reply")}};
        }
        return QJsonDocument::fromJson(buf.left(nl)).object();
    }

private slots:
    void initTestCase() {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }

    void testPingListAndExists() {
        QQmlEngine engine;
        QQmlComponent comp(&engine);
        comp.setData(R"qml(
            import QtQuick
            Window {
                width: 320
                height: 240
                visible: true
                property string customProp: "hello"
                Rectangle {
                    id: btn
                    objectName: "testButton"
                    x: 10; y: 10; width: 100; height: 40
                    property int clickCount: 0
                    MouseArea {
                        anchors.fill: parent
                        onClicked: btn.clickCount += 1
                    }
                }
                TextInput {
                    id: input
                    objectName: "testInput"
                    x: 10; y: 60; width: 160; height: 30
                    text: "initial"
                }
            }
        )qml",
                     QUrl());
        QScopedPointer<QObject> root(comp.create());
        QVERIFY2(root != nullptr, qPrintable(comp.errorString()));
        auto* win = qobject_cast<QQuickWindow*>(root.data());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

        AutomationServer server;
        server.setRootObject(root.data());
        QVERIFY(server.start(0));
        const quint16 port = server.port();
        QVERIFY(port > 0);

        // ping
        const QJsonObject pingResp = sendCmd(
            port, {{QStringLiteral("cmd"), QStringLiteral("ping")}});
        QVERIFY(pingResp.value(QStringLiteral("ok")).toBool());
        QCOMPARE(pingResp.value(QStringLiteral("result"))
                     .toObject()
                     .value(QStringLiteral("app"))
                     .toString(),
                 QStringLiteral("SckdIn"));

        // listObjects
        const QJsonObject listResp = sendCmd(
            port, {{QStringLiteral("cmd"), QStringLiteral("listObjects")}});
        QVERIFY(listResp.value(QStringLiteral("ok")).toBool());
        const QJsonArray objs = listResp.value(QStringLiteral("result"))
                                    .toObject()
                                    .value(QStringLiteral("objects"))
                                    .toArray();
        QVERIFY(objs.size() >= 2);

        // exists
        const QJsonObject existsResp = sendCmd(
            port,
            {{QStringLiteral("cmd"), QStringLiteral("exists")},
             {QStringLiteral("target"), QStringLiteral("testButton")}});
        QVERIFY(existsResp.value(QStringLiteral("ok")).toBool());
        QVERIFY(existsResp.value(QStringLiteral("result"))
                    .toObject()
                    .value(QStringLiteral("exists"))
                    .toBool());

        // missing object
        const QJsonObject missingResp = sendCmd(
            port,
            {{QStringLiteral("cmd"), QStringLiteral("exists")},
             {QStringLiteral("target"), QStringLiteral("doesNotExist")}});
        QVERIFY(missingResp.value(QStringLiteral("ok")).toBool());
        QVERIFY(!missingResp.value(QStringLiteral("result"))
                     .toObject()
                     .value(QStringLiteral("exists"))
                     .toBool());

        // click
        const QJsonObject clickResp = sendCmd(
            port,
            {{QStringLiteral("cmd"), QStringLiteral("click")},
             {QStringLiteral("target"), QStringLiteral("testButton")}});
        QVERIFY2(
            clickResp.value(QStringLiteral("ok")).toBool(),
            qPrintable(clickResp.value(QStringLiteral("error")).toString()));

        const QJsonObject countResp = sendCmd(
            port,
            {{QStringLiteral("cmd"), QStringLiteral("getProperty")},
             {QStringLiteral("target"), QStringLiteral("testButton")},
             {QStringLiteral("property"), QStringLiteral("clickCount")}});
        QVERIFY(countResp.value(QStringLiteral("ok")).toBool());
        const int actualClicks = countResp.value(QStringLiteral("result"))
                                     .toObject()
                                     .value(QStringLiteral("value"))
                                     .toInt();
        QVERIFY2(actualClicks == 1,
                 qPrintable(
                     QStringLiteral("clickCount=%1 clickResp=%2 exposed=%3")
                         .arg(actualClicks)
                         .arg(QString::fromUtf8(QJsonDocument(clickResp).toJson(
                                  QJsonDocument::Compact)),
                              win->isExposed() ? QStringLiteral("true")
                                               : QStringLiteral("false"))));

        // inputText
        const QJsonObject inputResp = sendCmd(
            port,
            {{QStringLiteral("cmd"), QStringLiteral("inputText")},
             {QStringLiteral("target"), QStringLiteral("testInput")},
             {QStringLiteral("text"), QStringLiteral("automated!")}});
        QVERIFY(inputResp.value(QStringLiteral("ok")).toBool());

        const QJsonObject textResp = sendCmd(
            port,
            {{QStringLiteral("cmd"), QStringLiteral("getProperty")},
             {QStringLiteral("target"), QStringLiteral("testInput")},
             {QStringLiteral("property"), QStringLiteral("text")}});
        QVERIFY(textResp.value(QStringLiteral("ok")).toBool());
        QCOMPARE(textResp.value(QStringLiteral("result"))
                     .toObject()
                     .value(QStringLiteral("value"))
                     .toString(),
                 QStringLiteral("automated!"));

        // unknown command returns ok=false
        const QJsonObject badResp = sendCmd(
            port, {{QStringLiteral("cmd"), QStringLiteral("bogusCmd")}});
        QVERIFY(!badResp.value(QStringLiteral("ok")).toBool());

        server.stop();
    }
};

QTEST_MAIN(TestAutomationServer)
#include "tst_automation_server.moc"
