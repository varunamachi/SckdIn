#pragma once

#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QString>
#include <QtGlobal>
#include <limits>

namespace SckdYouTube {

constexpr const char* kAllLatestChannelId = "__all_followed_latest__";
constexpr const char* kHighVolumeChannelId = "__high_volume__";
constexpr const char* kFavoritesChannelId = "__favorite_videos__";
constexpr const char* kHistoryChannelId = "__watch_history__";
constexpr const char* kSearchChannelId = "__youtube_search__";
constexpr qint64 kHighVolumeMaxAgeSecs = 3LL * 86400LL;

inline bool isWithinMaxAge(const QDateTime& pubDt,
                           const QDateTime& nowUtc,
                           qint64 maxAgeSecs) {
    if (!pubDt.isValid()) {
        return false;
    }
    return pubDt.secsTo(nowUtc) <= maxAgeSecs;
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

} // namespace SckdYouTube
