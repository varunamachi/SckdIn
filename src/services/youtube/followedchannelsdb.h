#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class FollowedChannelsDb : public QObject {
    Q_OBJECT

public:
    explicit FollowedChannelsDb(QObject* parent = nullptr);
    ~FollowedChannelsDb() override;

    bool open(const QString& customPath = QString());
    bool isOpen() const {
        return m_db.isOpen();
    }
    QString databasePath() const;
    static QString defaultDatabasePath();
    bool setDatabasePath(const QString& newPath,
                         bool moveExisting,
                         QString* errorOut = nullptr);

    QVariantList loadChannels() const;
    QStringList allTags() const;
    QStringList channelTags(const QString& channelId) const;

    // Returns true if the channel was newly inserted, false if it already
    // existed (metadata updated).
    bool upsertChannel(const QVariantMap& channel);
    // Adds new channels from account subscriptions and updates metadata; NEVER
    // removes existing FCs.
    int mergeAccountSubscriptions(const QVariantList& channels);
    bool removeChannel(const QString& channelId);

    void updateChannelTimestamp(const QString& channelId,
                                qint64 lastPublishedSecs,
                                const QString& lastPublishedLabel);
    void updateChannelTitle(const QString& channelId, const QString& title);
    void setChannelOrder(const QStringList& orderedChannelIds);
    void setExcludeFromLatest(const QString& channelId, bool excluded);
    void setHighVolume(const QString& channelId, bool highVolume);

    void setChannelTags(const QString& channelId, const QStringList& tags);
    void addTagToChannel(const QString& channelId, const QString& tag);
    void removeTagFromChannel(const QString& channelId, const QString& tag);

    QVariantList loadFavoriteVideos() const;
    bool isFavoriteVideo(const QString& videoId) const;
    bool addFavoriteVideo(const QVariantMap& video);
    bool removeFavoriteVideo(const QString& videoId);

    void saveVideoProgress(const QString& videoId,
                           double currentTime,
                           double duration,
                           int percentWatched);
    bool deleteVideoProgress(const QString& videoId);
    QHash<QString, int> loadAllVideoProgress() const;
    QHash<QString, double> loadAllVideoProgressTimes() const;
    int videoProgressPercent(const QString& videoId) const;

    QVariantList loadVideoHistory() const;
    bool addVideoHistoryEntry(const QVariantMap& video);
    bool updateVideoHistoryMetadata(const QString& videoId,
                                    const QString& title,
                                    const QString& channelId,
                                    const QString& channelTitle);
    bool removeVideoHistoryEntry(const QString& videoId);

    // Generic key-value store for all app & service configurations (keeps
    // config file for db_path only)
    QString getConfigValue(const QString& key,
                           const QString& defaultValue = QString()) const;
    void setConfigValue(const QString& key, const QString& value);

    // Dedicated AudioAddict tables (no JSON blob in app_config)
    QSet<QString> loadAaFollowedChannels() const;
    void setAaChannelFollowed(const QString& networkKey,
                              int channelId,
                              bool followed);

    QVariantList loadAaLikedTracks() const;
    void upsertAaLikedTrack(const QVariantMap& track);
    void removeAaLikedTrack(const QString& trackKey);

    QSet<QString> loadAaDislikedTracks() const;
    void setAaTrackDisliked(const QString& trackKey, bool disliked);

    QStringList loadAaStationOrder() const;
    void saveAaStationOrder(const QStringList& orderedNetworkKeys);

    QHash<QString, QStringList> loadAaChannelOrder() const;
    void saveAaChannelOrder(const QString& networkKey,
                            const QStringList& orderedChannelKeys);

    QHash<QString, QString> loadAaSelectedCategories() const;
    void saveAaSelectedCategory(const QString& networkKey,
                                const QString& categoryId);

    // Equalizer presets
    QVariantList loadEqPresets() const;
    bool upsertEqPreset(const QString& name,
                        const QString& gainsJson,
                        double preampDb = 0.0);
    bool deleteEqPreset(const QString& name);

    // Local Audio library
    QVariantList loadLocalAudioTracks(const QString& rootDir = QString()) const;
    bool upsertLocalAudioTrack(const QVariantMap& track);
    bool replaceLocalAudioTracksForDir(const QString& rootDir,
                                       const QVariantList& tracks);
    void clearLocalAudioTracks(const QString& rootDir = QString());
    void updateLocalAudioArt(const QString& filePath,
                             const QString& artPath,
                             const QString& artSource);
    bool deleteLocalAudioTrackByPath(const QString& filePath);
    bool updateLocalAudioTrackFix(const QString& filePath,
                                  const QString& artist,
                                  const QString& album,
                                  const QString& primaryArtist);
    bool updateLocalAudioTrackMetadata(const QString& filePath,
                                       const QString& title,
                                       const QString& artist,
                                       const QString& primaryArtist,
                                       const QString& album,
                                       const QString& genre,
                                       int year,
                                       int trackNumber);
    bool updateLocalAudioTrackGenre(const QString& filePath,
                                    const QString& genre);
    bool updateLocalAudioTrackArtist(const QString& filePath,
                                     const QString& artist,
                                     const QString& primaryArtist);
    bool updateLocalAudioTrackAlbum(const QString& filePath,
                                    const QString& album);
    QHash<QString, QString> loadLocalAudioGenreMap() const;
    bool seedDefaultLocalAudioGenreMapIfEmpty();
    bool setLocalAudioGenreMapping(const QString& narrowGenre,
                                   const QString& broadGenre);
    int renameLocalAudioGenre(const QString& oldGenre, const QString& newGenre);
    int renameLocalAudioBroadGenre(const QString& oldBroad,
                                   const QString& newBroad);
    int removeBrokenLocalAudioTracks(
        const QStringList& missingPaths = QStringList());
    void updateLocalAudioPrimaryArtistsBatch(
        const QHash<QString, QString>& primaryByPath);
    void updateLocalAudioHashesBatch(const QHash<QString, QString>& hashByPath);
    void updateLocalAudioTrackProgress(const QString& filePath,
                                       double positionSecs);
    void resetLocalAudioTrackProgress(const QString& filePath);
    void resetAllLocalAudioTrackProgress();
    QVariantMap loadLocalAudioTrackProgress(const QString& filePath) const;
    QVariantMap loadVideoProgressEntry(const QString& videoId) const;
    void incrementLocalAudioTrackPlayCount(const QString& filePath);
    void deleteConfigKey(const QString& key);
    void checkpointAndVacuum();

    // Local Audio playlists
    QVariantList loadLocalAudioPlaylists() const;
    int createLocalAudioPlaylist(const QString& name);
    bool renameLocalAudioPlaylist(int playlistId, const QString& newName);
    bool deleteLocalAudioPlaylist(int playlistId);
    QStringList loadLocalAudioPlaylistPaths(int playlistId) const;
    bool addLocalAudioPlaylistItem(int playlistId, const QString& filePath);
    bool removeLocalAudioPlaylistItem(int playlistId, const QString& filePath);

    // Local Audio play queue
    QStringList loadLocalAudioPlayQueue() const;
    void saveLocalAudioPlayQueue(const QStringList& filePaths);

    // Local Audio favorites (artists, albums, tracks)
    QVariantList loadLocalAudioFavorites() const;
    void setLocalAudioFavorite(const QString& itemType,
                               const QString& itemKey,
                               const QString& artist,
                               const QString& album,
                               const QString& title,
                               bool favorite);

    // Global play history across all services (last 30 days, deduplicated)
    QVariantList loadGlobalHistory(int maxAgeDays = 30) const;
    void recordGlobalHistory(const QString& serviceId,
                             const QString& itemKey,
                             const QString& title,
                             const QString& subtitle,
                             const QString& thumbnailUrl,
                             const QString& metaJson = QStringLiteral("{}"));
    void removeGlobalHistoryItem(const QString& serviceId,
                                 const QString& itemKey);
    void clearGlobalHistory();

    QJsonObject exportToJson(const QStringList& sections = QStringList()) const;
    bool importFromJson(const QJsonObject& root,
                        int* importedChannels = nullptr,
                        int* importedFavorites = nullptr,
                        const QStringList& sections = QStringList());

private:
    bool ensureSchema();

    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_customPath;
};
