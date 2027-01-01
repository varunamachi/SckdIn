#include <QVariantList>
#include <QVariantMap>
#include <QtTest>

#include "../src/services/podcasts/podcastparsers.h"
#include "../src/services/radio/radioparsers.h"

class TestPodcastsAndRadio : public QObject {
    Q_OBJECT

private slots:
    void parsePodcastRssFeed() {
        const QByteArray xml(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<rss version=\"2.0\" "
            "xmlns:itunes=\"http://www.itunes.com/dtds/podcast-1.0.dtd\">"
            "<channel>"
            "<title>Tech Talk</title>"
            "<description>Weekly engineering chat</description>"
            "<itunes:author>Jane Doe</itunes:author>"
            "<itunes:image href=\"https://example.com/art.jpg\"/>"
            "<item>"
            "<guid>ep-1</guid>"
            "<title>Episode 1: Qt 6</title>"
            "<pubDate>Mon, 01 Dec 2025 10:00:00 +0000</pubDate>"
            "<itunes:duration>01:02:03</itunes:duration>"
            "<enclosure url=\"https://cdn.example.com/ep1.mp3\" "
            "type=\"audio/mpeg\" length=\"12345\"/>"
            "</item>"
            "<item>"
            "<guid>ep-no-audio</guid>"
            "<title>Text Only Post</title>"
            "</item>"
            "<item>"
            "<guid>ep-2</guid>"
            "<title>Episode 2: libmpv</title>"
            "<itunes:duration>300</itunes:duration>"
            "<enclosure url=\"https://cdn.example.com/ep2.mp3\" "
            "type=\"audio/mpeg\"/>"
            "</item>"
            "</channel></rss>");

        const auto feed = SckdPodcast::parseRssFeed(
            xml, QStringLiteral("https://example.com/feed.xml"));
        QCOMPARE(feed.title, QStringLiteral("Tech Talk"));
        QCOMPARE(feed.author, QStringLiteral("Jane Doe"));
        QCOMPARE(feed.artworkUrl,
                 QStringLiteral("https://example.com/art.jpg"));
        QCOMPARE(feed.episodes.size(), 2);

        const QVariantMap ep1 = feed.episodes[0].toMap();
        QCOMPARE(ep1.value(QStringLiteral("guid")).toString(),
                 QStringLiteral("ep-1"));
        QCOMPARE(ep1.value(QStringLiteral("title")).toString(),
                 QStringLiteral("Episode 1: Qt 6"));
        QCOMPARE(ep1.value(QStringLiteral("audioUrl")).toString(),
                 QStringLiteral("https://cdn.example.com/ep1.mp3"));
        QCOMPARE(ep1.value(QStringLiteral("durationSecs")).toDouble(), 3723.0);

        const QVariantMap ep2 = feed.episodes[1].toMap();
        QCOMPARE(ep2.value(QStringLiteral("durationSecs")).toDouble(), 300.0);
    }

    void parseItunesPodcastSearch() {
        const QByteArray json("{\"results\":["
                              "{\"collectionName\":\"Syntax\","
                              "\"artistName\":\"Wes Bos\","
                              "\"feedUrl\":\"https://feed.syntax.fm/rss\","
                              "\"artworkUrl600\":\"https://example.com/"
                              "syntax600.jpg\","
                              "\"primaryGenreName\":\"Technology\"},"
                              "{\"collectionName\":\"No Feed "
                              "URL\",\"artistName\":\"Nobody\"}"
                              "]}");

        const QVariantList results = SckdPodcast::parseItunesSearchJson(json);
        QCOMPARE(results.size(), 1);
        const QVariantMap first = results[0].toMap();
        QCOMPARE(first.value(QStringLiteral("title")).toString(),
                 QStringLiteral("Syntax"));
        QCOMPARE(first.value(QStringLiteral("author")).toString(),
                 QStringLiteral("Wes Bos"));
        QCOMPARE(first.value(QStringLiteral("feedUrl")).toString(),
                 QStringLiteral("https://feed.syntax.fm/rss"));
        QCOMPARE(first.value(QStringLiteral("artworkUrl")).toString(),
                 QStringLiteral("https://example.com/syntax600.jpg"));
    }

    void parseSomaFmChannels() {
        const QByteArray json("{\"channels\":[{\"id\":\"groovesalad\","
                              "\"title\":\"Groove Salad\","
                              "\"description\":\"Ambient downtempo beats\","
                              "\"genre\":\"ambient|electronica\","
                              "\"largeimage\":\"https://somafm.com/img/"
                              "groovesalad.png\","
                              "\"playlists\":[{\"url\":\"https://somafm.com/"
                              "groovesalad.pls\","
                              "\"format\":\"mp3\",\"quality\":\"high\"}]}]}");

        const QVariantList channels = SckdRadio::parseSomaFmJson(json);
        QCOMPARE(channels.size(), 1);
        const QVariantMap c = channels[0].toMap();
        QCOMPARE(c.value(QStringLiteral("stationId")).toString(),
                 QStringLiteral("somafm:groovesalad"));
        QCOMPARE(c.value(QStringLiteral("name")).toString(),
                 QStringLiteral("Groove Salad"));
        QCOMPARE(c.value(QStringLiteral("streamUrl")).toString(),
                 QStringLiteral("https://ice1.somafm.com/groovesalad-128-mp3"));
        QCOMPARE(c.value(QStringLiteral("source")).toString(),
                 QStringLiteral("somafm"));
    }
};

QTEST_MAIN(TestPodcastsAndRadio)
#include "tst_podcasts_and_radio.moc"
