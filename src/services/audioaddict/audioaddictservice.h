#pragma once

#include "../../core/serviceinterface.h"

#include <QHash>
#include <QNetworkAccessManager>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#ifdef HAVE_LIBMPV
    #include <mpv/client.h>
#endif

class FollowedChannelsDb;

struct AudioAddictNetwork {
    QString key;
    QString name;
    QString listenUrl;
    QString shortName;
    QString logoRelPath;
};

class AudioAddictService : public ServiceInterface {
    Q_OBJECT
    Q_PROPERTY(QString listenKey READ listenKey NOTIFY listenKeyChanged)
    Q_PROPERTY(bool hasListenKey READ hasListenKey NOTIFY listenKeyChanged)
    Q_PROPERTY(QString quality READ quality NOTIFY qualityChanged)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(QString activeNetworkKey READ activeNetworkKey NOTIFY
                   activeNetworkChanged)
    Q_PROPERTY(QString activeNetworkName READ activeNetworkName NOTIFY
                   activeNetworkChanged)
    Q_PROPERTY(QString activeNetworkLogoUrl READ activeNetworkLogoUrl NOTIFY
                   activeNetworkChanged)
    Q_PROPERTY(QString viewMode READ viewMode NOTIFY viewModeChanged)
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(
        QVariantList followedGroups READ followedGroups NOTIFY channelsChanged)
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(QString selectedCategoryId READ selectedCategoryId NOTIFY
                   selectedCategoryIdChanged)
    Q_PROPERTY(
        QVariantList likedTracks READ likedTracks NOTIFY likedTracksChanged)
    Q_PROPERTY(int favoritesCount READ favoritesCount NOTIFY favoritesChanged)
    Q_PROPERTY(int totalFavoritesCount READ totalFavoritesCount NOTIFY
                   favoritesChanged)
    Q_PROPERTY(
        int likedTracksCount READ likedTracksCount NOTIFY likedTracksChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(
        int currentChannelId READ currentChannelId NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelKey READ currentChannelKey NOTIFY
                   currentChannelChanged)
    Q_PROPERTY(QString currentChannelName READ currentChannelName NOTIFY
                   currentChannelChanged)
    Q_PROPERTY(QString currentChannelNetworkKey READ currentChannelNetworkKey
                   NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelNetworkName READ currentChannelNetworkName
                   NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelNetworkLogoUrl READ
                   currentChannelNetworkLogoUrl NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelArt READ currentChannelArt NOTIFY
                   currentChannelChanged)
    Q_PROPERTY(
        int currentTrackId READ currentTrackId NOTIFY currentTrackChanged)
    Q_PROPERTY(QString currentTrackTitle READ currentTrackTitle NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(QString currentTrackArtist READ currentTrackArtist NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(double currentTrackElapsed READ currentTrackElapsed NOTIFY
                   currentTrackProgressChanged)
    Q_PROPERTY(double currentTrackDuration READ currentTrackDuration NOTIFY
                   currentTrackProgressChanged)
    Q_PROPERTY(
        bool currentTrackLiked READ currentTrackLiked NOTIFY likedTracksChanged)
    Q_PROPERTY(bool currentTrackDisliked READ currentTrackDisliked NOTIFY
                   likedTracksChanged)
    Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)

public:
    using ConfigGetter = std::function<QString(const QString& key,
                                               const QString& defaultValue)>;
    using ConfigSetter = std::function<void(const QString& key,
                                            const QString& value)>;

    explicit AudioAddictService(QObject* parent = nullptr);
    ~AudioAddictService() override;

    void setConfigStore(ConfigGetter getter, ConfigSetter setter);
    void setDatabase(FollowedChannelsDb* db);
    void setAssetsBaseDir(const QString& assetsDir);
    void setIconPath(const QString& path) {
        m_iconPath = path;
    }

    // ServiceInterface overrides
    QString serviceId() const override {
        return QStringLiteral("audioaddict");
    }
    QString displayName() const override {
        return QStringLiteral("AudioAddict");
    }
    QString description() const override {
        return QStringLiteral("DI.fm, RadioTunes, JazzRadio, ROCKRADIO.COM, "
                              "Classical Radio, and Zen Radio (native API "
                              "player)");
    }
    QString iconUrl() const override;
    QVariantMap diagnostics() const override;

    // Unified playback contract overrides
    bool isPlaybackActive() const override {
        return m_isPlaying;
    }
    double playbackPosition() const override {
        return m_currentTrackElapsed;
    }
    double playbackDuration() const override {
        return m_currentTrackDuration;
    }
    int playbackVolume() const override {
        return m_volume;
    }
    QString mediaTitle() const override {
        return m_currentTrackTitle.isEmpty() ? m_currentChannelName
                                             : m_currentTrackTitle;
    }
    QString mediaSubtitle() const override {
        return m_currentTrackArtist.isEmpty() ? currentChannelNetworkName()
                                              : m_currentTrackArtist;
    }
    QString mediaArtUrl() const override {
        return m_currentChannelArt;
    }
    QString mediaItemId() const override {
        return m_currentChannelKey;
    }
    bool isLiveStream() const override {
        return true;
    }

    QString listenKey() const {
        return m_listenKey;
    }
    bool hasListenKey() const {
        return !m_listenKey.isEmpty();
    }
    QString quality() const {
        return m_quality;
    }
    QVariantList networks() const {
        return m_networksList;
    }
    QString activeNetworkKey() const {
        return m_activeNetworkKey;
    }
    QString activeNetworkName() const;
    QString activeNetworkLogoUrl() const;
    QString viewMode() const {
        return m_viewMode;
    }
    QVariantList channels() const {
        return m_filteredChannels;
    }
    QVariantList followedGroups() const {
        return m_followedGroups;
    }
    QVariantList categories() const {
        return m_categories;
    }
    QString selectedCategoryId() const {
        return m_selectedCategoryId;
    }
    QVariantList likedTracks() const {
        return m_likedTracks;
    }
    int favoritesCount() const;
    int totalFavoritesCount() const {
        return m_followedScopedKeys.size();
    }
    int likedTracksCount() const {
        return m_likedTracks.size();
    }
    bool loading() const {
        return m_loading;
    }
    bool isPlaying() const {
        return m_isPlaying;
    }
    int currentChannelId() const {
        return m_currentChannelId;
    }
    QString currentChannelKey() const {
        return m_currentChannelKey;
    }
    QString currentChannelName() const {
        return m_currentChannelName;
    }
    QString currentChannelNetworkKey() const {
        return m_currentChannelNetworkKey;
    }
    QString currentChannelNetworkName() const;
    QString currentChannelNetworkLogoUrl() const;
    QString currentChannelArt() const {
        return m_currentChannelArt;
    }
    QString currentStreamUrl() const {
        return m_currentStreamUrl;
    }
    int currentTrackId() const {
        return m_currentTrackId;
    }
    QString currentTrackTitle() const {
        return m_currentTrackTitle;
    }
    QString currentTrackArtist() const {
        return m_currentTrackArtist;
    }
    double currentTrackElapsed() const {
        return m_currentTrackElapsed;
    }
    double currentTrackDuration() const {
        return m_currentTrackDuration;
    }
    bool currentTrackLiked() const;
    bool currentTrackDisliked() const;
    int volume() const {
        return m_volume;
    }

public slots:
    void setListenKey(const QString& key);
    void setQuality(const QString& quality);
    void setSearchFilter(const QString& query);
    void selectNetwork(const QString& networkKey);
    void selectViewMode(const QString& mode);
    void moveNetworkToIndex(const QString& networkKey, int targetIndex);
    void selectCategory(const QString& categoryId);
    void refreshChannels();
    void playChannel(const QVariantMap& channel);
    void toggleFollowChannel(int channelId);
    void toggleFollowScopedChannel(const QString& networkKey, int channelId);
    void unfollowChannel(int channelId);
    void moveChannelToFilteredIndex(const QString& channelKey,
                                    int targetFilteredIndex);
    Q_INVOKABLE bool isChannelFollowed(int channelId) const;
    Q_INVOKABLE bool isScopedChannelFollowed(const QString& networkKey,
                                             int channelId) const;
    void togglePlayPause();
    void togglePlayback() override {
        togglePlayPause();
    }
    void pausePlayback() override;
    void nextTrack();
    void nextItem() override {
        nextTrack();
    }
    void likeCurrentTrack();
    void dislikeCurrentTrack();
    void removeLikedTrack(const QString& trackKey);
    void stop();
    void stopPlayback() override {
        stop();
    }
    void setVolume(int vol);
    void setPlaybackVolume(int vol) override {
        setVolume(vol);
    }
    void setAudioFilter(const QString& af) override;

signals:
    void listenKeyChanged(const QString& key);
    void qualityChanged(const QString& quality);
    void activeNetworkChanged(const QString& networkKey);
    void viewModeChanged(const QString& mode);
    void networksChanged();
    void channelsChanged();
    void categoriesChanged();
    void selectedCategoryIdChanged(const QString& categoryId);
    void favoritesChanged();
    void likedTracksChanged();
    void loadingChanged(bool loading);
    void isPlayingChanged(bool playing);
    void currentChannelChanged();
    void currentTrackChanged();
    void currentTrackProgressChanged();
    void volumeChanged(int vol);

private:
    const AudioAddictNetwork* findNetwork(const QString& key) const;
    QString resolveLogoUrl(const QString& logoRelPath) const;
    void rebuildNetworksList();
    void applySavedNetworkOrder();
    void loadSettings();
    void saveSettings() const;
    void loadLocalState();
    void saveLocalState() const;
    void applyFilter();
    void applySavedOrder(const QString& networkKey,
                         QVariantList& channels) const;
    void rebuildCategories();
    void fetchCategories(const QString& networkKey, const QString& shortName);
    void fetchMissingFollowedNetworks();
    void setError(const QString& msg);
    void setStatus(const QString& msg);
    void resolveAndPlayStream(const QString& networkKey,
                              const QString& channelKey);
    void fetchCurrentTrack();
    QString currentTrackKey() const;
    QString scopedChannelKey(const QString& networkKey, int channelId) const;
    static QString normalizeAssetUrl(QString url);

    QString m_assetsBaseDir;
    QString m_iconPath;
    QList<AudioAddictNetwork> m_networks;
    QVariantList m_networksList;
    QString m_activeNetworkKey = QStringLiteral("di");
    QString m_viewMode = QStringLiteral(
        "station"); // "station", "favorites", "liked_tracks"

    QString m_listenKey;
    QString m_quality = QStringLiteral("premium_high");
    QString m_searchQuery;
    QString m_selectedCategoryId = QStringLiteral("__all__");

    // In-memory per-network cache so switching networks is instant
    QHash<QString, QVariantList> m_channelsByNetwork;
    QHash<QString, QVariantList> m_categoriesByNetwork;
    QVariantList m_filteredChannels;
    QVariantList m_followedGroups;
    QVariantList m_categories;

    // Local persistence (stored in SQLite app_config)
    QSet<QString> m_followedScopedKeys; // "<networkKey>:<channelId>"
    QHash<QString, QStringList>
        m_channelOrderByNetwork; // "<networkKey>" -> ordered channel keys
    QHash<QString, QString>
        m_selectedCategoryByNetwork; // "<networkKey>" -> selected category id
    QStringList m_networkOrder; // ordered network keys
    QVariantList m_likedTracks;
    QSet<QString> m_dislikedTrackKeys;
    // Track loading per network so switching networks mid-load doesn't drop the
    // new request
    QString m_loadingNetworkKey;
    bool m_loading = false;

    bool m_isPlaying = false;
    int m_currentChannelId = 0;
    QString m_currentChannelKey;
    QString m_currentChannelName;
    QString m_currentChannelNetworkKey;
    QString m_currentChannelArt;
    QString m_currentStreamUrl;
    int m_currentTrackId = 0;
    QString m_currentTrackTitle;
    QString m_currentTrackArtist;
    qint64 m_currentTrackStartedAt = 0;
    double m_currentTrackElapsed = 0.0;
    double m_currentTrackDuration = 0.0;
    int m_volume = 80;

private slots:
    void onMpvEvents();

private:
#ifdef HAVE_LIBMPV
    void handleMpvEvent(mpv_event* event);
    void playStreamUrl(const QUrl& url);
    void stopMpv();
    mpv_handle* m_mpv = nullptr;
#endif
    QString m_audioFilter;

    QNetworkAccessManager* m_nam = nullptr;
    QTimer* m_trackPollTimer = nullptr;
    QTimer* m_progressTimer = nullptr;
    ConfigGetter m_getConfig;
    ConfigSetter m_setConfig;
    FollowedChannelsDb* m_db = nullptr;
};
