#include <QFile>
#include <QNetworkAccessManager>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "../src/core/casthttpserver.h"

class TestCastHttpServer : public QObject {
    Q_OBJECT

private:
    static QByteArray sendHttpRequest(quint16 port,
                                      const QByteArray& rawRequest) {
        QTcpSocket sock;
        QByteArray resp;
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        QObject::connect(
            &sock, &QTcpSocket::connected, &sock, [&sock, rawRequest]() {
                sock.write(rawRequest);
                sock.flush();
            });
        QObject::connect(
            &sock, &QTcpSocket::readyRead, &sock, [&sock, &resp]() {
                resp.append(sock.readAll());
            });
        QObject::connect(
            &sock, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
        timeout.start(3000);
        sock.connectToHost(QStringLiteral("127.0.0.1"), port);
        loop.exec();
        resp.append(sock.readAll());
        return resp;
    }

private slots:
    void utilityHelpers() {
        QCOMPARE(CastHttpServer::stripLavfiWrapper(QStringLiteral("lavfi=["
                                                                  "equalizer=f="
                                                                  "60:g=3]")),
                 QStringLiteral("equalizer=f=60:g=3"));
        QCOMPARE(CastHttpServer::stripLavfiWrapper(QStringLiteral("equalizer=f="
                                                                  "60:g=3")),
                 QStringLiteral("equalizer=f=60:g=3"));
        QCOMPARE(CastHttpServer::mimeTypeForFile(QStringLiteral("song.flac")),
                 QStringLiteral("audio/flac"));
        QCOMPARE(CastHttpServer::mimeTypeForFile(QStringLiteral("song.mp3")),
                 QStringLiteral("audio/mpeg"));
        QCOMPARE(CastHttpServer::mimeTypeForFile(QStringLiteral("cover.jpg")),
                 QStringLiteral("image/jpeg"));
    }

    void servesFullRangeHeadAndRejectsBadToken() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString filePath = dir.filePath(QStringLiteral("sample.mp3"));
        QByteArray payload;
        for (int i = 0; i < 100000; ++i) {
            payload.append(static_cast<char>('A' + (i % 26)));
        }
        QFile f(filePath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(payload);
        f.close();

        QNetworkAccessManager nam;
        CastHttpServer srv(&nam);
        QVERIFY(srv.ensureRunning());
        const quint16 port = srv.serverPort();
        QVERIFY(port > 0);
        srv.setLocalMedia(QStringLiteral("tok123"), filePath, QString());

        // 404 on wrong token
        const QByteArray r404 = sendHttpRequest(
            port, "GET /media/wrongtok HTTP/1.1\r\nHost: localhost\r\n\r\n");
        QVERIFY(r404.startsWith("HTTP/1.1 404 Not Found"));

        // HEAD without EQ advertises Accept-Ranges: bytes
        const QByteArray rHead = sendHttpRequest(
            port, "HEAD /media/tok123 HTTP/1.1\r\nHost: localhost\r\n\r\n");
        QVERIFY(rHead.startsWith("HTTP/1.1 200 OK"));
        QVERIFY(rHead.contains("Accept-Ranges: bytes"));

        // 206 Partial Content Range request
        const QByteArray rRange = sendHttpRequest(port,
                                                  "GET /media/tok123 "
                                                  "HTTP/1.1\r\nHost: "
                                                  "localhost\r\nRange: "
                                                  "bytes=10-19\r\n\r\n");
        QVERIFY(rRange.startsWith("HTTP/1.1 206 Partial Content"));
        QVERIFY(rRange.contains("Content-Range: bytes 10-19/100000"));
        const int sep = rRange.indexOf("\r\n\r\n");
        QVERIFY(sep > 0);
        QCOMPARE(rRange.mid(sep + 4), payload.mid(10, 10));

        // Full async chunked GET matches exact 100 KB payload
        const QByteArray rFull = sendHttpRequest(
            port, "GET /media/tok123 HTTP/1.1\r\nHost: localhost\r\n\r\n");
        QVERIFY(rFull.startsWith("HTTP/1.1 200 OK"));
        const int fullSep = rFull.indexOf("\r\n\r\n");
        QVERIFY(fullSep > 0);
        QCOMPARE(rFull.mid(fullSep + 4), payload);
    }
};

QTEST_MAIN(TestCastHttpServer)
#include "tst_cast_http_server.moc"
