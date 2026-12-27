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

    void youtubeCastStartOffsetAndYtDlpParse() {
        // Active playback time wins
        QCOMPARE(
            ChromecastService::resolveYouTubeStartOffset(95.0, 40.0, 20, 300.0),
            95.0);
        // Saved seconds used when currentTime is 0 and not yet completed
        QCOMPARE(
            ChromecastService::resolveYouTubeStartOffset(0.0, 142.5, 45, 0.0),
            142.5);
        // Saved percentage used when duration becomes known
        QCOMPARE(
            ChromecastService::resolveYouTubeStartOffset(0.0, 0.0, 50, 200.0),
            100.0);
        // Completed videos (>=95%) restart from beginning
        QCOMPARE(
            ChromecastService::resolveYouTubeStartOffset(0.0, 290.0, 96, 300.0),
            0.0);

        double dur = 0.0;
        QString url;
        QVERIFY(ChromecastService::parseYtDlpDurationAndUrl(
            QStringLiteral("321.5\nhttps://example.com/audio.m4a\n"),
            dur,
            url));
        QCOMPARE(dur, 321.5);
        QCOMPARE(url, QStringLiteral("https://example.com/audio.m4a"));

        dur = 0.0;
        url.clear();
        QVERIFY(ChromecastService::parseYtDlpDurationAndUrl(
            QStringLiteral("NA\nhttps://example.com/live.m4a\n"), dur, url));
        QCOMPARE(dur, 0.0);
        QCOMPARE(url, QStringLiteral("https://example.com/live.m4a"));
    }

    void localAudioCastAutoAdvanceGuard() {
        QVERIFY(ChromecastService::shouldAutoAdvanceLocalAudio(
            false,
            true,
            QStringLiteral("IDLE"),
            QStringLiteral("FINISHED"),
            7,
            0));
        // Already handled this session
        QVERIFY(!ChromecastService::shouldAutoAdvanceLocalAudio(
            false,
            true,
            QStringLiteral("IDLE"),
            QStringLiteral("FINISHED"),
            7,
            7));
        // Cancelled / error / interrupted should not auto-advance
        QVERIFY(!ChromecastService::shouldAutoAdvanceLocalAudio(
            false,
            true,
            QStringLiteral("IDLE"),
            QStringLiteral("CANCELLED"),
            7,
            0));
        // YouTube casting should not trigger LocalAudio queue advance
        QVERIFY(!ChromecastService::shouldAutoAdvanceLocalAudio(
            true,
            true,
            QStringLiteral("IDLE"),
            QStringLiteral("FINISHED"),
            7,
            0));
        // Still playing should not auto-advance
        QVERIFY(!ChromecastService::shouldAutoAdvanceLocalAudio(
            false, true, QStringLiteral("PLAYING"), QString(), 7, 0));
    }
};

QTEST_MAIN(TestThumbnailAndCastProtocol)
#include "tst_thumbnail_and_cast_protocol.moc"
