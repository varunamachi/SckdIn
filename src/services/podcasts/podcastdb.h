#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class PodcastDb {
public:
    PodcastDb() = default;
    ~PodcastDb();

    bool open(const QString& dbPath);
    bool isOpen() const {
        return m_db.isOpen();
    }

    QVariantList loadFeeds() const;
    void upsertFeed(const QVariantMap& feed);
    void removeFeed(const QString& feedUrl);

    QVariantList loadEpisodes(const QString& feedUrl) const;
    void upsertEpisodes(const QString& feedUrl, const QVariantList& episodes);
    void updateEpisodeProgress(const QString& feedUrl,
                               const QString& guid,
                               double positionSecs,
                               bool played);

private:
    bool ensureSchema();

    QSqlDatabase m_db;
    QString m_connectionName;
};
