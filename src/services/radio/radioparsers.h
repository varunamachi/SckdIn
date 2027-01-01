#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace SckdRadio {

inline QVariantList parseSomaFmJson(const QByteArray& jsonBytes) {
    QVariantList out;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes);
    if (!doc.isObject()) {
        return out;
    }
    const QJsonArray
        channels = doc.object().value(QStringLiteral("channels")).toArray();
    for (const QJsonValue& val : channels) {
        const QJsonObject obj = val.toObject();
        const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
        const QString
            title = obj.value(QStringLiteral("title")).toString().trimmed();
        if (id.isEmpty() || title.isEmpty()) {
            continue;
        }
        QString
            art = obj.value(QStringLiteral("largeimage")).toString().trimmed();
        if (art.isEmpty()) {
            art = obj.value(QStringLiteral("image")).toString().trimmed();
        }
        // SomaFM provides direct Icecast MP3 streams at 128k for every channel.
        const QString streamUrl = QStringLiteral("https://ice1.somafm.com/"
                                                 "%1-128-mp3")
                                      .arg(id);
        out.append(QVariantMap{
            {QStringLiteral("stationId"), QStringLiteral("somafm:%1").arg(id)},
            {QStringLiteral("name"), title},
            {QStringLiteral("description"),
             obj.value(QStringLiteral("description")).toString().trimmed()},
            {QStringLiteral("streamUrl"), streamUrl},
            {QStringLiteral("artworkUrl"), art},
            {QStringLiteral("tags"),
             obj.value(QStringLiteral("genre"))
                 .toString()
                 .replace('|', QStringLiteral(", "))},
            {QStringLiteral("country"), QStringLiteral("USA")},
            {QStringLiteral("bitrate"), 128},
            {QStringLiteral("source"), QStringLiteral("somafm")},
            {QStringLiteral("isFavorite"), false},
        });
    }
    return out;
}

} // namespace SckdRadio
