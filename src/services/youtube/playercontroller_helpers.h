#pragma once

#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>
#include <algorithm>
#include <functional>
#include <limits>

namespace SckdYouTube {

constexpr const char* kAllLatestChannelId = "__all_followed_latest__";
constexpr const char* kHighVolumeChannelId = "__high_volume__";
constexpr const char* kFavoritesChannelId = "__favorite_videos__";
constexpr const char* kHistoryChannelId = "__watch_history__";
constexpr const char* kSearchChannelId = "__youtube_search__";
constexpr qint64 kHighVolumeMaxAgeSecs = 3LL * 86400LL;
constexpr qint64 kLatestInitialMaxAgeSecs = 3LL * 86400LL;
constexpr qint64 kLatestLoadMoreStepSecs = 2LL * 86400LL;

inline qint64 nextLatestMaxAgeSecs(qint64 currentMaxAgeSecs) {
    return currentMaxAgeSecs + kLatestLoadMoreStepSecs;
}

inline bool looksLikeChannelId(const QString& s) {
    static const QRegularExpression re(QStringLiteral("^UC[a-zA-Z0-9_-]{22}$"));
    return re.match(s.trimmed()).hasMatch();
}

inline QString extractChannelTitleFromHtml(const QByteArray& htmlBytes) {
    const QString html = QString::fromUtf8(htmlBytes);
    static const QRegularExpression ogTitleRe(QStringLiteral("<meta\\s+"
                                                             "property=[\"']og:"
                                                             "title[\"']\\s+"
                                                             "content=[\"']([^"
                                                             "\"']+)[\"']"));
    static const QRegularExpression ogTitleRevRe(QStringLiteral("<meta\\s+"
                                                                "content=[\"']("
                                                                "[^\"']+)[\"']"
                                                                "\\s+"
                                                                "property=[\"']"
                                                                "og:title[\"'"
                                                                "]"));
    static const QRegularExpression nameTitleRe(QStringLiteral("<meta\\s+name=["
                                                               "\"']title[\"']"
                                                               "\\s+"
                                                               "content=[\"'](["
                                                               "^\"']+)[\"']"));

    QRegularExpressionMatch m = ogTitleRe.match(html);
    if (!m.hasMatch()) {
        m = ogTitleRevRe.match(html);
    }
    if (!m.hasMatch()) {
        m = nameTitleRe.match(html);
    }
    if (!m.hasMatch()) {
        return {};
    }
    QString title = m.captured(1).trimmed();
    title.replace(QLatin1String("&amp;"), QLatin1String("&"));
    title.replace(QLatin1String("&quot;"), QLatin1String("\""));
    title.replace(QLatin1String("&#39;"), QLatin1String("'"));
    title.replace(QLatin1String("&apos;"), QLatin1String("'"));
    title.replace(QLatin1String("&lt;"), QLatin1String("<"));
    title.replace(QLatin1String("&gt;"), QLatin1String(">"));
    title = title.trimmed();
    if (title.isEmpty()
        || title.compare(QLatin1String("YouTube"), Qt::CaseInsensitive) == 0
        || looksLikeChannelId(title)) {
        return {};
    }
    return title;
}

inline double extractDurationSecondsFromHtml(const QByteArray& htmlBytes) {
    const QString html = QString::fromUtf8(htmlBytes);
    static const QRegularExpression lenRe(QStringLiteral("\"lengthSeconds\"\\s*"
                                                         ":\\s*\"(\\d+)\""));
    if (const auto m = lenRe.match(html); m.hasMatch()) {
        bool ok = false;
        const double secs = m.captured(1).toDouble(&ok);
        if (ok && secs > 0.0) {
            return secs;
        }
    }
    static const QRegularExpression isoRe(QStringLiteral("itemprop="
                                                         "\"duration\"\\s+"
                                                         "content=\"PT"
                                                         "(?:(\\d+)H)?(?:(\\d+)"
                                                         "M)?(?:(\\d+)S)?\""));
    if (const auto m = isoRe.match(html); m.hasMatch()) {
        const double h = m.captured(1).toDouble();
        const double min = m.captured(2).toDouble();
        const double s = m.captured(3).toDouble();
        const double total = h * 3600.0 + min * 60.0 + s;
        if (total > 0.0) {
            return total;
        }
    }
    return 0.0;
}

inline bool isWithinMaxAge(const QDateTime& pubDt,
                           const QDateTime& nowUtc,
                           qint64 maxAgeSecs) {
    if (!pubDt.isValid()) {
        return false;
    }
    return pubDt.secsTo(nowUtc) <= maxAgeSecs;
}

inline bool shouldFetchChannelForLatest(qint64 lastPublishedSecs,
                                        qint64 nowEpochSecs,
                                        qint64 maxAgeSecs) {
    if (lastPublishedSecs <= 0 || maxAgeSecs <= 0) {
        return true;
    }
    return (nowEpochSecs - lastPublishedSecs) <= maxAgeSecs;
}

inline int countWithinMaxAge(const QVariantList& videos,
                             qint64 nowEpochSecs,
                             qint64 maxAgeSecs) {
    int count = 0;
    for (const QVariant& v : videos) {
        const qint64 pubSecs = v.toMap()
                                   .value(QStringLiteral("publishedSecs"))
                                   .toLongLong();
        if (pubSecs > 0 && (nowEpochSecs - pubSecs) <= maxAgeSecs) {
            ++count;
        }
    }
    return count;
}

inline bool shouldRetryRssFetch(int attempt,
                                int httpStatus,
                                bool isTimeout,
                                bool parseError) {
    if (attempt >= 3) {
        return false;
    }
    if (isTimeout || parseError) {
        return true;
    }
    return httpStatus == 0 || httpStatus == 404 || httpStatus == 429
        || httpStatus >= 500;
}

inline int rssRetryDelayMs(int attempt) {
    if (attempt <= 0) {
        return 3000;
    }
    if (attempt == 1) {
        return 6000;
    }
    return 12000;
}

inline QString formatAgeLabel(const QDateTime& dt) {
    if (!dt.isValid()) {
        return {};
    }
    const qint64 age = qMax<qint64>(0,
                                    dt.secsTo(QDateTime::currentDateTimeUtc()));
    if (age < 3600)
        return QString("%1m ago").arg(qMax<qint64>(1, age / 60));
    if (age < 86400)
        return QString("%1h ago").arg(age / 3600);
    if (age < 7 * 86400)
        return QString("%1d ago").arg(age / 86400);
    return dt.toLocalTime().toString("MMM d, yyyy");
}

inline QString formatPublishedDate(const QString& rawPublished,
                                   qint64& outAgeSeconds) {
    outAgeSeconds = std::numeric_limits<qint64>::max();
    const QString s = rawPublished.trimmed();
    if (s.isEmpty()) {
        return {};
    }
    if (s.contains("just now", Qt::CaseInsensitive)
        || s.contains("watching", Qt::CaseInsensitive)
        || s.compare("live", Qt::CaseInsensitive) == 0) {
        outAgeSeconds = 0;
        return s;
    }

    static const QRegularExpression relRe(
        "(\\d+)\\s+(second|sec|minute|min|hour|hr|day|week|month|mo|year|yr)s?"
        "\\s+ago",
        QRegularExpression::CaseInsensitiveOption);
    const auto m = relRe.match(s);
    if (m.hasMatch()) {
        const qint64 n = m.captured(1).toLongLong();
        const QString unit = m.captured(2).toLower();
        qint64 mult = 1;
        if (unit == "minute" || unit == "min")
            mult = 60;
        else if (unit == "hour" || unit == "hr")
            mult = 3600;
        else if (unit == "day")
            mult = 86400;
        else if (unit == "week")
            mult = 7 * 86400;
        else if (unit == "month" || unit == "mo")
            mult = 30 * 86400;
        else if (unit == "year" || unit == "yr")
            mult = 365 * 86400;

        outAgeSeconds = n * mult;
        if (outAgeSeconds < 30LL * 86400LL) {
            return s;
        }
        const QDateTime dt = QDateTime::currentDateTime().addSecs(
            -outAgeSeconds);
        return dt.toString("MMM d, yyyy");
    }

    const QDate absDate = QDate::fromString(s, "MMM d, yyyy");
    if (absDate.isValid()) {
        outAgeSeconds = qMax<qint64>(
            0, absDate.startOfDay().secsTo(QDateTime::currentDateTime()));
        return s;
    }
    return s;
}

inline QString extractJsonText(const QJsonValue& val) {
    if (!val.isObject()) {
        return {};
    }
    const QJsonObject obj = val.toObject();
    if (obj.contains("simpleText")) {
        return obj.value("simpleText").toString().trimmed();
    }
    const QJsonArray runs = obj.value("runs").toArray();
    QString out;
    for (const QJsonValue& r : runs) {
        out.append(r.toObject().value("text").toString());
    }
    return out.trimmed();
}

inline bool isShortEntry(const QString& linkHref, const QString& title) {
    if (linkHref.contains(QLatin1String("/shorts/"), Qt::CaseInsensitive)) {
        return true;
    }
    static const QRegularExpression shortsTagRe(
        QStringLiteral("(?:^|\\s)#shorts\\b"),
        QRegularExpression::CaseInsensitiveOption);
    return shortsTagRe.match(title).hasMatch();
}

inline bool isMembersOnlyVideoRenderer(const QJsonObject& vr) {
    const QJsonArray badges = vr.value(QStringLiteral("badges")).toArray();
    for (const QJsonValue& b : badges) {
        const QJsonObject mbr = b.toObject()
                                    .value(QStringLiteral("metadataBadgeRendere"
                                                          "r"))
                                    .toObject();
        if (mbr.isEmpty()) {
            continue;
        }
        const QString style = mbr.value(QStringLiteral("style")).toString();
        if (style == QLatin1String("BADGE_STYLE_TYPE_MEMBERS_ONLY")) {
            return true;
        }
        const QString label = mbr.value(QStringLiteral("label")).toString();
        if (label.contains(QLatin1String("Members only"),
                           Qt::CaseInsensitive)) {
            return true;
        }
        const QString iconType = mbr.value(QStringLiteral("icon"))
                                     .toObject()
                                     .value(QStringLiteral("iconType"))
                                     .toString();
        if (iconType == QLatin1String("SPONSORSHIP_STAR")) {
            return true;
        }
        const QString a11y = mbr.value(QStringLiteral("accessibilityData"))
                                 .toObject()
                                 .value(QStringLiteral("label"))
                                 .toString();
        if (a11y.contains(QLatin1String("Members only"), Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

inline bool extractAccountWatchProgress(const QJsonObject& playerResp,
                                        const QJsonObject& initialData,
                                        double& outSeconds,
                                        double& outDuration,
                                        int& outPercent) {
    outSeconds = 0.0;
    outDuration = 0.0;
    outPercent = 0;

    if (!playerResp.isEmpty()) {
        const QJsonObject details = playerResp
                                        .value(QStringLiteral("videoDetai"
                                                              "ls"))
                                        .toObject();
        bool ok = false;
        const double len = details.value(QStringLiteral("lengthSeconds"))
                               .toString()
                               .toDouble(&ok);
        if (ok && len > 0.0) {
            outDuration = len;
        } else if (details.value(QStringLiteral("lengthSeconds")).isDouble()) {
            outDuration = qMax(
                0.0, details.value(QStringLiteral("lengthSeconds")).toDouble());
        }

        const double startSecs = playerResp
                                     .value(QStringLiteral("playerConfig"))
                                     .toObject()
                                     .value(QStringLiteral("playbackStartConfi"
                                                           "g"))
                                     .toObject()
                                     .value(QStringLiteral("startSeconds"))
                                     .toDouble();
        if (startSecs > 0.0) {
            outSeconds = startSecs;
            if (outDuration > 0.0) {
                outPercent = qBound(
                    0, qRound((outSeconds / outDuration) * 100.0), 100);
            }
            return outPercent > 0 || outSeconds > 0.0;
        }
    }

    // Fallback: scan ytInitialData for resume-playback percentage overlays
    int bestPct = 0;
    std::function<void(const QJsonValue&)> walk = [&](const QJsonValue& node) {
        if (bestPct >= 100) {
            return;
        }
        if (node.isObject()) {
            const QJsonObject obj = node.toObject();
            if (obj.contains(QStringLiteral("thumbnailOverlayResumePlaybackRend"
                                            "erer"))) {
                const int p = obj.value(QStringLiteral("thumbnailOverlayResumeP"
                                                       "laybackRenderer"))
                                  .toObject()
                                  .value(QStringLiteral("percentDurationWatche"
                                                        "d"))
                                  .toInt();
                bestPct = qMax(bestPct, p);
            }
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                walk(it.value());
            }
        } else if (node.isArray()) {
            for (const QJsonValue& v : node.toArray()) {
                walk(v);
            }
        }
    };
    if (!initialData.isEmpty()) {
        walk(initialData);
    }
    if (bestPct > 0) {
        outPercent = qBound(0, bestPct, 100);
        if (outDuration > 0.0) {
            outSeconds = (outPercent / 100.0) * outDuration;
        }
        return true;
    }
    return false;
}

inline bool isPublishedSince(qint64 pubSecs, qint64 lastLoadSecs) {
    if (lastLoadSecs <= 0) {
        return true;
    }
    return pubSecs > 0 && pubSecs >= lastLoadSecs;
}

inline bool hasNewVideos(const QVariantList& cached,
                         const QVariantList& fresh) {
    QSet<QString> existingIds;
    existingIds.reserve(cached.size());
    for (const QVariant& v : cached) {
        const QString
            vid = v.toMap().value(QStringLiteral("videoId")).toString();
        if (!vid.isEmpty()) {
            existingIds.insert(vid);
        }
    }
    for (const QVariant& v : fresh) {
        const QString
            vid = v.toMap().value(QStringLiteral("videoId")).toString();
        if (!vid.isEmpty() && !existingIds.contains(vid)) {
            return true;
        }
    }
    return false;
}

inline QVariantList mergeVideosByNewest(const QVariantList& fresh,
                                        const QVariantList& cached) {
    QVariantList merged;
    QSet<QString> seenIds;
    merged.reserve(fresh.size() + cached.size());
    for (const QVariant& v : fresh) {
        const QString
            vid = v.toMap().value(QStringLiteral("videoId")).toString();
        if (!vid.isEmpty() && !seenIds.contains(vid)) {
            seenIds.insert(vid);
            merged.append(v);
        }
    }
    for (const QVariant& v : cached) {
        const QString
            vid = v.toMap().value(QStringLiteral("videoId")).toString();
        if (!vid.isEmpty() && !seenIds.contains(vid)) {
            seenIds.insert(vid);
            merged.append(v);
        }
    }
    std::sort(
        merged.begin(), merged.end(), [](const QVariant& a, const QVariant& b) {
            return a.toMap().value(QStringLiteral("publishedSecs")).toLongLong()
                > b.toMap().value(QStringLiteral("publishedSecs")).toLongLong();
        });
    return merged;
}

} // namespace SckdYouTube
