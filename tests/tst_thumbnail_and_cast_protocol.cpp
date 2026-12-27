#include <QImage>
#include <QtTest>

#include "../src/core/chromecastservice.h"
#include "../src/core/thumbnailcache.h"

class TestThumbnailAndCastProtocol : public QObject {
    Q_OBJECT

private slots:
    void thumbnailCacheInsertLookupAndClear() {
        ThumbnailCache cache(4 * 1024 * 1024);
        cache.clear();

        QImage img(16, 16, QImage::Format_RGB32);
        img.fill(Qt::red);

        const QString key = QStringLiteral("aa:di:psychill");
        cache.insert(key, img);
        QVERIFY(cache.contains(key));

        QImage out;
        QVERIFY(cache.lookup(key, out));
        QCOMPARE(out.size(), QSize(16, 16));
        QVERIFY(cache.hits() >= 1);

        const int epochBefore = cache.cacheEpoch();
        cache.clear();
        QVERIFY(!cache.contains(key));
        QCOMPARE(cache.cacheEpoch(), epochBefore + 1);
    }

    void castV2ProtobufRoundtrip() {
        const QString src = QStringLiteral("sender-0");
        const QString dst = QStringLiteral("receiver-0");
        const QString ns = QStringLiteral("urn:x-cast:com.google.cast.tp."
                                          "heartbeat");
        const QString payload = QStringLiteral("{\"type\":\"PING\"}");

        const QByteArray wire = ChromecastService::encodeCastMessage(
            src, dst, ns, payload);
        QVERIFY(wire.size() > 4);
        // First 4 bytes are big-endian payload length
        const QByteArray body = wire.mid(4);

        QString outSrc, outDst, outNs, outPayload;
        QVERIFY(ChromecastService::decodeCastMessage(
            body, outSrc, outDst, outNs, outPayload));
        QCOMPARE(outSrc, src);
        QCOMPARE(outDst, dst);
        QCOMPARE(outNs, ns);
        QCOMPARE(outPayload, payload);
    }

    void mdnsPtrQueryBuilder() {
        const QByteArray pkt = ChromecastService::buildMdnsPtrQuery(
            QStringLiteral("_googlecast._tcp.local"));
        QVERIFY(pkt.size() > 12);
        // Standard DNS header: QDCOUNT = 1 at bytes 4..5
        QCOMPARE(static_cast<unsigned char>(pkt[4]), 0);
        QCOMPARE(static_cast<unsigned char>(pkt[5]), 1);
        QVERIFY(pkt.contains("_googlecast"));
    }
};

QTEST_MAIN(TestThumbnailAndCastProtocol)
#include "tst_thumbnail_and_cast_protocol.moc"
