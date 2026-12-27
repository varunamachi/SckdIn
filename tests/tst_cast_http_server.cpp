#include <QFile>
#include <QNetworkAccessManager>
#include <QTcpServer>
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

    void serveProxyDrainsLargeUpstreamBody() {
        // Spin up a local loopback upstream HTTP server that bursts >1 MB
        // and closes immediately so QNetworkReply::finished fires while the
        // proxy client socket still has buffered data under backpressure.
        QByteArray payload(1536 * 1024, '\0');
        for (int i = 0; i < payload.size(); ++i) {
            payload[i] = static_cast<char>('a' + (i % 26));
        }

        QTcpServer upstream;
        QVERIFY(upstream.listen(QHostAddress::LocalHost, 0));
        QObject::connect(&upstream, &QTcpServer::newConnection, [&]() {
            while (upstream.hasPendingConnections()) {
                QTcpSocket* s = upstream.nextPendingConnection();
                QObject::connect(s, &QTcpSocket::readyRead, s, [s, &payload]() {
                    s->readAll();
                    QByteArray hdr = "HTTP/1.1 200 OK\r\n"
                                     "Content-Type: audio/mp4\r\n"
                                     "Content-Length: "
                        + QByteArray::number(payload.size())
                        + "\r\nConnection: close\r\n\r\n";
                    s->write(hdr);
                    s->write(payload);
                    s->disconnectFromHost();
                });
                QObject::connect(
                    s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });

        QNetworkAccessManager nam;
        CastHttpServer srv(&nam);
        QVERIFY(srv.ensureRunning());
        srv.setProxyUpstream(QStringLiteral("proxytok"),
                             QStringLiteral("http://127.0.0.1:%1/stream")
                                 .arg(upstream.serverPort()),
                             QStringLiteral("audio/mp4"));

        QTcpSocket client;
        QByteArray resp;
        bool disconnected = false;
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        QObject::connect(&client, &QTcpSocket::connected, &client, [&client]() {
            client.setReadBufferSize(16384);
            client.write("GET /proxy/proxytok HTTP/1.1\r\n"
                         "Host: localhost\r\n\r\n");
            client.flush();
        });
        QObject::connect(&client, &QTcpSocket::readyRead, &client, [&]() {
            // Read in small delayed chunks to force backpressure on the proxy
            QTimer::singleShot(2, &client, [&]() {
                resp.append(client.readAll());
            });
        });
        QObject::connect(&client, &QTcpSocket::disconnected, &loop, [&]() {
            disconnected = true;
            resp.append(client.readAll());
            loop.quit();
        });
        timeout.start(5000);
        client.connectToHost(QStringLiteral("127.0.0.1"), srv.serverPort());
        loop.exec();
        resp.append(client.readAll());

        QVERIFY2(disconnected,
                 "Proxy did not close client socket after upstream finished");
        const int sep = resp.indexOf("\r\n\r\n");
        QVERIFY(sep > 0);
        const QByteArray body = resp.mid(sep + 4);
        QCOMPARE(body.size(), payload.size());
        QCOMPARE(body, payload);
    }
};

QTEST_MAIN(TestCastHttpServer)
#include "tst_cast_http_server.moc"
