#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest>

#include "../src/services/youtube/playercontroller.h"
#include "../src/services/youtube/playercontroller_helpers.h"

class TestYoutubeParsers : public QObject {
    Q_OBJECT

private slots:
    void videoIdExtraction() {
        PlayerController pc(QStringLiteral("Test"),
                            QStringLiteral("127.0.0.1"),
                            8080,
                            QString(),
                            true);
        QCOMPARE(pc.extractVideoId(QStringLiteral("dQw4w9WgXcQ")),
                 QStringLiteral("dQw4w9WgXcQ"));
        QCOMPARE(pc.extractVideoId(QStringLiteral("https://www.youtube.com/"
                                                  "watch?v=dQw4w9WgXcQ&t=42s")),
                 QStringLiteral("dQw4w9WgXcQ"));
        QCOMPARE(pc.extractVideoId(QStringLiteral("https://youtu.be/"
                                                  "dQw4w9WgXcQ")),
                 QStringLiteral("dQw4w9WgXcQ"));
        QCOMPARE(pc.extractVideoId(QStringLiteral("https://www.youtube.com/"
                                                  "shorts/dQw4w9WgXcQ")),
                 QStringLiteral("dQw4w9WgXcQ"));
        QCOMPARE(pc.extractVideoId(QStringLiteral("https://www.youtube.com/"
                                                  "live/dQw4w9WgXcQ")),
                 QStringLiteral("dQw4w9WgXcQ"));
        QCOMPARE(pc.extractVideoId(QStringLiteral("https://www.youtube.com/"
                                                  "embed/dQw4w9WgXcQ")),
                 QStringLiteral("dQw4w9WgXcQ"));
        QCOMPARE(pc.extractVideoId(QStringLiteral("   ")), QString());
    }

    void timestampAndChapterParsing() {
        bool ok = false;
        QCOMPARE(PlayerController::parseTimestamp(QStringLiteral("02:35"), &ok),
                 155.0);
        QVERIFY(ok);
        QCOMPARE(
            PlayerController::parseTimestamp(QStringLiteral("1:02:03"), &ok),
            3723.0);
        QVERIFY(ok);
        QCOMPARE(PlayerController::formatTimestamp(155.0),
                 QStringLiteral("2:35"));
        QCOMPARE(PlayerController::formatTimestamp(3723.0),
                 QStringLiteral("1:02:03"));

        const QString desc = QStringLiteral("0:00 Intro\n"
                                            "01:30 Setup & Build\n"
                                            "12:45 Final Benchmark\n");
        const QVariantList
            ch = PlayerController::extractChaptersFromDescription(desc);
        QCOMPARE(ch.size(), 3);
        QCOMPARE(ch[0].toMap().value(QStringLiteral("title")).toString(),
                 QStringLiteral("Intro"));
        QCOMPARE(ch[1].toMap().value(QStringLiteral("startTime")).toDouble(),
                 90.0);
        QCOMPARE(ch[2].toMap().value(QStringLiteral("title")).toString(),
                 QStringLiteral("Final Benchmark"));
    }

    void jsonExtractionAndPublishedDates() {
        const QString html = QStringLiteral("<html><script>var ytInitialData = "
                                            "{\"a\": 1, \"nested\": {\"b\": "
                                            "\"hello}\"}};</script></html>");
        const QJsonObject obj = PlayerController::extractJsonObject(
            html, QStringLiteral("var ytInitialData = "));
        QCOMPARE(obj.value(QStringLiteral("a")).toInt(), 1);
        QCOMPARE(obj.value(QStringLiteral("nested"))
                     .toObject()
                     .value(QStringLiteral("b"))
                     .toString(),
                 QStringLiteral("hello}"));

        qint64 age = 0;
        QCOMPARE(SckdYouTube::formatPublishedDate(QStringLiteral("3 hours ago"),
                                                  age),
                 QStringLiteral("3 hours ago"));
        QCOMPARE(age, 3LL * 3600LL);

        SckdYouTube::formatPublishedDate(QStringLiteral("Live"), age);
        QCOMPARE(age, 0LL);
    }

    void shortsDetectionInLatestFeed() {
        QVERIFY(SckdYouTube::isShortEntry(QStringLiteral("https://"
                                                         "www.youtube.com/"
                                                         "shorts/abc123def45"),
                                          QStringLiteral("Cool trick")));
        QVERIFY(SckdYouTube::isShortEntry(QStringLiteral("https://"
                                                         "www.youtube.com/"
                                                         "watch?v=abc123def45"),
                                          QStringLiteral("Quick tip #shorts")));
        QVERIFY(SckdYouTube::isShortEntry(QStringLiteral("https://"
                                                         "www.youtube.com/"
                                                         "watch?v=abc123def45"),
                                          QStringLiteral("Quick tip #Shorts")));
        QVERIFY(!SckdYouTube::isShortEntry(QStringLiteral("https://"
                                                          "www.youtube.com/"
                                                          "watch?v="
                                                          "abc123def45"),
                                           QStringLiteral("Full Documentary "
                                                          "Episode 1")));
    }

    void highVolumeMaxAgeFilter() {
        const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
        QCOMPARE(SckdYouTube::kHighVolumeMaxAgeSecs, 3LL * 86400LL);
        QVERIFY(SckdYouTube::isWithinMaxAge(
            nowUtc.addSecs(-3600), nowUtc, SckdYouTube::kHighVolumeMaxAgeSecs));
        QVERIFY(
            SckdYouTube::isWithinMaxAge(nowUtc.addSecs(-3LL * 86400LL),
                                        nowUtc,
                                        SckdYouTube::kHighVolumeMaxAgeSecs));
        QVERIFY(
            !SckdYouTube::isWithinMaxAge(nowUtc.addSecs(-3LL * 86400LL - 60),
                                         nowUtc,
                                         SckdYouTube::kHighVolumeMaxAgeSecs));
        QVERIFY(!SckdYouTube::isWithinMaxAge(
            QDateTime(), nowUtc, SckdYouTube::kHighVolumeMaxAgeSecs));
    }

    void debugPageDisabledByDefaultAndToggleable() {
        PlayerController pc(QStringLiteral("Test"),
                            QStringLiteral("127.0.0.1"),
                            8080,
                            QString(),
                            true);
        QCOMPARE(pc.debugPageEnabled(), false);

        QSignalSpy spy(&pc, &PlayerController::debugPageEnabledChanged);
        pc.setDebugPageEnabled(true);
        QCOMPARE(pc.debugPageEnabled(), true);
        QCOMPARE(spy.count(), 1);

        pc.setDebugPageEnabled(false);
        QCOMPARE(pc.debugPageEnabled(), false);
        QCOMPARE(spy.count(), 2);
    }

    void maxVideoQualityCappingAndPersistence() {
        PlayerController pc(QStringLiteral("Test"),
                            QStringLiteral("127.0.0.1"),
                            8080,
                            QString(),
                            true);
        QCOMPARE(pc.maxVideoQuality(), QStringLiteral("auto"));
        QCOMPARE(pc.effectiveVideoQuality(QStringLiteral("auto")),
                 QStringLiteral("auto"));
        QCOMPARE(pc.effectiveVideoQuality(QStringLiteral("hd1080")),
                 QStringLiteral("hd1080"));

        QSignalSpy spy(&pc, &PlayerController::maxVideoQualityChanged);
        pc.setMaxVideoQuality(QStringLiteral("hd720"));
        QCOMPARE(pc.maxVideoQuality(), QStringLiteral("hd720"));
        QCOMPARE(spy.count(), 1);

        // Default video quality applies to each new video; user can override
        // higher per video
        QCOMPARE(pc.effectiveVideoQuality(QStringLiteral("auto")),
                 QStringLiteral("auto"));
        QCOMPARE(pc.effectiveVideoQuality(QStringLiteral("hd1080")),
                 QStringLiteral("hd1080"));
        QCOMPARE(pc.effectiveVideoQuality(QStringLiteral("medium")),
                 QStringLiteral("medium"));

        pc.setMaxVideoQuality(QStringLiteral("auto"));
        QCOMPARE(pc.effectiveVideoQuality(QStringLiteral("hd1080")),
                 QStringLiteral("hd1080"));
    }
};

QTEST_MAIN(TestYoutubeParsers)
#include "tst_youtube_parsers.moc"
