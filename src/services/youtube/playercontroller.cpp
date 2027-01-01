#include "playercontroller.h"
#include "playercontroller_helpers.h"
#include "../../core/apppaths.h"
#include "../../core/debuglog.h"

#include "dialserver.h"
#include "followedchannelsdb.h"
#include "loungeservice.h"
#include "mpvvideoitem.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QNetworkCookie>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>
#include <QtMath>
#include <limits>
#include <memory>

using namespace SckdYouTube;

namespace {
void walkForChapters(const QJsonValue& node,
                     QSet<double>& seenTimes,
                     QVariantList& out,
                     double (*parseTs)(const QString&, bool*),
                     QString (*formatTs)(double)) {
    if (node.isObject()) {
        const QJsonObject obj = node.toObject();
        if (obj.contains("chapterRenderer")
            && obj.value("chapterRenderer").isObject()) {
            const QJsonObject ch = obj.value("chapterRenderer").toObject();
            const QString title = extractJsonText(ch.value("title"));
            if (!title.isEmpty() && ch.contains("timeRangeStartMillis")) {
                bool ok = false;
                const double sec = ch.value("timeRangeStartMillis")
                                       .toVariant()
                                       .toDouble(&ok)
                    / 1000.0;
                if (ok && !seenTimes.contains(sec)) {
                    seenTimes.insert(sec);
                    out.append(QVariantMap{
                        {"title", title},
                        {"startTime", sec},
                        {"timeLabel", formatTs(sec)},
                    });
                }
            }
        } else if (obj.contains("macroMarkersListItemRenderer")
                   && obj.value("macroMarkersListItemRenderer").isObject()) {
            const QJsonObject mk = obj.value("macroMarkersListItemRenderer")
                                       .toObject();
            const QString title = extractJsonText(mk.value("title"));
            bool ok = false;
            double sec = mk.value("onTap")
                             .toObject()
                             .value("watchEndpoint")
                             .toObject()
                             .value("startTimeSeconds")
                             .toVariant()
                             .toDouble(&ok);
            if (!ok) {
                sec = parseTs(extractJsonText(mk.value("timeDescription")),
                              &ok);
            }
            if (!title.isEmpty() && ok && !seenTimes.contains(sec)) {
                seenTimes.insert(sec);
                out.append(QVariantMap{
                    {"title", title},
                    {"startTime", sec},
                    {"timeLabel", formatTs(sec)},
                });
            }
        }
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            walkForChapters(it.value(), seenTimes, out, parseTs, formatTs);
        }
    } else if (node.isArray()) {
        const QJsonArray arr = node.toArray();
        for (const QJsonValue& v : arr) {
            walkForChapters(v, seenTimes, out, parseTs, formatTs);
        }
    }
}
} // namespace

PlayerController::PlayerController(const QString& friendlyName,
                                   const QString& localIp,
                                   int port,
                                   const QString& dbPathOverride,
                                   bool testMode,
                                   QObject* parent)
    : ServiceInterface(parent)
    , m_availableQualities(buildQualityOptions({}))
    , m_availableCaptions({QVariantMap{{"id", "off"}, {"label", "Off"}}})
    , m_deviceName(friendlyName)
    , m_localIp(localIp)
    , m_dialPort(port)
    , m_isTestMode(testMode)
    , m_followedDb(new FollowedChannelsDb(this))
    , m_nam(new QNetworkAccessManager(this)) {
    QString configuredDb;
    if (m_isTestMode) {
        m_testDbPath = QDir::temp().filePath(
            QString("sckdin_test_%1.db")
                .arg(QCoreApplication::applicationPid()));
        QFile::remove(m_testDbPath);
        configuredDb = m_testDbPath;
    } else {
        configuredDb = !dbPathOverride.trimmed().isEmpty()
            ? dbPathOverride.trimmed()
            : loadConfiguredDbPath();
    }
    if (m_followedDb->open(configuredDb)) {
        const QString activeDb = m_followedDb->databasePath();
        // Ensure config file always explicitly stores the active database path
        // (never overwrite in test mode)
        if (!m_isTestMode
            && (configuredDb.isEmpty()
                || !dbPathOverride.trimmed().isEmpty())) {
            saveConfiguredDbPath(activeDb);
        }
        addLog(m_isTestMode
                   ? QString("Test Mode active — using temporary empty DB: %1")
                         .arg(activeDb)
                   : QString("Opened followed channels DB: %1").arg(activeDb));
    } else {
        addLog("Warning: Could not open followed channels SQLite DB.");
    }
    loadServiceSettings();
    reloadFollowedFromDb(true);

    // Restore YouTube cookies from persisted Netscape cookies file (if present)
    const QString savedCookies = cookiesFilePath();
    if (!m_isTestMode && QFile::exists(savedCookies)) {
        loadCookiesFromNetscapeFile(savedCookies, false);
    }
    refreshYtdlpVersion();
}

QString PlayerController::appIconUrl() const {
    if (!m_appIconPath.isEmpty() && QFile::exists(m_appIconPath)) {
        return QUrl::fromLocalFile(m_appIconPath).toString();
    }
    return {};
}

QString PlayerController::difmIconUrl() const {
    if (!m_difmIconPath.isEmpty() && QFile::exists(m_difmIconPath)) {
        return QUrl::fromLocalFile(m_difmIconPath).toString();
    }
    return {};
}

QString PlayerController::getConfigValue(const QString& key,
                                         const QString& defaultValue) const {
    return (m_followedDb != nullptr)
        ? m_followedDb->getConfigValue(key, defaultValue)
        : defaultValue;
}

void PlayerController::setConfigValue(const QString& key,
                                      const QString& value) {
    if (m_followedDb != nullptr) {
        m_followedDb->setConfigValue(key, value);
    }
}

void PlayerController::loadServiceSettings() {
    const QString raw = getConfigValue(QStringLiteral("enabled_services"),
                                       QString());
    if (!raw.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8());
        if (doc.isObject()) {
            const QJsonObject services = doc.object();
            if (services.contains("youtube")) {
                m_youtubeEnabled = services.value("youtube").toBool(true);
            }
            if (services.contains("difm")) {
                m_difmEnabled = services.value("difm").toBool(false);
            }
        }
    }
    const QString compactRaw = getConfigValue(QStringLiteral("yt_fc_compact_"
                                                             "mode"),
                                              QStringLiteral("false"));
    m_fcCompactMode = (compactRaw.compare(QStringLiteral("true"),
                                          Qt::CaseInsensitive)
                           == 0
                       || compactRaw == QStringLiteral("1"));
    bool okSeek = false;
    const int storedSeek = getConfigValue(QStringLiteral("yt_seek_step_"
                                                         "seconds"),
                                          QStringLiteral("10"))
                               .toInt(&okSeek);
    m_seekStepSeconds = okSeek ? qBound(1, storedSeek, 300) : 10;
    const QString maxQRaw = getConfigValue(QStringLiteral("yt_max_video_"
                                                          "quality"),
                                           QStringLiteral("auto"))
                                .trimmed();
    m_maxVideoQuality = maxQRaw.isEmpty() ? QStringLiteral("auto") : maxQRaw;
    const QString dbgRaw = getConfigValue(QStringLiteral("debug_page_enabled"),
                                          QStringLiteral("false"));
    m_debugPageEnabled = (dbgRaw.compare(QStringLiteral("true"),
                                         Qt::CaseInsensitive)
                              == 0
                          || dbgRaw == QStringLiteral("1"));
    const QString nativeFrameRaw = getConfigValue(
        QStringLiteral("use_native_window_frame"), QStringLiteral("true"));
    m_useNativeWindowFrame = (nativeFrameRaw.compare(QStringLiteral("true"),
                                                     Qt::CaseInsensitive)
                                  == 0
                              || nativeFrameRaw == QStringLiteral("1"));
    const QString defaultLevelStr = SckdDebug::logLevelToString(
        SckdDebug::defaultLogLevel());
    const QString storedLevelRaw = getConfigValue(QStringLiteral("log_level"),
                                                  defaultLevelStr);
    const auto parsedLevel = SckdDebug::logLevelFromString(
        storedLevelRaw, SckdDebug::defaultLogLevel());
    SckdDebug::setLogLevel(parsedLevel);
    m_logLevel = SckdDebug::logLevelToString(parsedLevel);
    bool okDays = false;
    const int storedDays = getConfigValue(QStringLiteral("yt_latest_videos_"
                                                         "days"),
                                          QStringLiteral("3"))
                               .toInt(&okDays);
    m_latestVideosDays = okDays ? qBound(1, storedDays, 30) : 3;
    m_latestWindowMaxAgeSecs = static_cast<qint64>(m_latestVideosDays)
        * 86400LL;
}

void PlayerController::setMaxVideoQuality(const QString& quality) {
    const QString clean = quality.trimmed().isEmpty() ? QStringLiteral("auto")
                                                      : quality.trimmed();
    if (m_maxVideoQuality != clean) {
        m_maxVideoQuality = clean;
        setConfigValue(QStringLiteral("yt_max_video_quality"), clean);
        emit maxVideoQualityChanged(clean);
    }
}

QString PlayerController::effectiveVideoQuality(
    const QString& requested) const {
    return requested.trimmed().isEmpty() ? QStringLiteral("auto")
                                         : requested.trimmed();
}

void PlayerController::setDebugPageEnabled(bool enabled) {
    if (m_debugPageEnabled != enabled) {
        m_debugPageEnabled = enabled;
        setConfigValue(QStringLiteral("debug_page_enabled"),
                       enabled ? QStringLiteral("true")
                               : QStringLiteral("false"));
        emit debugPageEnabledChanged(enabled);
    }
}

void PlayerController::setUseNativeWindowFrame(bool enabled) {
    if (m_useNativeWindowFrame != enabled) {
        m_useNativeWindowFrame = enabled;
        setConfigValue(QStringLiteral("use_native_window_frame"),
                       enabled ? QStringLiteral("true")
                               : QStringLiteral("false"));
        emit useNativeWindowFrameChanged(enabled);
    }
}

void PlayerController::setLogLevel(const QString& level) {
    const auto parsed = SckdDebug::logLevelFromString(
        level, SckdDebug::defaultLogLevel());
    const QString norm = SckdDebug::logLevelToString(parsed);
    SckdDebug::setLogLevel(parsed);
    if (m_logLevel != norm) {
        m_logLevel = norm;
        setConfigValue(QStringLiteral("log_level"), norm);
        emit logLevelChanged(norm);
    }
    SCKD_LOG_INFO() << "[Logging] Log level set to" << norm;
}

void PlayerController::setLatestVideosDays(int days) {
    const int clamped = qBound(1, days, 30);
    if (m_latestVideosDays != clamped) {
        m_latestVideosDays = clamped;
        m_latestWindowMaxAgeSecs = static_cast<qint64>(clamped) * 86400LL;
        setConfigValue(QStringLiteral("yt_latest_videos_days"),
                       QString::number(clamped));
        emit latestVideosDaysChanged(clamped);
        SCKD_LOG_INFO() << "[YouTube] Latest videos default window set to"
                        << clamped << "day(s)";
        if (m_selectedChannelId == allLatestChannelId()
            && !m_cachedLatestVideos.isEmpty()) {
            const int recent = SckdYouTube::countWithinMaxAge(
                m_cachedLatestVideos,
                QDateTime::currentSecsSinceEpoch(),
                m_latestWindowMaxAgeSecs);
            m_visibleVideoLimit = (recent > 0)
                ? recent
                : qMin(30, static_cast<int>(m_cachedLatestVideos.size()));
            applyChannelVideos(m_cachedLatestVideos, false);
        }
    }
}

void PlayerController::setSeekStepSeconds(int seconds) {
    const int clamped = qBound(1, seconds, 300);
    if (m_seekStepSeconds != clamped) {
        m_seekStepSeconds = clamped;
        setConfigValue(QStringLiteral("yt_seek_step_seconds"),
                       QString::number(clamped));
        emit seekStepSecondsChanged(clamped);
    }
}

void PlayerController::setFcCompactMode(bool compact) {
    if (m_fcCompactMode != compact) {
        m_fcCompactMode = compact;
        setConfigValue(QStringLiteral("yt_fc_compact_mode"),
                       compact ? QStringLiteral("true")
                               : QStringLiteral("false"));
        emit fcCompactModeChanged(compact);
    }
}

void PlayerController::applyServiceStatesFromRegistry(bool youtubeEnabled,
                                                      bool difmEnabled) {
    bool changed = false;
    if (m_youtubeEnabled != youtubeEnabled) {
        m_youtubeEnabled = youtubeEnabled;
        changed = true;
    }
    if (m_difmEnabled != difmEnabled) {
        m_difmEnabled = difmEnabled;
        changed = true;
    }
    if (changed) {
        emit serviceSettingsChanged();
    }
}

void PlayerController::saveServiceSettings() const {
    QJsonObject services;
    const QString existing = getConfigValue(QStringLiteral("enabled_services"),
                                            QString());
    if (!existing.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(existing.toUtf8());
        if (doc.isObject()) {
            services = doc.object();
        }
    }
    services["youtube"] = m_youtubeEnabled;
    services["difm"] = m_difmEnabled;
    if (m_followedDb != nullptr) {
        m_followedDb->setConfigValue(
            QStringLiteral("enabled_services"),
            QString::fromUtf8(
                QJsonDocument(services).toJson(QJsonDocument::Compact)));
    }
}

void PlayerController::setServiceEnabled(const QString& serviceId,
                                         bool enabled) {
    const QString sid = serviceId.trimmed().toLower();
    bool changed = false;
    if (sid == "youtube" && m_youtubeEnabled != enabled) {
        m_youtubeEnabled = enabled;
        changed = true;
    } else if (sid == "difm" && m_difmEnabled != enabled) {
        m_difmEnabled = enabled;
        changed = true;
    }
    if (changed) {
        saveServiceSettings();
        emit serviceSettingsChanged();
        addLog(QString("Service '%1' %2.")
                   .arg(sid, enabled ? "enabled" : "disabled"));
    }
}

QString PlayerController::databasePath() const {
    return (m_followedDb != nullptr)
        ? m_followedDb->databasePath()
        : FollowedChannelsDb::defaultDatabasePath();
}

QString PlayerController::allLatestChannelId() const {
    return QString::fromLatin1(kAllLatestChannelId);
}

QString PlayerController::highVolumeChannelId() const {
    return QString::fromLatin1(kHighVolumeChannelId);
}

QString PlayerController::favoritesChannelId() const {
    return QString::fromLatin1(kFavoritesChannelId);
}

QString PlayerController::historyChannelId() const {
    return QString::fromLatin1(kHistoryChannelId);
}

QString PlayerController::searchChannelId() const {
    return QString::fromLatin1(kSearchChannelId);
}

void PlayerController::setChannelVideoFilter(const QString& query) {
    const QString clean = query.trimmed();
    if (m_channelVideoFilter == clean)
        return;
    m_channelVideoFilter = clean;
    emit channelVideoFilterChanged();
    emit channelVideosChanged();
}

int PlayerController::historyVideosCount() const {
    return (m_followedDb != nullptr) ? m_followedDb->loadVideoHistory().size()
                                     : 0;
}

QStringList PlayerController::activeLogs() const {
    if (m_logs.size() <= 50) {
        return m_logs;
    }
    return m_logs.mid(m_logs.size() - 50);
}

void PlayerController::setDialPort(int port) {
    if (m_dialPort != port) {
        m_dialPort = port;
        emit dialPortChanged(port);
    }
}

void PlayerController::copyLogsToClipboard() {
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(m_logs.join('\n'));
        addLog("Activity logs copied to clipboard.");
    }
}

void PlayerController::onDialCastRequest(const QVariantMap& params) {
    addLog("Phone Cast Request received.");
    if (!m_isRemoteCast) {
        m_isRemoteCast = true;
        emit isRemoteCastChanged(true);
    }
    onRemoteConnected("YouTube Mobile App", "");

    QString videoId = params.value("v").toString();
    if (videoId.isEmpty())
        videoId = params.value("videoId").toString();
    if (videoId.isEmpty())
        videoId = params.value("video_id").toString();
    if (videoId.isEmpty())
        videoId = params.value("videoIds").toString();
    if (videoId.isEmpty())
        videoId = params.value("watch").toString();
    if (videoId.isEmpty())
        videoId = params.value("url").toString();
    if (videoId.contains(',')) {
        videoId = videoId.split(',').first().trimmed();
    }

    double startTime = params.value("t").toDouble();
    if (startTime == 0.0) {
        startTime = params.value("currentTime").toDouble();
    }

    if (!videoId.isEmpty()) {
        const QString cleanId = extractVideoId(videoId);
        if (!cleanId.isEmpty()) {
            m_lastVideoId = cleanId;
            emit lastVideoIdChanged(cleanId);
            loadVideo(cleanId, startTime);
            return;
        }
    }

    QString pairingCode = params.value("pairingCode").toString();
    if (pairingCode.isEmpty()) {
        pairingCode = params.value("pairing_code").toString();
    }
    if (!pairingCode.isEmpty()) {
        if (m_loungeService != nullptr) {
            addLog(QString("Registering DIAL pairingCode via Lounge API: %1")
                       .arg(pairingCode));
            m_loungeService->registerPairingCode(pairingCode);
            setStatus("Connected to YouTube app. Waiting for video "
                      "selection...");
        } else {
            addLog("Cannot register DIAL pairingCode: LoungeService "
                   "unavailable.");
            setStatus("Casting unavailable (Lounge service not initialized).");
        }
        return;
    }

    setStatus("Connected to YouTube sender. Waiting for video selection...");
}

void PlayerController::onLoungeVideo(const QString& videoId,
                                     double startTime,
                                     const QString&) {
    addLog(QString("Lounge Cast Video: %1 (offset: %2s)")
               .arg(videoId)
               .arg(startTime));
    if (!m_isRemoteCast) {
        m_isRemoteCast = true;
        emit isRemoteCastChanged(true);
    }
    const QString cleanId = extractVideoId(videoId);
    if (!cleanId.isEmpty()) {
        m_lastVideoId = cleanId;
        emit lastVideoIdChanged(cleanId);
        loadVideo(cleanId, startTime);
    }
}

void PlayerController::onRemoteConnected(const QString& name,
                                         const QString& user) {
    m_senderConnected = true;
    m_senderName = name.isEmpty() ? "Mobile Device" : name;
    emit senderConnectedChanged(true);
    emit senderNameChanged(m_senderName);
    setStatus(QString("Connected to %1").arg(m_senderName));
    addLog(QString("Sender connected: %1 (%2)").arg(m_senderName, user));
}

void PlayerController::onRemoteDisconnected(const QString& name) {
    m_senderConnected = false;
    emit senderConnectedChanged(false);
    addLog(QString("Sender disconnected: %1")
               .arg(name.isEmpty() ? "Mobile Device" : name));
    if (m_isRemoteCast) {
        stopCast();
    } else {
        setStatus("Ready to cast from YouTube app.");
    }
}

void PlayerController::onPairingCodeUpdated(const QString& code) {
    m_pairingCode = code;
    emit pairingCodeChanged(code);
}

void PlayerController::addLog(const QString& text) {
    m_logs.append(text);
    if (m_logs.size() > 100) {
        m_logs.removeFirst();
    }
    emit logsChanged();
    emit logMessage(text);
}

QVariantMap PlayerController::diagnostics() const {
    return QVariantMap{
        {"enabled", isEnabled()},
        {"deviceName", m_deviceName},
        {"endpoint",
         QString("http://%1:%2/dd.xml").arg(m_localIp).arg(m_dialPort)},
        {"senderConnected", m_senderConnected},
        {"senderName", m_senderName},
        {"signedIn", m_isSignedIn},
        {"testMode", m_isTestMode},
        {"databasePath", databasePath()},
        {"followedCount", m_allFollowedChannels.size()},
        {"favoritesCount", m_favoriteVideoIds.size()},
    };
}

void PlayerController::setStatus(const QString& msg) {
    m_statusMessage = msg;
    emit statusMessageChanged(msg);
}

void PlayerController::loadVideo(const QString& videoId, double startTime) {
    const QString cleanId = extractVideoId(videoId);
    if (cleanId.isEmpty()) {
        return;
    }

    if (m_tvCastMode) {
        m_tvCastMode = false;
        m_tvCastUrl.clear();
        emit tvCastModeChanged(false);
        emit tvCastUrlChanged("");
    }
    // Apply configured default video quality for each newly loaded video
    if (m_selectedQuality != m_maxVideoQuality) {
        m_selectedQuality = m_maxVideoQuality;
        emit selectedQualityChanged(m_selectedQuality);
    }
    m_videoId = cleanId;
    m_lastVideoId = cleanId;
    m_videoTitle = QString("YouTube Video (%1)").arg(cleanId);
    m_chapters.clear();
    m_currentTime = startTime;
    m_isPlaying = true;
    m_isCasting = true;

    int initialWatched = m_localProgressMap.value(cleanId, 0);
    QVariantMap historyMeta{
        {"videoId", cleanId},
        {"title", m_videoTitle},
        {"thumbnail",
         QString("https://i.ytimg.com/vi/%1/mqdefault.jpg").arg(cleanId)},
    };
    for (const QVariant& v : m_channelVideos) {
        const QVariantMap vm = v.toMap();
        if (vm.value("videoId").toString() == cleanId) {
            initialWatched = qMax(initialWatched,
                                  vm.value("percentWatched").toInt());
            historyMeta = vm;
            break;
        }
    }
    if (historyMeta.value(QStringLiteral("channelId"))
            .toString()
            .trimmed()
            .isEmpty()
        && !m_selectedChannelId.isEmpty()
        && m_selectedChannelId != allLatestChannelId()
        && m_selectedChannelId != highVolumeChannelId()
        && m_selectedChannelId != favoritesChannelId()
        && m_selectedChannelId != historyChannelId()
        && m_selectedChannelId != searchChannelId()) {
        historyMeta.insert(QStringLiteral("channelId"), m_selectedChannelId);
    }
    if (historyMeta.value(QStringLiteral("channelTitle"))
            .toString()
            .trimmed()
            .isEmpty()) {
        const QString chId = historyMeta.value(QStringLiteral("channelId"))
                                 .toString()
                                 .trimmed();
        if (!chId.isEmpty()) {
            for (const QVariant& cv : m_allFollowedChannels) {
                const QVariantMap cm = cv.toMap();
                if (cm.value(QStringLiteral("id")).toString() == chId) {
                    historyMeta.insert(
                        QStringLiteral("channelTitle"),
                        cm.value(QStringLiteral("title")).toString());
                    break;
                }
            }
        }
    }
    if (m_followedDb != nullptr) {
        m_followedDb->addVideoHistoryEntry(historyMeta);
        emit historyChanged();
        rebuildFilteredFollowedChannels();
        if (m_selectedChannelId == historyChannelId()) {
            applyChannelVideos(m_followedDb->loadVideoHistory(), false);
        }
    }
    if (m_currentVideoWatchedPercent != initialWatched) {
        m_currentVideoWatchedPercent = initialWatched;
        emit currentVideoWatchedPercentChanged(initialWatched);
    }

    emit lastVideoIdChanged(m_lastVideoId);
    emit videoIdChanged(m_videoId);
    emit videoTitleChanged(m_videoTitle);
    emit favoritesChanged();
    emit chaptersChanged();
    emit isPlayingChanged(m_isPlaying);
    emit isCastingChanged(m_isCasting);
    setStatus(QString("Playing video: %1").arg(cleanId));

    emit loadVideoRequested(cleanId, startTime);
    emit playbackStarted();
    fetchVideoMetadata(cleanId);
}

QString PlayerController::extractVideoId(const QString& inputStr) const {
    const QString s = inputStr.trimmed();
    if (s.isEmpty()) {
        return {};
    }
    static const QRegularExpression bareRe("^[a-zA-Z0-9_-]{11}$");
    if (bareRe.match(s).hasMatch()) {
        return s;
    }
    static const QRegularExpression watchRe("[?&]v=([a-zA-Z0-9_-]{11})");
    if (const auto m = watchRe.match(s); m.hasMatch()) {
        return m.captured(1);
    }
    static const QRegularExpression shortRe("youtu\\.be/([a-zA-Z0-9_-]{11})");
    if (const auto m = shortRe.match(s); m.hasMatch()) {
        return m.captured(1);
    }
    static const QRegularExpression embedRe("/(?:embed|shorts|live)/"
                                            "([a-zA-Z0-9_-]{11})");
    if (const auto m = embedRe.match(s); m.hasMatch()) {
        return m.captured(1);
    }
    return s;
}

void PlayerController::play() {
    m_isPlaying = true;
    emit isPlayingChanged(true);
    emit playRequested();
    emit playbackStarted();
}

void PlayerController::pause() {
    m_isPlaying = false;
    emit isPlayingChanged(false);
    emit pauseRequested();
}

void PlayerController::pausePlayback() {
    if (m_isCasting || m_isPlaying) {
        stopCast();
    }
}

void PlayerController::togglePlay() {
    if (m_isPlaying) {
        pause();
    } else {
        play();
    }
}

void PlayerController::seek(double seconds) {
    m_currentTime = seconds;
    emit currentTimeChanged(m_currentTime);
    emit seekRequested(seconds);
}

void PlayerController::setVolume(int vol) {
    m_volume = qBound(0, vol, 100);
    emit volumeChanged(m_volume);
    emit setVolumeRequested(m_volume);
}

void PlayerController::setPlaybackSpeed(double rate) {
    const double clamped = qBound(0.25, rate, 2.0);
    if (qAbs(m_playbackSpeed - clamped) > 0.01) {
        m_playbackSpeed = clamped;
        emit playbackSpeedChanged(clamped);
    }
    emit setPlaybackSpeedRequested(clamped);
    addLog(QString("Playback speed set to: %1x").arg(clamped));
}

void PlayerController::setQuality(const QString& quality) {
    const QString q = quality.trimmed().isEmpty() ? "auto" : quality.trimmed();
    if (m_selectedQuality != q) {
        m_selectedQuality = q;
        emit selectedQualityChanged(q);
    }
    emit setQualityRequested(q);
    addLog(QString("Quality set to: %1").arg(qualityLabel(q)));
}

void PlayerController::updateQualityInfo(const QString& currentQ,
                                         const QStringList& availableList) {
    QString cur = currentQ.trimmed().isEmpty() ? "auto" : currentQ.trimmed();
    if (cur == "default") {
        cur = "auto";
    }
    if (m_currentQuality != cur) {
        m_currentQuality = cur;
        emit currentQualityChanged(cur);
    }
    const QVariantList opts = buildQualityOptions(availableList);
    if (opts != m_availableQualities) {
        m_availableQualities = opts;
        emit availableQualitiesChanged();
    }
}

QString PlayerController::qualityLabel(const QString& q) {
    static const QHash<QString, QString> labels = {
        {"auto", "Auto"},
        {"default", "Auto"},
        {"highres", "4K / Original"},
        {"hd2160", "2160p (4K)"},
        {"hd1440", "1440p (HD)"},
        {"hd1080", "1080p (HD)"},
        {"hd720", "720p (HD)"},
        {"large", "480p"},
        {"medium", "360p"},
        {"small", "240p"},
        {"tiny", "144p"},
    };
    return labels.value(q, q);
}

QVariantList PlayerController::buildQualityOptions(
    const QStringList& availableList) {
    QVariantList options;
    options.append(QVariantMap{{"id", "auto"}, {"label", "Auto"}});
    QSet<QString> seen = {"auto", "default"};
    const QStringList source = availableList.isEmpty()
        ? QStringList{"hd1080", "hd720", "large", "medium", "small"}
        : availableList;
    for (const QString& q : source) {
        const QString s = q.trimmed();
        if (s.isEmpty() || seen.contains(s)) {
            continue;
        }
        seen.insert(s);
        options.append(QVariantMap{{"id", s}, {"label", qualityLabel(s)}});
    }
    return options;
}

void PlayerController::stopCast() {
    if (m_tvCastMode) {
        m_tvCastMode = false;
        m_tvCastUrl.clear();
        emit tvCastModeChanged(false);
        emit tvCastUrlChanged("");
    }
    // Apply configured default video quality for each newly loaded video
    if (m_selectedQuality != m_maxVideoQuality) {
        m_selectedQuality = m_maxVideoQuality;
        emit selectedQualityChanged(m_selectedQuality);
    }
    if (m_isRemoteCast) {
        m_isRemoteCast = false;
        emit isRemoteCastChanged(false);
    }
    m_isCasting = false;
    m_isPlaying = false;
    m_videoId.clear();
    m_chapters.clear();
    m_currentTime = 0.0;
    m_duration = 0.0;
    m_senderConnected = false;
    emit chaptersChanged();
    emit senderConnectedChanged(false);
    emit isCastingChanged(false);
    emit isPlayingChanged(false);
    emit videoIdChanged("");
    setStatus("Ready to cast from YouTube app.");
    emit stopRequested();
}

void PlayerController::manualCast(const QString& inputStr) {
    const QString vid = extractVideoId(inputStr);
    if (!vid.isEmpty()) {
        double resumeAt = 0.0;
        m_pendingResumePercent = 0;
        const int savedPct = m_localProgressMap.value(vid, 0);
        const double savedTime = m_localProgressTimeMap.value(vid, 0.0);
        if (savedTime > 5.0 && savedPct < 95) {
            resumeAt = savedTime;
        } else if (savedPct >= 1 && savedPct < 95) {
            // We have a saved percentage (e.g. synced from account) without
            // exact seconds; seek once duration is known in
            // updatePlaybackState().
            m_pendingResumePercent = savedPct;
        }
        if (m_isRemoteCast) {
            m_isRemoteCast = false;
            emit isRemoteCastChanged(false);
        }
        addLog(resumeAt > 0.0 ? QString("Playing video: %1 (resuming at %2s / "
                                        "%3%)")
                                    .arg(vid)
                                    .arg(qRound(resumeAt))
                                    .arg(savedPct)
                              : (m_pendingResumePercent > 0
                                     ? QString("Playing video: %1 (will resume "
                                               "at ~%2% once duration loads)")
                                           .arg(vid)
                                           .arg(m_pendingResumePercent)
                                     : QString("Playing video: %1").arg(vid)));
        loadVideo(vid, resumeAt);
    }
}

void PlayerController::refreshPairingCode() {
    if (m_loungeService != nullptr) {
        m_loungeService->refreshPairingCode();
    }
}

void PlayerController::updatePlaybackState(bool isPlaying,
                                           double curTime,
                                           double dur) {
    const bool stateChanged = (m_isPlaying != isPlaying);
    if (stateChanged) {
        m_isPlaying = isPlaying;
        emit isPlayingChanged(isPlaying);
    }
    if (qAbs(m_currentTime - curTime) > 0.5) {
        m_currentTime = curTime;
        emit currentTimeChanged(curTime);
    }
    if (qAbs(m_duration - dur) > 0.5) {
        m_duration = dur;
        emit durationChanged(dur);
    }
    if (dur > 1.0 && !m_videoId.isEmpty()) {
        if (m_pendingResumePercent >= 1 && m_pendingResumePercent < 95) {
            const double targetSec = (m_pendingResumePercent / 100.0) * dur;
            m_pendingResumePercent = 0;
            addLog(QString("Resuming %1 at %2s from saved progress.")
                       .arg(m_videoId)
                       .arg(qRound(targetSec)));
            seek(targetSec);
            return;
        }
        const int pct = qBound(0, qRound((curTime / dur) * 100.0), 100);
        // Avoid clobbering existing saved progress on initial startup ticks
        // before resume seek completes
        const bool isStartupResetTick = (curTime <= 2.0
                                         && m_currentVideoWatchedPercent >= 5);
        if (!isStartupResetTick) {
            if (pct != m_currentVideoWatchedPercent) {
                m_currentVideoWatchedPercent = pct;
                m_localProgressMap.insert(m_videoId, pct);
                emit currentVideoWatchedPercentChanged(pct);
                bool listUpdated = false;
                for (int i = 0; i < m_allChannelVideos.size(); ++i) {
                    QVariantMap vm = m_allChannelVideos[i].toMap();
                    if (vm.value("videoId").toString() == m_videoId) {
                        if (vm.value("percentWatched").toInt() != pct) {
                            vm["percentWatched"] = pct;
                            m_allChannelVideos[i] = vm;
                        }
                        break;
                    }
                }
                for (int i = 0; i < m_channelVideos.size(); ++i) {
                    QVariantMap vm = m_channelVideos[i].toMap();
                    if (vm.value("videoId").toString() == m_videoId) {
                        if (vm.value("percentWatched").toInt() != pct) {
                            vm["percentWatched"] = pct;
                            m_channelVideos[i] = vm;
                            listUpdated = true;
                        }
                        break;
                    }
                }
                if (listUpdated) {
                    emit channelVideosChanged();
                }
            }
            m_localProgressTimeMap.insert(m_videoId, curTime);
            // Persist local video progress (throttled every 3s or on state
            // change; capped to last 1000 videos in DB)
            if ((m_followedDb != nullptr)
                && (stateChanged || !m_localProgressSaveTimer.isValid()
                    || m_localProgressSaveTimer.elapsed() >= 3000)) {
                m_localProgressSaveTimer.restart();
                m_followedDb->saveVideoProgress(
                    m_videoId, curTime, dur, m_currentVideoWatchedPercent);
            }
        }
    }
}

void PlayerController::reportLoungeState(bool force) {
    // Sync progress back to YouTube account only when logged in
    if (!m_isSignedIn || (m_loungeService == nullptr) || !m_isCasting
        || m_videoId.isEmpty()) {
        return;
    }
    if (!force && m_loungeReportTimer.isValid()
        && m_loungeReportTimer.elapsed() < 5000) {
        return;
    }
    m_loungeReportTimer.restart();
    m_loungeService->reportState(
        m_videoId, m_currentTime, m_duration, m_isPlaying);
}

void PlayerController::logFromQml(const QString& msg) {
    addLog(QString("[QML] %1").arg(msg));
}

void PlayerController::setCaption(const QString& captionId) {
    const QString c = captionId.trimmed().isEmpty() ? "off"
                                                    : captionId.trimmed();
    if (m_selectedCaption != c) {
        m_selectedCaption = c;
        emit selectedCaptionChanged(c);
    }
    emit setCaptionRequested(c);
    addLog(c == "off" ? "Captions disabled."
                      : QString("Caption language set to: %1").arg(c));
}

void PlayerController::updateCaptionInfo(const QString& currentLang,
                                         const QVariantList& tracksList) {
    QVariantList opts;
    opts.append(QVariantMap{{"id", "off"}, {"label", "Off"}});
    QSet<QString> seen = {"off"};
    for (const QVariant& v : tracksList) {
        const QVariantMap m = v.toMap();
        const QString id = m.value("id").toString().trimmed();
        const QString label = m.value("label").toString().trimmed();
        if (id.isEmpty() || seen.contains(id)) {
            continue;
        }
        seen.insert(id);
        opts.append(
            QVariantMap{{"id", id}, {"label", label.isEmpty() ? id : label}});
    }
    if (opts != m_availableCaptions) {
        m_availableCaptions = opts;
        emit availableCaptionsChanged();
    }
    const QString cur = currentLang.trimmed().isEmpty() ? "off"
                                                        : currentLang.trimmed();
    if (m_selectedCaption != cur && m_selectedCaption != "off") {
        m_selectedCaption = cur;
        emit selectedCaptionChanged(cur);
    }
}

QByteArray PlayerController::buildYouTubeCookieHeader() const {
    QByteArray header;
    for (auto it = m_ytCookies.constBegin(); it != m_ytCookies.constEnd();
         ++it) {
        if (!header.isEmpty()) {
            header.append("; ");
        }
        header.append(it.key());
        header.append('=');
        header.append(it.value());
    }
    return header;
}

QString PlayerController::loadConfiguredDbPath() const {
    QFile f(SckdPaths::deviceConfigPath(
        SckdPaths::isRunningInFlatpak(), QString(), false));
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            return doc.object().value("db_path").toString().trimmed();
        }
    }
    return {};
}

void PlayerController::saveConfiguredDbPath(const QString& dbPath) const {
    // Config file stores ONLY db_path; all service & app settings live in
    // SQLite app_config table
    const QString path = SckdPaths::deviceConfigPath();
    const QJsonObject obj{{"db_path", dbPath.trimmed()}};
    QFile wf(path);
    if (wf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        wf.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

QString PlayerController::changeDatabasePath(const QString& newPathOrUrl,
                                             bool moveExisting) {
    if (m_followedDb == nullptr) {
        return QStringLiteral("Database is not initialized.");
    }
    QString path = newPathOrUrl.trimmed();
    if (path.startsWith("file://")) {
        path = QUrl(path).toLocalFile();
    }
    if (path.isEmpty()) {
        return QStringLiteral("Please enter a valid database file path.");
    }
    QString err;
    if (!m_followedDb->setDatabasePath(path, moveExisting, &err)) {
        addLog(QString("Failed to change DB path: %1").arg(err));
        return err.isEmpty() ? QStringLiteral("Failed to change database path.")
                             : err;
    }
    const QString activePath = m_followedDb->databasePath();
    if (m_isTestMode) {
        m_isTestMode = false;
        emit isTestModeChanged(false);
    }
    saveConfiguredDbPath(activePath);
    emit databasePathChanged(activePath);
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == favoritesChannelId()) {
        applyChannelVideos(m_followedDb->loadFavoriteVideos(), true);
    } else if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos();
    }
    const QString msg = moveExisting
        ? QString("Database moved to: %1").arg(activePath)
        : QString("Database loaded: %1 (saved as default for next launch)")
              .arg(activePath);
    addLog(msg);
    return msg;
}

QString PlayerController::setTestMode(bool enabled) {
    if (m_followedDb == nullptr) {
        return QStringLiteral("Database is not initialized.");
    }
    if (enabled == m_isTestMode) {
        return m_isTestMode ? QStringLiteral("Already in Test Mode.")
                            : QStringLiteral("Already using normal database.");
    }

    QString targetPath;
    if (enabled) {
        m_testDbPath = QDir::temp().filePath(
            QString("sckdin_test_%1_%2.db")
                .arg(QCoreApplication::applicationPid())
                .arg(QDateTime::currentMSecsSinceEpoch()));
        QFile::remove(m_testDbPath);
        targetPath = m_testDbPath;
    } else {
        const QString saved = loadConfiguredDbPath();
        targetPath = saved.isEmpty() ? FollowedChannelsDb::defaultDatabasePath()
                                     : saved;
    }

    QString err;
    if (!m_followedDb->setDatabasePath(targetPath, false, &err)) {
        return err.isEmpty() ? QStringLiteral("Failed to switch database mode.")
                             : err;
    }
    m_isTestMode = enabled;
    emit isTestModeChanged(enabled);
    emit databasePathChanged(m_followedDb->databasePath());
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == favoritesChannelId()) {
        applyChannelVideos(m_followedDb->loadFavoriteVideos(), true);
    } else if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos();
    }
    const QString msg = enabled
        ? QString("Test Mode enabled: %1").arg(m_followedDb->databasePath())
        : QString("Test Mode disabled — restored DB: %1")
              .arg(m_followedDb->databasePath());
    addLog(msg);
    return msg;
}

QVariantList PlayerController::exportSectionDefinitions() const {
    return {
        QVariantMap{{"id", "youtube_channels"},
                    {"label", "YouTube Followed Channels & Tags"}},
        QVariantMap{{"id", "youtube_favorites"},
                    {"label", "YouTube Favourite Videos"}},
        QVariantMap{{"id", "youtube_progress"},
                    {"label", "YouTube Watch Progress"}},
        QVariantMap{{"id", "youtube_history"},
                    {"label", "YouTube Watch History"}},
        QVariantMap{{"id", "audioaddict"},
                    {"label", "AudioAddict (Followed, Likes, Order)"}},
        QVariantMap{{"id", "equalizer"}, {"label", "Equalizer Presets"}},
        QVariantMap{{"id", "local_audio"},
                    {"label",
                     "Local Audio (Directories, Playlists, Favourites, "
                     "Queue)"}},
        QVariantMap{{"id", "app_config"},
                    {"label", "App Settings & Preferences"}},
    };
}

QVariantList PlayerController::inspectImportJsonSections(
    const QString& filePathOrUrl) const {
    QString path = filePathOrUrl.trimmed();
    if (path.startsWith("file://")) {
        path = QUrl(path).toLocalFile();
    }
    QFile f(path);
    QJsonObject root;
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            root = doc.object();
        }
    }

    auto hasArray = [&root](const char* key) {
        return root.contains(QLatin1String(key))
            && root.value(QLatin1String(key)).isArray();
    };
    auto hasObject = [&root](const char* key) {
        return root.contains(QLatin1String(key))
            && root.value(QLatin1String(key)).isObject();
    };

    const QVariantList defs = exportSectionDefinitions();
    QVariantList out;
    for (const QVariant& v : defs) {
        QVariantMap m = v.toMap();
        const QString id = m.value(QStringLiteral("id")).toString();
        bool available = false;
        if (id == QLatin1String("youtube_channels")) {
            available = hasArray("followed_channels");
        } else if (id == QLatin1String("youtube_favorites")) {
            available = hasArray("favorite_videos");
        } else if (id == QLatin1String("youtube_progress")) {
            available = hasArray("video_progress");
        } else if (id == QLatin1String("youtube_history")) {
            available = hasArray("video_history");
        } else if (id == QLatin1String("audioaddict")) {
            available = hasArray("aa_followed_channels")
                || hasArray("aa_liked_tracks") || hasArray("aa_disliked_tracks")
                || hasArray("aa_station_order") || hasArray("aa_channel_order")
                || hasObject("aa_selected_category");
        } else if (id == QLatin1String("equalizer")) {
            available = hasArray("eq_presets");
        } else if (id == QLatin1String("local_audio")) {
            available = hasArray("local_audio_dirs")
                || hasArray("local_audio_playlists")
                || hasArray("local_audio_favorites")
                || hasArray("local_audio_play_queue")
                || hasArray("local_audio_tracks");
        } else if (id == QLatin1String("app_config")) {
            available = hasObject("app_config");
        }
        m.insert(QStringLiteral("available"), available);
        out.append(m);
    }
    return out;
}

QString PlayerController::exportConfigJson(const QString& filePathOrUrl) {
    return exportConfigJsonSelected(filePathOrUrl, QStringList());
}

QString PlayerController::exportConfigJsonSelected(
    const QString& filePathOrUrl,
    const QStringList& sections) {
    if (m_followedDb == nullptr) {
        return QStringLiteral("Database is not initialized.");
    }
    QString path = filePathOrUrl.trimmed();
    if (path.startsWith("file://")) {
        path = QUrl(path).toLocalFile();
    }
    if (path.isEmpty()) {
        return QStringLiteral("Invalid export file path.");
    }
    QJsonObject obj = m_followedDb->exportToJson(sections);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return QStringLiteral("Could not write to: ") + path;
    }
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    const QString msg = QString("Exported %1 section(s) to %2.")
                            .arg(sections.isEmpty()
                                     ? exportSectionDefinitions().size()
                                     : sections.size())
                            .arg(QFileInfo(path).fileName());
    addLog(msg + " -> " + path);
    return msg;
}

QString PlayerController::importConfigJson(const QString& filePathOrUrl) {
    return importConfigJsonSelected(filePathOrUrl, QStringList());
}

QString PlayerController::importConfigJsonSelected(
    const QString& filePathOrUrl,
    const QStringList& sections) {
    if (m_followedDb == nullptr) {
        return QStringLiteral("Database is not initialized.");
    }
    QString path = filePathOrUrl.trimmed();
    if (path.startsWith("file://")) {
        path = QUrl(path).toLocalFile();
    }
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return QStringLiteral("Could not open file: ") + path;
    }
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        return QStringLiteral("Invalid JSON file: ") + perr.errorString();
    }
    int chCount = 0;
    int favCount = 0;
    if (!m_followedDb->importFromJson(
            doc.object(), &chCount, &favCount, sections)) {
        return QStringLiteral("Failed to import configuration into database.");
    }
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == favoritesChannelId()) {
        applyChannelVideos(m_followedDb->loadFavoriteVideos(), true);
    } else if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos();
    }
    emit configImported();
    const QString msg = QString("Imported selected data (%1 channels, %2 "
                                "YouTube favourites).")
                            .arg(chCount)
                            .arg(favCount);
    addLog(msg + " <- " + path);
    return msg;
}

void PlayerController::openCurrentVideoInBrowser() {
    if (m_videoId.isEmpty()) {
        return;
    }
    if (m_isPlaying) {
        pause();
    }
    const QUrl url(
        QString("https://www.youtube.com/watch?v=%1").arg(m_videoId));
    QDesktopServices::openUrl(url);
    addLog(QString("Opened video in browser (paused local playback): %1")
               .arg(url.toString()));
}

bool PlayerController::isFavoriteVideo(const QString& videoId) const {
    return !videoId.isEmpty() && m_favoriteVideoIds.contains(videoId);
}

QVariantList PlayerController::favoriteVideos() const {
    return (m_followedDb != nullptr) ? m_followedDb->loadFavoriteVideos()
                                     : QVariantList{};
}

void PlayerController::toggleFavoriteVideo(const QVariantMap& video) {
    if (m_followedDb == nullptr) {
        return;
    }
    const QString vid = video.value("videoId").toString().trimmed();
    if (vid.isEmpty()) {
        return;
    }
    if (m_favoriteVideoIds.contains(vid)) {
        removeFavoriteVideo(vid);
        return;
    }
    if (m_followedDb->addFavoriteVideo(video)) {
        m_favoriteVideoIds.insert(vid);
        addLog(QString("Added to Favourites: %1")
                   .arg(video.value("title", vid).toString()));
        emit favoritesChanged();
        rebuildFilteredFollowedChannels();
        if (m_selectedChannelId == favoritesChannelId()) {
            applyChannelVideos(m_followedDb->loadFavoriteVideos(), false);
        }
    }
}

void PlayerController::toggleCurrentVideoFavorite() {
    if (m_videoId.isEmpty()) {
        return;
    }
    if (m_favoriteVideoIds.contains(m_videoId)) {
        removeFavoriteVideo(m_videoId);
        return;
    }
    QVariantMap videoData{
        {"videoId", m_videoId},
        {"title", m_videoTitle},
        {"thumbnail",
         QString("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(m_videoId)},
    };
    // Enrich with metadata from currently loaded video list if available
    for (const QVariant& v : m_allChannelVideos) {
        const QVariantMap vm = v.toMap();
        if (vm.value("videoId").toString() == m_videoId) {
            if (!vm.value("title").toString().isEmpty())
                videoData["title"] = vm.value("title");
            if (!vm.value("channelId").toString().isEmpty())
                videoData["channelId"] = vm.value("channelId");
            if (!vm.value("channelTitle").toString().isEmpty())
                videoData["channelTitle"] = vm.value("channelTitle");
            if (!vm.value("thumbnail").toString().isEmpty())
                videoData["thumbnail"] = vm.value("thumbnail");
            if (!vm.value("duration").toString().isEmpty())
                videoData["duration"] = vm.value("duration");
            if (!vm.value("published").toString().isEmpty())
                videoData["published"] = vm.value("published");
            break;
        }
    }
    toggleFavoriteVideo(videoData);
}

void PlayerController::removeFavoriteVideo(const QString& videoId) {
    const QString vid = videoId.trimmed();
    if ((m_followedDb == nullptr) || vid.isEmpty()) {
        return;
    }
    if (m_followedDb->removeFavoriteVideo(vid)) {
        m_favoriteVideoIds.remove(vid);
        addLog(QString("Removed from Favourites: %1").arg(vid));
        emit favoritesChanged();
        rebuildFilteredFollowedChannels();
        if (m_selectedChannelId == favoritesChannelId()) {
            for (int i = m_allChannelVideos.size() - 1; i >= 0; --i) {
                if (m_allChannelVideos[i].toMap().value("videoId").toString()
                    == vid) {
                    m_allChannelVideos.removeAt(i);
                }
            }
            const int count = qMin(m_visibleVideoLimit,
                                   m_allChannelVideos.size());
            m_channelVideos = m_allChannelVideos.mid(0, count);
            emit channelVideosChanged();
        }
    }
}

void PlayerController::removeFromHistory(const QString& videoId) {
    const QString vid = videoId.trimmed();
    if ((m_followedDb == nullptr) || vid.isEmpty()) {
        return;
    }
    if (m_followedDb->removeVideoHistoryEntry(vid)) {
        emit historyChanged();
        rebuildFilteredFollowedChannels();
        if (m_selectedChannelId == historyChannelId()) {
            applyChannelVideos(m_followedDb->loadVideoHistory(), false);
        }
        emit toastRequested(QStringLiteral("Removed video from history."),
                            false);
    }
}

void PlayerController::eraseVideoProgress(const QString& videoId) {
    const QString vid = videoId.trimmed();
    if (vid.isEmpty()) {
        return;
    }
    if (m_followedDb != nullptr) {
        m_followedDb->deleteVideoProgress(vid);
    }
    m_localProgressMap.remove(vid);
    m_localProgressTimeMap.remove(vid);
    if (m_videoId == vid) {
        m_currentVideoWatchedPercent = 0;
        emit currentVideoWatchedPercentChanged(0);
    }
    for (int i = 0; i < m_allChannelVideos.size(); ++i) {
        QVariantMap vm = m_allChannelVideos[i].toMap();
        if (vm.value("videoId").toString() == vid) {
            vm.insert(QStringLiteral("percentWatched"), 0);
            vm.insert(QStringLiteral("localPercentWatched"), 0);
            m_allChannelVideos[i] = vm;
        }
    }
    for (int i = 0; i < m_channelVideos.size(); ++i) {
        QVariantMap vm = m_channelVideos[i].toMap();
        if (vm.value("videoId").toString() == vid) {
            vm.insert(QStringLiteral("percentWatched"), 0);
            vm.insert(QStringLiteral("localPercentWatched"), 0);
            m_channelVideos[i] = vm;
        }
    }
    emit channelVideosChanged();
    emit toastRequested(QStringLiteral("Erased local progress for video."),
                        false);
}

void PlayerController::fetchVideoMetadata(const QString& videoId) {
    QUrl url(QString("https://www.youtube.com/watch?v=%1")
                 .arg(QString::fromUtf8(QUrl::toPercentEncoding(videoId))));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, "
                  "like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    req.setTransferTimeout(8000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, videoId]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || videoId != m_videoId) {
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());

        QString title;
        QString description;
        QString author;
        QString channelId;
        const QJsonObject playerResp = extractJsonObject(html,
                                                         "ytInitialPlayerRespon"
                                                         "se = ");
        if (!playerResp.isEmpty()) {
            const QJsonObject details = playerResp.value("videoDetails")
                                            .toObject();
            title = details.value("title").toString();
            description = details.value("shortDescription").toString();
            author = details.value("author").toString();
            channelId = details.value("channelId").toString();
        }
        if (!title.isEmpty() && videoId == m_videoId) {
            m_videoTitle = title;
            emit videoTitleChanged(m_videoTitle);
        }
        if (m_followedDb
            && (!title.isEmpty() || !channelId.isEmpty()
                || !author.isEmpty())) {
            if (m_followedDb->updateVideoHistoryMetadata(
                    videoId, title, channelId, author)
                && m_selectedChannelId == historyChannelId()) {
                applyChannelVideos(m_followedDb->loadVideoHistory(), false);
            }
        }

        QVariantList chapters;
        const QJsonObject initialData = extractJsonObject(html,
                                                          "ytInitialData = ");
        if (!initialData.isEmpty()) {
            chapters = extractChaptersFromData(initialData);
        }
        if (chapters.isEmpty() && !description.isEmpty()) {
            chapters = extractChaptersFromDescription(description);
        }
        if (!chapters.isEmpty() && videoId == m_videoId) {
            m_chapters = chapters;
            emit chaptersChanged();
            addLog(QString("Loaded %1 chapters for %2")
                       .arg(chapters.size())
                       .arg(videoId));
        }
    });
}

QJsonObject PlayerController::extractJsonObject(const QString& html,
                                                const QString& marker) {
    const int idx = html.indexOf(marker);
    if (idx == -1) {
        return {};
    }
    const int start = html.indexOf('{', idx + marker.size());
    if (start == -1) {
        return {};
    }

    // Brace-matching scan (respecting JSON string literals) to isolate the
    // top-level object
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    int end = -1;
    for (int i = start; i < html.size(); ++i) {
        const QChar c = html.at(i);
        if (escaped) {
            escaped = false;
            continue;
        }
        if (c == '\\' && inString) {
            escaped = true;
            continue;
        }
        if (c == '"') {
            inString = !inString;
            continue;
        }
        if (!inString) {
            if (c == '{') {
                ++depth;
            } else if (c == '}') {
                if (--depth == 0) {
                    end = i;
                    break;
                }
            }
        }
    }
    if (end == -1) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(
        html.mid(start, end - start + 1).toUtf8());
    return doc.isObject() ? doc.object() : QJsonObject{};
}

QVariantList PlayerController::extractChaptersFromData(
    const QJsonObject& data) {
    QVariantList chapters;
    QSet<double> seenTimes;
    walkForChapters(data,
                    seenTimes,
                    chapters,
                    &PlayerController::parseTimestamp,
                    &PlayerController::formatTimestamp);
    std::sort(chapters.begin(),
              chapters.end(),
              [](const QVariant& a, const QVariant& b) {
                  return a.toMap().value("startTime").toDouble()
                      < b.toMap().value("startTime").toDouble();
              });
    return chapters;
}

QVariantList PlayerController::extractChaptersFromDescription(
    const QString& description) {
    static const QRegularExpression lineRe("^\\s*(?:\\[?\\(?(\\d{1,2}(?::\\d{2}"
                                           "){1,2})\\)?\\]?)\\s*(?:[-–—:|]\\s*)"
                                           "?(.+?)\\s*$");
    QVariantList chapters;
    QSet<double> seenTimes;
    const QStringList lines = description.split('\n');
    for (const QString& line : lines) {
        const auto m = lineRe.match(line);
        if (!m.hasMatch()) {
            continue;
        }
        bool ok = false;
        const double sec = parseTimestamp(m.captured(1), &ok);
        QString title = m.captured(2).trimmed();
        while (!title.isEmpty()
               && QStringLiteral(" -–—:|").contains(title.front())) {
            title.remove(0, 1);
        }
        while (!title.isEmpty()
               && QStringLiteral(" -–—:|").contains(title.back())) {
            title.chop(1);
        }
        if (ok && !title.isEmpty() && !seenTimes.contains(sec)) {
            seenTimes.insert(sec);
            chapters.append(QVariantMap{
                {"title", title},
                {"startTime", sec},
                {"timeLabel", formatTimestamp(sec)},
            });
        }
    }
    std::sort(chapters.begin(),
              chapters.end(),
              [](const QVariant& a, const QVariant& b) {
                  return a.toMap().value("startTime").toDouble()
                      < b.toMap().value("startTime").toDouble();
              });
    if (chapters.size() >= 2
        && chapters.first().toMap().value("startTime").toDouble() <= 10.0) {
        return chapters;
    }
    return {};
}

double PlayerController::parseTimestamp(const QString& tsStr, bool* ok) {
    if (ok != nullptr)
        *ok = false;
    const QStringList parts = tsStr.trimmed().split(':');
    if (parts.size() != 2 && parts.size() != 3) {
        return 0.0;
    }
    QList<int> nums;
    for (const QString& p : parts) {
        bool partOk = false;
        const int v = p.toInt(&partOk);
        if (!partOk) {
            return 0.0;
        }
        nums.append(v);
    }
    if (ok != nullptr)
        *ok = true;
    if (nums.size() == 2) {
        return nums[0] * 60.0 + nums[1];
    }
    return nums[0] * 3600.0 + nums[1] * 60.0 + nums[2];
}

QString PlayerController::formatTimestamp(double seconds) {
    const int total = qMax(0, qFloor(seconds));
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0) {
        return QString("%1:%2:%3")
            .arg(h)
            .arg(m, 2, 10, QChar('0'))
            .arg(s, 2, 10, QChar('0'));
    }
    return QString("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}
