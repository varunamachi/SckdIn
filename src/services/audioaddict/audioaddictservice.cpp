#include "audioaddictservice.h"
#include "../../core/debuglog.h"
#include "../youtube/followedchannelsdb.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#ifdef HAVE_LIBMPV
    #include <clocale>

namespace {
void onAaMpvWakeup(void* ctx) {
    auto* svc = static_cast<AudioAddictService*>(ctx);
    QMetaObject::invokeMethod(svc, "onMpvEvents", Qt::QueuedConnection);
}
} // namespace
#endif

namespace {
constexpr const char* kAllCategoryId = "__all__";
constexpr const char* kFavoritesCategoryId = "__favorites__";
constexpr const char* kLikedTracksCategoryId = "__liked_tracks__";
} // namespace

AudioAddictService::AudioAddictService(QObject* parent)
    : ServiceInterface(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_trackPollTimer(new QTimer(this))
    , m_progressTimer(new QTimer(this)) {
    m_networks = {
        {"di", "DI.fm", "http://listen.di.fm", "di", "assets/difm-logo.svg"},
        {"classicalradio",
         "Classical Radio",
         "http://listen.classicalradio.com",
         "classicalradio",
         "assets/classical_radio.svg"},
        {"radiotunes",
         "RadioTunes",
         "http://listen.radiotunes.com",
         "radiotunes",
         "assets/radio_tuner.svg"},
        {"rockradio",
         "ROCKRADIO.COM",
         "http://listen.rockradio.com",
         "rockradio",
         "assets/rock_radio.svg"},
        {"jazzradio",
         "JazzRadio",
         "http://listen.jazzradio.com",
         "jazzradio",
         "assets/jazz_radio.svg"},
        {"zenradio",
         "Zen Radio",
         "http://listen.zenradio.com",
         "zenradio",
         "assets/zen_radio.svg"},
    };
    rebuildNetworksList();

#ifdef HAVE_LIBMPV
    std::setlocale(LC_NUMERIC, "C");
    m_mpv = mpv_create();
    if (m_mpv != nullptr) {
        mpv_set_option_string(m_mpv, "terminal", "no");
        mpv_set_option_string(m_mpv, "msg-level", "all=warn");
        mpv_set_option_string(m_mpv, "vid", "no");
        mpv_set_option_string(m_mpv, "vo", "null");
        mpv_set_option_string(m_mpv, "audio-buffer", "0.1");
        mpv_set_option_string(m_mpv, "pulse-buffer", "50");
        mpv_set_option_string(m_mpv, "network-timeout", "15");
        mpv_set_option_string(m_mpv,
                              "demuxer-lavf-o",
                              "reconnect=1,reconnect_streamed=1,reconnect_"
                              "delay_max=5");
        double vol = static_cast<double>(m_volume);
        mpv_set_option(m_mpv, "volume", MPV_FORMAT_DOUBLE, &vol);
        mpv_observe_property(m_mpv, 0, "idle-active", MPV_FORMAT_FLAG);
        mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
        mpv_set_wakeup_callback(m_mpv, onAaMpvWakeup, this);
        if (mpv_initialize(m_mpv) < 0) {
            mpv_terminate_destroy(m_mpv);
            m_mpv = nullptr;
        }
    }
#endif

    m_trackPollTimer->setInterval(20000);
    connect(m_trackPollTimer,
            &QTimer::timeout,
            this,
            &AudioAddictService::fetchCurrentTrack);

    m_progressTimer->setInterval(1000);
    connect(m_progressTimer, &QTimer::timeout, this, [this]() {
        if (m_currentTrackStartedAt > 0 && m_currentTrackDuration > 0.0) {
            const qint64 now = QDateTime::currentSecsSinceEpoch();
            const double elapsed = qBound(
                0.0,
                static_cast<double>(now - m_currentTrackStartedAt),
                m_currentTrackDuration);
            if (qAbs(elapsed - m_currentTrackElapsed) >= 0.5) {
                m_currentTrackElapsed = elapsed;
                emit currentTrackProgressChanged();
            }
            if (now >= m_currentTrackStartedAt
                    + static_cast<qint64>(m_currentTrackDuration)) {
                fetchCurrentTrack();
            }
        }
    });

    rebuildCategories();
}

AudioAddictService::~AudioAddictService() {
    m_trackPollTimer->stop();
    m_progressTimer->stop();
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

void AudioAddictService::onMpvEvents() {
#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        return;
    }
    while (m_mpv != nullptr) {
        mpv_event* event = mpv_wait_event(m_mpv, 0);
        if ((event == nullptr) || event->event_id == MPV_EVENT_NONE) {
            break;
        }
        handleMpvEvent(event);
    }
#endif
}

#ifdef HAVE_LIBMPV
void AudioAddictService::handleMpvEvent(mpv_event* event) {
    if (event == nullptr) {
        return;
    }
    if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
        auto* prop = static_cast<mpv_event_property*>(event->data);
        if ((prop == nullptr) || (prop->name == nullptr)
            || prop->format != MPV_FORMAT_FLAG) {
            return;
        }
        const QByteArray name(prop->name);
        if (name == "idle-active") {
            const bool idle = (*static_cast<int*>(prop->data) != 0);
            if (idle && m_isPlaying) {
                m_isPlaying = false;
                m_trackPollTimer->stop();
                m_progressTimer->stop();
                emit isPlayingChanged(false);
                emit diagnosticsChanged();
            }
        }
    } else if (event->event_id == MPV_EVENT_START_FILE) {
        if (!m_isPlaying) {
            m_isPlaying = true;
            emit isPlayingChanged(true);
            emit diagnosticsChanged();
        }
        setError({});
        setStatus(QString("Playing %1 (%2)")
                      .arg(m_currentChannelName, currentChannelNetworkName()));
        emit playbackStarted();
        if (!m_trackPollTimer->isActive()) {
            m_trackPollTimer->start();
        }
        if (!m_progressTimer->isActive()) {
            m_progressTimer->start();
        }
    } else if (event->event_id == MPV_EVENT_END_FILE) {
        auto* ef = static_cast<mpv_event_end_file*>(event->data);
        if ((ef != nullptr) && ef->reason == MPV_END_FILE_REASON_ERROR) {
            setError(QStringLiteral("Stream error: %1")
                         .arg(QString::fromUtf8(mpv_error_string(ef->error))));
        }
    }
}

void AudioAddictService::playStreamUrl(const QUrl& url) {
    m_currentStreamUrl = url.toString();
    if (m_mpv == nullptr) {
        setError(QStringLiteral("libmpv failed to initialize for AudioAddict "
                                "playback."));
        return;
    }
    if (!m_audioFilter.isEmpty()) {
        const QByteArray af = m_audioFilter.toUtf8();
        const char* afPtr = af.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &afPtr);
    } else {
        const char* empty = "";
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &empty);
    }
    const QByteArray urlUtf8 = url.toString().toUtf8();
    const char* cmd[] = {"loadfile", urlUtf8.constData(), "replace", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    int pauseFlag = 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);

    if (!m_isPlaying) {
        m_isPlaying = true;
        emit isPlayingChanged(true);
        emit diagnosticsChanged();
    }
    setError({});
    setStatus(QString("Playing %1 (%2)")
                  .arg(m_currentChannelName, currentChannelNetworkName()));
    emit playbackStarted();
    if (!m_trackPollTimer->isActive()) {
        m_trackPollTimer->start();
    }
    if (!m_progressTimer->isActive()) {
        m_progressTimer->start();
    }
}

void AudioAddictService::stopMpv() {
    if (m_mpv != nullptr) {
        const char* cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
    if (m_isPlaying) {
        m_isPlaying = false;
        emit isPlayingChanged(false);
        emit diagnosticsChanged();
    }
    m_trackPollTimer->stop();
    m_progressTimer->stop();
}
#endif

void AudioAddictService::setAssetsBaseDir(const QString& assetsDir) {
    m_assetsBaseDir = assetsDir;
    rebuildNetworksList();
    emit activeNetworkChanged(m_activeNetworkKey);
}

const AudioAddictNetwork* AudioAddictService::findNetwork(
    const QString& key) const {
    for (const auto& n : m_networks) {
        if (n.key.compare(key, Qt::CaseInsensitive) == 0) {
            return &n;
        }
    }
    return nullptr;
}

QString AudioAddictService::resolveLogoUrl(const QString& logoRelPath) const {
    QStringList candidates;
    if (!m_assetsBaseDir.isEmpty()) {
        candidates.append(
            QDir(m_assetsBaseDir).filePath(QFileInfo(logoRelPath).fileName()));
        candidates.append(QDir(m_assetsBaseDir).filePath("../" + logoRelPath));
    }
    candidates.append(QDir::current().filePath(logoRelPath));
#ifdef SCKDIN_SOURCE_DIR
    candidates.append(
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR)).filePath(logoRelPath));
#endif
    for (const QString& p : candidates) {
        QFileInfo fi(p);
        if (fi.exists() && fi.size() > 0) {
            return QUrl::fromLocalFile(fi.absoluteFilePath()).toString();
        }
    }
    return {};
}

void AudioAddictService::rebuildNetworksList() {
    QVariantList out;
    for (const auto& n : m_networks) {
        out.append(QVariantMap{
            {"key", n.key},
            {"name", n.name},
            {"listenUrl", n.listenUrl},
            {"shortName", n.shortName},
            {"logoUrl", resolveLogoUrl(n.logoRelPath)},
        });
    }
    m_networksList = out;
    emit networksChanged();
}

void AudioAddictService::applySavedNetworkOrder() {
    if (m_networkOrder.isEmpty()) {
        return;
    }
    QHash<QString, int> rank;
    rank.reserve(m_networkOrder.size());
    for (int i = 0; i < m_networkOrder.size(); ++i) {
        rank.insert(m_networkOrder.at(i), i);
    }
    const int tailBase = m_networkOrder.size();
    std::stable_sort(m_networks.begin(),
                     m_networks.end(),
                     [&rank, tailBase](const AudioAddictNetwork& a,
                                       const AudioAddictNetwork& b) {
                         const int ra = rank.value(a.key, tailBase);
                         const int rb = rank.value(b.key, tailBase);
                         return ra < rb;
                     });
}

void AudioAddictService::moveNetworkToIndex(const QString& networkKey,
                                            int targetIndex) {
    if (networkKey.isEmpty() || targetIndex < 0
        || targetIndex >= m_networks.size()) {
        return;
    }
    int fromIdx = -1;
    for (int i = 0; i < m_networks.size(); ++i) {
        if (m_networks.at(i).key == networkKey) {
            fromIdx = i;
            break;
        }
    }
    if (fromIdx < 0 || fromIdx == targetIndex) {
        return;
    }
    const AudioAddictNetwork moved = m_networks.takeAt(fromIdx);
    m_networks.insert(targetIndex, moved);
    m_networkOrder.clear();
    m_networkOrder.reserve(m_networks.size());
    for (const auto& n : m_networks) {
        m_networkOrder.append(n.key);
    }
    if (m_db != nullptr)
        m_db->saveAaStationOrder(m_networkOrder);
    rebuildNetworksList();
}

QString AudioAddictService::activeNetworkName() const {
    const auto* n = findNetwork(m_activeNetworkKey);
    return (n != nullptr) ? n->name : QStringLiteral("DI.fm");
}

QString AudioAddictService::activeNetworkLogoUrl() const {
    const auto* n = findNetwork(m_activeNetworkKey);
    return (n != nullptr) ? resolveLogoUrl(n->logoRelPath) : QString();
}

QString AudioAddictService::currentChannelNetworkName() const {
    const auto* n = findNetwork(m_currentChannelNetworkKey);
    return (n != nullptr) ? n->name : activeNetworkName();
}

QString AudioAddictService::currentChannelNetworkLogoUrl() const {
    const auto* n = findNetwork(m_currentChannelNetworkKey);
    return (n != nullptr) ? resolveLogoUrl(n->logoRelPath)
                          : activeNetworkLogoUrl();
}

QString AudioAddictService::scopedChannelKey(const QString& networkKey,
                                             int channelId) const {
    return QString("%1:%2").arg(networkKey).arg(channelId);
}

int AudioAddictService::favoritesCount() const {
    const QString prefix = m_activeNetworkKey + ":";
    int count = 0;
    for (const QString& k : m_followedScopedKeys) {
        if (k.startsWith(prefix)) {
            ++count;
        }
    }
    return count;
}

void AudioAddictService::setDatabase(FollowedChannelsDb* db) {
    m_db = db;
}

void AudioAddictService::setConfigStore(ConfigGetter getter,
                                        ConfigSetter setter) {
    m_getConfig = std::move(getter);
    m_setConfig = std::move(setter);
    loadSettings();
    loadLocalState();
    applySavedNetworkOrder();
    rebuildNetworksList();
    const QString savedCat = m_selectedCategoryByNetwork
                                 .value(m_activeNetworkKey,
                                        QString::fromLatin1(kAllCategoryId))
                                 .trimmed();
    m_selectedCategoryId = savedCat.isEmpty()
        ? QString::fromLatin1(kAllCategoryId)
        : savedCat;
    rebuildCategories();
    emit listenKeyChanged(m_listenKey);
    emit qualityChanged(m_quality);
    emit activeNetworkChanged(m_activeNetworkKey);
    emit selectedCategoryIdChanged(m_selectedCategoryId);
    emit favoritesChanged();
    emit likedTracksChanged();
    emit diagnosticsChanged();
}

QString AudioAddictService::iconUrl() const {
    if (!m_iconPath.isEmpty() && QFile::exists(m_iconPath)) {
        return QUrl::fromLocalFile(m_iconPath).toString();
    }
    return resolveLogoUrl(QStringLiteral("assets/audio-addict.svg"));
}

QVariantMap AudioAddictService::diagnostics() const {
    return QVariantMap{
        {"enabled", isEnabled()},
        {"listenKeyConfigured", !m_listenKey.isEmpty()},
        {"listenKeyLength", m_listenKey.size()},
        {"quality", m_quality},
        {"activeNetwork", activeNetworkName()},
        {"channelsLoaded",
         m_channelsByNetwork.value(m_activeNetworkKey).size()},
        {"categoriesCount",
         m_categoriesByNetwork.value(m_activeNetworkKey).size()},
        {"favoritesCount", favoritesCount()},
        {"likedTracksCount", m_likedTracks.size()},
        {"isPlaying", m_isPlaying},
        {"currentChannel", m_currentChannelName},
        {"currentNetwork", currentChannelNetworkName()},
        {"currentTrack",
         m_currentTrackTitle.isEmpty()
             ? QString()
             : (m_currentTrackArtist.isEmpty()
                    ? m_currentTrackTitle
                    : m_currentTrackArtist + " - " + m_currentTrackTitle)},
        {"status", m_statusMessage},
        {"lastError", m_errorMessage},
    };
}

void AudioAddictService::loadSettings() {
    if (!m_getConfig) {
        return;
    }
    // Support legacy difm_* config keys seamlessly
    m_listenKey = m_getConfig(
                      QStringLiteral("aa_listen_key"),
                      m_getConfig(QStringLiteral("difm_listen_key"), QString()))
                      .trimmed();
    const QString q = m_getConfig(QStringLiteral("aa_quality"),
                                  m_getConfig(QStringLiteral("difm_quality"),
                                              QStringLiteral("premium_high")))
                          .trimmed();
    if (q == "premium_high" || q == "premium" || q == "premium_medium") {
        m_quality = q;
    }
    const QString net = m_getConfig(QStringLiteral("aa_active_network"),
                                    QStringLiteral("di"))
                            .trimmed();
    if (findNetwork(net) != nullptr) {
        m_activeNetworkKey = net;
    }
}

void AudioAddictService::saveSettings() const {
    if (!m_setConfig) {
        return;
    }
    m_setConfig(QStringLiteral("aa_listen_key"), m_listenKey);
    m_setConfig(QStringLiteral("aa_quality"), m_quality);
    m_setConfig(QStringLiteral("aa_active_network"), m_activeNetworkKey);
}

void AudioAddictService::loadLocalState() {
    m_likedTracks.clear();
    m_dislikedTrackKeys.clear();
    m_followedScopedKeys.clear();
    m_channelOrderByNetwork.clear();
    m_networkOrder.clear();
    m_selectedCategoryByNetwork.clear();
    if (m_db == nullptr) {
        return;
    }
    m_followedScopedKeys = m_db->loadAaFollowedChannels();
    m_likedTracks = m_db->loadAaLikedTracks();
    m_dislikedTrackKeys = m_db->loadAaDislikedTracks();
    m_networkOrder = m_db->loadAaStationOrder();
    m_channelOrderByNetwork = m_db->loadAaChannelOrder();
    m_selectedCategoryByNetwork = m_db->loadAaSelectedCategories();
    const QString savedCat = m_selectedCategoryByNetwork
                                 .value(m_activeNetworkKey,
                                        QString::fromLatin1(kAllCategoryId))
                                 .trimmed();
    m_selectedCategoryId = savedCat.isEmpty()
        ? QString::fromLatin1(kAllCategoryId)
        : savedCat;
    if (m_selectedCategoryId == QLatin1String(kFavoritesCategoryId)) {
        m_viewMode = QStringLiteral("favorites");
    } else if (m_selectedCategoryId == QLatin1String(kLikedTracksCategoryId)) {
        m_viewMode = QStringLiteral("liked_tracks");
    } else {
        m_viewMode = QStringLiteral("station");
    }
}

void AudioAddictService::saveLocalState() const {
    // All AudioAddict state is persisted directly into dedicated SQLite tables.
}

QString AudioAddictService::currentTrackKey() const {
    if (m_currentTrackId > 0) {
        return QString("%1:id:%2")
            .arg(m_currentChannelNetworkKey)
            .arg(m_currentTrackId);
    }
    if (m_currentTrackTitle.isEmpty()) {
        return {};
    }
    return QString("%1|%2").arg(m_currentTrackArtist.toLower(),
                                m_currentTrackTitle.toLower());
}

bool AudioAddictService::currentTrackLiked() const {
    const QString key = currentTrackKey();
    if (key.isEmpty())
        return false;
    for (const QVariant& v : m_likedTracks) {
        if (v.toMap().value("trackKey").toString() == key) {
            return true;
        }
    }
    return false;
}

bool AudioAddictService::currentTrackDisliked() const {
    const QString key = currentTrackKey();
    return !key.isEmpty() && m_dislikedTrackKeys.contains(key);
}

bool AudioAddictService::isChannelFollowed(int channelId) const {
    return channelId > 0
        && m_followedScopedKeys.contains(
            scopedChannelKey(m_activeNetworkKey, channelId));
}

bool AudioAddictService::isScopedChannelFollowed(const QString& networkKey,
                                                 int channelId) const {
    const QString nk = networkKey.trimmed().isEmpty() ? m_activeNetworkKey
                                                      : networkKey.trimmed();
    return channelId > 0
        && m_followedScopedKeys.contains(scopedChannelKey(nk, channelId));
}

void AudioAddictService::toggleFollowChannel(int channelId) {
    toggleFollowScopedChannel(m_activeNetworkKey, channelId);
}

void AudioAddictService::toggleFollowScopedChannel(const QString& networkKey,
                                                   int channelId) {
    if (channelId <= 0)
        return;
    const QString nk = networkKey.trimmed().isEmpty() ? m_activeNetworkKey
                                                      : networkKey.trimmed();
    const QString sk = scopedChannelKey(nk, channelId);
    if (m_followedScopedKeys.contains(sk)) {
        if (m_followedScopedKeys.remove(sk)) {
            if (m_db != nullptr)
                m_db->setAaChannelFollowed(nk, channelId, false);
            emit favoritesChanged();
            rebuildCategories();
            if (m_viewMode == QLatin1String("favorites")) {
                applyFilter();
            }
            emit logMessage(QString("Removed %1 channel from local Followed "
                                    "Channels (ID %2).")
                                .arg(nk)
                                .arg(channelId));
        }
        return;
    }
    m_followedScopedKeys.insert(sk);
    if (m_db != nullptr)
        m_db->setAaChannelFollowed(nk, channelId, true);
    emit favoritesChanged();
    rebuildCategories();
    if (m_viewMode == QLatin1String("favorites")) {
        applyFilter();
    }
    emit logMessage(
        QString("Followed %1 channel locally (ID %2).").arg(nk).arg(channelId));
}

void AudioAddictService::unfollowChannel(int channelId) {
    const QString sk = scopedChannelKey(m_activeNetworkKey, channelId);
    if (m_followedScopedKeys.remove(sk)) {
        if (m_db != nullptr)
            m_db->setAaChannelFollowed(m_activeNetworkKey, channelId, false);
        emit favoritesChanged();
        rebuildCategories();
        if (m_viewMode == QLatin1String("favorites")) {
            applyFilter();
        }
        emit logMessage(QString("Removed %1 channel from local Followed "
                                "Channels (ID %2).")
                            .arg(activeNetworkName())
                            .arg(channelId));
    }
}

void AudioAddictService::selectViewMode(const QString& mode) {
    const QString m = mode.trimmed().toLower();
    const QString valid = (m == "favorites" || m == "liked_tracks")
        ? m
        : QStringLiteral("station");
    if (m_viewMode != valid) {
        m_viewMode = valid;
        emit viewModeChanged(m_viewMode);
    }
    if (m_viewMode == QLatin1String("favorites")) {
        fetchMissingFollowedNetworks();
    }
    applyFilter();
}

void AudioAddictService::fetchMissingFollowedNetworks() {
    if (m_listenKey.isEmpty()) {
        return;
    }
    QSet<QString> neededNetworks;
    for (const QString& sk : m_followedScopedKeys) {
        const int colon = sk.indexOf(QLatin1Char(':'));
        if (colon > 0) {
            const QString nk = sk.left(colon);
            if (!m_channelsByNetwork.contains(nk)
                || m_channelsByNetwork.value(nk).isEmpty()) {
                neededNetworks.insert(nk);
            }
        }
    }
    for (const QString& nk : neededNetworks) {
        const auto* net = findNetwork(nk);
        if (net == nullptr)
            continue;
        const QString netKey = net->key;
        const QString shortName = net->shortName;
        QNetworkRequest req(QUrl(QString("https://api.audioaddict.com/v1/%1/"
                                         "channels")
                                     .arg(shortName)));
        req.setHeader(QNetworkRequest::UserAgentHeader, "SckdIn/1.0 (Qt6)");
        req.setTransferTimeout(10000);
        QNetworkReply* reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, netKey]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError)
                return;
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            if (!doc.isArray())
                return;
            QVariantList list;
            for (const QJsonValue& v : doc.array()) {
                if (!v.isObject())
                    continue;
                const QJsonObject o = v.toObject();
                const int id = o.value("id").toInt();
                const QString key = o.value("key").toString().trimmed();
                const QString name = o.value("name").toString().trimmed();
                if (key.isEmpty() || name.isEmpty())
                    continue;
                QString art = normalizeAssetUrl(
                    o.value("asset_url").toString());
                if (art.isEmpty())
                    art = normalizeAssetUrl(o.value("images")
                                                .toObject()
                                                .value("default")
                                                .toString());
                list.append(QVariantMap{
                    {"id", id},
                    {"key", key},
                    {"name", name},
                    {"networkKey", netKey},
                    {"description",
                     o.value("description_short").toString().trimmed().isEmpty()
                         ? o.value("description").toString().trimmed()
                         : o.value("description_short").toString().trimmed()},
                    {"art", art},
                });
            }
            std::sort(list.begin(),
                      list.end(),
                      [](const QVariant& a, const QVariant& b) {
                          return a.toMap().value("name").toString().compare(
                                     b.toMap().value("name").toString(),
                                     Qt::CaseInsensitive)
                              < 0;
                      });
            applySavedOrder(netKey, list);
            m_channelsByNetwork.insert(netKey, list);
            if (m_viewMode == QLatin1String("favorites")
                || m_activeNetworkKey == netKey) {
                rebuildCategories();
                applyFilter();
            }
        });
    }
}

void AudioAddictService::selectNetwork(const QString& networkKey) {
    const auto* n = findNetwork(networkKey);
    if (n == nullptr)
        return;
    if (m_activeNetworkKey == n->key) {
        if (!m_listenKey.isEmpty()) {
            if (!m_channelsByNetwork.contains(m_activeNetworkKey)
                || m_channelsByNetwork.value(m_activeNetworkKey).isEmpty()) {
                refreshChannels();
            } else if (!m_categoriesByNetwork.contains(m_activeNetworkKey)
                       || m_categoriesByNetwork.value(m_activeNetworkKey)
                              .isEmpty()) {
                fetchCategories(n->key, n->shortName);
            }
        }
        return;
    }
    m_activeNetworkKey = n->key;
    const QString savedCat = m_selectedCategoryByNetwork
                                 .value(m_activeNetworkKey,
                                        QString::fromLatin1(kAllCategoryId))
                                 .trimmed();
    m_selectedCategoryId = savedCat.isEmpty()
        ? QString::fromLatin1(kAllCategoryId)
        : savedCat;
    QString targetMode = QStringLiteral("station");
    if (m_selectedCategoryId == QLatin1String(kFavoritesCategoryId)) {
        targetMode = QStringLiteral("favorites");
    } else if (m_selectedCategoryId == QLatin1String(kLikedTracksCategoryId)) {
        targetMode = QStringLiteral("liked_tracks");
    }
    const bool modeChanged = (m_viewMode != targetMode);
    m_viewMode = targetMode;
    saveSettings();
    emit activeNetworkChanged(m_activeNetworkKey);
    if (modeChanged) {
        emit viewModeChanged(m_viewMode);
    }
    emit selectedCategoryIdChanged(m_selectedCategoryId);
    emit favoritesChanged();
    rebuildCategories();
    applyFilter();
    emit diagnosticsChanged();

    if (m_viewMode == QLatin1String("favorites")) {
        fetchMissingFollowedNetworks();
    }
    if (m_listenKey.isEmpty()) {
        return;
    }
    if (!m_channelsByNetwork.contains(m_activeNetworkKey)
        || m_channelsByNetwork.value(m_activeNetworkKey).isEmpty()) {
        refreshChannels();
    } else if (!m_categoriesByNetwork.contains(m_activeNetworkKey)
               || m_categoriesByNetwork.value(m_activeNetworkKey).isEmpty()) {
        fetchCategories(n->key, n->shortName);
    }
}

void AudioAddictService::setListenKey(const QString& key) {
    const QString cleaned = key.trimmed();
    if (m_listenKey != cleaned) {
        m_listenKey = cleaned;
        saveSettings();
        emit listenKeyChanged(m_listenKey);
        emit diagnosticsChanged();
        setError({});
        if (m_listenKey.isEmpty()) {
            stop();
            m_channelsByNetwork.clear();
            m_categoriesByNetwork.clear();
            m_filteredChannels.clear();
            emit channelsChanged();
            rebuildCategories();
            setStatus(QStringLiteral("Listen key removed."));
        } else {
            setStatus(QStringLiteral("Listen key saved."));
            refreshChannels();
        }
    }
}

void AudioAddictService::setQuality(const QString& quality) {
    const QString q = quality.trimmed();
    if (q != "premium_high" && q != "premium" && q != "premium_medium") {
        return;
    }
    if (m_quality != q) {
        m_quality = q;
        saveSettings();
        emit qualityChanged(m_quality);
        emit diagnosticsChanged();
        if (m_isPlaying && !m_currentChannelKey.isEmpty()
            && !m_currentChannelNetworkKey.isEmpty()) {
            resolveAndPlayStream(m_currentChannelNetworkKey,
                                 m_currentChannelKey);
        }
    }
}

void AudioAddictService::setSearchFilter(const QString& query) {
    const QString cleaned = query.trimmed();
    if (m_searchQuery != cleaned) {
        m_searchQuery = cleaned;
        applyFilter();
    }
}

void AudioAddictService::selectCategory(const QString& categoryId) {
    const QString cid = categoryId.trimmed().isEmpty()
        ? QString::fromLatin1(kAllCategoryId)
        : categoryId.trimmed();
    QString targetMode = QStringLiteral("station");
    if (cid == QLatin1String(kFavoritesCategoryId)) {
        targetMode = QStringLiteral("favorites");
    } else if (cid == QLatin1String(kLikedTracksCategoryId)) {
        targetMode = QStringLiteral("liked_tracks");
    }
    const bool modeChanged = (m_viewMode != targetMode);
    const bool catChanged = (m_selectedCategoryId != cid);
    if (!modeChanged && !catChanged) {
        return;
    }
    m_viewMode = targetMode;
    m_selectedCategoryId = cid;
    m_selectedCategoryByNetwork.insert(m_activeNetworkKey, cid);
    if (m_db != nullptr)
        m_db->saveAaSelectedCategory(m_activeNetworkKey, cid);
    if (targetMode == QLatin1String("favorites")) {
        fetchMissingFollowedNetworks();
    }
    if (modeChanged) {
        emit viewModeChanged(m_viewMode);
    }
    if (catChanged) {
        emit selectedCategoryIdChanged(cid);
    }
    applyFilter();
}

void AudioAddictService::rebuildCategories() {
    const QVariantList allCh = m_channelsByNetwork.value(m_activeNetworkKey);
    const QVariantList rawCats = m_categoriesByNetwork.value(
        m_activeNetworkKey);
    QVariantList list;
    list.append(QVariantMap{
        {"id", QString::fromLatin1(kAllCategoryId)},
        {"name", QStringLiteral("All Channels")},
        {"count", allCh.size()},
        {"isPseudo", true},
    });
    list.append(QVariantMap{
        {"id", QString::fromLatin1(kFavoritesCategoryId)},
        {"name", QStringLiteral("Followed")},
        {"count", m_followedScopedKeys.size()},
        {"isPseudo", true},
    });
    list.append(QVariantMap{
        {"id", QString::fromLatin1(kLikedTracksCategoryId)},
        {"name", QStringLiteral("Liked Tracks")},
        {"count", m_likedTracks.size()},
        {"isPseudo", true},
    });
    for (const QVariant& v : rawCats) {
        list.append(v);
    }
    m_categories = list;
    emit categoriesChanged();
    emit diagnosticsChanged();
}

void AudioAddictService::applyFilter() {
    if (m_viewMode == QLatin1String("liked_tracks")) {
        m_filteredChannels.clear();
        emit channelsChanged();
        return;
    }

    if (m_viewMode == QLatin1String("favorites")) {
        QVariantList out;
        QVariantList groups;
        for (const auto& net : m_networks) {
            const QVariantList netCh = m_channelsByNetwork.value(net.key);
            QVariantList groupChannels;
            for (const QVariant& v : netCh) {
                QVariantMap ch = v.toMap();
                const int cid = ch.value("id").toInt();
                if (!m_followedScopedKeys.contains(
                        scopedChannelKey(net.key, cid))) {
                    continue;
                }
                if (!m_searchQuery.isEmpty()) {
                    const QString name = ch.value("name").toString();
                    const QString desc = ch.value("description").toString();
                    if (!name.contains(m_searchQuery, Qt::CaseInsensitive)
                        && !desc.contains(m_searchQuery, Qt::CaseInsensitive)
                        && !net.name.contains(m_searchQuery,
                                              Qt::CaseInsensitive)) {
                        continue;
                    }
                }
                ch["networkName"] = net.name;
                out.append(ch);
                groupChannels.append(ch);
            }
            if (!groupChannels.isEmpty()) {
                groups.append(QVariantMap{
                    {"networkKey", net.key},
                    {"networkName", net.name},
                    {"logoUrl", resolveLogoUrl(net.logoRelPath)},
                    {"channels", groupChannels},
                });
            }
        }
        m_filteredChannels = out;
        m_followedGroups = groups;
        emit channelsChanged();
        return;
    }
    m_followedGroups.clear();

    const QVariantList allCh = m_channelsByNetwork.value(m_activeNetworkKey);
    const QVariantList rawCats = m_categoriesByNetwork.value(
        m_activeNetworkKey);

    bool filterBySet = false;
    QSet<int> allowedIds;
    if (m_selectedCategoryId != QLatin1String(kAllCategoryId)) {
        for (const QVariant& v : rawCats) {
            const QVariantMap cm = v.toMap();
            if (cm.value("id").toString() == m_selectedCategoryId) {
                filterBySet = true;
                for (const QVariant& idVar : cm.value("channelIds").toList()) {
                    allowedIds.insert(idVar.toInt());
                }
                break;
            }
        }
    }

    QVariantList out;
    for (const QVariant& v : allCh) {
        const QVariantMap ch = v.toMap();
        if (filterBySet && !allowedIds.contains(ch.value("id").toInt())) {
            continue;
        }
        if (!m_searchQuery.isEmpty()) {
            const QString name = ch.value("name").toString();
            const QString desc = ch.value("description").toString();
            if (!name.contains(m_searchQuery, Qt::CaseInsensitive)
                && !desc.contains(m_searchQuery, Qt::CaseInsensitive)) {
                continue;
            }
        }
        out.append(ch);
    }
    m_filteredChannels = out;
    emit channelsChanged();
}

void AudioAddictService::setError(const QString& msg) {
    updateErrorMessage(msg);
    if (!msg.isEmpty()) {
        emit logMessage(msg);
    }
}

void AudioAddictService::setStatus(const QString& msg) {
    updateStatusMessage(msg);
    if (!msg.isEmpty()) {
        emit logMessage(msg);
    }
}

QString AudioAddictService::normalizeAssetUrl(QString url) {
    url = url.trimmed();
    if (url.startsWith("//")) {
        url.prepend("https:");
    }
    const int braceIdx = url.indexOf('{');
    if (braceIdx != -1) {
        url = url.left(braceIdx);
    }
    return url;
}

void AudioAddictService::applySavedOrder(const QString& networkKey,
                                         QVariantList& channels) const {
    const QStringList order = m_channelOrderByNetwork.value(networkKey);
    if (order.isEmpty()) {
        return;
    }
    QHash<QString, int> rank;
    rank.reserve(order.size());
    for (int i = 0; i < order.size(); ++i) {
        rank.insert(order.at(i), i);
    }
    const int tailBase = order.size();
    std::stable_sort(channels.begin(),
                     channels.end(),
                     [&rank, tailBase](const QVariant& a, const QVariant& b) {
                         const QString ka = a.toMap().value("key").toString();
                         const QString kb = b.toMap().value("key").toString();
                         const int ra = rank.value(ka, tailBase);
                         const int rb = rank.value(kb, tailBase);
                         if (ra != rb) {
                             return ra < rb;
                         }
                         return a.toMap().value("name").toString().compare(
                                    b.toMap().value("name").toString(),
                                    Qt::CaseInsensitive)
                             < 0;
                     });
}

void AudioAddictService::moveChannelToFilteredIndex(const QString& channelKey,
                                                    int targetFilteredIndex) {
    if (channelKey.isEmpty() || targetFilteredIndex < 0
        || targetFilteredIndex >= m_filteredChannels.size()) {
        return;
    }
    const QString targetKey = m_filteredChannels.at(targetFilteredIndex)
                                  .toMap()
                                  .value("key")
                                  .toString();
    if (targetKey.isEmpty() || targetKey == channelKey) {
        return;
    }

    QVariantList allCh = m_channelsByNetwork.value(m_activeNetworkKey);
    int fromIdx = -1;
    int toIdx = -1;
    for (int i = 0; i < allCh.size(); ++i) {
        const QString k = allCh.at(i).toMap().value("key").toString();
        if (k == channelKey)
            fromIdx = i;
        if (k == targetKey)
            toIdx = i;
    }
    if (fromIdx < 0 || toIdx < 0 || fromIdx == toIdx) {
        return;
    }

    const QVariant item = allCh.takeAt(fromIdx);
    allCh.insert(toIdx, item);
    m_channelsByNetwork.insert(m_activeNetworkKey, allCh);

    QStringList newOrder;
    newOrder.reserve(allCh.size());
    for (const QVariant& v : allCh) {
        const QString k = v.toMap().value("key").toString();
        if (!k.isEmpty())
            newOrder.append(k);
    }
    m_channelOrderByNetwork.insert(m_activeNetworkKey, newOrder);
    if (m_db != nullptr)
        m_db->saveAaChannelOrder(m_activeNetworkKey, newOrder);
    applyFilter();
}

void AudioAddictService::refreshChannels() {
    if (m_listenKey.isEmpty()) {
        m_channelsByNetwork.clear();
        m_categoriesByNetwork.clear();
        m_filteredChannels.clear();
        emit channelsChanged();
        rebuildCategories();
        return;
    }
    const auto* net = findNetwork(m_activeNetworkKey);
    if (net == nullptr)
        return;

    const QString netKey = net->key;
    const QString shortName = net->shortName;
    const QString netName = net->name;

    if (m_loading && m_loadingNetworkKey == netKey) {
        return;
    }

    m_loading = true;
    m_loadingNetworkKey = netKey;
    emit loadingChanged(true);
    setError({});
    setStatus(QString("Loading %1 channels...").arg(netName));

    QNetworkRequest req(QUrl(
        QString("https://api.audioaddict.com/v1/%1/channels").arg(shortName)));
    req.setHeader(QNetworkRequest::UserAgentHeader, "SckdIn/1.0 (Qt6)");
    req.setTransferTimeout(10000);

    QNetworkReply* reply = m_nam->get(req);
    connect(
        reply,
        &QNetworkReply::finished,
        this,
        [this, reply, netKey, netName]() {
            reply->deleteLater();
            if (m_loadingNetworkKey == netKey) {
                m_loading = false;
                m_loadingNetworkKey.clear();
                emit loadingChanged(false);
            }

            if (reply->error() != QNetworkReply::NoError) {
                setError(QString("Failed to load %1 channels: %2")
                             .arg(netName, reply->errorString()));
                updateStatusMessage({});
                return;
            }
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            if (!doc.isArray()) {
                setError(
                    QString("Unexpected API response from %1.").arg(netName));
                return;
            }

            QVariantList list;
            for (const QJsonValue& v : doc.array()) {
                if (!v.isObject())
                    continue;
                const QJsonObject o = v.toObject();
                const int id = o.value("id").toInt();
                const QString key = o.value("key").toString().trimmed();
                const QString name = o.value("name").toString().trimmed();
                if (key.isEmpty() || name.isEmpty())
                    continue;

                QString art = normalizeAssetUrl(
                    o.value("asset_url").toString());
                if (art.isEmpty()) {
                    art = normalizeAssetUrl(o.value("images")
                                                .toObject()
                                                .value("default")
                                                .toString());
                }
                list.append(QVariantMap{
                    {"id", id},
                    {"key", key},
                    {"name", name},
                    {"networkKey", netKey},
                    {"description",
                     o.value("description_short").toString().trimmed().isEmpty()
                         ? o.value("description").toString().trimmed()
                         : o.value("description_short").toString().trimmed()},
                    {"art", art},
                });
            }

            std::sort(list.begin(),
                      list.end(),
                      [](const QVariant& a, const QVariant& b) {
                          return a.toMap().value("name").toString().compare(
                                     b.toMap().value("name").toString(),
                                     Qt::CaseInsensitive)
                              < 0;
                      });
            applySavedOrder(netKey, list);

            m_channelsByNetwork.insert(netKey, list);
            if (m_activeNetworkKey == netKey) {
                rebuildCategories();
                applyFilter();
            }
            setStatus(QString("Loaded %1 %2 channels.")
                          .arg(list.size())
                          .arg(netName));
        });

    fetchCategories(netKey, shortName);
}

void AudioAddictService::fetchCategories(const QString& networkKey,
                                         const QString& shortName) {
    QNetworkRequest req(QUrl(QString("https://api.audioaddict.com/v1/%1/"
                                     "channel_filters")
                                 .arg(shortName)));
    req.setHeader(QNetworkRequest::UserAgentHeader, "SckdIn/1.0 (Qt6)");
    req.setTransferTimeout(10000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, networkKey]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit logMessage(QString("Failed to load %1 categories: %2")
                                .arg(networkKey, reply->errorString()));
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isArray()) {
            return;
        }

        QVariantList cats;
        for (const QJsonValue& v : doc.array()) {
            if (!v.isObject())
                continue;
            const QJsonObject o = v.toObject();
            const QString id = o.value("id").toVariant().toString().trimmed();
            const QString name = o.value("name").toString().trimmed();
            if (id.isEmpty() || name.isEmpty())
                continue;

            QVariantList chIds;
            for (const QJsonValue& cv : o.value("channels").toArray()) {
                chIds.append(cv.isObject() ? cv.toObject().value("id").toInt()
                                           : cv.toInt());
            }
            if (chIds.isEmpty())
                continue;

            cats.append(QVariantMap{
                {"id", id},
                {"name", name},
                {"count", chIds.size()},
                {"channelIds", chIds},
                {"isPseudo", false},
            });
        }

        std::sort(
            cats.begin(), cats.end(), [](const QVariant& a, const QVariant& b) {
                return a.toMap().value("name").toString().compare(
                           b.toMap().value("name").toString(),
                           Qt::CaseInsensitive)
                    < 0;
            });

        m_categoriesByNetwork.insert(networkKey, cats);
        if (m_activeNetworkKey == networkKey) {
            rebuildCategories();
            applyFilter();
        }
        emit logMessage(QString("Loaded %1 categories for %2.")
                            .arg(cats.size())
                            .arg(networkKey));
    });
}

void AudioAddictService::playChannel(const QVariantMap& channel) {
    if (m_listenKey.isEmpty()) {
        setError(QStringLiteral("Please configure your AudioAddict Listen Key "
                                "first."));
        return;
    }
    const QString key = channel.value("key").toString().trimmed();
    if (key.isEmpty()) {
        return;
    }
    const QString
        netKey = channel.value("networkKey").toString().trimmed().isEmpty()
        ? m_activeNetworkKey
        : channel.value("networkKey").toString().trimmed();

    m_currentChannelId = channel.value("id").toInt();
    m_currentChannelKey = key;
    SCKD_LOG_INFO() << "[AudioAddict] Playing channel:" << netKey << "/" << key;
    m_currentChannelName = channel.value("name").toString().trimmed();
    m_currentChannelNetworkKey = netKey;
    m_currentChannelArt = channel.value("art").toString().trimmed();
    m_currentTrackId = 0;
    m_currentTrackTitle.clear();
    m_currentTrackArtist.clear();
    m_currentTrackStartedAt = 0;
    m_currentTrackElapsed = 0.0;
    m_currentTrackDuration = 0.0;
    emit currentChannelChanged();
    emit currentTrackChanged();
    emit currentTrackProgressChanged();
    emit likedTracksChanged();
    emit diagnosticsChanged();

    setError({});
    setStatus(QString("Connecting to %1 (%2)...")
                  .arg(m_currentChannelName, currentChannelNetworkName()));
    emit playbackStarted();
    resolveAndPlayStream(netKey, key);
    fetchCurrentTrack();
}

void AudioAddictService::nextTrack() {
    const QVariantList allCh = m_channelsByNetwork.value(m_activeNetworkKey);
    const QVariantList& pool = m_filteredChannels.isEmpty()
        ? allCh
        : m_filteredChannels;
    if (pool.isEmpty()) {
        return;
    }
    int curIdx = -1;
    for (int i = 0; i < pool.size(); ++i) {
        if (pool[i].toMap().value("key").toString() == m_currentChannelKey) {
            curIdx = i;
            break;
        }
    }
    const int nextIdx = (curIdx + 1) % pool.size();
    playChannel(pool[nextIdx].toMap());
}

void AudioAddictService::likeCurrentTrack() {
    const QString key = currentTrackKey();
    if (key.isEmpty()) {
        return;
    }
    m_dislikedTrackKeys.remove(key);
    if (m_db != nullptr)
        m_db->setAaTrackDisliked(key, false);

    for (int i = 0; i < m_likedTracks.size(); ++i) {
        if (m_likedTracks[i].toMap().value("trackKey").toString() == key) {
            m_likedTracks.removeAt(i);
            if (m_db != nullptr)
                m_db->removeAaLikedTrack(key);
            emit likedTracksChanged();
            rebuildCategories();
            emit logMessage(QString("Removed from Liked Tracks: %1")
                                .arg(m_currentTrackTitle));
            return;
        }
    }

    const QVariantMap track{
        {"trackKey", key},
        {"trackId", m_currentTrackId},
        {"title", m_currentTrackTitle},
        {"artist", m_currentTrackArtist},
        {"networkKey", m_currentChannelNetworkKey},
        {"networkName", currentChannelNetworkName()},
        {"channelId", m_currentChannelId},
        {"channelKey", m_currentChannelKey},
        {"channelName", m_currentChannelName},
        {"art", m_currentChannelArt},
        {"likedAt", QDateTime::currentSecsSinceEpoch()},
    };
    m_likedTracks.prepend(track);
    if (m_db != nullptr)
        m_db->upsertAaLikedTrack(track);
    emit likedTracksChanged();
    rebuildCategories();
    emit logMessage(QString("Liked track locally: %1 - %2")
                        .arg(m_currentTrackArtist, m_currentTrackTitle));
}

void AudioAddictService::dislikeCurrentTrack() {
    const QString key = currentTrackKey();
    if (key.isEmpty()) {
        return;
    }
    for (int i = m_likedTracks.size() - 1; i >= 0; --i) {
        if (m_likedTracks[i].toMap().value("trackKey").toString() == key) {
            m_likedTracks.removeAt(i);
            if (m_db != nullptr)
                m_db->removeAaLikedTrack(key);
        }
    }
    if (m_dislikedTrackKeys.contains(key)) {
        m_dislikedTrackKeys.remove(key);
        if (m_db != nullptr)
            m_db->setAaTrackDisliked(key, false);
    } else {
        m_dislikedTrackKeys.insert(key);
        if (m_db != nullptr)
            m_db->setAaTrackDisliked(key, true);
        emit logMessage(QString("Disliked track locally: %1 - %2")
                            .arg(m_currentTrackArtist, m_currentTrackTitle));
    }
    emit likedTracksChanged();
    rebuildCategories();
}

void AudioAddictService::removeLikedTrack(const QString& trackKey) {
    for (int i = m_likedTracks.size() - 1; i >= 0; --i) {
        if (m_likedTracks[i].toMap().value("trackKey").toString() == trackKey) {
            m_likedTracks.removeAt(i);
            if (m_db != nullptr)
                m_db->removeAaLikedTrack(trackKey);
            emit likedTracksChanged();
            rebuildCategories();
            return;
        }
    }
}

void AudioAddictService::resolveAndPlayStream(const QString& networkKey,
                                              const QString& channelKey) {
    const auto* net = findNetwork(networkKey);
    if (net == nullptr)
        return;

    QString baseUrl = net->listenUrl;
    if (baseUrl.startsWith("http://")) {
        baseUrl.replace(0, 7, "https://");
    }
    const QString streamUrl = QString("%1/%2/%3?listen_key=%4")
                                  .arg(
                                      baseUrl,
                                      m_quality,
                                      channelKey,
                                      QString::fromUtf8(QUrl::toPercentEncoding(
                                          m_listenKey)));

    QNetworkRequest req((QUrl(streamUrl)));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, "SckdIn/1.0 (Qt6)");
    req.setTransferTimeout(8000);

    QNetworkReply* reply = m_nam->get(req);
    connect(
        reply,
        &QNetworkReply::metaDataChanged,
        this,
        [this, reply, networkKey, channelKey]() {
            const QString ctype = reply
                                      ->header(
                                          QNetworkRequest::ContentTypeHeader)
                                      .toString()
                                      .toLower();
            const int
                statusCode = reply
                                 ->attribute(
                                     QNetworkRequest::HttpStatusCodeAttribute)
                                 .toInt();
            if (networkKey != m_currentChannelNetworkKey
                || channelKey != m_currentChannelKey) {
                reply->abort();
                return;
            }
            if (statusCode >= 400) {
                return;
            }
            if (ctype.startsWith("audio/") || ctype.contains("mpeg")
                || ctype.contains("aac") || ctype.contains("ogg")) {
                const QUrl finalUrl = reply->url();
                reply->abort();
#ifdef HAVE_LIBMPV
                playStreamUrl(finalUrl);
#else
                setError(QStringLiteral("libmpv is not compiled into this "
                                        "build."));
#endif
            }
        });

    connect(
        reply,
        &QNetworkReply::finished,
        this,
        [this, reply, networkKey, channelKey]() {
            reply->deleteLater();
            if (networkKey != m_currentChannelNetworkKey
                || channelKey != m_currentChannelKey
                || reply->error() == QNetworkReply::OperationCanceledError) {
                return;
            }
            const int
                statusCode = reply
                                 ->attribute(
                                     QNetworkRequest::HttpStatusCodeAttribute)
                                 .toInt();
            if (reply->error() != QNetworkReply::NoError || statusCode >= 400) {
                if (statusCode == 401 || statusCode == 403) {
                    setError(QStringLiteral("Authentication failed (401/403). "
                                            "Please verify your AudioAddict "
                                            "Listen Key."));
                } else {
                    setError(QString("Could not start stream: %1")
                                 .arg(reply->errorString()));
                }
                return;
            }

            const QString body = QString::fromUtf8(reply->readAll());
            QString resolvedUrl;
            static const QRegularExpression plsRe(
                "^File1\\s*=\\s*(https?://\\S+)",
                QRegularExpression::MultilineOption
                    | QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression httpRe(
                "(https?://[^\\s\"'<>]+)",
                QRegularExpression::CaseInsensitiveOption);
            if (const auto m = plsRe.match(body); m.hasMatch()) {
                resolvedUrl = m.captured(1).trimmed();
            } else if (const auto hm = httpRe.match(body); hm.hasMatch()) {
                resolvedUrl = hm.captured(1).trimmed();
            }

            const QUrl finalPlayUrl = resolvedUrl.isEmpty() ? reply->url()
                                                            : QUrl(resolvedUrl);
#ifdef HAVE_LIBMPV
            playStreamUrl(finalPlayUrl);
#else
            setError(QStringLiteral("libmpv is not compiled into this build."));
#endif
        });
}

void AudioAddictService::fetchCurrentTrack() {
    if (m_currentChannelId <= 0 || m_currentChannelNetworkKey.isEmpty()) {
        return;
    }
    const auto* net = findNetwork(m_currentChannelNetworkKey);
    if (net == nullptr)
        return;

    const int cid = m_currentChannelId;
    const QString netKey = net->key;
    QNetworkRequest req(QUrl(QString("https://api.audioaddict.com/v1/%1/"
                                     "track_history/channel/%2")
                                 .arg(net->shortName)
                                 .arg(cid)));
    req.setHeader(QNetworkRequest::UserAgentHeader, "SckdIn/1.0 (Qt6)");
    req.setTransferTimeout(6000);

    QNetworkReply* reply = m_nam->get(req);
    connect(
        reply, &QNetworkReply::finished, this, [this, reply, netKey, cid]() {
            reply->deleteLater();
            if (netKey != m_currentChannelNetworkKey
                || cid != m_currentChannelId
                || reply->error() != QNetworkReply::NoError) {
                return;
            }
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            if (!doc.isArray() || doc.array().isEmpty()) {
                return;
            }
            const QJsonObject first = doc.array().first().toObject();
            const int trackId = first.value("track_id")
                                    .toInt(first.value("id").toInt());
            const QString title = first.value("title").toString().trimmed();
            const QString
                artist = first.value("display_artist").toString().trimmed();
            const qint64
                started = first.value("started").toVariant().toLongLong();
            double dur = first.value("duration").toDouble();
            if (dur <= 0.0) {
                dur = first.value("length").toDouble();
            }
            if (trackId != m_currentTrackId || title != m_currentTrackTitle
                || artist != m_currentTrackArtist) {
                m_currentTrackId = trackId;
                m_currentTrackTitle = title;
                m_currentTrackArtist = artist;
                emit currentTrackChanged();
                emit likedTracksChanged();
                emit diagnosticsChanged();
            }
            const qint64 now = QDateTime::currentSecsSinceEpoch();
            const double elapsed = (started > 0 && dur > 0.0)
                ? qBound(0.0, static_cast<double>(now - started), dur)
                : 0.0;
            if (started != m_currentTrackStartedAt
                || qAbs(dur - m_currentTrackDuration) > 0.5
                || qAbs(elapsed - m_currentTrackElapsed) > 0.5) {
                m_currentTrackStartedAt = started;
                m_currentTrackDuration = dur;
                m_currentTrackElapsed = elapsed;
                emit currentTrackProgressChanged();
            }
        });
}

void AudioAddictService::togglePlayPause() {
    if (m_isPlaying) {
        // Stop (not pause) so live radio closes the PipeWire/PulseAudio sink
        // and clears the taskbar audio indicator
#ifdef HAVE_LIBMPV
        stopMpv();
#else
        m_trackPollTimer->stop();
        m_progressTimer->stop();
        m_isPlaying = false;
        emit isPlayingChanged(false);
#endif
        setStatus(QString("Paused %1 (%2)")
                      .arg(m_currentChannelName, currentChannelNetworkName()));
    } else if (!m_currentChannelKey.isEmpty()
               && !m_currentChannelNetworkKey.isEmpty()) {
        emit playbackStarted();
        resolveAndPlayStream(m_currentChannelNetworkKey, m_currentChannelKey);
        fetchCurrentTrack();
    }
}

void AudioAddictService::pausePlayback() {
    if (m_isPlaying) {
#ifdef HAVE_LIBMPV
        stopMpv();
#else
        m_trackPollTimer->stop();
        m_progressTimer->stop();
        m_isPlaying = false;
        emit isPlayingChanged(false);
#endif
        setStatus(QString("Paused %1 (%2)")
                      .arg(m_currentChannelName, currentChannelNetworkName()));
    }
}

void AudioAddictService::stop() {
#ifdef HAVE_LIBMPV
    stopMpv();
#else
    m_trackPollTimer->stop();
    m_progressTimer->stop();
    m_isPlaying = false;
    emit isPlayingChanged(false);
#endif
    setStatus(QStringLiteral("Stopped."));
}

void AudioAddictService::setVolume(int vol) {
    const int clamped = qBound(0, vol, 100);
    if (m_volume != clamped) {
        m_volume = clamped;
#ifdef HAVE_LIBMPV
        if (m_mpv != nullptr) {
            double d = static_cast<double>(m_volume);
            mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &d);
        }
#endif
        emit volumeChanged(m_volume);
    }
}

void AudioAddictService::setAudioFilter(const QString& af) {
    m_audioFilter = af;
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const QByteArray utf8 = m_audioFilter.toUtf8();
        const char* str = utf8.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &str);
    }
#endif
}
