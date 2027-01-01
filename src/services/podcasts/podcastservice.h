#pragma once

#include "../../core/serviceinterface.h"

#include <QNetworkAccessManager>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class PodcastDb;
struct mpv_handle;

class PodcastService : public ServiceInterface {
    Q_OBJECT
    Q_PROPERTY(QVariantList feeds READ feeds NOTIFY feedsChanged)
    Q_PROPERTY(QVariantList episodes READ episodes NOTIFY episodesChanged)
    Q_PROPERTY(
        QVariantList searchResults READ searchResults NOTIFY searchChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(
        QString selectedFeedUrl READ selectedFeedUrl NOTIFY selectedFeedChanged)
    Q_PROPERTY(QString currentEpisodeTitle READ currentEpisodeTitle NOTIFY
                   currentEpisodeChanged)
    Q_PROPERTY(QString currentFeedTitle READ currentFeedTitle NOTIFY
                   currentEpisodeChanged)
    Q_PROPERTY(QString currentEpisodeArt READ currentEpisodeArt NOTIFY
                   currentEpisodeChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackStateChanged)
    Q_PROPERTY(double position READ position NOTIFY playbackPositionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY playbackPositionChanged)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool rssEnabled READ rssEnabled NOTIFY sourcesChanged)
    Q_PROPERTY(bool itunesEnabled READ itunesEnabled NOTIFY sourcesChanged)
    Q_PROPERTY(bool isPreviewing READ isPreviewing NOTIFY previewChanged)
    Q_PROPERTY(QString previewFeedUrl READ previewFeedUrl NOTIFY previewChanged)
    Q_PROPERTY(
        QString previewFeedTitle READ previewFeedTitle NOTIFY previewChanged)
    Q_PROPERTY(
        QString previewFeedAuthor READ previewFeedAuthor NOTIFY previewChanged)
    Q_PROPERTY(QString previewFeedArt READ previewFeedArt NOTIFY previewChanged)

public:
    explicit PodcastService(QObject* parent = nullptr);
    ~PodcastService() override;

    void openDatabase(const QString& dbPath);

    // ServiceInterface overrides
    QString serviceId() const override {
        return QStringLiteral("podcasts");
    }
    QString displayName() const override {
        return QStringLiteral("Podcasts");
    }
    QString description() const override {
        return QStringLiteral("RSS feed subscriptions and Apple Podcasts "
                              "discovery");
    }
    QString iconUrl() const override {
        return {};
    }
    QVariantMap diagnostics() const override;

    bool isPlaybackActive() const override {
        return m_isPlaying;
    }
    double playbackPosition() const override {
        return m_position;
    }
    double playbackDuration() const override {
        return m_duration;
    }
    int playbackVolume() const override {
        return m_volume;
    }
    QString mediaTitle() const override {
        return m_currentEpisodeTitle;
    }
    QString mediaSubtitle() const override {
        return m_currentFeedTitle;
    }
    QString mediaArtUrl() const override {
        return m_currentEpisodeArt;
    }
    QString mediaItemId() const override {
        return m_currentEpisodeGuid;
    }
    bool isLiveStream() const override {
        return false;
    }

    QVariantList feeds() const {
        return m_feeds;
    }
    QVariantList episodes() const {
        return m_episodes;
    }
    QVariantList searchResults() const {
        return m_searchResults;
    }
    bool loading() const {
        return m_loading;
    }
    QString selectedFeedUrl() const {
        return m_selectedFeedUrl;
    }
    QString currentEpisodeTitle() const {
        return m_currentEpisodeTitle;
    }
    QString currentFeedTitle() const {
        return m_currentFeedTitle;
    }
    QString currentEpisodeArt() const {
        return m_currentEpisodeArt;
    }
    QString currentAudioUrl() const {
        return m_currentAudioUrl;
    }
    bool isPlaying() const {
        return m_isPlaying;
    }
    double position() const {
        return m_position;
    }
    double duration() const {
        return m_duration;
    }
    int volume() const {
        return m_volume;
    }
    bool rssEnabled() const {
        return m_rssEnabled;
    }
    bool itunesEnabled() const {
        return m_itunesEnabled;
    }
    bool isPreviewing() const {
        return m_isPreviewing;
    }
    QString previewFeedUrl() const {
        return m_previewFeedUrl;
    }
    QString previewFeedTitle() const {
        return m_previewFeedTitle;
    }
    QString previewFeedAuthor() const {
        return m_previewFeedAuthor;
    }
    QString previewFeedArt() const {
        return m_previewFeedArt;
    }

    Q_INVOKABLE bool isFeedSubscribed(const QString& feedUrl) const;
    Q_INVOKABLE void previewFeed(const QString& feedUrl,
                                 const QString& fallbackTitle = QString(),
                                 const QString& fallbackAuthor = QString(),
                                 const QString& fallbackArt = QString());
    Q_INVOKABLE void exitPreview();

    Q_INVOKABLE void setSourceEnabled(const QString& sourceId, bool enabled);
    Q_INVOKABLE void subscribeFeed(const QString& feedUrl,
                                   const QString& source = QStringLiteral("rs"
                                                                          "s"));
    Q_INVOKABLE void unsubscribeFeed(const QString& feedUrl);
    Q_INVOKABLE void selectFeed(const QString& feedUrl);
    Q_INVOKABLE void refreshFeed(const QString& feedUrl);
    Q_INVOKABLE void searchItunes(const QString& query);
    Q_INVOKABLE void playEpisode(const QVariantMap& episode);
    Q_INVOKABLE void togglePlayed(const QString& feedUrl,
                                  const QString& guid,
                                  bool played);
    Q_INVOKABLE void setVolume(int vol);

public slots:
    void togglePlayback() override;
    void pausePlayback() override;
    void stopPlayback() override;
    void seekTo(double seconds) override;
    void setAudioFilter(const QString& af) override;

signals:
    void feedsChanged();
    void episodesChanged();
    void searchChanged();
    void loadingChanged();
    void selectedFeedChanged();
    void currentEpisodeChanged();
    void volumeChanged(int vol);
    void sourcesChanged();
    void previewChanged();
    void toastRequested(const QString& message, bool isError);

private:
    void initMpv();
    void pollProgress();
    void saveCurrentProgress(bool emitListUpdate);
    void reloadFeedsFromDb();
    void setLoading(bool loading);
    void setError(const QString& err);

    PodcastDb* m_db = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    mpv_handle* m_mpv = nullptr;
    QTimer* m_progressTimer = nullptr;

    QVariantList m_feeds;
    QVariantList m_episodes;
    QVariantList m_searchResults;
    bool m_loading = false;
    QString m_selectedFeedUrl;
    QString m_currentFeedUrl;
    QString m_currentFeedTitle;
    QString m_currentEpisodeGuid;
    QString m_currentEpisodeTitle;
    QString m_currentEpisodeArt;
    QString m_currentAudioUrl;
    QString m_audioFilter;
    bool m_isPlaying = false;
    double m_position = 0.0;
    double m_duration = 0.0;
    int m_volume = 85;
    bool m_rssEnabled = true;
    bool m_itunesEnabled = true;
    bool m_isPreviewing = false;
    QString m_previewFeedUrl;
    QString m_previewFeedTitle;
    QString m_previewFeedAuthor;
    QString m_previewFeedArt;
};
