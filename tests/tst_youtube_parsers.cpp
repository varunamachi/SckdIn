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

    void latestFeedWindowAndRetryPolicy() {
        const qint64 nowSecs = 1700000000LL;
        QCOMPARE(SckdYouTube::kLatestInitialMaxAgeSecs, 3LL * 86400LL);

        QVariantList videos = {
            QVariantMap{{"videoId", "v1"}, {"publishedSecs", nowSecs - 3600}},
            QVariantMap{{"videoId", "v2"},
                        {"publishedSecs", nowSecs - 2LL * 86400LL}},
            QVariantMap{{"videoId", "v3"},
                        {"publishedSecs", nowSecs - 3LL * 86400LL}},
            QVariantMap{{"videoId", "v4"},
                        {"publishedSecs", nowSecs - 4LL * 86400LL}},
            QVariantMap{{"videoId", "v5"}, {"publishedSecs", 0}},
        };
        QCOMPARE(SckdYouTube::countWithinMaxAge(
                     videos, nowSecs, SckdYouTube::kLatestInitialMaxAgeSecs),
                 3);

        // Load more expands the Latest window by 2 days at a time.
        QCOMPARE(SckdYouTube::kLatestLoadMoreStepSecs, 2LL * 86400LL);
        const qint64 expandedMaxAge = SckdYouTube::nextLatestMaxAgeSecs(
            SckdYouTube::kLatestInitialMaxAgeSecs);
        QCOMPARE(expandedMaxAge, 5LL * 86400LL);
        QCOMPARE(
            SckdYouTube::countWithinMaxAge(videos, nowSecs, expandedMaxAge), 4);

        // Retry policy: up to 3 retries on transient HTTP errors, 404, 429,
        // 5xx, timeout, or XML parse error
        QVERIFY(SckdYouTube::shouldRetryRssFetch(0, 404, false, false));
        QVERIFY(SckdYouTube::shouldRetryRssFetch(1, 429, false, false));
        QVERIFY(SckdYouTube::shouldRetryRssFetch(2, 503, false, false));
        QVERIFY(SckdYouTube::shouldRetryRssFetch(0, 0, true, false));
        QVERIFY(SckdYouTube::shouldRetryRssFetch(1, 200, false, true));
        QVERIFY(!SckdYouTube::shouldRetryRssFetch(3, 503, false, false));
        QVERIFY(!SckdYouTube::shouldRetryRssFetch(0, 403, false, false));
        QCOMPARE(SckdYouTube::rssRetryDelayMs(0), 3000);
        QCOMPARE(SckdYouTube::rssRetryDelayMs(1), 6000);
        QCOMPARE(SckdYouTube::rssRetryDelayMs(2), 12000);
    }

    void accountWatchProgressExtraction() {
        double secs = 0.0;
        double dur = 0.0;
        int pct = 0;

        // Case 1: playbackStartConfig.startSeconds + videoDetails.lengthSeconds
        const QJsonObject playerResp{
            {"videoDetails", QJsonObject{{"lengthSeconds", "200"}}},
            {"playerConfig",
             QJsonObject{{"playbackStartConfig",
                          QJsonObject{{"startSeconds", 80.0}}}}}};
        QVERIFY(SckdYouTube::extractAccountWatchProgress(
            playerResp, QJsonObject(), secs, dur, pct));
        QCOMPARE(secs, 80.0);
        QCOMPARE(dur, 200.0);
        QCOMPARE(pct, 40);

        // Case 2: percentDurationWatched inside ytInitialData (e.g. from
        // resumePlaybackRenderer)
        const QJsonObject playerRespNoStart{
            {"videoDetails", QJsonObject{{"lengthSeconds", "100"}}}};
        const QJsonObject initialData{
            {"overlay",
             QJsonObject{{"thumbnailOverlayResumePlaybackRenderer",
                          QJsonObject{{"percentDurationWatched", 65}}}}}};
        QVERIFY(SckdYouTube::extractAccountWatchProgress(
            playerRespNoStart, initialData, secs, dur, pct));
        QCOMPARE(pct, 65);
        QCOMPARE(dur, 100.0);
        QCOMPARE(secs, 65.0);

        // Case 3: No progress present
        QVERIFY(!SckdYouTube::extractAccountWatchProgress(
            playerRespNoStart, QJsonObject(), secs, dur, pct));
    }

    void latestFeedCacheMergeAndAdditionDetection() {
        const QVariantList cached = {
            QVariantMap{
                {"videoId", "v2"}, {"title", "Old 2"}, {"publishedSecs", 200}},
            QVariantMap{
                {"videoId", "v1"}, {"title", "Old 1"}, {"publishedSecs", 100}},
        };

        // Same IDs -> no additions
        const QVariantList sameFresh = {
            QVariantMap{
                {"videoId", "v2"}, {"title", "Old 2"}, {"publishedSecs", 200}},
        };
        QVERIFY(!SckdYouTube::hasNewVideos(cached, sameFresh));

        // Contains v3 -> addition detected
        const QVariantList withNew = {
            QVariantMap{
                {"videoId", "v3"}, {"title", "New 3"}, {"publishedSecs", 300}},
            QVariantMap{{"videoId", "v2"},
                        {"title", "Updated 2"},
                        {"publishedSecs", 200}},
        };
        QVERIFY(SckdYouTube::hasNewVideos(cached, withNew));

        // Merge keeps v1 (transiently missing from fresh), prefers fresh v2,
        // includes v3, and sorts newest-first
        const QVariantList merged = SckdYouTube::mergeVideosByNewest(withNew,
                                                                     cached);
        QCOMPARE(merged.size(), 3);
        QCOMPARE(merged[0].toMap().value(QStringLiteral("videoId")).toString(),
                 QStringLiteral("v3"));
        QCOMPARE(merged[1].toMap().value(QStringLiteral("videoId")).toString(),
                 QStringLiteral("v2"));
        QCOMPARE(merged[1].toMap().value(QStringLiteral("title")).toString(),
                 QStringLiteral("Updated 2"));
        QCOMPARE(merged[2].toMap().value(QStringLiteral("videoId")).toString(),
                 QStringLiteral("v1"));

        // Incremental cache cutoff: accepts all when lastLoadSecs <= 0,
        // otherwise only videos published at or after lastLoadSecs.
        QVERIFY(SckdYouTube::isPublishedSince(100, 0));
        QVERIFY(SckdYouTube::isPublishedSince(0, 0));
        QVERIFY(!SckdYouTube::isPublishedSince(199, 200));
        QVERIFY(SckdYouTube::isPublishedSince(200, 200));
        QVERIFY(SckdYouTube::isPublishedSince(250, 200));
        QVERIFY(!SckdYouTube::isPublishedSince(0, 200));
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

    void channelIdHeuristicDetectsRawIds() {
        QVERIFY(SckdYouTube::looksLikeChannelId(QStringLiteral("UCYldxBSTvUwJiw"
                                                               "3haNlb123")));
        QVERIFY(!SckdYouTube::looksLikeChannelId(QStringLiteral("Veritasium")));
        QVERIFY(!SckdYouTube::looksLikeChannelId(QStringLiteral("UCShort")));
        QVERIFY(!SckdYouTube::looksLikeChannelId(QString()));
    }

    void extractDurationFromWatchHtml() {
        QCOMPARE(SckdYouTube::extractDurationSecondsFromHtml(QByteArray("..."
                                                                        "\"leng"
                                                                        "thSeco"
                                                                        "nds\":"
                                                                        "\"245"
                                                                        "\".."
                                                                        ".")),
                 245.0);
        QCOMPARE(SckdYouTube::extractDurationSecondsFromHtml(QByteArray("<meta "
                                                                        "itempr"
                                                                        "op="
                                                                        "\"dura"
                                                                        "tion\""
                                                                        " "
                                                                        "conten"
                                                                        "t="
                                                                        "\"PT1H"
                                                                        "2M3S\""
                                                                        ">")),
                 3723.0);
        QCOMPARE(SckdYouTube::extractDurationSecondsFromHtml(QByteArray("<meta "
                                                                        "itempr"
                                                                        "op="
                                                                        "\"dura"
                                                                        "tion\""
                                                                        " "
                                                                        "conten"
                                                                        "t="
                                                                        "\"PT4M"
                                                                        "15S\""
                                                                        ">")),
                 255.0);
        QCOMPARE(SckdYouTube::extractDurationSecondsFromHtml(QByteArray("no "
                                                                        "durati"
                                                                        "on "
                                                                        "her"
                                                                        "e")),
                 0.0);
    }

    void latestVideosDaysConfigurableAndPersisted() {
        PlayerController pc(QStringLiteral("Test"),
                            QStringLiteral("127.0.0.1"),
                            8080,
                            QString(),
                            true);
        QCOMPARE(pc.latestVideosDays(), 3);

        QSignalSpy spy(&pc, &PlayerController::latestVideosDaysChanged);
        pc.setLatestVideosDays(7);
        QCOMPARE(pc.latestVideosDays(), 7);
        QCOMPARE(spy.count(), 1);

        // Clamp bounds [1, 30]
        pc.setLatestVideosDays(0);
        QCOMPARE(pc.latestVideosDays(), 1);
        pc.setLatestVideosDays(99);
        QCOMPARE(pc.latestVideosDays(), 30);
    }

    void membersOnlyVideoDetection() {
        const QJsonObject byStyle{
            {"badges",
             QJsonArray{QJsonObject{
                 {"metadataBadgeRenderer",
                  QJsonObject{{"style", "BADGE_STYLE_TYPE_MEMBERS_ONLY"}}}}}}};
        QVERIFY(SckdYouTube::isMembersOnlyVideoRenderer(byStyle));

        const QJsonObject byLabel{
            {"badges",
             QJsonArray{
                 QJsonObject{{"metadataBadgeRenderer",
                              QJsonObject{{"label", "Members only"}}}}}}};
        QVERIFY(SckdYouTube::isMembersOnlyVideoRenderer(byLabel));

        const QJsonObject byIcon{
            {"badges",
             QJsonArray{QJsonObject{{"metadataBadgeRenderer",
                                     QJsonObject{{"icon",
                                                  QJsonObject{{"iconType",
                                                               "SPONSORSHIP_"
                                                               "STAR"}}}}}}}}};
        QVERIFY(SckdYouTube::isMembersOnlyVideoRenderer(byIcon));

        const QJsonObject byAccessibility{
            {"badges",
             QJsonArray{QJsonObject{
                 {"metadataBadgeRenderer",
                  QJsonObject{{"accessibilityData",
                               QJsonObject{{"label", "Members only"}}}}}}}}};
        QVERIFY(SckdYouTube::isMembersOnlyVideoRenderer(byAccessibility));

        const QJsonObject regularVideo{
            {"badges",
             QJsonArray{
                 QJsonObject{{"metadataBadgeRenderer",
                              QJsonObject{{"style", "BADGE_STYLE_TYPE_SIMPLE"},
                                          {"label", "4K"}}}},
                 QJsonObject{{"metadataBadgeRenderer",
                              QJsonObject{{"style", "BADGE_STYLE_TYPE_SIMPLE"},
                                          {"label", "CC"}}}}}}};
        QVERIFY(!SckdYouTube::isMembersOnlyVideoRenderer(regularVideo));
        QVERIFY(!SckdYouTube::isMembersOnlyVideoRenderer(QJsonObject{}));
    }

    void extractChannelTitleFromHtml() {
        QCOMPARE(SckdYouTube::extractChannelTitleFromHtml(QByteArray("<meta "
                                                                     "property="
                                                                     "\"og:"
                                                                     "title\" "
                                                                     "content="
                                                                     "\"Veritas"
                                                                     "ium &amp;"
                                                                     " Co\">")),
                 QStringLiteral("Veritasium & Co"));
        QCOMPARE(SckdYouTube::extractChannelTitleFromHtml(QByteArray("<meta "
                                                                     "content="
                                                                     "\"Real "
                                                                     "Channel\""
                                                                     " "
                                                                     "property="
                                                                     "\"og:"
                                                                     "title\""
                                                                     ">")),
                 QStringLiteral("Real Channel"));
        QCOMPARE(SckdYouTube::extractChannelTitleFromHtml(QByteArray("<meta "
                                                                     "name="
                                                                     "\"title\""
                                                                     " content="
                                                                     "\"Fallbac"
                                                                     "k"
                                                                     " Name\""
                                                                     ">")),
                 QStringLiteral("Fallback Name"));
        // Reject generic "YouTube" and raw UC... channel IDs
        QCOMPARE(SckdYouTube::extractChannelTitleFromHtml(QByteArray("<meta "
                                                                     "property="
                                                                     "\"og:"
                                                                     "title\" "
                                                                     "content="
                                                                     "\"YouTube"
                                                                     "\">")),
                 QString());
        QCOMPARE(SckdYouTube::extractChannelTitleFromHtml(QByteArray("<meta "
                                                                     "property="
                                                                     "\"og:"
                                                                     "title\" "
                                                                     "content="
                                                                     "\"UC12345"
                                                                     "6"
                                                                     "789012345"
                                                                     "6789012\""
                                                                     ">")),
                 QString());
    }

    void shouldFetchChannelForLatestFilter() {
        const qint64 nowSecs = 1700000000LL;
        const qint64 threeDays = 3LL * 86400LL;
        // Unknown lastPublishedSecs (0) -> always fetch
        QVERIFY(
            SckdYouTube::shouldFetchChannelForLatest(0, nowSecs, threeDays));
        // Published within window -> fetch
        QVERIFY(SckdYouTube::shouldFetchChannelForLatest(
            nowSecs - 3600, nowSecs, threeDays));
        QVERIFY(SckdYouTube::shouldFetchChannelForLatest(
            nowSecs - threeDays, nowSecs, threeDays));
        // Older than window -> skip
        QVERIFY(!SckdYouTube::shouldFetchChannelForLatest(
            nowSecs - threeDays - 60, nowSecs, threeDays));
    }
};

QTEST_MAIN(TestYoutubeParsers)
#include "tst_youtube_parsers.moc"
