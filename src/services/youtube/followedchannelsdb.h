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
    bool deleteVideoProgress(const QString &videoId);
    QHash<QString, int> loadAllVideoProgress() const;
    QHash<QString, double> loadAllVideoProgressTimes() const;
    int videoProgressPercent(const QString &videoId) const;

    QVariantList loadVideoHistory() const;
    bool addVideoHistoryEntry(const QVariantMap &video);
    bool removeVideoHistoryEntry(const QString &videoId);

    // Generic key-value store for all app & service configurations (keeps config file for db_path only)
    QString getConfigValue(const QString &key, const QString &defaultValue = QString()) const;
    void setConfigValue(const QString &key, const QString &value);

    // Dedicated AudioAddict tables (no JSON blob in app_config)
    QSet<QString> loadAaFollowedChannels() const;
    void setAaChannelFollowed(const QString &networkKey, int channelId, bool followed);

    QVariantList loadAaLikedTracks() const;
    void upsertAaLikedTrack(const QVariantMap &track);
    void removeAaLikedTrack(const QString &trackKey);

    QSet<QString> loadAaDislikedTracks() const;
    void setAaTrackDisliked(const QString &trackKey, bool disliked);

    QStringList loadAaStationOrder() const;
    void saveAaStationOrder(const QStringList &orderedNetworkKeys);

    QHash<QString, QStringList> loadAaChannelOrder() const;
    void saveAaChannelOrder(const QString &networkKey, const QStringList &orderedChannelKeys);

    QHash<QString, QString> loadAaSelectedCategories() const;
    void saveAaSelectedCategory(const QString &networkKey, const QString &categoryId);

    // Equalizer presets
    QVariantList loadEqPresets() const;
    bool upsertEqPreset(const QString &name, const QString &gainsJson, double preampDb = 0.0);
    bool deleteEqPreset(const QString &name);

    QJsonObject exportToJson() const;
    bool importFromJson(const QJsonObject &root, int *importedChannels = nullptr, int *importedFavorites = nullptr);

private:
    bool ensureSchema();

    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_customPath;
};
