#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class FollowedChannelsDb : public QObject
{
    Q_OBJECT

public:
    explicit FollowedChannelsDb(QObject *parent = nullptr);
    ~FollowedChannelsDb() override;

    bool open(const QString &customPath = QString());
    bool isOpen() const { return m_db.isOpen(); }
    QString databasePath() const;
    static QString defaultDatabasePath();
    bool setDatabasePath(const QString &newPath, bool moveExisting, QString *errorOut = nullptr);

    QVariantList loadChannels() const;
    QStringList allTags() const;
    QStringList channelTags(const QString &channelId) const;

    // Returns true if the channel was newly inserted, false if it already existed (metadata updated).
    bool upsertChannel(const QVariantMap &channel);
    // Adds new channels from account subscriptions and updates metadata; NEVER removes existing FCs.
    int mergeAccountSubscriptions(const QVariantList &channels);
    bool removeChannel(const QString &channelId);

    void updateChannelTimestamp(const QString &channelId, qint64 lastPublishedSecs, const QString &lastPublishedLabel);
    void setChannelOrder(const QStringList &orderedChannelIds);
    void setExcludeFromLatest(const QString &channelId, bool excluded);

    void setChannelTags(const QString &channelId, const QStringList &tags);
    void addTagToChannel(const QString &channelId, const QString &tag);
    void removeTagFromChannel(const QString &channelId, const QString &tag);

    QVariantList loadFavoriteVideos() const;
    bool isFavoriteVideo(const QString &videoId) const;
    bool addFavoriteVideo(const QVariantMap &video);
    bool removeFavoriteVideo(const QString &videoId);

    void saveVideoProgress(const QString &videoId, double currentTime, double duration, int percentWatched);
    QHash<QString, int> loadAllVideoProgress() const;
    QHash<QString, double> loadAllVideoProgressTimes() const;
    int videoProgressPercent(const QString &videoId) const;

    // Generic key-value store for all app & service configurations (keeps config file for db_path only)
    QString getConfigValue(const QString &key, const QString &defaultValue = QString()) const;
    void setConfigValue(const QString &key, const QString &value);

    QJsonObject exportToJson() const;
    bool importFromJson(const QJsonObject &root, int *importedChannels = nullptr, int *importedFavorites = nullptr);

private:
    bool ensureSchema();

    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_customPath;
};
