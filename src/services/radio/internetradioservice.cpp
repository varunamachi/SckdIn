#include "internetradioservice.h"
#include "radiodb.h"
#include "radioparsers.h"
#include "../../core/debuglog.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>

#ifdef HAVE_LIBMPV
    #include <mpv/client.h>
#endif

InternetRadioService::InternetRadioService(QObject* parent)
    : ServiceInterface(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_metaTimer(new QTimer(this)) {
    m_metaTimer->setInterval(2000);
    connect(m_metaTimer,
            &QTimer::timeout,
            this,
            &InternetRadioService::pollMetadata);
    initMpv();
}

InternetRadioService::~InternetRadioService() {
    if (m_metaTimer != nullptr) {
        m_metaTimer->stop();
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

void InternetRadioService::initMpv() {
#ifdef HAVE_LIBMPV
    m_mpv = mpv_create();
    if (m_mpv == nullptr) {
        SCKD_LOG_ERROR() << "[SomaFM] Failed to create libmpv handle";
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
        SCKD_LOG_ERROR() << "[SomaFM] Failed to initialize libmpv";
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

void InternetRadioService::openDatabase(const QString& dbPath) {
    if (m_db == nullptr) {
        m_db = new RadioDb();
    }
    m_db->open(dbPath);
    reloadFavoritesFromDb();
}

void InternetRadioService::reloadFavoritesFromDb() {
    if (m_db == nullptr) {
        return;
    }
    m_favorites = m_db->loadFavorites();
    annotateFavorites(m_stations);
    emit favoritesChanged();
    emit stationsChanged();
    emit diagnosticsChanged();
}

void InternetRadioService::annotateFavorites(QVariantList& list) const {
    QSet<QString> favIds;
    for (const QVariant& f : m_favorites) {
        favIds.insert(f.toMap().value(QStringLiteral("stationId")).toString());
    }
    for (int i = 0; i < list.size(); ++i) {
        QVariantMap m = list[i].toMap();
        m.insert(
            QStringLiteral("isFavorite"),
            favIds.contains(m.value(QStringLiteral("stationId")).toString()));
        list[i] = m;
    }
}

QVariantMap InternetRadioService::diagnostics() const {
    return QVariantMap{
        {QStringLiteral("stationsLoaded"), m_stations.size()},
        {QStringLiteral("favoritesCount"), m_favorites.size()},
        {QStringLiteral("isPlaying"), m_isPlaying},
        {QStringLiteral("currentStation"), m_currentStationName},
        {QStringLiteral("lastError"), m_errorMessage},
    };
}

void InternetRadioService::setLoading(bool loading) {
    if (m_loading != loading) {
        m_loading = loading;
        emit loadingChanged();
    }
}

void InternetRadioService::setError(const QString& err) {
    if (m_errorMessage != err) {
        m_errorMessage = err;
        emit errorMessageChanged(err);
        emit diagnosticsChanged();
    }
}

void InternetRadioService::setShowFavoritesOnly(bool favOnly) {
    if (m_showFavoritesOnly != favOnly) {
        m_showFavoritesOnly = favOnly;
        emit showFavoritesOnlyChanged();
        emit stationsChanged();
    }
}

void InternetRadioService::loadSomaFmChannels() {
    if (m_nam == nullptr) {
        return;
    }
    setLoading(true);
    setError({});
    SCKD_LOG_INFO() << "[SomaFM] Loading channels";

    QNetworkRequest req(QUrl(QStringLiteral("https://api.somafm.com/"
                                            "channels.json")));
    req.setTransferTimeout(12000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        setLoading(false);
        if (reply->error() != QNetworkReply::NoError) {
            const QString err = QStringLiteral("SomaFM failed: %1")
                                    .arg(reply->errorString());
            SCKD_LOG_WARN() << "[SomaFM]" << err;
            setError(err);
            return;
        }
        m_stations = SckdRadio::parseSomaFmJson(reply->readAll());
        annotateFavorites(m_stations);
        emit stationsChanged();
        emit diagnosticsChanged();
    });
}

void InternetRadioService::toggleFavorite(const QVariantMap& station) {
    if (m_db == nullptr) {
        return;
    }
    const bool currentlyFav = station.value(QStringLiteral("isFavorite"))
                                  .toBool();
    m_db->setFavorite(station, !currentlyFav);
    reloadFavoritesFromDb();
}

void InternetRadioService::playStation(const QVariantMap& station) {
    const QString
        url = station.value(QStringLiteral("streamUrl")).toString().trimmed();
    if (url.isEmpty()) {
        return;
    }
#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        setError(QStringLiteral("libmpv is unavailable."));
        return;
    }
    m_currentStationId = station.value(QStringLiteral("stationId")).toString();
    m_currentStationName = station.value(QStringLiteral("name")).toString();
    m_currentStationArt = station.value(QStringLiteral("artworkUrl"))
                              .toString();
    m_currentTrackTitle.clear();
    m_currentStreamUrl = url;

    if (!m_audioFilter.isEmpty()) {
        const QByteArray af = m_audioFilter.toUtf8();
        const char* afPtr = af.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &afPtr);
    }
    const QByteArray urlUtf8 = url.toUtf8();
    const char* cmd[] = {"loadfile", urlUtf8.constData(), "replace", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    int pauseFlag = 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);

    m_isPlaying = true;
    m_metaTimer->start();
    SCKD_LOG_INFO() << "[SomaFM] Playing station:" << m_currentStationName;
    emit currentStationChanged();
    emit mediaMetadataChanged();
    emit playbackStateChanged();
    emit playbackStarted();
    emit diagnosticsChanged();
#else
    setError(QStringLiteral("libmpv is not compiled into this build."));
#endif
}

void InternetRadioService::setVolume(int vol) {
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

void InternetRadioService::togglePlayback() {
#ifdef HAVE_LIBMPV
    if ((m_mpv == nullptr) || m_currentStationId.isEmpty()) {
        return;
    }
    int pauseFlag = m_isPlaying ? 1 : 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    m_isPlaying = !m_isPlaying;
    if (m_isPlaying) {
        m_metaTimer->start();
        emit playbackStarted();
    } else {
        m_metaTimer->stop();
    }
    emit playbackStateChanged();
    emit diagnosticsChanged();
#endif
}

void InternetRadioService::pausePlayback() {
    if (m_isPlaying) {
        togglePlayback();
    }
}

void InternetRadioService::stopPlayback() {
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const char* cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#endif
    m_isPlaying = false;
    m_metaTimer->stop();
    emit playbackStateChanged();
    emit diagnosticsChanged();
}

void InternetRadioService::setAudioFilter(const QString& af) {
    m_audioFilter = af;
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const QByteArray utf8 = af.toUtf8();
        const char* ptr = utf8.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &ptr);
    }
#endif
}

void InternetRadioService::pollMetadata() {
#ifdef HAVE_LIBMPV
    if ((m_mpv == nullptr) || !m_isPlaying) {
        return;
    }
    char* titlePtr = nullptr;
    if (mpv_get_property(m_mpv, "media-title", MPV_FORMAT_STRING, &titlePtr)
            >= 0
        && (titlePtr != nullptr)) {
        const QString t = QString::fromUtf8(titlePtr).trimmed();
        mpv_free(titlePtr);
        if (!t.isEmpty() && t != m_currentTrackTitle) {
            m_currentTrackTitle = t;
            emit currentStationChanged();
            emit mediaMetadataChanged();
        }
    }
#endif
}
