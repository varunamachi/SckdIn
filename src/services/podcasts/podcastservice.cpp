#include "podcastservice.h"
#include "podcastdb.h"
#include "podcastparsers.h"
#include "../../core/debuglog.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

#ifdef HAVE_LIBMPV
    #include <mpv/client.h>
#endif

PodcastService::PodcastService(QObject* parent)
    : ServiceInterface(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_progressTimer(new QTimer(this)) {
    m_progressTimer->setInterval(1000);
    connect(
        m_progressTimer, &QTimer::timeout, this, &PodcastService::pollProgress);
    initMpv();
}

PodcastService::~PodcastService() {
    saveCurrentProgress(false);
    if (m_progressTimer != nullptr) {
        m_progressTimer->stop();
    }
    delete m_db;
    m_db = nullptr;
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

void PodcastService::initMpv() {
#ifdef HAVE_LIBMPV
    m_mpv = mpv_create();
    if (m_mpv == nullptr) {
        SCKD_LOG_ERROR() << "[Podcasts] Failed to create libmpv handle";
        return;
    }
    mpv_set_option_string(m_mpv, "vid", "no");
    mpv_set_option_string(m_mpv, "audio-display", "no");
    mpv_set_option_string(m_mpv, "input-default-bindings", "no");
    mpv_set_option_string(m_mpv, "input-vo-keyboard", "no");
    mpv_set_option_string(m_mpv, "terminal", "no");
    double vol = m_volume;
    mpv_set_option(m_mpv, "volume", MPV_FORMAT_DOUBLE, &vol);
    if (mpv_initialize(m_mpv) < 0) {
        SCKD_LOG_ERROR() << "[Podcasts] Failed to initialize libmpv";
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

void PodcastService::openDatabase(const QString& dbPath) {
    if (m_db == nullptr) {
        m_db = new PodcastDb();
    }
    m_db->open(dbPath);
    reloadFeedsFromDb();
}

void PodcastService::reloadFeedsFromDb() {
    if (m_db == nullptr) {
        return;
    }
    m_feeds = m_db->loadFeeds();
    emit feedsChanged();
    emit diagnosticsChanged();
}

void PodcastService::setSourceEnabled(const QString& sourceId, bool enabled) {
    bool changed = false;
    if (sourceId == QLatin1String("podcasts:rss") && m_rssEnabled != enabled) {
        m_rssEnabled = enabled;
        changed = true;
    } else if (sourceId == QLatin1String("podcasts:itunes")
               && m_itunesEnabled != enabled) {
        m_itunesEnabled = enabled;
        changed = true;
    }
    if (changed) {
        emit sourcesChanged();
        emit diagnosticsChanged();
    }
}

QVariantMap PodcastService::diagnostics() const {
    return QVariantMap{
        {QStringLiteral("feedsCount"), m_feeds.size()},
        {QStringLiteral("episodesShown"), m_episodes.size()},
        {QStringLiteral("rssSource"),
         m_rssEnabled ? QStringLiteral("Enabled") : QStringLiteral("Disabled")},
        {QStringLiteral("itunesSource"),
         m_itunesEnabled ? QStringLiteral("Enabled")
                         : QStringLiteral("Disabled")},
        {QStringLiteral("isPlaying"), m_isPlaying},
        {QStringLiteral("currentEpisode"), m_currentEpisodeTitle},
        {QStringLiteral("lastError"), m_errorMessage},
    };
}

void PodcastService::setLoading(bool loading) {
    if (m_loading != loading) {
        m_loading = loading;
        emit loadingChanged();
    }
}

void PodcastService::setError(const QString& err) {
    if (m_errorMessage != err) {
        m_errorMessage = err;
        emit errorMessageChanged(err);
        emit diagnosticsChanged();
    }
}

void PodcastService::subscribeFeed(const QString& feedUrl,
                                   const QString& source) {
    const QString cleanUrl = feedUrl.trimmed();
    if (cleanUrl.isEmpty() || (m_nam == nullptr)) {
        return;
    }
    SCKD_LOG_INFO() << "[Podcasts] Subscribing feed:" << cleanUrl
                    << "(source=" << source << ")";
    setLoading(true);
    setError({});

    QNetworkRequest req(QUrl{cleanUrl});
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("SckdIn/1.0 PodcastClient"));
    req.setTransferTimeout(15000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply,
            &QNetworkReply::finished,
            this,
            [this, reply, cleanUrl, source]() {
                reply->deleteLater();
                setLoading(false);
                if (reply->error() != QNetworkReply::NoError) {
                    const QString err = QStringLiteral("Failed to load feed: "
                                                       "%1")
                                            .arg(reply->errorString());
                    SCKD_LOG_WARN() << "[Podcasts]" << err;
                    setError(err);
                    emit toastRequested(err, true);
                    return;
                }
                const auto parsed = SckdPodcast::parseRssFeed(reply->readAll(),
                                                              cleanUrl);
                if (parsed.title.isEmpty() && parsed.episodes.isEmpty()) {
                    const QString err = QStringLiteral("Feed did not contain "
                                                       "valid podcast XML.");
                    setError(err);
                    emit toastRequested(err, true);
                    return;
                }
                if (m_db) {
                    m_db->upsertFeed(QVariantMap{
                        {QStringLiteral("feedUrl"), cleanUrl},
                        {QStringLiteral("title"),
                         parsed.title.isEmpty() ? cleanUrl : parsed.title},
                        {QStringLiteral("author"), parsed.author},
                        {QStringLiteral("description"), parsed.description},
                        {QStringLiteral("artworkUrl"), parsed.artworkUrl},
                        {QStringLiteral("source"), source},
                    });
                    m_db->upsertEpisodes(cleanUrl, parsed.episodes);
                }
                reloadFeedsFromDb();
                selectFeed(cleanUrl);
                emit toastRequested(
                    QStringLiteral("Subscribed to %1")
                        .arg(parsed.title.isEmpty() ? cleanUrl : parsed.title),
                    false);
            });
}

void PodcastService::unsubscribeFeed(const QString& feedUrl) {
    if ((m_db == nullptr) || feedUrl.isEmpty()) {
        return;
    }
    m_db->removeFeed(feedUrl);
    if (m_selectedFeedUrl == feedUrl) {
        m_selectedFeedUrl.clear();
        m_episodes.clear();
        emit selectedFeedChanged();
        emit episodesChanged();
    }
    reloadFeedsFromDb();
}

bool PodcastService::isFeedSubscribed(const QString& feedUrl) const {
    const QString clean = feedUrl.trimmed();
    if (clean.isEmpty()) {
        return false;
    }
    for (const QVariant& f : m_feeds) {
        if (f.toMap().value(QStringLiteral("feedUrl")).toString() == clean) {
            return true;
        }
    }
    return false;
}

void PodcastService::previewFeed(const QString& feedUrl,
                                 const QString& fallbackTitle,
                                 const QString& fallbackAuthor,
                                 const QString& fallbackArt) {
    const QString cleanUrl = feedUrl.trimmed();
    if (cleanUrl.isEmpty() || (m_nam == nullptr)) {
        return;
    }
    SCKD_LOG_INFO() << "[Podcasts] Previewing feed:" << cleanUrl;
    m_isPreviewing = true;
    m_previewFeedUrl = cleanUrl;
    m_previewFeedTitle = fallbackTitle.trimmed().isEmpty()
        ? cleanUrl
        : fallbackTitle.trimmed();
    m_previewFeedAuthor = fallbackAuthor.trimmed();
    m_previewFeedArt = fallbackArt.trimmed();
    m_episodes.clear();
    emit previewChanged();
    emit episodesChanged();

    setLoading(true);
    setError({});

    QNetworkRequest req(QUrl{cleanUrl});
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("SckdIn/1.0 PodcastClient"));
    req.setTransferTimeout(15000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cleanUrl]() {
        reply->deleteLater();
        setLoading(false);
        if (!m_isPreviewing || m_previewFeedUrl != cleanUrl) {
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            const QString err = QStringLiteral("Failed to load preview: %1")
                                    .arg(reply->errorString());
            SCKD_LOG_WARN() << "[Podcasts]" << err;
            setError(err);
            emit toastRequested(err, true);
            return;
        }
        const auto parsed = SckdPodcast::parseRssFeed(reply->readAll(),
                                                      cleanUrl);
        if (!parsed.title.isEmpty()) {
            m_previewFeedTitle = parsed.title;
        }
        if (!parsed.author.isEmpty()) {
            m_previewFeedAuthor = parsed.author;
        }
        if (!parsed.artworkUrl.isEmpty()) {
            m_previewFeedArt = parsed.artworkUrl;
        }
        m_episodes = parsed.episodes;
        emit previewChanged();
        emit episodesChanged();
    });
}

void PodcastService::exitPreview() {
    if (!m_isPreviewing) {
        return;
    }
    m_isPreviewing = false;
    m_previewFeedUrl.clear();
    m_previewFeedTitle.clear();
    m_previewFeedAuthor.clear();
    m_previewFeedArt.clear();
    emit previewChanged();
    if ((m_db != nullptr) && !m_selectedFeedUrl.isEmpty()) {
        m_episodes = m_db->loadEpisodes(m_selectedFeedUrl);
    } else {
        m_episodes.clear();
    }
    emit episodesChanged();
}

void PodcastService::selectFeed(const QString& feedUrl) {
    if (m_isPreviewing) {
        m_isPreviewing = false;
        m_previewFeedUrl.clear();
        m_previewFeedTitle.clear();
        m_previewFeedAuthor.clear();
        m_previewFeedArt.clear();
        emit previewChanged();
    }
    m_selectedFeedUrl = feedUrl.trimmed();
    emit selectedFeedChanged();
    if ((m_db != nullptr) && !m_selectedFeedUrl.isEmpty()) {
        m_episodes = m_db->loadEpisodes(m_selectedFeedUrl);
    } else {
        m_episodes.clear();
    }
    emit episodesChanged();
}

void PodcastService::refreshFeed(const QString& feedUrl) {
    if (feedUrl.isEmpty()) {
        return;
    }
    subscribeFeed(feedUrl, QStringLiteral("rss"));
}

void PodcastService::searchItunes(const QString& query) {
    const QString q = query.trimmed();
    if (q.isEmpty() || !m_itunesEnabled || (m_nam == nullptr)) {
        return;
    }
    SCKD_LOG_INFO() << "[Podcasts] Searching Apple Podcasts for:" << q;
    setLoading(true);
    setError({});

    QUrl url(QStringLiteral("https://itunes.apple.com/search"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("media"), QStringLiteral("podcast"));
    uq.addQueryItem(QStringLiteral("limit"), QStringLiteral("25"));
    uq.addQueryItem(QStringLiteral("term"), q);
    url.setQuery(uq);

    QNetworkRequest req(url);
    req.setTransferTimeout(12000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        setLoading(false);
        if (reply->error() != QNetworkReply::NoError) {
            const QString err = QStringLiteral("Apple Podcasts search failed: "
                                               "%1")
                                    .arg(reply->errorString());
            SCKD_LOG_WARN() << "[Podcasts]" << err;
            setError(err);
            return;
        }
        m_searchResults = SckdPodcast::parseItunesSearchJson(reply->readAll());
        emit searchChanged();
    });
}

void PodcastService::playEpisode(const QVariantMap& episode) {
    const QString audioUrl = episode.value(QStringLiteral("audioUrl"))
                                 .toString()
                                 .trimmed();
    if (audioUrl.isEmpty()) {
        return;
    }
#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        setError(QStringLiteral("libmpv is unavailable."));
        return;
    }
    m_currentFeedUrl = episode.value(QStringLiteral("feedUrl")).toString();
    m_currentEpisodeGuid = episode.value(QStringLiteral("guid")).toString();
    m_currentEpisodeTitle = episode.value(QStringLiteral("title")).toString();
    m_currentEpisodeArt = episode.value(QStringLiteral("artworkUrl"))
                              .toString();
    m_currentAudioUrl = audioUrl;
    m_currentFeedTitle.clear();
    for (const QVariant& f : m_feeds) {
        const QVariantMap fm = f.toMap();
        if (fm.value(QStringLiteral("feedUrl")).toString()
            == m_currentFeedUrl) {
            m_currentFeedTitle = fm.value(QStringLiteral("title")).toString();
            break;
        }
    }
    if (m_currentFeedTitle.isEmpty() && m_isPreviewing
        && m_previewFeedUrl == m_currentFeedUrl) {
        m_currentFeedTitle = m_previewFeedTitle;
    }
    m_duration = episode.value(QStringLiteral("durationSecs")).toDouble();
    const double startPos = episode.value(QStringLiteral("positionSecs"))
                                .toDouble();
    m_position = startPos;

    if (!m_audioFilter.isEmpty()) {
        const QByteArray af = m_audioFilter.toUtf8();
        const char* afPtr = af.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &afPtr);
    }
    const QByteArray urlUtf8 = audioUrl.toUtf8();
    const char* cmd[] = {"loadfile", urlUtf8.constData(), "replace", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    int pauseFlag = 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    if (startPos > 5.0) {
        QTimer::singleShot(1200, this, [this, startPos]() {
            seekTo(startPos);
        });
    }

    m_isPlaying = true;
    m_progressTimer->start();
    SCKD_LOG_INFO() << "[Podcasts] Playing episode:" << m_currentEpisodeTitle;
    emit currentEpisodeChanged();
    emit mediaMetadataChanged();
    emit playbackStateChanged();
    emit playbackStarted();
    emit diagnosticsChanged();
#else
    setError(QStringLiteral("libmpv is not compiled into this build."));
#endif
}

void PodcastService::togglePlayed(const QString& feedUrl,
                                  const QString& guid,
                                  bool played) {
    if (m_db == nullptr) {
        return;
    }
    m_db->updateEpisodeProgress(feedUrl, guid, 0.0, played);
    if (m_selectedFeedUrl == feedUrl) {
        m_episodes = m_db->loadEpisodes(feedUrl);
        emit episodesChanged();
    }
}

void PodcastService::setVolume(int vol) {
    const int clamped = qBound(0, vol, 100);
    if (m_volume == clamped) {
        return;
    }
    m_volume = clamped;
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        double v = clamped;
        mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &v);
    }
#endif
    emit volumeChanged(clamped);
    emit playbackStateChanged();
}

void PodcastService::togglePlayback() {
#ifdef HAVE_LIBMPV
    if ((m_mpv == nullptr) || m_currentEpisodeGuid.isEmpty()) {
        return;
    }
    int pauseFlag = m_isPlaying ? 1 : 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    m_isPlaying = !m_isPlaying;
    if (m_isPlaying) {
        m_progressTimer->start();
        emit playbackStarted();
    } else {
        m_progressTimer->stop();
        saveCurrentProgress(true);
    }
    emit playbackStateChanged();
    emit diagnosticsChanged();
#endif
}

void PodcastService::pausePlayback() {
    if (m_isPlaying) {
        togglePlayback();
    }
}

void PodcastService::stopPlayback() {
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const char* cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#endif
    m_isPlaying = false;
    m_progressTimer->stop();
    saveCurrentProgress(true);
    emit playbackStateChanged();
    emit diagnosticsChanged();
}

void PodcastService::seekTo(double seconds) {
#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        return;
    }
    const QByteArray sec = QByteArray::number(qMax(0.0, seconds));
    const char* cmd[] = {"seek", sec.constData(), "absolute", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    m_position = qMax(0.0, seconds);
    saveCurrentProgress(true);
    emit playbackPositionChanged();
#else
    Q_UNUSED(seconds);
#endif
}

void PodcastService::setAudioFilter(const QString& af) {
    m_audioFilter = af;
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const QByteArray utf8 = af.toUtf8();
        const char* ptr = utf8.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &ptr);
    }
#endif
}

void PodcastService::saveCurrentProgress(bool emitListUpdate) {
    if ((m_db == nullptr) || m_currentFeedUrl.isEmpty()
        || m_currentEpisodeGuid.isEmpty()) {
        return;
    }
    const bool played = (m_duration > 30.0 && m_position >= m_duration - 15.0);
    if (m_position > 1.0 || played) {
        m_db->updateEpisodeProgress(
            m_currentFeedUrl, m_currentEpisodeGuid, m_position, played);
    }
    bool updated = false;
    if (m_selectedFeedUrl == m_currentFeedUrl) {
        for (int i = 0; i < m_episodes.size(); ++i) {
            QVariantMap ep = m_episodes[i].toMap();
            if (ep.value(QStringLiteral("guid")).toString()
                == m_currentEpisodeGuid) {
                ep.insert(QStringLiteral("positionSecs"), m_position);
                if (m_duration > 0.0) {
                    ep.insert(QStringLiteral("durationSecs"), m_duration);
                }
                if (played) {
                    ep.insert(QStringLiteral("played"), true);
                }
                m_episodes[i] = ep;
                updated = true;
                break;
            }
        }
    }
    if (emitListUpdate && updated) {
        emit episodesChanged();
    }
}

void PodcastService::pollProgress() {
#ifdef HAVE_LIBMPV
    if ((m_mpv == nullptr) || !m_isPlaying) {
        return;
    }
    double pos = 0.0;
    double dur = 0.0;
    if (mpv_get_property(m_mpv, "time-pos", MPV_FORMAT_DOUBLE, &pos) >= 0) {
        m_position = pos;
    }
    if (mpv_get_property(m_mpv, "duration", MPV_FORMAT_DOUBLE, &dur) >= 0
        && dur > 0.0) {
        m_duration = dur;
    }
    saveCurrentProgress(false);
    emit playbackPositionChanged();
#endif
}
