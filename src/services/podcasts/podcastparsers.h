#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QXmlStreamReader>

namespace SckdPodcast {

struct ParsedFeed {
    QString feedUrl;
    QString title;
    QString author;
    QString description;
    QString artworkUrl;
    QVariantList episodes;
};

inline double parseDurationSecs(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty()) {
        return 0.0;
    }
    if (s.contains(':')) {
        const QStringList parts = s.split(':');
        double total = 0.0;
        for (const QString& p : parts) {
            bool ok = false;
            const double val = p.trimmed().toDouble(&ok);
            if (!ok || val < 0.0) {
                return 0.0;
            }
            total = total * 60.0 + val;
        }
        return total;
    }
    bool ok = false;
    const double secs = s.toDouble(&ok);
    return (ok && secs > 0.0) ? secs : 0.0;
}

inline ParsedFeed parseRssFeed(const QByteArray& xmlBytes,
                               const QString& feedUrl) {
    ParsedFeed feed;
    feed.feedUrl = feedUrl;

    QXmlStreamReader xml(xmlBytes);
    bool inChannel = false;
    bool inItem = false;

    QString guid, title, summary, pubDateStr, audioUrl, epArt, durStr;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            const QString qual = xml.qualifiedName().toString();
            if (name == QLatin1String("channel")) {
                inChannel = true;
            } else if (inChannel && name == QLatin1String("item")) {
                inItem = true;
                guid.clear();
                title.clear();
                summary.clear();
                pubDateStr.clear();
                audioUrl.clear();
                epArt.clear();
                durStr.clear();
            } else if (inItem) {
                if (name == QLatin1String("guid")) {
                    guid = xml.readElementText().trimmed();
                } else if (name == QLatin1String("title")) {
                    title = xml.readElementText().trimmed();
                } else if (name == QLatin1String("description")
                           || qual == QLatin1String("itunes:summary")) {
                    if (summary.isEmpty()) {
                        summary = xml.readElementText().trimmed();
                    }
                } else if (name == QLatin1String("pubDate")) {
                    pubDateStr = xml.readElementText().trimmed();
                } else if (qual == QLatin1String("itunes:duration")) {
                    durStr = xml.readElementText().trimmed();
                } else if (name == QLatin1String("enclosure")) {
                    const QString url = xml.attributes()
                                            .value(QLatin1String("url"))
                                            .toString()
                                            .trimmed();
                    if (!url.isEmpty()) {
                        audioUrl = url;
                    }
                } else if (qual == QLatin1String("itunes:image")) {
                    const QString href = xml.attributes()
                                             .value(QLatin1String("href"))
                                             .toString()
                                             .trimmed();
                    if (!href.isEmpty()) {
                        epArt = href;
                    }
                }
            } else if (inChannel) {
                if (name == QLatin1String("title") && feed.title.isEmpty()) {
                    feed.title = xml.readElementText().trimmed();
                } else if (qual == QLatin1String("itunes:author")
                           && feed.author.isEmpty()) {
                    feed.author = xml.readElementText().trimmed();
                } else if (name == QLatin1String("description")
                           && feed.description.isEmpty()) {
                    feed.description = xml.readElementText().trimmed();
                } else if (qual == QLatin1String("itunes:image")
                           && feed.artworkUrl.isEmpty()) {
                    feed.artworkUrl = xml.attributes()
                                          .value(QLatin1String("href"))
                                          .toString()
                                          .trimmed();
                } else if (name == QLatin1String("url")
                           && feed.artworkUrl.isEmpty()) {
                    const QString u = xml.readElementText().trimmed();
                    if (u.startsWith(QLatin1String("http"))) {
                        feed.artworkUrl = u;
                    }
                }
            }
        } else if (xml.isEndElement()) {
            const QString name = xml.name().toString();
            if (inItem && name == QLatin1String("item")) {
                inItem = false;
                if (!audioUrl.isEmpty() && !title.isEmpty()) {
                    if (guid.isEmpty()) {
                        guid = audioUrl;
                    }
                    QDateTime pubDt = QDateTime::fromString(pubDateStr,
                                                            Qt::RFC2822Date);
                    if (!pubDt.isValid()) {
                        pubDt = QDateTime::fromString(pubDateStr, Qt::ISODate);
                    }
                    const qint64 pubSecs = pubDt.isValid()
                        ? pubDt.toSecsSinceEpoch()
                        : 0;
                    const double durSecs = parseDurationSecs(durStr);
                    feed.episodes.append(QVariantMap{
                        {QStringLiteral("guid"), guid},
                        {QStringLiteral("feedUrl"), feedUrl},
                        {QStringLiteral("title"), title},
                        {QStringLiteral("summary"), summary},
                        {QStringLiteral("audioUrl"), audioUrl},
                        {QStringLiteral("artworkUrl"),
                         epArt.isEmpty() ? feed.artworkUrl : epArt},
                        {QStringLiteral("durationSecs"), durSecs},
                        {QStringLiteral("publishedSecs"), pubSecs},
                        {QStringLiteral("publishedLabel"),
                         pubDt.isValid()
                             ? pubDt.toLocalTime().toString(QStringLiteral("MMM"
                                                                           " d,"
                                                                           " yy"
                                                                           "y"
                                                                           "y"))
                             : QString()},
                        {QStringLiteral("positionSecs"), 0.0},
                        {QStringLiteral("played"), false},
                    });
                }
            } else if (name == QLatin1String("channel")) {
                inChannel = false;
            }
        }
    }
    return feed;
}

inline QVariantList parseItunesSearchJson(const QByteArray& jsonBytes) {
    QVariantList out;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes);
    if (!doc.isObject()) {
        return out;
    }
    const QJsonArray
        results = doc.object().value(QStringLiteral("results")).toArray();
    for (const QJsonValue& val : results) {
        const QJsonObject obj = val.toObject();
        const QString
            feedUrl = obj.value(QStringLiteral("feedUrl")).toString().trimmed();
        const QString title = obj.value(QStringLiteral("collectionName"))
                                  .toString()
                                  .trimmed();
        if (feedUrl.isEmpty() || title.isEmpty()) {
            continue;
        }
        QString art = obj.value(QStringLiteral("artworkUrl600"))
                          .toString()
                          .trimmed();
        if (art.isEmpty()) {
            art = obj.value(QStringLiteral("artworkUrl100"))
                      .toString()
                      .trimmed();
        }
        out.append(QVariantMap{
            {QStringLiteral("feedUrl"), feedUrl},
            {QStringLiteral("title"), title},
            {QStringLiteral("author"),
             obj.value(QStringLiteral("artistName")).toString().trimmed()},
            {QStringLiteral("artworkUrl"), art},
            {QStringLiteral("genre"),
             obj.value(QStringLiteral("primaryGenreName"))
                 .toString()
                 .trimmed()},
            {QStringLiteral("source"), QStringLiteral("itunes")},
        });
    }
    return out;
}

} // namespace SckdPodcast
