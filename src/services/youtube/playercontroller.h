#pragma once

#include "../../core/serviceinterface.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class DialServer;
class FollowedChannelsDb;
class LoungeService;
class QProcess;
class QTimer;
class TestYoutubeParsers;

class PlayerController : public ServiceInterface {
    Q_OBJECT
    friend class TestYoutubeParsers;
    Q_PROPERTY(QString videoId READ videoId NOTIFY videoIdChanged)
    Q_PROPERTY(QString videoTitle READ videoTitle NOTIFY videoTitleChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(double currentTime READ currentTime NOTIFY currentTimeChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(
        double playbackSpeed READ playbackSpeed NOTIFY playbackSpeedChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceNameChanged)
    Q_PROPERTY(QString localIp READ localIp NOTIFY localIpChanged)
    Q_PROPERTY(int dialPort READ dialPort NOTIFY dialPortChanged)
    Q_PROPERTY(QString pairingCode READ pairingCode NOTIFY pairingCodeChanged)
    Q_PROPERTY(
        QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(bool isCasting READ isCasting NOTIFY isCastingChanged)
    Q_PROPERTY(bool isRemoteCast READ isRemoteCast NOTIFY isRemoteCastChanged)
    Q_PROPERTY(QString lastVideoId READ lastVideoId NOTIFY lastVideoIdChanged)
    Q_PROPERTY(
        bool senderConnected READ senderConnected NOTIFY senderConnectedChanged)
    Q_PROPERTY(QString senderName READ senderName NOTIFY senderNameChanged)
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY chaptersChanged)
    Q_PROPERTY(QString selectedQuality READ selectedQuality NOTIFY
                   selectedQualityChanged)
    Q_PROPERTY(
        QString currentQuality READ currentQuality NOTIFY currentQualityChanged)
    Q_PROPERTY(QVariantList availableQualities READ availableQualities NOTIFY
                   availableQualitiesChanged)
    Q_PROPERTY(QString selectedCaption READ selectedCaption NOTIFY
                   selectedCaptionChanged)
    Q_PROPERTY(QVariantList availableCaptions READ availableCaptions NOTIFY
                   availableCaptionsChanged)
    Q_PROPERTY(bool isSignedIn READ isSignedIn NOTIFY isSignedInChanged)
    Q_PROPERTY(bool tvCastMode READ tvCastMode NOTIFY tvCastModeChanged)
    Q_PROPERTY(QString tvCastUrl READ tvCastUrl NOTIFY tvCastUrlChanged)
    Q_PROPERTY(int currentVideoWatchedPercent READ currentVideoWatchedPercent
                   NOTIFY currentVideoWatchedPercentChanged)
    Q_PROPERTY(QVariantList subscribedChannels READ subscribedChannels NOTIFY
                   subscribedChannelsChanged)
    Q_PROPERTY(QVariantList followedChannels READ followedChannels NOTIFY
                   followedChannelsChanged)
    Q_PROPERTY(int followedChannelCount READ followedChannelCount NOTIFY
                   followedChannelsChanged)
    Q_PROPERTY(QStringList allTags READ allTags NOTIFY allTagsChanged)
    Q_PROPERTY(QString selectedTag READ selectedTag NOTIFY selectedTagChanged)
    Q_PROPERTY(
        bool fcCompactMode READ fcCompactMode NOTIFY fcCompactModeChanged)
    Q_PROPERTY(int seekStepSeconds READ seekStepSeconds WRITE setSeekStepSeconds
                   NOTIFY seekStepSecondsChanged)
    Q_PROPERTY(QString maxVideoQuality READ maxVideoQuality WRITE
                   setMaxVideoQuality NOTIFY maxVideoQualityChanged)
    Q_PROPERTY(bool debugPageEnabled READ debugPageEnabled WRITE
                   setDebugPageEnabled NOTIFY debugPageEnabledChanged)
    Q_PROPERTY(bool useNativeWindowFrame READ useNativeWindowFrame WRITE
                   setUseNativeWindowFrame NOTIFY useNativeWindowFrameChanged)
    Q_PROPERTY(
        QString logLevel READ logLevel WRITE setLogLevel NOTIFY logLevelChanged)
    Q_PROPERTY(int latestVideosDays READ latestVideosDays WRITE
                   setLatestVideosDays NOTIFY latestVideosDaysChanged)
    Q_PROPERTY(QString allLatestChannelId READ allLatestChannelId CONSTANT)
    Q_PROPERTY(QString highVolumeChannelId READ highVolumeChannelId CONSTANT)
    Q_PROPERTY(QString favoritesChannelId READ favoritesChannelId CONSTANT)
    Q_PROPERTY(QString historyChannelId READ historyChannelId CONSTANT)
    Q_PROPERTY(QString searchChannelId READ searchChannelId CONSTANT)
    Q_PROPERTY(QString channelVideoFilter READ channelVideoFilter NOTIFY
                   channelVideoFilterChanged)
    Q_PROPERTY(int favoriteVideosCount READ favoriteVideosCount NOTIFY
                   favoritesChanged)
    Q_PROPERTY(
        int historyVideosCount READ historyVideosCount NOTIFY historyChanged)
    Q_PROPERTY(
        QVariantList favoriteVideos READ favoriteVideos NOTIFY favoritesChanged)
    Q_PROPERTY(bool currentVideoIsFavorite READ currentVideoIsFavorite NOTIFY
                   favoritesChanged)
    Q_PROPERTY(QVariantList channelSearchResults READ channelSearchResults
                   NOTIFY channelSearchResultsChanged)
    Q_PROPERTY(bool channelSearchLoading READ channelSearchLoading NOTIFY
                   channelSearchLoadingChanged)
    Q_PROPERTY(QVariantList videoSearchResults READ videoSearchResults NOTIFY
                   videoSearchResultsChanged)
    Q_PROPERTY(bool videoSearchLoading READ videoSearchLoading NOTIFY
                   videoSearchLoadingChanged)
    Q_PROPERTY(QString videoSearchQuery READ videoSearchQuery NOTIFY
                   videoSearchQueryChanged)
    Q_PROPERTY(bool videoSearchActive READ videoSearchActive NOTIFY
                   videoSearchQueryChanged)
    Q_PROPERTY(QString selectedChannelId READ selectedChannelId NOTIFY
                   selectedChannelIdChanged)
    Q_PROPERTY(QVariantList channelVideos READ channelVideos NOTIFY
                   channelVideosChanged)
    Q_PROPERTY(
        bool hasMoreVideos READ hasMoreVideos NOTIFY channelVideosChanged)
    Q_PROPERTY(int remainingVideosCount READ remainingVideosCount NOTIFY
                   channelVideosChanged)
    Q_PROPERTY(bool canFetchMoreFromChannel READ canFetchMoreFromChannel NOTIFY
                   channelVideosChanged)
    Q_PROPERTY(
        QString databasePath READ databasePath NOTIFY databasePathChanged)
    Q_PROPERTY(bool isTestMode READ isTestMode NOTIFY isTestModeChanged)
    Q_PROPERTY(QString appIconUrl READ appIconUrl CONSTANT)
    Q_PROPERTY(QString difmIconUrl READ difmIconUrl CONSTANT)
    Q_PROPERTY(
        bool youtubeEnabled READ youtubeEnabled NOTIFY serviceSettingsChanged)
    Q_PROPERTY(bool difmEnabled READ difmEnabled NOTIFY serviceSettingsChanged)
    Q_PROPERTY(QVariantList browserHistoryResults READ browserHistoryResults
                   NOTIFY browserHistoryResultsChanged)
    Q_PROPERTY(bool browserHistoryLoading READ browserHistoryLoading NOTIFY
                   browserHistoryLoadingChanged)
    Q_PROPERTY(QString browserHistoryStatus READ browserHistoryStatus NOTIFY
                   browserHistoryStatusChanged)
    Q_PROPERTY(bool subscriptionsLoading READ subscriptionsLoading NOTIFY
                   subscriptionsLoadingChanged)
    Q_PROPERTY(bool channelVideosLoading READ channelVideosLoading NOTIFY
                   channelVideosLoadingChanged)
    Q_PROPERTY(
        QString cookiesFilePath READ cookiesFilePath NOTIFY isSignedInChanged)
    Q_PROPERTY(QString ytdlpPath READ ytdlpPath NOTIFY ytdlpInfoChanged)
    Q_PROPERTY(QString ytdlpVersion READ ytdlpVersion NOTIFY ytdlpInfoChanged)
    Q_PROPERTY(bool ytdlpUpdating READ ytdlpUpdating NOTIFY ytdlpInfoChanged)
    Q_PROPERTY(QStringList activeLogs READ activeLogs NOTIFY logsChanged)
    Q_PROPERTY(QString fullLogsText READ fullLogsText NOTIFY logsChanged)

public:
    explicit PlayerController(const QString& friendlyName = "SckdIn",
                              const QString& localIp = "127.0.0.1",
                              int port = 8080,
                              const QString& dbPathOverride = QString(),
                              bool testMode = false,
                              QObject* parent = nullptr);

    void setAppIconPath(const QString& path) {
        m_appIconPath = path;
    }
    void setDifmIconPath(const QString& path) {
        m_difmIconPath = path;
    }
    QString getConfigValue(const QString& key,
                           const QString& defaultValue = QString()) const;
    void setConfigValue(const QString& key, const QString& value);

    // ServiceInterface overrides
    QString serviceId() const override {
        return QStringLiteral("youtube");
    }
    QString displayName() const override {
        return QStringLiteral("YouTube");
    }
    QString description() const override {
        return QStringLiteral("Local followed channels, video search, "
                              "favourites, and optional account sync");
    }
    QString iconUrl() const override {
        return appIconUrl();
    }
    QVariantMap diagnostics() const override;

    // Unified playback contract overrides
    bool isPlaybackActive() const override {
        return m_isPlaying;
    }
    double playbackPosition() const override {
        return m_currentTime;
    }
    double playbackDuration() const override {
        return m_duration;
    }
    int playbackVolume() const override {
        return m_volume;
    }
    QString mediaTitle() const override {
        return m_videoTitle;
    }
    QString mediaSubtitle() const override {
        return QStringLiteral("YouTube");
    }
    QString mediaArtUrl() const override {
        return m_videoId.isEmpty() ? QString()
                                   : QStringLiteral("https://i.ytimg.com/vi/%1/"
                                                    "hqdefault.jpg")
                                         .arg(m_videoId);
    }
    QString mediaItemId() const override {
        return m_videoId;
    }
    bool isLiveStream() const override {
        return false;
    }

    void setDialServer(DialServer* dial) {
        m_dialServer = dial;
    }
    void setLoungeService(LoungeService* lounge) {
        m_loungeService = lounge;
    }
    FollowedChannelsDb* followedDb() const {
        return m_followedDb;
    }

    QString videoId() const {
        return m_videoId;
    }
    QString videoTitle() const {
        return m_videoTitle;
    }
    bool isPlaying() const {
        return m_isPlaying;
    }
    double currentTime() const {
        return m_currentTime;
    }
    double duration() const {
        return m_duration;
    }
    int volume() const {
        return m_volume;
    }
    double playbackSpeed() const {
        return m_playbackSpeed;
    }
    QString deviceName() const {
        return m_deviceName;
    }
    QString localIp() const {
        return m_localIp;
    }
    int dialPort() const {
        return m_dialPort;
    }
    QString pairingCode() const {
        return m_pairingCode;
    }
    QString statusMessage() const {
        return m_statusMessage;
    }
    bool isCasting() const {
        return m_isCasting;
    }
    bool isRemoteCast() const {
        return m_isRemoteCast;
    }
    QString lastVideoId() const {
        return m_lastVideoId;
    }
    bool senderConnected() const {
        return m_senderConnected;
    }
    QString senderName() const {
        return m_senderName;
    }
    QVariantList chapters() const {
        return m_chapters;
    }
    QString selectedQuality() const {
        return m_selectedQuality;
    }
    QString currentQuality() const {
        return m_currentQuality;
    }
    QVariantList availableQualities() const {
        return m_availableQualities;
    }
    QString selectedCaption() const {
        return m_selectedCaption;
    }
    QVariantList availableCaptions() const {
        return m_availableCaptions;
    }
    bool isSignedIn() const {
        return m_isSignedIn;
    }
    bool tvCastMode() const {
        return m_tvCastMode;
    }
    QString tvCastUrl() const {
        return m_tvCastUrl;
    }
    int currentVideoWatchedPercent() const {
        return m_currentVideoWatchedPercent;
    }
    double savedProgressSeconds(const QString& videoId) const {
        return m_localProgressTimeMap.value(videoId, 0.0);
    }
    int savedProgressPercent(const QString& videoId) const {
        return m_localProgressMap.value(videoId, 0);
    }
    QVariantList subscribedChannels() const {
        return m_followedChannels;
    }
    QVariantList followedChannels() const {
        return m_followedChannels;
    }
    int followedChannelCount() const {
        return m_allFollowedChannels.size();
    }
    QStringList allTags() const {
        return m_allTags;
    }
    QString selectedTag() const {
        return m_selectedTag;
    }
    bool fcCompactMode() const {
        return m_fcCompactMode;
    }
    int seekStepSeconds() const {
        return m_seekStepSeconds;
    }
    Q_INVOKABLE void setSeekStepSeconds(int seconds);
    QString maxVideoQuality() const {
        return m_maxVideoQuality;
    }
    Q_INVOKABLE void setMaxVideoQuality(const QString& quality);
    Q_INVOKABLE QString effectiveVideoQuality(const QString& requested) const;
    bool debugPageEnabled() const {
        return m_debugPageEnabled;
    }
    Q_INVOKABLE void setDebugPageEnabled(bool enabled);
    bool useNativeWindowFrame() const {
        return m_useNativeWindowFrame;
    }
    Q_INVOKABLE void setUseNativeWindowFrame(bool enabled);
    QString logLevel() const {
        return m_logLevel;
    }
    Q_INVOKABLE void setLogLevel(const QString& level);
    int latestVideosDays() const {
        return m_latestVideosDays;
    }
    Q_INVOKABLE void setLatestVideosDays(int days);
    QString allLatestChannelId() const;
    QString highVolumeChannelId() const;
    QString favoritesChannelId() const;
    QString historyChannelId() const;
    QString searchChannelId() const;
    QString channelVideoFilter() const {
        return m_channelVideoFilter;
    }
    int favoriteVideosCount() const {
        return m_favoriteVideoIds.size();
    }
    int historyVideosCount() const;
    QVariantList favoriteVideos() const;
    bool currentVideoIsFavorite() const {
        return !m_videoId.isEmpty() && m_favoriteVideoIds.contains(m_videoId);
    }
    QVariantList channelSearchResults() const {
        return m_channelSearchResults;
    }
    bool channelSearchLoading() const {
        return m_channelSearchLoading;
    }
    QVariantList videoSearchResults() const {
        return m_videoSearchResults;
    }
    bool videoSearchLoading() const {
        return m_videoSearchLoading;
    }
    QString videoSearchQuery() const {
        return m_videoSearchQuery;
    }
    bool videoSearchActive() const {
        return !m_videoSearchQuery.isEmpty();
    }
    QString selectedChannelId() const {
        return m_selectedChannelId;
    }
    QVariantList channelVideos() const {
        return m_channelVideos;
    }
    bool hasMoreVideos() const {
        return (m_channelVideos.size() < m_allChannelVideos.size())
            || !m_channelContinuationToken.isEmpty();
    }
    int remainingVideosCount() const {
        return qMax(0, m_allChannelVideos.size() - m_channelVideos.size());
    }
    bool canFetchMoreFromChannel() const {
        return !m_channelContinuationToken.isEmpty();
    }
    QString databasePath() const;
    bool isTestMode() const {
        return m_isTestMode;
    }
    QString appIconUrl() const;
    QString difmIconUrl() const;
    bool youtubeEnabled() const {
        return m_youtubeEnabled;
    }
    bool difmEnabled() const {
        return m_difmEnabled;
    }
    QVariantList browserHistoryResults() const {
        return m_browserHistoryResults;
    }
    bool browserHistoryLoading() const {
        return m_browserHistoryLoading;
    }
    QString browserHistoryStatus() const {
        return m_browserHistoryStatus;
    }
    bool subscriptionsLoading() const {
        return m_subscriptionsLoading;
    }
    bool channelVideosLoading() const {
        return m_channelVideosLoading;
    }
    QString cookiesFilePath() const;
    QString ytdlpPath() const;
    QString ytdlpVersion() const {
        return m_ytdlpVersion;
    }
    bool ytdlpUpdating() const {
        return m_ytdlpUpdating;
    }
    QStringList activeLogs() const;
    QString fullLogsText() const {
        return m_logs.join('\n');
    }

    void setDialPort(int port);
    void setSignedIn(bool signedIn);
    QString extractVideoId(const QString& inputStr) const;

public slots:
    void onDialCastRequest(const QVariantMap& params);
    void onLoungeVideo(const QString& videoId,
                       double startTime,
                       const QString& listId);
    void onRemoteConnected(const QString& name, const QString& user);
    void onRemoteDisconnected(const QString& name);
    void onPairingCodeUpdated(const QString& code);
    void addLog(const QString& text);
    void setStatus(const QString& msg);

    void copyLogsToClipboard();
    void play();
    void pause();
    void pausePlayback() override;
    void togglePlay();
    void togglePlayback() override {
        togglePlay();
    }
    void stopPlayback() override {
        stopCast();
    }
    void seek(double seconds);
    void seekTo(double seconds) override {
        seek(seconds);
    }
    void setVolume(int vol);
    void setPlaybackVolume(int vol) override {
        setVolume(vol);
    }
    void setPlaybackSpeed(double rate);
    void setQuality(const QString& quality);
    void updateQualityInfo(const QString& currentQ,
                           const QStringList& availableList);
    void setCaption(const QString& captionId);
    void updateCaptionInfo(const QString& currentLang,
                           const QVariantList& tracksList);
    void refreshSubscriptions();
    void syncAccountSubscriptions();
    Q_INVOKABLE void syncVideoProgressFromAccount(const QString& videoId);
    void refreshCurrentChannelVideos();
    void loadMoreVideos();
    void selectChannel(const QString& channelId);
    void parseSubscriptionsJson(const QString& jsonStr);
    void parseChannelVideosJson(const QString& channelId,
                                const QString& jsonStr);
    void setSelectedTag(const QString& tag);
    void setFcCompactMode(bool compact);
    void moveFollowedChannel(const QString& channelId, int toRealIndex);
    void moveFollowedChannelToFilteredIndex(const QString& channelId,
                                            int targetFilteredIndex);
    void moveFollowedChannelByOffset(const QString& channelId, int delta);
    void addChannelTag(const QString& channelId, const QString& tag);
    void removeChannelTag(const QString& channelId, const QString& tag);
    void setChannelTags(const QString& channelId, const QStringList& tags);
    void setChannelExcludeFromLatest(const QString& channelId, bool excluded);
    void setChannelHighVolume(const QString& channelId, bool highVolume);
    void searchChannels(const QString& query);
    void clearChannelSearch();
    void searchVideos(const QString& query);
    void clearVideoSearch();
    void setChannelVideoFilter(const QString& query);
    void followChannel(const QVariantMap& channel);
    void followChannelWithTags(const QVariantMap& channel,
                               const QStringList& tags);
    Q_INVOKABLE void fetchChannelThumbnail(const QString& channelId);
    void unfollowChannel(const QString& channelId);
    void openCurrentVideoInBrowser();
    void toggleFavoriteVideo(const QVariantMap& video);
    void toggleCurrentVideoFavorite();
    void removeFavoriteVideo(const QString& videoId);
    Q_INVOKABLE void removeFromHistory(const QString& videoId);
    Q_INVOKABLE void eraseVideoProgress(const QString& videoId);
    Q_INVOKABLE QString changeDatabasePath(const QString& newPathOrUrl,
                                           bool moveExisting);
    Q_INVOKABLE QString setTestMode(bool enabled);
    Q_INVOKABLE void setServiceEnabled(const QString& serviceId, bool enabled);
    void applyServiceStatesFromRegistry(bool youtubeEnabled, bool difmEnabled);
    Q_INVOKABLE void scanBrowserHistory(
        const QString& browser = QStringLiteral("all"),
        int days = 30);
    Q_INVOKABLE void clearBrowserHistoryResults();
    Q_INVOKABLE QString exportConfigJson(const QString& filePathOrUrl);
    Q_INVOKABLE QString exportConfigJsonSelected(const QString& filePathOrUrl,
                                                 const QStringList& sections);
    Q_INVOKABLE QString importConfigJson(const QString& filePathOrUrl);
    Q_INVOKABLE QString importConfigJsonSelected(const QString& filePathOrUrl,
                                                 const QStringList& sections);
    Q_INVOKABLE QVariantList exportSectionDefinitions() const;
    Q_INVOKABLE QVariantList
    inspectImportJsonSections(const QString& filePathOrUrl) const;
    Q_INVOKABLE bool isFavoriteVideo(const QString& videoId) const;
    Q_INVOKABLE bool isChannelFollowed(const QString& channelId) const;
    Q_INVOKABLE QStringList tagsForChannel(const QString& channelId) const;
    void stopCast();
    void manualCast(const QString& inputStr);
    void refreshPairingCode();
    void updatePlaybackState(bool isPlaying, double curTime, double dur);
    void logFromQml(const QString& msg);
    void signOut();
    Q_INVOKABLE void openBrowserLogin();
    Q_INVOKABLE QString importCookiesFromFile(const QString& filePathOrUrl);
    Q_INVOKABLE QString
    importCookiesFromBrowser(const QString& browserName = QString());
    Q_INVOKABLE void recheckCookies();
    Q_INVOKABLE void refreshYtdlpVersion();
    Q_INVOKABLE void checkAndUpdateYtdlp(bool force = false);

signals:
    void videoIdChanged(const QString& videoId);
    void videoTitleChanged(const QString& videoTitle);
    void isPlayingChanged(bool isPlaying);
    void currentTimeChanged(double currentTime);
    void durationChanged(double duration);
    void volumeChanged(int volume);
    void playbackSpeedChanged(double rate);
    void deviceNameChanged(const QString& deviceName);
    void localIpChanged(const QString& localIp);
    void dialPortChanged(int dialPort);
    void pairingCodeChanged(const QString& pairingCode);
    void statusMessageChanged(const QString& statusMessage);
    void isCastingChanged(bool isCasting);
    void isRemoteCastChanged(bool isRemoteCast);
    void logsChanged();
    void toastRequested(const QString& message, bool isError);
    void configImported();
    void lastVideoIdChanged(const QString& lastVideoId);
    void senderConnectedChanged(bool senderConnected);
    void senderNameChanged(const QString& senderName);
    void chaptersChanged();
    void selectedQualityChanged(const QString& selectedQuality);
    void currentQualityChanged(const QString& currentQuality);
    void availableQualitiesChanged();
    void selectedCaptionChanged(const QString& selectedCaption);
    void availableCaptionsChanged();
    void isSignedInChanged(bool isSignedIn);
    void ytdlpInfoChanged();
    void tvCastModeChanged(bool tvCastMode);
    void tvCastUrlChanged(const QString& url);
    void currentVideoWatchedPercentChanged(int percent);
    void subscribedChannelsChanged();
    void followedChannelsChanged();
    void allTagsChanged();
    void selectedTagChanged(const QString& tag);
    void fcCompactModeChanged(bool compact);
    void seekStepSecondsChanged(int seconds);
    void maxVideoQualityChanged(const QString& quality);
    void debugPageEnabledChanged(bool enabled);
    void useNativeWindowFrameChanged(bool enabled);
    void logLevelChanged(const QString& level);
    void latestVideosDaysChanged(int days);
    void favoritesChanged();
    void historyChanged();
    void databasePathChanged(const QString& path);
    void isTestModeChanged(bool enabled);
    void serviceSettingsChanged();
    void browserHistoryResultsChanged();
    void browserHistoryLoadingChanged(bool loading);
    void browserHistoryStatusChanged(const QString& status);
    void channelSearchResultsChanged();
    void channelSearchLoadingChanged(bool loading);
    void videoSearchResultsChanged();
    void videoSearchLoadingChanged(bool loading);
    void videoSearchQueryChanged();
    void channelVideoFilterChanged();
    void selectedChannelIdChanged(const QString& selectedChannelId);
    void channelVideosChanged();
    void subscriptionsLoadingChanged(bool loading);
    void channelVideosLoadingChanged(bool loading);
    void subscriptionsFallbackRequested();
    void channelVideosFallbackRequested(const QString& channelId,
                                        const QString& url);

    void loadVideoRequested(const QString& videoId, double startTime);
    void launchTvCastRequested(const QString& url);
    void playRequested();
    void pauseRequested();
    void seekRequested(double seconds);
    void stopRequested();
    void setVolumeRequested(int volume);
    void setPlaybackSpeedRequested(double rate);
    void setQualityRequested(const QString& quality);
    void setCaptionRequested(const QString& captionId);

private:
    void loadVideo(const QString& videoId, double startTime = 0.0);
    void reportLoungeState(bool force = false);
    void fetchVideoMetadata(const QString& videoId);
    void fetchChannelLatestTimestamps();
    void finalizeSubscribedChannels();
    void reloadFollowedFromDb(bool autoSelectIfEmpty = false);
    void rebuildFilteredFollowedChannels();
    void fetchAllLatestVideos(bool highVolumeOnly = false);
    void fetchDurationsForVideos(const QStringList& videoIds);
    void fetchNextChannelVideosPage();
    void applyChannelVideos(const QVariantList& allVideos,
                            bool resetLimit = true);
    void mergeAndFinalizeAccountSubscriptions(const QVariantList& channels,
                                              const QString& sourceLabel);
    QByteArray buildYouTubeCookieHeader() const;
    void startBrowserCookiePolling();
    void stopBrowserCookiePolling();
    void pollBrowserCookiesStep();
    bool loadCookiesFromNetscapeFile(const QString& path, bool persistCopy);
    QString loadConfiguredDbPath() const;
    void saveConfiguredDbPath(const QString& dbPath) const;
    void loadServiceSettings();
    void saveServiceSettings() const;
    static QString extractContinuationToken(const QJsonObject& data);
    QString loadLastChannelId() const;
    void saveLastChannelId(const QString& channelId) const;

    static QString qualityLabel(const QString& q);
    static QVariantList buildQualityOptions(const QStringList& availableList);
    static QVariantList extractSubscribedChannels(const QJsonObject& data);
    static QVariantList extractChannelVideos(const QJsonObject& data);
    static QJsonObject extractJsonObject(const QString& html,
                                         const QString& marker);
    static QVariantList extractChaptersFromData(const QJsonObject& data);
    static QVariantList extractChaptersFromDescription(
        const QString& description);
    static double parseTimestamp(const QString& tsStr, bool* ok = nullptr);
    static QString formatTimestamp(double seconds);

    QString m_videoId;
    QString m_lastVideoId;
    bool m_senderConnected = false;
    QString m_senderName;
    QString m_videoTitle = "Ready to Cast";
    QVariantList m_chapters;
    QString m_selectedQuality = "auto";
    QString m_currentQuality = "auto";
    QVariantList m_availableQualities;
    QString m_selectedCaption = "off";
    QVariantList m_availableCaptions;
    bool m_isPlaying = false;
    double m_currentTime = 0.0;
    double m_duration = 0.0;
    int m_volume = 100;
    double m_playbackSpeed = 1.0;
    QString m_deviceName;
    QString m_localIp;
    int m_dialPort = 8080;
    QString m_pairingCode = "Generating...";
    QString m_statusMessage = "Listening for YouTube casting on local Wi-Fi...";
    bool m_isCasting = false;
    bool m_isRemoteCast = false;
    bool m_isSignedIn = false;
    bool m_tvCastMode = false;
    QString m_tvCastUrl;
    int m_currentVideoWatchedPercent = 0;
    QVariantList m_allFollowedChannels;
    QVariantList m_followedChannels;
    QStringList m_allTags;
    QString m_selectedTag;
    QVariantList m_channelSearchResults;
    bool m_channelSearchLoading = false;
    QVariantList m_videoSearchResults;
    bool m_videoSearchLoading = false;
    QString m_videoSearchQuery;
    QString m_channelVideoFilter;
    QProcess* m_videoSearchProc = nullptr;
    quint64 m_latestFetchGeneration = 0;
    QString m_selectedChannelId;
    QVariantList m_allChannelVideos;
    QVariantList m_channelVideos;
    QSet<QString> m_favoriteVideoIds;
    QHash<QString, int> m_localProgressMap;
    QHash<QString, double> m_localProgressTimeMap;
    int m_pendingResumePercent = 0;
    QElapsedTimer m_localProgressSaveTimer;
    bool m_youtubeEnabled = true;
    bool m_difmEnabled = false;
    bool m_fcCompactMode = false;
    int m_seekStepSeconds = 10;
    QString m_maxVideoQuality = QStringLiteral("auto");
    bool m_debugPageEnabled = false;
    bool m_useNativeWindowFrame = true;
    QString m_logLevel;
    int m_latestVideosDays = 3;
    QString m_difmIconPath;
    QVariantList m_browserHistoryResults;
    bool m_browserHistoryLoading = false;
    QString m_browserHistoryStatus;
    QString m_channelContinuationToken;
    bool m_loadingMoreChannelVideos = false;
    bool m_isTestMode = false;
    QString m_testDbPath;
    QString m_appIconPath;
    int m_visibleVideoLimit = 30;
    qint64 m_latestWindowMaxAgeSecs = 3LL * 86400LL;
    QVariantList m_cachedLatestVideos;
    QString m_cachedLatestTag;
    qint64 m_cachedLatestLastLoadSecs = 0;
    QVariantList m_cachedHighVolumeVideos;
    QString m_cachedHighVolumeTag;
    qint64 m_cachedHighVolumeLastLoadSecs = 0;
    bool m_subscriptionsLoading = false;
    bool m_channelVideosLoading = false;
    bool m_timestampsFetchRunning = false;
    QHash<QByteArray, QByteArray> m_ytCookies;
    QStringList m_logs;

    DialServer* m_dialServer = nullptr;
    FollowedChannelsDb* m_followedDb = nullptr;
    LoungeService* m_loungeService = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    QElapsedTimer m_loungeReportTimer;
    QTimer* m_browserLoginPollTimer = nullptr;
    QTimer* m_durationEmitTimer = nullptr;
    QProcess* m_cookieImportProc = nullptr;
    int m_browserLoginPollAttempts = 0;
    int m_browserCandidateIndex = 0;
    QString m_ytdlpVersion;
    bool m_ytdlpUpdating = false;
};
