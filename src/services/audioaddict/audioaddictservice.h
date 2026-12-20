#pragma once

#include "../../core/serviceinterface.h"

#include <QAudioOutput>
#include <QHash>
#include <QMediaPlayer>
#include <QNetworkAccessManager>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

struct AudioAddictNetwork
{
    QString key;
    QString name;
    QString listenUrl;
    QString shortName;
    QString logoRelPath;
};

class AudioAddictService : public ServiceInterface
{
    Q_OBJECT
    Q_PROPERTY(QString listenKey READ listenKey NOTIFY listenKeyChanged)
    Q_PROPERTY(bool hasListenKey READ hasListenKey NOTIFY listenKeyChanged)
    Q_PROPERTY(QString quality READ quality NOTIFY qualityChanged)
    Q_PROPERTY(QVariantList networks READ networks CONSTANT)
    Q_PROPERTY(QString activeNetworkKey READ activeNetworkKey NOTIFY activeNetworkChanged)
    Q_PROPERTY(QString activeNetworkName READ activeNetworkName NOTIFY activeNetworkChanged)
    Q_PROPERTY(QString activeNetworkLogoUrl READ activeNetworkLogoUrl NOTIFY activeNetworkChanged)
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(QString selectedCategoryId READ selectedCategoryId NOTIFY selectedCategoryIdChanged)
    Q_PROPERTY(QVariantList likedTracks READ likedTracks NOTIFY likedTracksChanged)
    Q_PROPERTY(int favoritesCount READ favoritesCount NOTIFY favoritesChanged)
    Q_PROPERTY(int likedTracksCount READ likedTracksCount NOTIFY likedTracksChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(int currentChannelId READ currentChannelId NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelKey READ currentChannelKey NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelName READ currentChannelName NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelNetworkKey READ currentChannelNetworkKey NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelNetworkName READ currentChannelNetworkName NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelArt READ currentChannelArt NOTIFY currentChannelChanged)
    Q_PROPERTY(int currentTrackId READ currentTrackId NOTIFY currentTrackChanged)
    Q_PROPERTY(QString currentTrackTitle READ currentTrackTitle NOTIFY currentTrackChanged)
    Q_PROPERTY(QString currentTrackArtist READ currentTrackArtist NOTIFY currentTrackChanged)
    Q_PROPERTY(bool currentTrackLiked READ currentTrackLiked NOTIFY likedTracksChanged)
    Q_PROPERTY(bool currentTrackDisliked READ currentTrackDisliked NOTIFY likedTracksChanged)
    Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)

public:
    using ConfigGetter = std::function<QString(const QString &key, const QString &defaultValue)>;
    using ConfigSetter = std::function<void(const QString &key, const QString &value)>;

    explicit AudioAddictService(QObject *parent = nullptr);
    ~AudioAddictService() override;

    void setConfigStore(ConfigGetter getter, ConfigSetter setter);
    void setAssetsBaseDir(const QString &assetsDir);
    void setIconPath(const QString &path) { m_iconPath = path; }

    // ServiceInterface overrides
    QString serviceId() const override { return QStringLiteral("audioaddict"); }
    QString displayName() const override { return QStringLiteral("AudioAddict"); }
    QString description() const override { return QStringLiteral("DI.fm, RadioTunes, JazzRadio, ROCKRADIO.COM, Classical Radio, and Zen Radio (native API player)"); }
    QString iconUrl() const override;
    QVariantMap diagnostics() const override;

    QString listenKey() const { return m_listenKey; }
    bool hasListenKey() const { return !m_listenKey.isEmpty(); }
    QString quality() const { return m_quality; }
    QVariantList networks() const { return m_networksList; }
    QString activeNetworkKey() const { return m_activeNetworkKey; }
    QString activeNetworkName() const;
    QString activeNetworkLogoUrl() const;
    QVariantList channels() const { return m_filteredChannels; }
    QVariantList categories() const { return m_categories; }
    QString selectedCategoryId() const { return m_selectedCategoryId; }
    QVariantList likedTracks() const { return m_likedTracks; }
    int favoritesCount() const;
    int likedTracksCount() const { return m_likedTracks.size(); }
    bool loading() const { return m_loading; }
    bool isPlaying() const { return m_isPlaying; }
    int currentChannelId() const { return m_currentChannelId; }
    QString currentChannelKey() const { return m_currentChannelKey; }
    QString currentChannelName() const { return m_currentChannelName; }
    QString currentChannelNetworkKey() const { return m_currentChannelNetworkKey; }
    QString currentChannelNetworkName() const;
    QString currentChannelArt() const { return m_currentChannelArt; }
    int currentTrackId() const { return m_currentTrackId; }
    QString currentTrackTitle() const { return m_currentTrackTitle; }
    QString currentTrackArtist() const { return m_currentTrackArtist; }
    bool currentTrackLiked() const;
    bool currentTrackDisliked() const;
    int volume() const { return m_volume; }

public slots:
    void setListenKey(const QString &key);
    void setQuality(const QString &quality);
    void setSearchFilter(const QString &query);
    void selectNetwork(const QString &networkKey);
    void selectCategory(const QString &categoryId);
    void refreshChannels();
    void playChannel(const QVariantMap &channel);
    void toggleFollowChannel(int channelId);
    void unfollowChannel(int channelId);
    Q_INVOKABLE bool isChannelFollowed(int channelId) const;
    void togglePlayPause();
    void pausePlayback() override;
    void nextTrack();
    void likeCurrentTrack();
    void dislikeCurrentTrack();
    void removeLikedTrack(const QString &trackKey);
    void stop();
    void setVolume(int vol);

signals:
    void listenKeyChanged(const QString &key);
    void qualityChanged(const QString &quality);
    void activeNetworkChanged(const QString &networkKey);
    void channelsChanged();
    void categoriesChanged();
    void selectedCategoryIdChanged(const QString &categoryId);
    void favoritesChanged();
    void likedTracksChanged();
    void loadingChanged(bool loading);
    void isPlayingChanged(bool playing);
    void currentChannelChanged();
    void currentTrackChanged();
    void volumeChanged(int vol);

private:
    const AudioAddictNetwork *findNetwork(const QString &key) const;
    QString resolveLogoUrl(const QString &logoRelPath) const;
    void rebuildNetworksList();
    void loadSettings();
    void saveSettings() const;
    void loadLocalState();
    void saveLocalState() const;
    void applyFilter();
    void rebuildCategories();
    void fetchCategories(const QString &networkKey, const QString &shortName);
    void setError(const QString &msg);
    void setStatus(const QString &msg);
    void resolveAndPlayStream(const QString &networkKey, const QString &channelKey);
    void fetchCurrentTrack();
    QString currentTrackKey() const;
    QString scopedChannelKey(const QString &networkKey, int channelId) const;
    static QString normalizeAssetUrl(QString url);

    QString m_assetsBaseDir;
    QString m_iconPath;
    QList<AudioAddictNetwork> m_networks;
    QVariantList m_networksList;
    QString m_activeNetworkKey = QStringLiteral("di");

    QString m_listenKey;
    QString m_quality = QStringLiteral("premium_high");
    QString m_searchQuery;
    QString m_selectedCategoryId = QStringLiteral("__all__");

    // In-memory per-network cache so switching networks is instant
    QHash<QString, QVariantList> m_channelsByNetwork;
    QHash<QString, QVariantList> m_categoriesByNetwork;
    QVariantList m_filteredChannels;
    QVariantList m_categories;

    // Local persistence (stored in SQLite app_config)
    QSet<QString> m_followedScopedKeys; // "<networkKey>:<channelId>"
    QVariantList m_likedTracks;
    QSet<QString> m_dislikedTrackKeys;
    bool m_loading = false;

    bool m_isPlaying = false;
    int m_currentChannelId = 0;
    QString m_currentChannelKey;
    QString m_currentChannelName;
    QString m_currentChannelNetworkKey;
    QString m_currentChannelArt;
    int m_currentTrackId = 0;
    QString m_currentTrackTitle;
    QString m_currentTrackArtist;
    int m_volume = 80;

    QNetworkAccessManager *m_nam = nullptr;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOutput = nullptr;
    QTimer *m_trackPollTimer = nullptr;
    ConfigGetter m_getConfig;
    ConfigSetter m_setConfig;
};
