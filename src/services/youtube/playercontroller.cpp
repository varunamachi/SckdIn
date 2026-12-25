#include "playercontroller.h"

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

namespace {
constexpr const char *kAllLatestChannelId = "__all_followed_latest__";
constexpr const char *kHighVolumeChannelId = "__high_volume__";
constexpr const char *kFavoritesChannelId = "__favorite_videos__";
constexpr const char *kHistoryChannelId = "__watch_history__";
constexpr const char *kSearchChannelId = "__youtube_search__";

QString formatAgeLabel(const QDateTime &dt)
{
    if (!dt.isValid()) {
        return {};
    }
    const qint64 age = qMax<qint64>(0, dt.secsTo(QDateTime::currentDateTimeUtc()));
    if (age < 3600) return QString("%1m ago").arg(qMax<qint64>(1, age / 60));
    if (age < 86400) return QString("%1h ago").arg(age / 3600);
    if (age < 7 * 86400) return QString("%1d ago").arg(age / 86400);
    return dt.toLocalTime().toString("MMM d, yyyy");
}
QString formatPublishedDate(const QString &rawPublished, qint64 &outAgeSeconds)
{
    outAgeSeconds = std::numeric_limits<qint64>::max();
    const QString s = rawPublished.trimmed();
    if (s.isEmpty()) {
        return {};
    }
    if (s.contains("just now", Qt::CaseInsensitive)
        || s.contains("watching", Qt::CaseInsensitive)
        || s.compare("live", Qt::CaseInsensitive) == 0) {
        outAgeSeconds = 0;
        return s;
    }

    static const QRegularExpression relRe(
        "(\\d+)\\s+(second|sec|minute|min|hour|hr|day|week|month|mo|year|yr)s?\\s+ago",
        QRegularExpression::CaseInsensitiveOption);
    const auto m = relRe.match(s);
    if (m.hasMatch()) {
        const qint64 n = m.captured(1).toLongLong();
        const QString unit = m.captured(2).toLower();
        qint64 mult = 1;
        if (unit == "minute" || unit == "min") mult = 60;
        else if (unit == "hour" || unit == "hr") mult = 3600;
        else if (unit == "day") mult = 86400;
        else if (unit == "week") mult = 7 * 86400;
        else if (unit == "month" || unit == "mo") mult = 30 * 86400;
        else if (unit == "year" || unit == "yr") mult = 365 * 86400;

        outAgeSeconds = n * mult;
        // Recent (< 30 days): show how long ago; older: show estimated upload date
        if (outAgeSeconds < 30LL * 86400LL) {
            return s;
        }
        const QDateTime dt = QDateTime::currentDateTime().addSecs(-outAgeSeconds);
        return dt.toString("MMM d, yyyy");
    }

    // Check if already an absolute date (e.g. "Nov 7, 2025")
    const QDate absDate = QDate::fromString(s, "MMM d, yyyy");
    if (absDate.isValid()) {
        outAgeSeconds = qMax<qint64>(0, absDate.startOfDay().secsTo(QDateTime::currentDateTime()));
        return s;
    }
    return s;
}
QString extractJsonText(const QJsonValue &val)
{
    if (!val.isObject()) {
        return {};
    }
    const QJsonObject obj = val.toObject();
    if (obj.contains("simpleText")) {
        return obj.value("simpleText").toString().trimmed();
    }
    const QJsonArray runs = obj.value("runs").toArray();
    QString out;
    for (const QJsonValue &r : runs) {
        out.append(r.toObject().value("text").toString());
    }
    return out.trimmed();
}

void walkForChapters(const QJsonValue &node, QSet<double> &seenTimes, QVariantList &out,
                     double (*parseTs)(const QString &, bool *),
                     QString (*formatTs)(double))
{
    if (node.isObject()) {
        const QJsonObject obj = node.toObject();
        if (obj.contains("chapterRenderer") && obj.value("chapterRenderer").isObject()) {
            const QJsonObject ch = obj.value("chapterRenderer").toObject();
            const QString title = extractJsonText(ch.value("title"));
            if (!title.isEmpty() && ch.contains("timeRangeStartMillis")) {
                bool ok = false;
                const double sec = ch.value("timeRangeStartMillis").toVariant().toDouble(&ok) / 1000.0;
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
            const QJsonObject mk = obj.value("macroMarkersListItemRenderer").toObject();
            const QString title = extractJsonText(mk.value("title"));
            bool ok = false;
            double sec = mk.value("onTap").toObject()
                             .value("watchEndpoint").toObject()
                             .value("startTimeSeconds").toVariant().toDouble(&ok);
            if (!ok) {
                sec = parseTs(extractJsonText(mk.value("timeDescription")), &ok);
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
        for (const QJsonValue &v : arr) {
            walkForChapters(v, seenTimes, out, parseTs, formatTs);
        }
    }
}
} // namespace

PlayerController::PlayerController(const QString &friendlyName,
                                   const QString &localIp,
                                   int port,
                                   const QString &dbPathOverride,
                                   bool testMode,
                                   QObject *parent)
    : ServiceInterface(parent)
    , m_availableQualities(buildQualityOptions({}))
    , m_availableCaptions({QVariantMap{{"id", "off"}, {"label", "Off"}}})
    , m_deviceName(friendlyName)
    , m_localIp(localIp)
    , m_dialPort(port)
    , m_isTestMode(testMode)
    , m_followedDb(new FollowedChannelsDb(this))
    , m_nam(new QNetworkAccessManager(this))
{
    QString configuredDb;
    if (m_isTestMode) {
        m_testDbPath = QDir::temp().filePath(QString("sckdin_test_%1.db").arg(QCoreApplication::applicationPid()));
        QFile::remove(m_testDbPath);
        configuredDb = m_testDbPath;
    } else {
        configuredDb = !dbPathOverride.trimmed().isEmpty()
            ? dbPathOverride.trimmed()
            : loadConfiguredDbPath();
    }
    if (m_followedDb->open(configuredDb)) {
        const QString activeDb = m_followedDb->databasePath();
        // Ensure config file always explicitly stores the active database path (never overwrite in test mode)
        if (!m_isTestMode && (configuredDb.isEmpty() || !dbPathOverride.trimmed().isEmpty())) {
            saveConfiguredDbPath(activeDb);
        }
        addLog(m_isTestMode
                   ? QString("Test Mode active — using temporary empty DB: %1").arg(activeDb)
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

QString PlayerController::appIconUrl() const
{
    if (!m_appIconPath.isEmpty() && QFile::exists(m_appIconPath)) {
        return QUrl::fromLocalFile(m_appIconPath).toString();
    }
    return {};
}

QString PlayerController::difmIconUrl() const
{
    if (!m_difmIconPath.isEmpty() && QFile::exists(m_difmIconPath)) {
        return QUrl::fromLocalFile(m_difmIconPath).toString();
    }
    return {};
}

QString PlayerController::getConfigValue(const QString &key, const QString &defaultValue) const
{
    return m_followedDb ? m_followedDb->getConfigValue(key, defaultValue) : defaultValue;
}

void PlayerController::setConfigValue(const QString &key, const QString &value)
{
    if (m_followedDb) {
        m_followedDb->setConfigValue(key, value);
    }
}

void PlayerController::loadServiceSettings()
{
    const QString raw = getConfigValue(QStringLiteral("enabled_services"), QString());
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
    const QString compactRaw = getConfigValue(QStringLiteral("yt_fc_compact_mode"), QStringLiteral("false"));
    m_fcCompactMode = (compactRaw.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0 || compactRaw == QStringLiteral("1"));
    bool okSeek = false;
    const int storedSeek = getConfigValue(QStringLiteral("yt_seek_step_seconds"), QStringLiteral("10")).toInt(&okSeek);
    m_seekStepSeconds = okSeek ? qBound(1, storedSeek, 300) : 10;
}

void PlayerController::setSeekStepSeconds(int seconds)
{
    const int clamped = qBound(1, seconds, 300);
    if (m_seekStepSeconds != clamped) {
        m_seekStepSeconds = clamped;
        setConfigValue(QStringLiteral("yt_seek_step_seconds"), QString::number(clamped));
        emit seekStepSecondsChanged(clamped);
    }
}

void PlayerController::setFcCompactMode(bool compact)
{
    if (m_fcCompactMode != compact) {
        m_fcCompactMode = compact;
        setConfigValue(QStringLiteral("yt_fc_compact_mode"), compact ? QStringLiteral("true") : QStringLiteral("false"));
        emit fcCompactModeChanged(compact);
    }
}

void PlayerController::applyServiceStatesFromRegistry(bool youtubeEnabled, bool difmEnabled)
{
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

void PlayerController::saveServiceSettings() const
{
    QJsonObject services;
    const QString existing = getConfigValue(QStringLiteral("enabled_services"), QString());
    if (!existing.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(existing.toUtf8());
        if (doc.isObject()) {
            services = doc.object();
        }
    }
    services["youtube"] = m_youtubeEnabled;
    services["difm"] = m_difmEnabled;
    if (m_followedDb) {
        m_followedDb->setConfigValue(QStringLiteral("enabled_services"),
                                     QString::fromUtf8(QJsonDocument(services).toJson(QJsonDocument::Compact)));
    }
}

void PlayerController::setServiceEnabled(const QString &serviceId, bool enabled)
{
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
        addLog(QString("Service '%1' %2.").arg(sid, enabled ? "enabled" : "disabled"));
    }
}

QString PlayerController::databasePath() const
{
    return m_followedDb ? m_followedDb->databasePath() : FollowedChannelsDb::defaultDatabasePath();
}

QString PlayerController::allLatestChannelId() const
{
    return QString::fromLatin1(kAllLatestChannelId);
}

QString PlayerController::highVolumeChannelId() const
{
    return QString::fromLatin1(kHighVolumeChannelId);
}

QString PlayerController::favoritesChannelId() const
{
    return QString::fromLatin1(kFavoritesChannelId);
}

QString PlayerController::historyChannelId() const
{
    return QString::fromLatin1(kHistoryChannelId);
}

QString PlayerController::searchChannelId() const
{
    return QString::fromLatin1(kSearchChannelId);
}

void PlayerController::setChannelVideoFilter(const QString &query)
{
    const QString clean = query.trimmed();
    if (m_channelVideoFilter == clean) return;
    m_channelVideoFilter = clean;
    emit channelVideoFilterChanged();
    emit channelVideosChanged();
}

int PlayerController::historyVideosCount() const
{
    return m_followedDb ? m_followedDb->loadVideoHistory().size() : 0;
}

QString PlayerController::cookiesFilePath() const
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(base);
    return QDir(base).filePath(QStringLiteral("youtube_cookies.txt"));
}

QString PlayerController::ytdlpPath() const
{
    return MpvVideoItem::resolveYtdlpPath();
}

void PlayerController::refreshYtdlpVersion()
{
    const QString path = MpvVideoItem::resolveYtdlpPath();
    if (path.isEmpty()) {
        m_ytdlpVersion = QStringLiteral("not found");
        emit ytdlpInfoChanged();
        return;
    }
    auto *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        m_ytdlpVersion = (exitCode == 0 && !out.isEmpty()) ? out : QStringLiteral("unknown");
        emit ytdlpInfoChanged();
    });
    proc->start(path, {QStringLiteral("--version")});
}

void PlayerController::checkAndUpdateYtdlp(bool force)
{
    if (m_ytdlpUpdating) {
        return;
    }
    m_ytdlpUpdating = true;
    emit ytdlpInfoChanged();
    addLog(QStringLiteral("Checking GitHub for latest yt-dlp release..."));

    QNetworkRequest req(QUrl(QStringLiteral("https://api.github.com/repos/yt-dlp/yt-dlp/releases/latest")));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SckdIn/1.0"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(15000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, force]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_ytdlpUpdating = false;
            emit ytdlpInfoChanged();
            const QString msg = QStringLiteral("Failed to check yt-dlp release: %1").arg(reply->errorString());
            addLog(msg);
            emit toastRequested(msg, true);
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QString latest = doc.object().value(QStringLiteral("tag_name")).toString().trimmed();
        if (latest.isEmpty()) {
            m_ytdlpUpdating = false;
            emit ytdlpInfoChanged();
            emit toastRequested(QStringLiteral("Could not determine latest yt-dlp version."), true);
            return;
        }
        if (!force && !m_ytdlpVersion.isEmpty()
            && m_ytdlpVersion != QStringLiteral("not found")
            && m_ytdlpVersion != QStringLiteral("unknown")
            && latest <= m_ytdlpVersion) {
            m_ytdlpUpdating = false;
            emit ytdlpInfoChanged();
            const QString msg = QStringLiteral("yt-dlp is already up to date (%1).").arg(m_ytdlpVersion);
            addLog(msg);
            emit toastRequested(msg, false);
            return;
        }

        const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dataDir);
        const QString destPath = QDir(dataDir).filePath(QStringLiteral("yt-dlp"));

        addLog(QString("Downloading yt-dlp %1 to %2...").arg(latest, destPath));
        emit toastRequested(QString("Downloading yt-dlp %1...").arg(latest), false);

        QNetworkRequest dlReq(QUrl(QString("https://github.com/yt-dlp/yt-dlp/releases/download/%1/yt-dlp").arg(latest)));
        dlReq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SckdIn/1.0"));
        dlReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        dlReq.setTransferTimeout(60000);

        QNetworkReply *dlReply = m_nam->get(dlReq);
        connect(dlReply, &QNetworkReply::finished, this, [this, dlReply, destPath, latest]() {
            dlReply->deleteLater();
            m_ytdlpUpdating = false;
            if (dlReply->error() != QNetworkReply::NoError) {
                emit ytdlpInfoChanged();
                const QString msg = QStringLiteral("Failed to download yt-dlp: %1").arg(dlReply->errorString());
                addLog(msg);
                emit toastRequested(msg, true);
                return;
            }
            const QByteArray payload = dlReply->readAll();
            if (payload.size() < 100000) {
                emit ytdlpInfoChanged();
                emit toastRequested(QStringLiteral("Downloaded yt-dlp file looks incomplete."), true);
                return;
            }
            QSaveFile out(destPath);
            if (!out.open(QIODevice::WriteOnly) || out.write(payload) != payload.size() || !out.commit()) {
                emit ytdlpInfoChanged();
                emit toastRequested(QStringLiteral("Failed to save yt-dlp to AppDataLocation."), true);
                return;
            }
            QFile::setPermissions(destPath,
                                  QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                                      | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                                      | QFileDevice::ReadOther | QFileDevice::ExeOther);
            m_ytdlpVersion = latest;
            emit ytdlpInfoChanged();
            const QString msg = QStringLiteral("Updated yt-dlp to %1.").arg(latest);
            addLog(QString("%1 (%2)").arg(msg, destPath));
            emit toastRequested(msg, false);
        });
    });
}

QStringList PlayerController::activeLogs() const
{
    if (m_logs.size() <= 50) {
        return m_logs;
    }
    return m_logs.mid(m_logs.size() - 50);
}

void PlayerController::setDialPort(int port)
{
    if (m_dialPort != port) {
        m_dialPort = port;
        emit dialPortChanged(port);
    }
}

void PlayerController::copyLogsToClipboard()
{
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(m_logs.join('\n'));
        addLog("Activity logs copied to clipboard.");
    }
}

void PlayerController::onDialCastRequest(const QVariantMap &params)
{
    addLog("Phone Cast Request received.");
    if (!m_isRemoteCast) {
        m_isRemoteCast = true;
        emit isRemoteCastChanged(true);
    }
    onRemoteConnected("YouTube Mobile App", "");

    QString videoId = params.value("v").toString();
    if (videoId.isEmpty()) videoId = params.value("videoId").toString();
    if (videoId.isEmpty()) videoId = params.value("video_id").toString();
    if (videoId.isEmpty()) videoId = params.value("videoIds").toString();
    if (videoId.isEmpty()) videoId = params.value("watch").toString();
    if (videoId.isEmpty()) videoId = params.value("url").toString();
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
        if (m_loungeService) {
            addLog(QString("Registering DIAL pairingCode via Lounge API: %1").arg(pairingCode));
            m_loungeService->registerPairingCode(pairingCode);
            setStatus("Connected to YouTube app. Waiting for video selection...");
        } else {
            addLog("Cannot register DIAL pairingCode: LoungeService unavailable.");
            setStatus("Casting unavailable (Lounge service not initialized).");
        }
        return;
    }

    setStatus("Connected to YouTube sender. Waiting for video selection...");
}

void PlayerController::onLoungeVideo(const QString &videoId, double startTime, const QString &)
{
    addLog(QString("Lounge Cast Video: %1 (offset: %2s)").arg(videoId).arg(startTime));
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

void PlayerController::onRemoteConnected(const QString &name, const QString &user)
{
    m_senderConnected = true;
    m_senderName = name.isEmpty() ? "Mobile Device" : name;
    emit senderConnectedChanged(true);
    emit senderNameChanged(m_senderName);
    setStatus(QString("Connected to %1").arg(m_senderName));
    addLog(QString("Sender connected: %1 (%2)").arg(m_senderName, user));
}

void PlayerController::onRemoteDisconnected(const QString &name)
{
    m_senderConnected = false;
    emit senderConnectedChanged(false);
    addLog(QString("Sender disconnected: %1").arg(name.isEmpty() ? "Mobile Device" : name));
    if (m_isRemoteCast) {
        stopCast();
    } else {
        setStatus("Ready to cast from YouTube app.");
    }
}

void PlayerController::onPairingCodeUpdated(const QString &code)
{
    m_pairingCode = code;
    emit pairingCodeChanged(code);
}

void PlayerController::addLog(const QString &text)
{
    m_logs.append(text);
    if (m_logs.size() > 100) {
        m_logs.removeFirst();
    }
    emit logsChanged();
    emit logMessage(text);
}

QVariantMap PlayerController::diagnostics() const
{
    return QVariantMap{
        {"enabled", isEnabled()},
        {"deviceName", m_deviceName},
        {"endpoint", QString("http://%1:%2/dd.xml").arg(m_localIp).arg(m_dialPort)},
        {"senderConnected", m_senderConnected},
        {"senderName", m_senderName},
        {"signedIn", m_isSignedIn},
        {"testMode", m_isTestMode},
        {"databasePath", databasePath()},
        {"followedCount", m_allFollowedChannels.size()},
        {"favoritesCount", m_favoriteVideoIds.size()},
    };
}

void PlayerController::setStatus(const QString &msg)
{
    m_statusMessage = msg;
    emit statusMessageChanged(msg);
}

void PlayerController::loadVideo(const QString &videoId, double startTime)
{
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
        {"thumbnail", QString("https://i.ytimg.com/vi/%1/mqdefault.jpg").arg(cleanId)},
    };
    for (const QVariant &v : m_channelVideos) {
        const QVariantMap vm = v.toMap();
        if (vm.value("videoId").toString() == cleanId) {
            initialWatched = qMax(initialWatched, vm.value("percentWatched").toInt());
            historyMeta = vm;
            break;
        }
    }
    if (m_followedDb) {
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

QString PlayerController::extractVideoId(const QString &inputStr) const
{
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
    static const QRegularExpression embedRe("/embed/([a-zA-Z0-9_-]{11})");
    if (const auto m = embedRe.match(s); m.hasMatch()) {
        return m.captured(1);
    }
    return s;
}

void PlayerController::play()
{
    m_isPlaying = true;
    emit isPlayingChanged(true);
    emit playRequested();
    emit playbackStarted();
}

void PlayerController::pause()
{
    m_isPlaying = false;
    emit isPlayingChanged(false);
    emit pauseRequested();
}

void PlayerController::pausePlayback()
{
    if (m_isCasting || m_isPlaying) {
        stopCast();
    }
}

void PlayerController::togglePlay()
{
    if (m_isPlaying) {
        pause();
    } else {
        play();
    }
}

void PlayerController::seek(double seconds)
{
    m_currentTime = seconds;
    emit currentTimeChanged(m_currentTime);
    emit seekRequested(seconds);
}

void PlayerController::setVolume(int vol)
{
    m_volume = qBound(0, vol, 100);
    emit volumeChanged(m_volume);
    emit setVolumeRequested(m_volume);
}

void PlayerController::setPlaybackSpeed(double rate)
{
    const double clamped = qBound(0.25, rate, 2.0);
    if (qAbs(m_playbackSpeed - clamped) > 0.01) {
        m_playbackSpeed = clamped;
        emit playbackSpeedChanged(clamped);
    }
    emit setPlaybackSpeedRequested(clamped);
    addLog(QString("Playback speed set to: %1x").arg(clamped));
}

void PlayerController::setQuality(const QString &quality)
{
    const QString q = quality.trimmed().isEmpty() ? "auto" : quality.trimmed();
    if (m_selectedQuality != q) {
        m_selectedQuality = q;
        emit selectedQualityChanged(q);
    }
    emit setQualityRequested(q);
    addLog(QString("Quality set to: %1").arg(qualityLabel(q)));
}

void PlayerController::updateQualityInfo(const QString &currentQ, const QStringList &availableList)
{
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

QString PlayerController::qualityLabel(const QString &q)
{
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

QVariantList PlayerController::buildQualityOptions(const QStringList &availableList)
{
    QVariantList options;
    options.append(QVariantMap{{"id", "auto"}, {"label", "Auto"}});
    QSet<QString> seen = {"auto", "default"};
    const QStringList source = availableList.isEmpty()
        ? QStringList{"hd1080", "hd720", "large", "medium", "small"}
        : availableList;
    for (const QString &q : source) {
        const QString s = q.trimmed();
        if (s.isEmpty() || seen.contains(s)) {
            continue;
        }
        seen.insert(s);
        options.append(QVariantMap{{"id", s}, {"label", qualityLabel(s)}});
    }
    return options;
}

void PlayerController::stopCast()
{
    if (m_tvCastMode) {
        m_tvCastMode = false;
        m_tvCastUrl.clear();
        emit tvCastModeChanged(false);
        emit tvCastUrlChanged("");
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

void PlayerController::manualCast(const QString &inputStr)
{
    const QString vid = extractVideoId(inputStr);
    if (!vid.isEmpty()) {
        double resumeAt = 0.0;
        m_pendingResumePercent = 0;
        const int savedPct = m_localProgressMap.value(vid, 0);
        const double savedTime = m_localProgressTimeMap.value(vid, 0.0);
        if (savedTime > 5.0 && savedPct < 95) {
            resumeAt = savedTime;
        } else if (savedPct >= 1 && savedPct < 95) {
            // We have a saved percentage (e.g. synced from account) without exact seconds;
            // seek once duration is known in updatePlaybackState().
            m_pendingResumePercent = savedPct;
        }
        if (m_isRemoteCast) {
            m_isRemoteCast = false;
            emit isRemoteCastChanged(false);
        }
        addLog(resumeAt > 0.0
                   ? QString("Playing video: %1 (resuming at %2s / %3%)").arg(vid).arg(qRound(resumeAt)).arg(savedPct)
                   : (m_pendingResumePercent > 0
                          ? QString("Playing video: %1 (will resume at ~%2% once duration loads)").arg(vid).arg(m_pendingResumePercent)
                          : QString("Playing video: %1").arg(vid)));
        loadVideo(vid, resumeAt);
    }
}

void PlayerController::refreshPairingCode()
{
    if (m_loungeService) {
        m_loungeService->refreshPairingCode();
    }
}

void PlayerController::updatePlaybackState(bool isPlaying, double curTime, double dur)
{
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
            addLog(QString("Resuming %1 at %2s from saved progress.").arg(m_videoId).arg(qRound(targetSec)));
            seek(targetSec);
            return;
        }
        const int pct = qBound(0, qRound((curTime / dur) * 100.0), 100);
        // Avoid clobbering existing saved progress on initial startup ticks before resume seek completes
        const bool isStartupResetTick = (curTime <= 2.0 && m_currentVideoWatchedPercent >= 5);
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
            // Persist local video progress (throttled every 3s or on state change; capped to last 1000 videos in DB)
            if (m_followedDb && (stateChanged || !m_localProgressSaveTimer.isValid() || m_localProgressSaveTimer.elapsed() >= 3000)) {
                m_localProgressSaveTimer.restart();
                m_followedDb->saveVideoProgress(m_videoId, curTime, dur, m_currentVideoWatchedPercent);
            }
        }
    }
}

void PlayerController::reportLoungeState(bool force)
{
    // Sync progress back to YouTube account only when logged in
    if (!m_isSignedIn || !m_loungeService || !m_isCasting || m_videoId.isEmpty()) {
        return;
    }
    if (!force && m_loungeReportTimer.isValid() && m_loungeReportTimer.elapsed() < 5000) {
        return;
    }
    m_loungeReportTimer.restart();
    m_loungeService->reportState(m_videoId, m_currentTime, m_duration, m_isPlaying);
}

void PlayerController::logFromQml(const QString &msg)
{
    addLog(QString("[QML] %1").arg(msg));
}

void PlayerController::setSignedIn(bool signedIn)
{
    if (m_isSignedIn != signedIn) {
        m_isSignedIn = signedIn;
        emit isSignedInChanged(signedIn);
        addLog(signedIn ? "YouTube account signed in." : "YouTube account signed out.");
        // Account subscriptions & progress sync are manual (on-demand) from Settings -> YouTube
    }
}

void PlayerController::signOut()
{
    stopBrowserCookiePolling();
    QFile::remove(cookiesFilePath());
    m_ytCookies.clear();
    // Keep local followed channels intact when signing out
    setSignedIn(false);
}

void PlayerController::openBrowserLogin()
{
    const QUrl loginUrl(
        QStringLiteral("https://accounts.google.com/ServiceLogin?service=youtube&passive=false&uilel=3&hl=en&continue=")
        + QString::fromUtf8(QUrl::toPercentEncoding(QStringLiteral("https://www.youtube.com/"))));
    const bool opened = QDesktopServices::openUrl(loginUrl);
    if (opened) {
        addLog(QStringLiteral("Opened YouTube sign-in in system default browser; watching for login cookies..."));
        emit toastRequested(QStringLiteral("Sign in in your browser — SckdIn will detect login automatically."), false);
        startBrowserCookiePolling();
    } else {
        addLog(QStringLiteral("Failed to open system default browser for YouTube sign-in."));
        emit toastRequested(QStringLiteral("Could not open your default browser."), true);
    }
}

void PlayerController::startBrowserCookiePolling()
{
    if (m_isSignedIn) {
        return;
    }
    if (!m_browserLoginPollTimer) {
        m_browserLoginPollTimer = new QTimer(this);
        m_browserLoginPollTimer->setInterval(5000);
        connect(m_browserLoginPollTimer, &QTimer::timeout, this, &PlayerController::pollBrowserCookiesStep);
    }
    m_browserLoginPollAttempts = 0;
    m_browserCandidateIndex = 0;
    m_browserLoginPollTimer->start();
}

void PlayerController::stopBrowserCookiePolling()
{
    if (m_browserLoginPollTimer) {
        m_browserLoginPollTimer->stop();
    }
    if (m_cookieImportProc) {
        m_cookieImportProc->kill();
        m_cookieImportProc->deleteLater();
        m_cookieImportProc = nullptr;
    }
}

void PlayerController::pollBrowserCookiesStep()
{
    if (m_isSignedIn) {
        stopBrowserCookiePolling();
        return;
    }
    if (m_cookieImportProc) {
        return; // previous attempt still running
    }
    if (++m_browserLoginPollAttempts > 24) { // ~2 minutes max
        stopBrowserCookiePolling();
        addLog(QStringLiteral("Stopped auto-detecting browser login (timed out). You can still click Import from Browser."));
        return;
    }
    const QString ytdlp = MpvVideoItem::resolveYtdlpPath();
    if (ytdlp.isEmpty()) {
        stopBrowserCookiePolling();
        return;
    }

    static const QStringList browsers = {
        QStringLiteral("firefox"), QStringLiteral("chrome"), QStringLiteral("chromium"),
        QStringLiteral("brave"), QStringLiteral("edge"), QStringLiteral("vivaldi")
    };
    const QString browser = browsers.at(m_browserCandidateIndex % browsers.size());
    ++m_browserCandidateIndex;

    const QString tmpOut = QDir::temp().filePath(
        QStringLiteral("sckdin_yt_poll_%1.txt").arg(QCoreApplication::applicationPid()));
    QFile::remove(tmpOut);

    auto *proc = new QProcess(this);
    m_cookieImportProc = proc;
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, tmpOut, browser](int exitCode, QProcess::ExitStatus) {
        if (m_cookieImportProc == proc) {
            m_cookieImportProc = nullptr;
        }
        proc->deleteLater();
        if (exitCode == 0 && QFile::exists(tmpOut) && loadCookiesFromNetscapeFile(tmpOut, true)) {
            QFile::remove(tmpOut);
            stopBrowserCookiePolling();
            emit toastRequested(QStringLiteral("YouTube login detected from %1!").arg(browser), false);
            return;
        }
        QFile::remove(tmpOut);
    });
    proc->start(ytdlp, {
        QStringLiteral("--cookies-from-browser"), browser,
        QStringLiteral("--cookies"), tmpOut,
        QStringLiteral("--skip-download"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("https://www.youtube.com/")
    });
}

bool PlayerController::loadCookiesFromNetscapeFile(const QString &path, bool persistCopy)
{
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    static const QSet<QByteArray> authNames = {
        "LOGIN_INFO", "SID", "SAPISID", "__Secure-1PSID", "__Secure-3PSID"
    };
    QHash<QByteArray, QByteArray> parsed;
    bool hasAuth = false;
    const QByteArray raw = f.readAll();
    f.close();

    const QList<QByteArray> lines = raw.split('\n');
    for (QByteArray line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        const QList<QByteArray> parts = line.split('\t');
        if (parts.size() < 7) {
            continue;
        }
        const QString domain = QString::fromUtf8(parts[0]).toLower();
        const QByteArray name = parts[5].trimmed();
        const QByteArray val = parts[6].trimmed();
        if (name.isEmpty() || val.isEmpty()) {
            continue;
        }
        if (domain.contains(QStringLiteral("youtube.com"))) {
            parsed.insert(name, val);
            if (authNames.contains(name)) {
                hasAuth = true;
            }
        } else if (domain.contains(QStringLiteral("google.com")) && authNames.contains(name) && !parsed.contains(name)) {
            parsed.insert(name, val);
        }
    }

    if (!hasAuth) {
        return false;
    }

    if (persistCopy) {
        const QString dest = cookiesFilePath();
        if (QFileInfo(path).absoluteFilePath() != QFileInfo(dest).absoluteFilePath()) {
            QFile::remove(dest);
            QFile::copy(path, dest);
        }
    }

    m_ytCookies = parsed;
    setSignedIn(true);
    addLog(QString("Loaded %1 YouTube cookies from %2").arg(m_ytCookies.size()).arg(path));
    return true;
}

QString PlayerController::importCookiesFromFile(const QString &filePathOrUrl)
{
    QString path = filePathOrUrl.trimmed();
    if (path.startsWith(QStringLiteral("file://"))) {
        path = QUrl(path).toLocalFile();
    }
    if (path.isEmpty() || !QFile::exists(path)) {
        return QStringLiteral("Invalid cookies file path.");
    }
    if (!loadCookiesFromNetscapeFile(path, true)) {
        return QStringLiteral("Could not find valid YouTube login cookies in that file.");
    }
    emit toastRequested(QStringLiteral("YouTube cookies imported successfully."), false);
    return QStringLiteral("Signed in using imported YouTube cookies.");
}

QString PlayerController::importCookiesFromBrowser(const QString &browserName)
{
    const QString ytdlp = MpvVideoItem::resolveYtdlpPath();
    if (ytdlp.isEmpty()) {
        return QStringLiteral("Could not find yt-dlp. Install yt-dlp or import a cookies.txt file instead.");
    }

    const QString dest = cookiesFilePath();
    const QStringList candidates = browserName.trimmed().isEmpty()
        ? QStringList{QStringLiteral("firefox"), QStringLiteral("chrome"), QStringLiteral("chromium"),
                      QStringLiteral("brave"), QStringLiteral("edge"), QStringLiteral("vivaldi")}
        : QStringList{browserName.trimmed().toLower()};

    for (const QString &browser : candidates) {
        const QString tmpOut = QDir::temp().filePath(
            QStringLiteral("sckdin_yt_cookies_%1.txt").arg(QCoreApplication::applicationPid()));
        QFile::remove(tmpOut);
        QProcess proc;
        proc.start(ytdlp, {
            QStringLiteral("--cookies-from-browser"), browser,
            QStringLiteral("--cookies"), tmpOut,
            QStringLiteral("--skip-download"),
            QStringLiteral("--no-warnings"),
            QStringLiteral("https://www.youtube.com/")
        });
        if (!proc.waitForFinished(15000)) {
            proc.kill();
            QFile::remove(tmpOut);
            continue;
        }
        if (QFile::exists(tmpOut) && loadCookiesFromNetscapeFile(tmpOut, true)) {
            QFile::remove(tmpOut);
            const QString msg = QStringLiteral("Signed in using YouTube cookies from %1.").arg(browser);
            emit toastRequested(msg, false);
            return msg;
        }
        QFile::remove(tmpOut);
    }

    if (QFile::exists(dest) && loadCookiesFromNetscapeFile(dest, false)) {
        return QStringLiteral("Restored existing YouTube cookies.");
    }
    return QStringLiteral("Could not read YouTube login cookies from your browser. Make sure you are signed in to YouTube, or export cookies.txt.");
}

void PlayerController::recheckCookies()
{
    const QString saved = cookiesFilePath();
    if (QFile::exists(saved)) {
        loadCookiesFromNetscapeFile(saved, false);
    }
}

void PlayerController::setCaption(const QString &captionId)
{
    const QString c = captionId.trimmed().isEmpty() ? "off" : captionId.trimmed();
    if (m_selectedCaption != c) {
        m_selectedCaption = c;
        emit selectedCaptionChanged(c);
    }
    emit setCaptionRequested(c);
    addLog(c == "off" ? "Captions disabled." : QString("Caption language set to: %1").arg(c));
}

void PlayerController::updateCaptionInfo(const QString &currentLang, const QVariantList &tracksList)
{
    QVariantList opts;
    opts.append(QVariantMap{{"id", "off"}, {"label", "Off"}});
    QSet<QString> seen = {"off"};
    for (const QVariant &v : tracksList) {
        const QVariantMap m = v.toMap();
        const QString id = m.value("id").toString().trimmed();
        const QString label = m.value("label").toString().trimmed();
        if (id.isEmpty() || seen.contains(id)) {
            continue;
        }
        seen.insert(id);
        opts.append(QVariantMap{{"id", id}, {"label", label.isEmpty() ? id : label}});
    }
    if (opts != m_availableCaptions) {
        m_availableCaptions = opts;
        emit availableCaptionsChanged();
    }
    const QString cur = currentLang.trimmed().isEmpty() ? "off" : currentLang.trimmed();
    if (m_selectedCaption != cur && m_selectedCaption != "off") {
        m_selectedCaption = cur;
        emit selectedCaptionChanged(cur);
    }
}

QByteArray PlayerController::buildYouTubeCookieHeader() const
{
    QByteArray header;
    for (auto it = m_ytCookies.constBegin(); it != m_ytCookies.constEnd(); ++it) {
        if (!header.isEmpty()) {
            header.append("; ");
        }
        header.append(it.key());
        header.append('=');
        header.append(it.value());
    }
    return header;
}

QString PlayerController::loadLastChannelId() const
{
    return getConfigValue(QStringLiteral("last_channel_id"), QString());
}

void PlayerController::saveLastChannelId(const QString &channelId) const
{
    if (m_followedDb) {
        m_followedDb->setConfigValue(QStringLiteral("last_channel_id"), channelId);
    }
}

void PlayerController::reloadFollowedFromDb(bool autoSelectIfEmpty)
{
    m_allFollowedChannels = m_followedDb ? m_followedDb->loadChannels() : QVariantList{};
    m_localProgressMap = m_followedDb ? m_followedDb->loadAllVideoProgress() : QHash<QString, int>{};
    m_localProgressTimeMap = m_followedDb ? m_followedDb->loadAllVideoProgressTimes() : QHash<QString, double>{};
    m_favoriteVideoIds.clear();
    if (m_followedDb) {
        const QVariantList favs = m_followedDb->loadFavoriteVideos();
        for (const QVariant &v : favs) {
            m_favoriteVideoIds.insert(v.toMap().value("videoId").toString());
        }
    }
    emit favoritesChanged();
    const QStringList tags = m_followedDb ? m_followedDb->allTags() : QStringList{};
    if (tags != m_allTags) {
        m_allTags = tags;
        emit allTagsChanged();
    }
    if (!m_selectedTag.isEmpty()) {
        bool stillExists = false;
        for (const QString &t : m_allTags) {
            if (t.compare(m_selectedTag, Qt::CaseInsensitive) == 0) {
                stillExists = true;
                m_selectedTag = t;
                break;
            }
        }
        if (!stillExists) {
            m_selectedTag.clear();
            emit selectedTagChanged(m_selectedTag);
        }
    }
    rebuildFilteredFollowedChannels();

    if (autoSelectIfEmpty && m_selectedChannelId.isEmpty()) {
        QString targetId = loadLastChannelId();
        bool valid = (targetId == allLatestChannelId() || targetId == highVolumeChannelId() || targetId == favoritesChannelId() || targetId == historyChannelId() || targetId == searchChannelId());
        if (!valid && !targetId.isEmpty()) {
            for (const QVariant &v : m_allFollowedChannels) {
                if (v.toMap().value("id").toString() == targetId) {
                    valid = true;
                    break;
                }
            }
        }
        if (!valid) {
            targetId = allLatestChannelId();
        }
        m_selectedChannelId = targetId;
        emit selectedChannelIdChanged(m_selectedChannelId);
        if (!m_allFollowedChannels.isEmpty() || targetId == allLatestChannelId() || targetId == highVolumeChannelId() || targetId == favoritesChannelId() || targetId == historyChannelId() || targetId == searchChannelId()) {
            selectChannel(targetId);
        }
    }
}

void PlayerController::rebuildFilteredFollowedChannels()
{
    QVariantList list;
    // Always add the pseudo channels at the top
    list.append(QVariantMap{
        {"id", allLatestChannelId()},
        {"title", "Latest from Followed"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel", m_selectedTag.isEmpty() ? QStringLiteral("All followed channels") : QStringLiteral("Tag: ") + m_selectedTag},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    list.append(QVariantMap{
        {"id", highVolumeChannelId()},
        {"title", "High Volume"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel", QStringLiteral("Latest from high volume channels")},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    const int favCount = m_favoriteVideoIds.size();
    list.append(QVariantMap{
        {"id", favoritesChannelId()},
        {"title", "Favourites"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel", favCount == 1 ? QStringLiteral("1 saved video") : QString("%1 saved videos").arg(favCount)},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    const int histCount = historyVideosCount();
    list.append(QVariantMap{
        {"id", historyChannelId()},
        {"title", "History"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel", histCount == 1 ? QStringLiteral("1 recent video") : QString("%1 recent videos").arg(histCount)},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    list.append(QVariantMap{
        {"id", searchChannelId()},
        {"title", "Search"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel", QStringLiteral("Search all of YouTube")},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });

    for (const QVariant &v : m_allFollowedChannels) {
        const QVariantMap ch = v.toMap();
        if (m_selectedTag.isEmpty()) {
            list.append(ch);
            continue;
        }
        const QStringList tags = ch.value("tags").toStringList();
        for (const QString &t : tags) {
            if (t.compare(m_selectedTag, Qt::CaseInsensitive) == 0) {
                list.append(ch);
                break;
            }
        }
    }

    m_followedChannels = list;
    emit followedChannelsChanged();
    emit subscribedChannelsChanged();
}

void PlayerController::setSelectedTag(const QString &tag)
{
    const QString cleaned = (tag.compare("All", Qt::CaseInsensitive) == 0) ? QString() : tag.trimmed();
    if (m_selectedTag == cleaned) {
        return;
    }
    m_selectedTag = cleaned;
    emit selectedTagChanged(m_selectedTag);
    rebuildFilteredFollowedChannels();
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

void PlayerController::moveFollowedChannel(const QString &channelId, int toRealIndex)
{
    if (channelId.isEmpty() || channelId == allLatestChannelId() || !m_followedDb) {
        return;
    }
    int fromIdx = -1;
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        if (m_allFollowedChannels[i].toMap().value("id").toString() == channelId) {
            fromIdx = i;
            break;
        }
    }
    if (fromIdx == -1) {
        return;
    }
    const int clampedTo = qBound(0, toRealIndex, m_allFollowedChannels.size() - 1);
    if (fromIdx == clampedTo) {
        return;
    }
    const QVariant item = m_allFollowedChannels.takeAt(fromIdx);
    m_allFollowedChannels.insert(clampedTo, item);

    QStringList orderedIds;
    orderedIds.reserve(m_allFollowedChannels.size());
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        QVariantMap ch = m_allFollowedChannels[i].toMap();
        ch["sortOrder"] = i;
        m_allFollowedChannels[i] = ch;
        orderedIds.append(ch.value("id").toString());
    }
    m_followedDb->setChannelOrder(orderedIds);
    rebuildFilteredFollowedChannels();
}

void PlayerController::moveFollowedChannelToFilteredIndex(const QString &channelId, int targetFilteredIndex)
{
    if (channelId.isEmpty() || channelId == allLatestChannelId() || channelId == favoritesChannelId() || channelId == historyChannelId() || !m_followedDb) {
        return;
    }
    int firstReal = 0;
    while (firstReal < m_followedChannels.size() && m_followedChannels[firstReal].toMap().value("isPseudo").toBool()) {
        ++firstReal;
    }
    const int realCount = m_followedChannels.size() - firstReal;
    if (realCount < 2) {
        return;
    }
    const int clampedFiltered = qBound(firstReal, targetFilteredIndex, m_followedChannels.size() - 1);
    const QString targetChannelId = m_followedChannels[clampedFiltered].toMap().value("id").toString();
    if (targetChannelId.isEmpty() || targetChannelId == channelId) {
        return;
    }

    int targetRealIdx = -1;
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        if (m_allFollowedChannels[i].toMap().value("id").toString() == targetChannelId) {
            targetRealIdx = i;
            break;
        }
    }
    if (targetRealIdx != -1) {
        moveFollowedChannel(channelId, targetRealIdx);
    }
}

void PlayerController::moveFollowedChannelByOffset(const QString &channelId, int delta)
{
    if (channelId.isEmpty() || channelId == allLatestChannelId() || delta == 0) {
        return;
    }
    // Find current position in the filtered list (excluding pseudo channel at index 0)
    QList<int> realIndices;
    int posInFiltered = -1;
    for (int i = 1; i < m_followedChannels.size(); ++i) {
        const QString cid = m_followedChannels[i].toMap().value("id").toString();
        if (cid == channelId) {
            posInFiltered = realIndices.size();
        }
        for (int r = 0; r < m_allFollowedChannels.size(); ++r) {
            if (m_allFollowedChannels[r].toMap().value("id").toString() == cid) {
                realIndices.append(r);
                break;
            }
        }
    }
    if (posInFiltered == -1 || realIndices.size() < 2) {
        return;
    }
    const int targetPos = qBound(0, posInFiltered + delta, realIndices.size() - 1);
    if (targetPos == posInFiltered) {
        return;
    }
    moveFollowedChannel(channelId, realIndices[targetPos]);
}

void PlayerController::addChannelTag(const QString &channelId, const QString &tag)
{
    if (!m_followedDb || channelId.isEmpty() || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->addTagToChannel(channelId, tag);
    reloadFollowedFromDb(false);
}

void PlayerController::removeChannelTag(const QString &channelId, const QString &tag)
{
    if (!m_followedDb || channelId.isEmpty() || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->removeTagFromChannel(channelId, tag);
    reloadFollowedFromDb(false);
}

void PlayerController::setChannelTags(const QString &channelId, const QStringList &tags)
{
    if (!m_followedDb || channelId.isEmpty() || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->setChannelTags(channelId, tags);
    reloadFollowedFromDb(false);
}

void PlayerController::setChannelExcludeFromLatest(const QString &channelId, bool excluded)
{
    if (!m_followedDb || channelId.isEmpty() || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->setExcludeFromLatest(channelId, excluded);
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

void PlayerController::setChannelHighVolume(const QString &channelId, bool highVolume)
{
    if (!m_followedDb || channelId.isEmpty() || channelId == allLatestChannelId() || channelId == highVolumeChannelId()) {
        return;
    }
    m_followedDb->setHighVolume(channelId, highVolume);
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

bool PlayerController::isChannelFollowed(const QString &channelId) const
{
    for (const QVariant &v : m_allFollowedChannels) {
        if (v.toMap().value("id").toString() == channelId) {
            return true;
        }
    }
    return false;
}

QStringList PlayerController::tagsForChannel(const QString &channelId) const
{
    if (!m_followedDb || channelId.isEmpty()) {
        return {};
    }
    return m_followedDb->channelTags(channelId);
}

void PlayerController::clearChannelSearch()
{
    m_channelSearchResults.clear();
    emit channelSearchResultsChanged();
    if (m_channelSearchLoading) {
        m_channelSearchLoading = false;
        emit channelSearchLoadingChanged(false);
    }
}

void PlayerController::clearVideoSearch()
{
    if (m_videoSearchProc) {
        QProcess *old = m_videoSearchProc;
        m_videoSearchProc = nullptr;
        old->disconnect(this);
        old->kill();
        old->deleteLater();
    }
    const bool hadQuery = !m_videoSearchQuery.isEmpty();
    m_videoSearchQuery.clear();
    m_videoSearchResults.clear();
    emit videoSearchResultsChanged();
    if (m_videoSearchLoading) {
        m_videoSearchLoading = false;
        emit videoSearchLoadingChanged(false);
    }
    if (hadQuery) {
        emit videoSearchQueryChanged();
    }
}

void PlayerController::searchVideos(const QString &query)
{
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        clearVideoSearch();
        return;
    }

    if (m_videoSearchProc) {
        QProcess *old = m_videoSearchProc;
        m_videoSearchProc = nullptr;
        old->disconnect(this);
        old->kill();
        old->deleteLater();
    }

    const QString bin = ytdlpPath();
    if (bin.isEmpty()) {
        addLog(QStringLiteral("Video search requires yt-dlp, which was not found."));
        emit toastRequested(QStringLiteral("yt-dlp not found. Update/install it in Settings → YouTube."), true);
        return;
    }

    m_videoSearchQuery = q;
    m_videoSearchResults.clear();
    m_videoSearchLoading = true;
    emit videoSearchQueryChanged();
    emit videoSearchResultsChanged();
    emit videoSearchLoadingChanged(true);

    auto *proc = new QProcess(this);
    m_videoSearchProc = proc;
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, q](int exitCode, QProcess::ExitStatus) {
        const QByteArray stdoutData = proc->readAllStandardOutput();
        const QByteArray stderrData = proc->readAllStandardError();
        if (m_videoSearchProc == proc) {
            m_videoSearchProc = nullptr;
        }
        proc->deleteLater();

        if (m_videoSearchQuery != q) {
            return;
        }

        QVariantList results;
        if (exitCode == 0 && !stdoutData.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(stdoutData);
            const QJsonArray entries = doc.object().value(QStringLiteral("entries")).toArray();
            for (const QJsonValue &val : entries) {
                const QJsonObject e = val.toObject();
                const QString vid = e.value(QStringLiteral("id")).toString().trimmed();
                if (vid.isEmpty()) {
                    continue;
                }
                const QString title = e.value(QStringLiteral("title")).toString().trimmed();
                const QString channelTitle = e.value(QStringLiteral("channel")).toString().isEmpty()
                    ? e.value(QStringLiteral("uploader")).toString()
                    : e.value(QStringLiteral("channel")).toString();
                const QString channelId = e.value(QStringLiteral("channel_id")).toString();
                const double durSecs = e.value(QStringLiteral("duration")).toDouble();
                const QString durText = durSecs > 0.0 ? formatTimestamp(durSecs) : QString();
                QString thumb;
                const QJsonArray thumbs = e.value(QStringLiteral("thumbnails")).toArray();
                if (!thumbs.isEmpty()) {
                    thumb = thumbs.last().toObject().value(QStringLiteral("url")).toString();
                }
                if (thumb.isEmpty()) {
                    thumb = QStringLiteral("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(vid);
                }
                const qint64 viewCount = e.value(QStringLiteral("view_count")).toVariant().toLongLong();
                QString published;
                if (viewCount >= 1000000) {
                    published = QStringLiteral("%1M views").arg(viewCount / 1000000.0, 0, 'f', 1);
                } else if (viewCount >= 1000) {
                    published = QStringLiteral("%1K views").arg(viewCount / 1000);
                } else if (viewCount > 0) {
                    published = QStringLiteral("%1 views").arg(viewCount);
                }

                QVariantMap item;
                item.insert(QStringLiteral("videoId"), vid);
                item.insert(QStringLiteral("id"), vid);
                item.insert(QStringLiteral("title"), title);
                item.insert(QStringLiteral("channelId"), channelId);
                item.insert(QStringLiteral("channelTitle"), channelTitle);
                item.insert(QStringLiteral("thumbnail"), thumb);
                item.insert(QStringLiteral("duration"), durText);
                item.insert(QStringLiteral("published"), published);
                item.insert(QStringLiteral("publishedLabel"), published);
                item.insert(QStringLiteral("progress"), m_localProgressMap.value(vid, 0));
                results.append(item);
            }
        } else {
            const QString err = QString::fromUtf8(stderrData).trimmed();
            addLog(QStringLiteral("YouTube video search failed (%1): %2").arg(exitCode).arg(err.left(200)));
        }

        m_videoSearchResults = results;
        m_videoSearchLoading = false;
        emit videoSearchResultsChanged();
        emit videoSearchLoadingChanged(false);
    });

    proc->start(bin, {
        QStringLiteral("--flat-playlist"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("-J"),
        QStringLiteral("ytsearch20:") + q
    });
}

void PlayerController::searchChannels(const QString &query)
{
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        clearChannelSearch();
        return;
    }
    m_channelSearchLoading = true;
    emit channelSearchLoadingChanged(true);
    m_channelSearchResults.clear();
    emit channelSearchResultsChanged();

    // Direct channel link, @handle, or UC... channel ID lookup support
    QUrl searchUrl;
    bool isDirectChannelLookup = false;
    static const QRegularExpression ucRe("^(UC[a-zA-Z0-9_-]{20,})$");
    static const QRegularExpression handleRe("^@[a-zA-Z0-9._-]+$");
    static const QRegularExpression ytChannelUrlRe(
        "^(?:https?://)?(?:www\\.|m\\.)?youtube\\.com/((?:channel/UC[a-zA-Z0-9_-]+)|(?:@[a-zA-Z0-9._-]+)|(?:c/[^/?#]+)|(?:user/[^/?#]+))",
        QRegularExpression::CaseInsensitiveOption);

    if (const auto um = ytChannelUrlRe.match(q); um.hasMatch()) {
        searchUrl = QUrl(QString("https://www.youtube.com/%1").arg(um.captured(1)));
        isDirectChannelLookup = true;
    } else if (ucRe.match(q).hasMatch()) {
        searchUrl = QUrl(QString("https://www.youtube.com/channel/%1").arg(q));
        isDirectChannelLookup = true;
    } else if (handleRe.match(q).hasMatch()) {
        searchUrl = QUrl(QString("https://www.youtube.com/%1").arg(q));
        isDirectChannelLookup = true;
    } else {
        searchUrl = QUrl("https://www.youtube.com/results");
        QUrlQuery uq;
        uq.addQueryItem("search_query", q);
        uq.addQueryItem("sp", "EgIQAg=="); // YouTube filter: Channels
        searchUrl.setQuery(uq);
    }

    QNetworkRequest req(searchUrl);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, q, isDirectChannelLookup]() {
        reply->deleteLater();
        m_channelSearchLoading = false;
        emit channelSearchLoadingChanged(false);
        if (reply->error() != QNetworkReply::NoError) {
            addLog(QString("Channel search failed (%1): %2").arg(q, reply->errorString()));
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());
        const QJsonObject initialData = extractJsonObject(html, "ytInitialData = ");

        QVariantList results;
        if (isDirectChannelLookup && !initialData.isEmpty()) {
            const QJsonObject meta = initialData.value("metadata").toObject()
                                         .value("channelMetadataRenderer").toObject();
            const QString id = meta.value("externalId").toString().trimmed();
            const QString title = meta.value("title").toString().trimmed();
            QString navUrl = meta.value("vanityChannelUrl").toString().trimmed();
            if (navUrl.isEmpty()) {
                navUrl = meta.value("channelUrl").toString().trimmed();
            }
            if (navUrl.startsWith("http://www.youtube.com")) {
                navUrl = navUrl.mid(QStringLiteral("http://www.youtube.com").size());
            } else if (navUrl.startsWith("https://www.youtube.com")) {
                navUrl = navUrl.mid(QStringLiteral("https://www.youtube.com").size());
            }
            QString avatar;
            const QJsonArray thumbs = meta.value("avatar").toObject().value("thumbnails").toArray();
            if (!thumbs.isEmpty()) {
                avatar = thumbs.last().toObject().value("url").toString();
                if (avatar.startsWith("//")) {
                    avatar.prepend("https:");
                }
            }
            if (!id.isEmpty() && !title.isEmpty()) {
                results.append(QVariantMap{
                    {"id", id},
                    {"title", title},
                    {"url", navUrl},
                    {"avatar", avatar},
                    {"subscribers", ""},
                });
            }
        }
        if (results.isEmpty() && !initialData.isEmpty()) {
            results = extractSubscribedChannels(initialData);
        }
        if (results.isEmpty()) {
            addLog(QString("Channel search '%1': 0 results.").arg(q));
            return;
        }
        // Mark whether each result is already followed
        for (int i = 0; i < results.size(); ++i) {
            QVariantMap m = results[i].toMap();
            m["isFollowed"] = isChannelFollowed(m.value("id").toString());
            results[i] = m;
        }
        m_channelSearchResults = results;
        emit channelSearchResultsChanged();
        addLog(QString("Channel search '%1': %2 results.").arg(q).arg(results.size()));
    });
}

void PlayerController::followChannel(const QVariantMap &channel)
{
    followChannelWithTags(channel, {});
}

void PlayerController::fetchChannelThumbnail(const QString &channelId)
{
    const QString cid = channelId.trimmed();
    if (!m_followedDb || !m_nam || cid.isEmpty()) {
        return;
    }

    QString title;
    QString rawUrl;
    for (const QVariant &v : m_allFollowedChannels) {
        const QVariantMap ch = v.toMap();
        if (ch.value("id").toString() == cid) {
            title = ch.value("title").toString();
            rawUrl = ch.value("url").toString().trimmed();
            break;
        }
    }
    if (title.isEmpty()) {
        title = cid;
    }
    const QUrl chUrl(rawUrl.isEmpty() ? QString("https://www.youtube.com/channel/%1").arg(cid) : rawUrl);

    QNetworkRequest req(chUrl);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"));
    req.setTransferTimeout(10000);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cid, title]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || !m_followedDb) {
            emit toastRequested(QStringLiteral("Failed to fetch thumbnail for %1").arg(title), true);
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());
        static const QRegularExpression ogImgRe(QStringLiteral("<meta\\s+property=[\"']og:image[\"']\\s+content=[\"']([^\"']+)[\"']"));
        static const QRegularExpression ogImgRevRe(QStringLiteral("<meta\\s+content=[\"']([^\"']+)[\"']\\s+property=[\"']og:image[\"']"));
        QRegularExpressionMatch m = ogImgRe.match(html);
        if (!m.hasMatch()) m = ogImgRevRe.match(html);
        const QString avatarUrl = m.hasMatch() ? m.captured(1).trimmed() : QString();
        if (avatarUrl.isEmpty()) {
            emit toastRequested(QStringLiteral("No thumbnail found for %1").arg(title), true);
            return;
        }
        m_followedDb->upsertChannel(QVariantMap{
            {"id", cid},
            {"title", title},
            {"avatar", avatarUrl},
        });
        reloadFollowedFromDb(false);
        emit toastRequested(QStringLiteral("Updated thumbnail for %1").arg(title), false);
    });
}

void PlayerController::followChannelWithTags(const QVariantMap &channel, const QStringList &tags)
{
    if (!m_followedDb) {
        return;
    }
    const QString cid = channel.value("id").toString().trimmed();
    const QString title = channel.value("title").toString().trimmed();
    if (cid.isEmpty() || title.isEmpty()) {
        return;
    }
    const bool inserted = m_followedDb->upsertChannel(channel);
    if (!tags.isEmpty()) {
        m_followedDb->setChannelTags(cid, tags);
    }
    addLog(inserted ? QString("Followed channel: %1").arg(title) : QString("Updated followed channel: %1").arg(title));

    // Fetch channel avatar asynchronously if missing (e.g., followed from video search results)
    if (channel.value("avatar").toString().trimmed().isEmpty()) {
        fetchChannelThumbnail(cid);
    }

    // Update isFollowed flag in search results
    bool searchChanged = false;
    for (int i = 0; i < m_channelSearchResults.size(); ++i) {
        QVariantMap m = m_channelSearchResults[i].toMap();
        if (m.value("id").toString() == cid && !m.value("isFollowed").toBool()) {
            m["isFollowed"] = true;
            m_channelSearchResults[i] = m;
            searchChanged = true;
        }
    }
    if (searchChanged) {
        emit channelSearchResultsChanged();
    }

    // Update isFollowed flag in browser history results
    bool histChanged = false;
    for (int i = 0; i < m_browserHistoryResults.size(); ++i) {
        QVariantMap m = m_browserHistoryResults[i].toMap();
        if (m.value("id").toString() == cid && !m.value("isFollowed").toBool()) {
            m["isFollowed"] = true;
            m_browserHistoryResults[i] = m;
            histChanged = true;
        }
    }
    if (histChanged) {
        emit browserHistoryResultsChanged();
    }

    reloadFollowedFromDb(false);
    fetchChannelLatestTimestamps();
}

void PlayerController::clearBrowserHistoryResults()
{
    m_browserHistoryResults.clear();
    emit browserHistoryResultsChanged();
    m_browserHistoryStatus.clear();
    emit browserHistoryStatusChanged(m_browserHistoryStatus);
}

void PlayerController::scanBrowserHistory(const QString &browser, int days)
{
    if (m_browserHistoryLoading) {
        return;
    }
    const int scanDays = qBound(1, days, 3650);
    const QString mode = browser.trimmed().toLower();
    const bool checkFirefox = (mode == "all" || mode == "firefox");
    const bool checkChrome = (mode == "all" || mode == "chrome");

    m_browserHistoryLoading = true;
    emit browserHistoryLoadingChanged(true);
    m_browserHistoryResults.clear();
    emit browserHistoryResultsChanged();
    m_browserHistoryStatus = QString("Scanning browser history (last %1 days) and bookmarks...").arg(scanDays);
    emit browserHistoryStatusChanged(m_browserHistoryStatus);

    const QString home = QDir::homePath();
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    const qint64 cutoffUnix = nowSecs - static_cast<qint64>(scanDays) * 86400LL;
    const qint64 ffCutoff = cutoffUnix * 1000000LL;
    const qint64 chromeCutoff = (cutoffUnix + 11644473600LL) * 1000000LL;

    QSet<QString> candidateUrls;

    auto scanSqliteCopy = [&](const QString &srcPath, const QString &querySql, qint64 cutoff) {
        if (!QFile::exists(srcPath)) return;
        const QString tmpPath = QDir::temp().filePath(
            QString("sckdin_hist_%1_%2.sqlite").arg(QCoreApplication::applicationPid()).arg(qHash(srcPath)));
        QFile::remove(tmpPath);
        if (!QFile::copy(srcPath, tmpPath)) return;

        const QString connName = QString("sckdin_hist_conn_%1").arg(qHash(tmpPath));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(tmpPath);
            if (db.open()) {
                QSqlQuery q(db);
                q.prepare(querySql);
                q.addBindValue(cutoff);
                if (q.exec()) {
                    while (q.next()) {
                        const QString u = q.value(0).toString().trimmed();
                        if (!u.isEmpty()) {
                            candidateUrls.insert(u);
                        }
                    }
                }
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(connName);
        QFile::remove(tmpPath);
    };

    auto scanChromeBookmarksFile = [&](const QString &bmPath) {
        QFile f(bmPath);
        if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject()) return;
        std::function<void(const QJsonObject &)> walk = [&](const QJsonObject &node) {
            if (node.value("type").toString() == QLatin1String("url")) {
                const QString u = node.value("url").toString().trimmed();
                if (u.contains(QStringLiteral("youtube.com"), Qt::CaseInsensitive)) {
                    candidateUrls.insert(u);
                }
            }
            for (const QJsonValue &child : node.value("children").toArray()) {
                if (child.isObject()) walk(child.toObject());
            }
        };
        const QJsonObject roots = doc.object().value("roots").toObject();
        for (auto it = roots.constBegin(); it != roots.constEnd(); ++it) {
            if (it.value().isObject()) walk(it.value().toObject());
        }
    };

    if (checkFirefox) {
        const QStringList ffRoots = {
            home + "/.mozilla/firefox",
            home + "/snap/firefox/common/.mozilla/firefox",
            home + "/.var/app/org.mozilla.firefox/.mozilla/firefox",
        };
        const QString ffSql = QStringLiteral(
            "SELECT DISTINCT p.url FROM moz_places p "
            "JOIN moz_historyvisits v ON v.place_id = p.id "
            "WHERE v.visit_date >= ? AND p.url LIKE '%youtube.com%' "
            "ORDER BY v.visit_date DESC LIMIT 200");
        const QString ffBmSql = QStringLiteral(
            "SELECT DISTINCT p.url FROM moz_bookmarks b "
            "JOIN moz_places p ON b.fk = p.id "
            "WHERE ? >= 0 AND p.url LIKE '%youtube.com%' LIMIT 200");
        for (const QString &root : ffRoots) {
            QDir d(root);
            if (!d.exists()) continue;
            for (const QString &sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                scanSqliteCopy(d.filePath(sub + "/places.sqlite"), ffSql, ffCutoff);
                scanSqliteCopy(d.filePath(sub + "/places.sqlite"), ffBmSql, 0);
            }
        }
    }

    if (checkChrome) {
        const QStringList chRoots = {
            home + "/.config/google-chrome",
            home + "/.config/chromium",
            home + "/.config/BraveSoftware/Brave-Browser",
            home + "/.config/microsoft-edge",
            home + "/.var/app/com.google.Chrome/config/google-chrome",
            home + "/.var/app/org.chromium.Chromium/config/chromium",
        };
        const QString chSql = QStringLiteral(
            "SELECT url FROM urls "
            "WHERE last_visit_time >= ? AND url LIKE '%youtube.com%' "
            "ORDER BY last_visit_time DESC LIMIT 200");
        for (const QString &root : chRoots) {
            QDir d(root);
            if (!d.exists()) continue;
            for (const QString &sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                scanSqliteCopy(d.filePath(sub + "/History"), chSql, chromeCutoff);
                scanChromeBookmarksFile(d.filePath(sub + "/Bookmarks"));
            }
        }
    }

    // Deduplicate into lookup targets (direct channel paths or watch video IDs)
    static const QRegularExpression chUrlRe(
        "youtube\\.com/((?:channel/UC[a-zA-Z0-9_-]+)|(?:@[a-zA-Z0-9._-]+)|(?:c/[^/?#]+)|(?:user/[^/?#]+))",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression vidRe("[?&]v=([a-zA-Z0-9_-]{11})");

    QStringList fetchUrls;
    QSet<QString> seenTargets;
    for (const QString &u : candidateUrls) {
        if (fetchUrls.size() >= 45) break;
        if (const auto cm = chUrlRe.match(u); cm.hasMatch()) {
            const QString target = QString("https://www.youtube.com/%1").arg(cm.captured(1));
            if (!seenTargets.contains(target)) {
                seenTargets.insert(target);
                fetchUrls.append(target);
            }
        } else if (const auto vm = vidRe.match(u); vm.hasMatch()) {
            const QString target = QString("https://www.youtube.com/watch?v=%1").arg(vm.captured(1));
            if (!seenTargets.contains(target)) {
                seenTargets.insert(target);
                fetchUrls.append(target);
            }
        }
    }

    if (fetchUrls.isEmpty()) {
        m_browserHistoryLoading = false;
        emit browserHistoryLoadingChanged(false);
        m_browserHistoryStatus = QStringLiteral("No YouTube channels or videos found in browser history (last 30 days).");
        emit browserHistoryStatusChanged(m_browserHistoryStatus);
        return;
    }

    m_browserHistoryStatus = QString("Resolving channels from %1 recent history links...").arg(fetchUrls.size());
    emit browserHistoryStatusChanged(m_browserHistoryStatus);

    auto pending = std::make_shared<int>(fetchUrls.size());
    auto seenChannelIds = std::make_shared<QSet<QString>>();
    auto resolved = std::make_shared<QVariantList>();

    for (const QString &targetUrl : fetchUrls) {
        QNetworkRequest req((QUrl(targetUrl)));
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
        req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
        req.setTransferTimeout(8000);
        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, targetUrl, pending, seenChannelIds, resolved]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                const QString html = QString::fromUtf8(reply->readAll());
                QString cid;
                QString title;
                QString navUrl;
                QString avatar;

                if (targetUrl.contains("/watch?v=")) {
                    const QJsonObject pr = extractJsonObject(html, "ytInitialPlayerResponse = ");
                    const QJsonObject vd = pr.value("videoDetails").toObject();
                    cid = vd.value("channelId").toString().trimmed();
                    title = vd.value("author").toString().trimmed();
                    if (!cid.isEmpty()) {
                        navUrl = QString("/channel/%1").arg(cid);
                    }
                } else {
                    const QJsonObject idata = extractJsonObject(html, "ytInitialData = ");
                    const QJsonObject meta = idata.value("metadata").toObject()
                                                 .value("channelMetadataRenderer").toObject();
                    cid = meta.value("externalId").toString().trimmed();
                    title = meta.value("title").toString().trimmed();
                    navUrl = meta.value("vanityChannelUrl").toString().trimmed();
                    if (navUrl.startsWith("http://www.youtube.com")) navUrl = navUrl.mid(22);
                    else if (navUrl.startsWith("https://www.youtube.com")) navUrl = navUrl.mid(23);
                    const QJsonArray thumbs = meta.value("avatar").toObject().value("thumbnails").toArray();
                    if (!thumbs.isEmpty()) {
                        avatar = thumbs.last().toObject().value("url").toString();
                        if (avatar.startsWith("//")) avatar.prepend("https:");
                    }
                }

                if (!cid.isEmpty() && !title.isEmpty() && !seenChannelIds->contains(cid)) {
                    seenChannelIds->insert(cid);
                    resolved->append(QVariantMap{
                        {"id", cid},
                        {"title", title},
                        {"url", navUrl},
                        {"avatar", avatar},
                        {"subscribers", ""},
                        {"isFollowed", isChannelFollowed(cid)},
                    });
                }
            }

            if (--(*pending) == 0) {
                std::sort(resolved->begin(), resolved->end(), [](const QVariant &a, const QVariant &b) {
                    return a.toMap().value("title").toString().compare(b.toMap().value("title").toString(), Qt::CaseInsensitive) < 0;
                });
                m_browserHistoryResults = *resolved;
                m_browserHistoryLoading = false;
                emit browserHistoryLoadingChanged(false);
                emit browserHistoryResultsChanged();
                m_browserHistoryStatus = QString("Found %1 channels from last 30 days of browser history.")
                                             .arg(m_browserHistoryResults.size());
                emit browserHistoryStatusChanged(m_browserHistoryStatus);
                addLog(m_browserHistoryStatus);
            }
        });
    }
}

QString PlayerController::loadConfiguredDbPath() const
{
    const QString cfgDir = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath("SckdIn");
    QFile f(QDir(cfgDir).filePath("device.json"));
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            return doc.object().value("db_path").toString().trimmed();
        }
    }
    return {};
}

void PlayerController::saveConfiguredDbPath(const QString &dbPath) const
{
    // Config file stores ONLY db_path; all service & app settings live in SQLite app_config table
    const QString cfgDir = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath("SckdIn");
    QDir().mkpath(cfgDir);
    const QString path = QDir(cfgDir).filePath("device.json");
    const QJsonObject obj{{"db_path", dbPath.trimmed()}};
    QFile wf(path);
    if (wf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        wf.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

QString PlayerController::changeDatabasePath(const QString &newPathOrUrl, bool moveExisting)
{
    if (!m_followedDb) {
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
        return err.isEmpty() ? QStringLiteral("Failed to change database path.") : err;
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
        : QString("Database loaded: %1 (saved as default for next launch)").arg(activePath);
    addLog(msg);
    return msg;
}

QString PlayerController::setTestMode(bool enabled)
{
    if (!m_followedDb) {
        return QStringLiteral("Database is not initialized.");
    }
    if (enabled == m_isTestMode) {
        return m_isTestMode ? QStringLiteral("Already in Test Mode.") : QStringLiteral("Already using normal database.");
    }

    QString targetPath;
    if (enabled) {
        m_testDbPath = QDir::temp().filePath(QString("sckdin_test_%1_%2.db")
                                                 .arg(QCoreApplication::applicationPid())
                                                 .arg(QDateTime::currentMSecsSinceEpoch()));
        QFile::remove(m_testDbPath);
        targetPath = m_testDbPath;
    } else {
        const QString saved = loadConfiguredDbPath();
        targetPath = saved.isEmpty() ? FollowedChannelsDb::defaultDatabasePath() : saved;
    }

    QString err;
    if (!m_followedDb->setDatabasePath(targetPath, false, &err)) {
        return err.isEmpty() ? QStringLiteral("Failed to switch database mode.") : err;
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
        : QString("Test Mode disabled — restored DB: %1").arg(m_followedDb->databasePath());
    addLog(msg);
    return msg;
}

QVariantList PlayerController::exportSectionDefinitions() const
{
    return {
        QVariantMap{{"id", "youtube_channels"}, {"label", "YouTube Followed Channels & Tags"}},
        QVariantMap{{"id", "youtube_favorites"}, {"label", "YouTube Favourite Videos"}},
        QVariantMap{{"id", "youtube_progress"}, {"label", "YouTube Watch Progress"}},
        QVariantMap{{"id", "youtube_history"}, {"label", "YouTube Watch History"}},
        QVariantMap{{"id", "audioaddict"}, {"label", "AudioAddict (Followed, Likes, Order)"}},
        QVariantMap{{"id", "equalizer"}, {"label", "Equalizer Presets"}},
        QVariantMap{{"id", "local_audio"}, {"label", "Local Audio (Directories, Playlists, Favourites, Queue)"}},
        QVariantMap{{"id", "app_config"}, {"label", "App Settings & Preferences"}},
    };
}

QVariantList PlayerController::inspectImportJsonSections(const QString &filePathOrUrl) const
{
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

    auto hasArray = [&root](const char *key) {
        return root.contains(QLatin1String(key)) && root.value(QLatin1String(key)).isArray();
    };
    auto hasObject = [&root](const char *key) {
        return root.contains(QLatin1String(key)) && root.value(QLatin1String(key)).isObject();
    };

    const QVariantList defs = exportSectionDefinitions();
    QVariantList out;
    for (const QVariant &v : defs) {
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
            available = hasArray("aa_followed_channels") || hasArray("aa_liked_tracks")
                        || hasArray("aa_disliked_tracks") || hasArray("aa_station_order")
                        || hasArray("aa_channel_order") || hasObject("aa_selected_category");
        } else if (id == QLatin1String("equalizer")) {
            available = hasArray("eq_presets");
        } else if (id == QLatin1String("local_audio")) {
            available = hasArray("local_audio_dirs") || hasArray("local_audio_playlists")
                        || hasArray("local_audio_favorites") || hasArray("local_audio_play_queue")
                        || hasArray("local_audio_tracks");
        } else if (id == QLatin1String("app_config")) {
            available = hasObject("app_config");
        }
        m.insert(QStringLiteral("available"), available);
        out.append(m);
    }
    return out;
}

QString PlayerController::exportConfigJson(const QString &filePathOrUrl)
{
    return exportConfigJsonSelected(filePathOrUrl, QStringList());
}

QString PlayerController::exportConfigJsonSelected(const QString &filePathOrUrl, const QStringList &sections)
{
    if (!m_followedDb) {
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
        .arg(sections.isEmpty() ? exportSectionDefinitions().size() : sections.size())
        .arg(QFileInfo(path).fileName());
    addLog(msg + " -> " + path);
    return msg;
}

QString PlayerController::importConfigJson(const QString &filePathOrUrl)
{
    return importConfigJsonSelected(filePathOrUrl, QStringList());
}

QString PlayerController::importConfigJsonSelected(const QString &filePathOrUrl, const QStringList &sections)
{
    if (!m_followedDb) {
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
    if (!m_followedDb->importFromJson(doc.object(), &chCount, &favCount, sections)) {
        return QStringLiteral("Failed to import configuration into database.");
    }
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == favoritesChannelId()) {
        applyChannelVideos(m_followedDb->loadFavoriteVideos(), true);
    } else if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos();
    }
    emit configImported();
    const QString msg = QString("Imported selected data (%1 channels, %2 YouTube favourites).")
        .arg(chCount)
        .arg(favCount);
    addLog(msg + " <- " + path);
    return msg;
}

void PlayerController::openCurrentVideoInBrowser()
{
    if (m_videoId.isEmpty()) {
        return;
    }
    if (m_isPlaying) {
        pause();
    }
    const QUrl url(QString("https://www.youtube.com/watch?v=%1").arg(m_videoId));
    QDesktopServices::openUrl(url);
    addLog(QString("Opened video in browser (paused local playback): %1").arg(url.toString()));
}

bool PlayerController::isFavoriteVideo(const QString &videoId) const
{
    return !videoId.isEmpty() && m_favoriteVideoIds.contains(videoId);
}

QVariantList PlayerController::favoriteVideos() const
{
    return m_followedDb ? m_followedDb->loadFavoriteVideos() : QVariantList{};
}

void PlayerController::toggleFavoriteVideo(const QVariantMap &video)
{
    if (!m_followedDb) {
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
        addLog(QString("Added to Favourites: %1").arg(video.value("title", vid).toString()));
        emit favoritesChanged();
        rebuildFilteredFollowedChannels();
        if (m_selectedChannelId == favoritesChannelId()) {
            applyChannelVideos(m_followedDb->loadFavoriteVideos(), false);
        }
    }
}

void PlayerController::toggleCurrentVideoFavorite()
{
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
        {"thumbnail", QString("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(m_videoId)},
    };
    // Enrich with metadata from currently loaded video list if available
    for (const QVariant &v : m_allChannelVideos) {
        const QVariantMap vm = v.toMap();
        if (vm.value("videoId").toString() == m_videoId) {
            if (!vm.value("title").toString().isEmpty()) videoData["title"] = vm.value("title");
            if (!vm.value("channelId").toString().isEmpty()) videoData["channelId"] = vm.value("channelId");
            if (!vm.value("channelTitle").toString().isEmpty()) videoData["channelTitle"] = vm.value("channelTitle");
            if (!vm.value("thumbnail").toString().isEmpty()) videoData["thumbnail"] = vm.value("thumbnail");
            if (!vm.value("duration").toString().isEmpty()) videoData["duration"] = vm.value("duration");
            if (!vm.value("published").toString().isEmpty()) videoData["published"] = vm.value("published");
            break;
        }
    }
    toggleFavoriteVideo(videoData);
}

void PlayerController::removeFavoriteVideo(const QString &videoId)
{
    const QString vid = videoId.trimmed();
    if (!m_followedDb || vid.isEmpty()) {
        return;
    }
    if (m_followedDb->removeFavoriteVideo(vid)) {
        m_favoriteVideoIds.remove(vid);
        addLog(QString("Removed from Favourites: %1").arg(vid));
        emit favoritesChanged();
        rebuildFilteredFollowedChannels();
        if (m_selectedChannelId == favoritesChannelId()) {
            for (int i = m_allChannelVideos.size() - 1; i >= 0; --i) {
                if (m_allChannelVideos[i].toMap().value("videoId").toString() == vid) {
                    m_allChannelVideos.removeAt(i);
                }
            }
            const int count = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
            m_channelVideos = m_allChannelVideos.mid(0, count);
            emit channelVideosChanged();
        }
    }
}

void PlayerController::removeFromHistory(const QString &videoId)
{
    const QString vid = videoId.trimmed();
    if (!m_followedDb || vid.isEmpty()) {
        return;
    }
    if (m_followedDb->removeVideoHistoryEntry(vid)) {
        emit historyChanged();
        rebuildFilteredFollowedChannels();
        if (m_selectedChannelId == historyChannelId()) {
            applyChannelVideos(m_followedDb->loadVideoHistory(), false);
        }
        emit toastRequested(QStringLiteral("Removed video from history."), false);
    }
}

void PlayerController::eraseVideoProgress(const QString &videoId)
{
    const QString vid = videoId.trimmed();
    if (vid.isEmpty()) {
        return;
    }
    if (m_followedDb) {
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
    emit toastRequested(QStringLiteral("Erased local progress for video."), false);
}

void PlayerController::unfollowChannel(const QString &channelId)
{
    if (!m_followedDb || channelId.isEmpty() || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->removeChannel(channelId);
    addLog(QString("Unfollowed channel: %1").arg(channelId));

    // Update isFollowed flag in search results
    bool searchChanged = false;
    for (int i = 0; i < m_channelSearchResults.size(); ++i) {
        QVariantMap m = m_channelSearchResults[i].toMap();
        if (m.value("id").toString() == channelId && m.value("isFollowed").toBool()) {
            m["isFollowed"] = false;
            m_channelSearchResults[i] = m;
            searchChanged = true;
        }
    }
    if (searchChanged) {
        emit channelSearchResultsChanged();
    }

    if (m_selectedChannelId == channelId) {
        m_selectedChannelId = allLatestChannelId();
        emit selectedChannelIdChanged(m_selectedChannelId);
    }
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

void PlayerController::mergeAndFinalizeAccountSubscriptions(const QVariantList &channels, const QString &sourceLabel)
{
    // One-way merge: add NEW account subscriptions to local DB, NEVER remove unsubscribed local FCs,
    // and NEVER sync local FCs back to YouTube subscriptions.
    const int added = m_followedDb ? m_followedDb->mergeAccountSubscriptions(channels) : 0;
    addLog(QString("Fetched %1 account subscriptions (%2); added %3 new to Followed Channels.")
               .arg(channels.size())
               .arg(sourceLabel)
               .arg(added));
    reloadFollowedFromDb(false);
    fetchChannelLatestTimestamps();
}

void PlayerController::refreshSubscriptions()
{
    if (m_subscriptionsLoading) {
        return;
    }
    // Sidebar refresh only updates channel upload timestamps; account subscription import is on-demand.
    m_subscriptionsLoading = true;
    emit subscriptionsLoadingChanged(true);
    fetchChannelLatestTimestamps();
}

void PlayerController::syncAccountSubscriptions()
{
    if (m_subscriptionsLoading) {
        return;
    }
    if (!m_isSignedIn) {
        addLog("Cannot sync account subscriptions: not signed in.");
        return;
    }
    m_subscriptionsLoading = true;
    emit subscriptionsLoadingChanged(true);

    QNetworkRequest req(QUrl("https://www.youtube.com/feed/channels"));
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_subscriptionsLoading = false;
            emit subscriptionsLoadingChanged(false);
            addLog(QString("Subscriptions HTTP fallback (%1)").arg(reply->errorString()));
            emit subscriptionsFallbackRequested();
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());
        const QJsonObject initialData = extractJsonObject(html, "ytInitialData = ");
        const QVariantList channels = initialData.isEmpty() ? QVariantList{} : extractSubscribedChannels(initialData);
        if (channels.isEmpty()) {
            m_subscriptionsLoading = false;
            emit subscriptionsLoadingChanged(false);
            addLog("Subscriptions: 0 channels returned via HTTP (check imported YouTube cookies).");
            emit toastRequested(QStringLiteral("No subscriptions found via HTTP. Try re-importing browser cookies."), true);
            return;
        }
        mergeAndFinalizeAccountSubscriptions(channels, QStringLiteral("HTTP"));
    });
}

void PlayerController::parseSubscriptionsJson(const QString &jsonStr)
{
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (!doc.isObject()) {
        return;
    }
    const QVariantList channels = extractSubscribedChannels(doc.object());
    if (channels.isEmpty()) {
        m_subscriptionsLoading = false;
        emit subscriptionsLoadingChanged(false);
        return;
    }
    mergeAndFinalizeAccountSubscriptions(channels, QStringLiteral("WebEngine"));
}

void PlayerController::fetchChannelLatestTimestamps()
{
    if (m_allFollowedChannels.isEmpty()) {
        finalizeSubscribedChannels();
        return;
    }

    auto pending = std::make_shared<int>(m_allFollowedChannels.size());
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        const QString cid = m_allFollowedChannels[i].toMap().value("id").toString();
        if (cid.isEmpty()) {
            if (--(*pending) == 0) {
                finalizeSubscribedChannels();
            }
            continue;
        }
        QNetworkRequest req(QUrl(QString("https://www.youtube.com/feeds/videos.xml?channel_id=%1").arg(cid)));
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        req.setTransferTimeout(5000);
        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, cid, pending]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                const QString xml = QString::fromUtf8(reply->readAll());
                static const QRegularExpression entryPubRe("<entry>.*?<published>([^<]+)</published>",
                                                           QRegularExpression::DotMatchesEverythingOption);
                QDateTime latestDt;
                qint64 maxSecs = 0;
                auto it = entryPubRe.globalMatch(xml);
                while (it.hasNext()) {
                    const auto m = it.next();
                    const QDateTime dt = QDateTime::fromString(m.captured(1).trimmed(), Qt::ISODate);
                    if (dt.isValid() && dt.toSecsSinceEpoch() > maxSecs) {
                        maxSecs = dt.toSecsSinceEpoch();
                        latestDt = dt;
                    }
                }
                if (latestDt.isValid()) {
                    const QString label = formatAgeLabel(latestDt);
                    if (m_followedDb) {
                        m_followedDb->updateChannelTimestamp(cid, maxSecs, label);
                    }
                    for (int j = 0; j < m_allFollowedChannels.size(); ++j) {
                        QVariantMap ch = m_allFollowedChannels[j].toMap();
                        if (ch.value("id").toString() == cid) {
                            ch["lastPublishedSecs"] = maxSecs;
                            ch["lastPublishedLabel"] = label;
                            m_allFollowedChannels[j] = ch;
                            break;
                        }
                    }
                }
            }
            if (--(*pending) == 0) {
                finalizeSubscribedChannels();
            }
        });
    }
}

void PlayerController::finalizeSubscribedChannels()
{
    m_subscriptionsLoading = false;
    emit subscriptionsLoadingChanged(false);
    // Preserve user-defined manual sort order from DB (do NOT re-sort by lastPublishedSecs)
    rebuildFilteredFollowedChannels();

    if (m_selectedChannelId.isEmpty()) {
        selectChannel(allLatestChannelId());
    } else if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos();
    }
}

void PlayerController::syncVideoProgressFromAccount(const QString &videoId)
{
    if (!m_isSignedIn) {
        addLog(QStringLiteral("Cannot sync video progress from account: not signed in."));
        emit toastRequested(QStringLiteral("Sign in to YouTube to sync progress."), true);
        return;
    }
    const QString vid = videoId.trimmed();
    if (vid.isEmpty()) {
        return;
    }
    int remotePct = -1;
    int allIdx = -1;
    for (int i = 0; i < m_allChannelVideos.size(); ++i) {
        const QVariantMap vm = m_allChannelVideos[i].toMap();
        if (vm.value("videoId").toString() == vid) {
            remotePct = vm.value("remotePercentWatched").toInt();
            allIdx = i;
            break;
        }
    }
    if (allIdx < 0) {
        addLog(QString("Cannot sync progress for %1: video not found in current list.").arg(vid));
        emit toastRequested(QStringLiteral("Video not found in current list."), true);
        return;
    }
    if (remotePct <= 0) {
        addLog(QString("No account watch progress available for %1.").arg(vid));
        emit toastRequested(QStringLiteral("No saved progress found on YouTube account."), true);
        return;
    }

    QVariantMap vm = m_allChannelVideos[allIdx].toMap();
    vm["percentWatched"] = remotePct;
    m_allChannelVideos[allIdx] = vm;
    m_localProgressMap.insert(vid, remotePct);
    // Clear stale local timestamp so playback resumes from the synced percentage rather than an old second offset
    m_localProgressTimeMap.remove(vid);
    if (m_followedDb) {
        m_followedDb->saveVideoProgress(vid, 0.0, 0.0, remotePct);
    }

    for (int i = 0; i < m_channelVideos.size(); ++i) {
        QVariantMap cvm = m_channelVideos[i].toMap();
        if (cvm.value("videoId").toString() == vid) {
            cvm["percentWatched"] = remotePct;
            m_channelVideos[i] = cvm;
            break;
        }
    }
    emit channelVideosChanged();

    if (m_videoId == vid) {
        m_currentVideoWatchedPercent = remotePct;
        emit currentVideoWatchedPercentChanged(remotePct);
        if (m_duration > 1.0 && remotePct >= 1 && remotePct < 95) {
            seek((remotePct / 100.0) * m_duration);
        }
    }
    addLog(QString("Synced progress for %1 from YouTube account to local (%2%).").arg(vid).arg(remotePct));
    emit toastRequested(QString("Synced progress from YouTube (%1%)").arg(remotePct), false);
}

void PlayerController::applyChannelVideos(const QVariantList &allVideos, bool resetLimit)
{
    QVariantList enriched = allVideos;
    for (int i = 0; i < enriched.size(); ++i) {
        QVariantMap vm = enriched[i].toMap();
        const QString vid = vm.value("videoId").toString();
        // Keep YouTube's remote progress separately; always display local progress state
        vm["remotePercentWatched"] = vm.value("percentWatched").toInt();
        vm["percentWatched"] = m_localProgressMap.value(vid, 0);
        enriched[i] = vm;
    }
    m_allChannelVideos = enriched;
    if (resetLimit) {
        m_visibleVideoLimit = 30;
    }
    const int count = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
    m_channelVideos = m_allChannelVideos.mid(0, count);
    m_channelVideosLoading = false;
    emit channelVideosLoadingChanged(false);
    emit channelVideosChanged();
}

void PlayerController::loadMoreVideos()
{
    if (m_channelVideos.size() < m_allChannelVideos.size()) {
        m_visibleVideoLimit += 20;
        const int count = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
        m_channelVideos = m_allChannelVideos.mid(0, count);
        emit channelVideosChanged();
        return;
    }
    if (!m_channelContinuationToken.isEmpty() && !m_loadingMoreChannelVideos) {
        fetchNextChannelVideosPage();
    }
}

QString PlayerController::extractContinuationToken(const QJsonObject &data)
{
    QString token;
    std::function<void(const QJsonValue &)> walk = [&](const QJsonValue &node) {
        if (!token.isEmpty()) return;
        if (node.isObject()) {
            const QJsonObject obj = node.toObject();
            if (obj.contains("continuationItemRenderer") && obj.value("continuationItemRenderer").isObject()) {
                const QJsonObject cir = obj.value("continuationItemRenderer").toObject();
                const QString t = cir.value("continuationEndpoint").toObject()
                                      .value("continuationCommand").toObject()
                                      .value("token").toString().trimmed();
                if (!t.isEmpty()) {
                    token = t;
                    return;
                }
            }
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                walk(it.value());
                if (!token.isEmpty()) return;
            }
        } else if (node.isArray()) {
            for (const QJsonValue &v : node.toArray()) {
                walk(v);
                if (!token.isEmpty()) return;
            }
        }
    };
    walk(data);
    return token;
}

void PlayerController::fetchNextChannelVideosPage()
{
    if (m_channelContinuationToken.isEmpty() || m_loadingMoreChannelVideos) {
        return;
    }
    const QString chId = m_selectedChannelId;
    const QString token = m_channelContinuationToken;
    m_loadingMoreChannelVideos = true;
    m_channelVideosLoading = true;
    emit channelVideosLoadingChanged(true);

    QNetworkRequest req(QUrl("https://www.youtube.com/youtubei/v1/browse?prettyPrint=false"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    const QJsonObject body{
        {"context", QJsonObject{
            {"client", QJsonObject{
                {"clientName", "WEB"},
                {"clientVersion", "2.20240501.00.00"},
                {"hl", "en"},
                {"gl", "US"}
            }}
        }},
        {"continuation", token}
    };

    QNetworkReply *reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, chId]() {
        reply->deleteLater();
        m_loadingMoreChannelVideos = false;
        m_channelVideosLoading = false;
        emit channelVideosLoadingChanged(false);

        if (chId != m_selectedChannelId) {
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            addLog(QString("Load more channel videos failed: %1").arg(reply->errorString()));
            emit channelVideosChanged();
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            m_channelContinuationToken.clear();
            emit channelVideosChanged();
            return;
        }
        const QJsonObject data = doc.object();
        const QVariantList moreVids = extractChannelVideos(data);
        QSet<QString> existingIds;
        for (const QVariant &v : m_allChannelVideos) {
            existingIds.insert(v.toMap().value("videoId").toString());
        }
        int added = 0;
        for (const QVariant &v : moreVids) {
            const QString vid = v.toMap().value("videoId").toString();
            if (!vid.isEmpty() && !existingIds.contains(vid)) {
                existingIds.insert(vid);
                m_allChannelVideos.append(v);
                ++added;
            }
        }
        const QString nextToken = extractContinuationToken(data);
        m_channelContinuationToken = (added > 0 && nextToken != m_channelContinuationToken) ? nextToken : QString();
        m_visibleVideoLimit += 20;
        const int count = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
        m_channelVideos = m_allChannelVideos.mid(0, count);
        addLog(QString("Loaded %1 more videos for channel %2.").arg(added).arg(chId));
        emit channelVideosChanged();
    });
}

void PlayerController::fetchAllLatestVideos(bool highVolumeOnly)
{
    const QString targetPseudoId = highVolumeOnly ? highVolumeChannelId() : allLatestChannelId();
    // Filter by the active tag selection and split normal vs high-volume channels
    QVariantList targetChannels;
    for (const QVariant &v : m_followedChannels) {
        const QVariantMap ch = v.toMap();
        if (ch.value("isPseudo").toBool() || ch.value("excludeFromLatest").toBool()) {
            continue;
        }
        const bool isHv = ch.value("highVolume").toBool();
        if (highVolumeOnly ? isHv : !isHv) {
            targetChannels.append(ch);
        }
    }

    if (targetChannels.isEmpty()) {
        applyChannelVideos({}, true);
        return;
    }

    const quint64 gen = ++m_latestFetchGeneration;
    const QString requestTag = m_selectedTag;
    auto aggregated = std::make_shared<QVariantList>();
    auto seenIds = std::make_shared<QSet<QString>>();
    auto pending = std::make_shared<int>(targetChannels.size());
    auto failedCount = std::make_shared<int>(0);
    auto lastEmitMs = std::make_shared<qint64>(0);

    auto publishAggregated = [this, gen, requestTag, targetPseudoId, aggregated, pending, lastEmitMs](bool finalUpdate) {
        if (gen != m_latestFetchGeneration || m_selectedChannelId != targetPseudoId || m_selectedTag != requestTag) {
            return;
        }
        // Don't flash a single random channel before the rest of the feeds arrive.
        if (!finalUpdate) {
            return;
        }
        std::sort(aggregated->begin(), aggregated->end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value("publishedSecs").toLongLong() > b.toMap().value("publishedSecs").toLongLong();
        });
        applyChannelVideos(*aggregated, true);
        QStringList missingDurIds;
        const int limit = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
        for (int i = 0; i < limit; ++i) {
            const QVariantMap vm = m_allChannelVideos[i].toMap();
            if (vm.value("duration").toString().isEmpty()) {
                const QString vid = vm.value("videoId").toString();
                if (!vid.isEmpty()) missingDurIds.append(vid);
            }
        }
        if (!missingDurIds.isEmpty()) {
            fetchDurationsForVideos(missingDurIds);
        }
    };

    auto parseFeed = [aggregated, seenIds](const QByteArray &data, const QString &cid, const QString &chTitle) -> int {
        QXmlStreamReader xml(data);
        bool inEntry = false;
        int added = 0;
        QString vid, title, author, thumb;
        QDateTime pubDt;

        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                const QString name = xml.name().toString();
                if (name == "entry") {
                    inEntry = true;
                    vid.clear();
                    title.clear();
                    author = chTitle;
                    thumb.clear();
                    pubDt = QDateTime();
                } else if (inEntry) {
                    if (name == "videoId") {
                        vid = xml.readElementText().trimmed();
                    } else if (name == "title") {
                        title = xml.readElementText().trimmed();
                    } else if (name == "name") {
                        const QString a = xml.readElementText().trimmed();
                        if (!a.isEmpty()) author = a;
                    } else if (name == "published") {
                        pubDt = QDateTime::fromString(xml.readElementText().trimmed(), Qt::ISODate);
                    } else if (name == "thumbnail") {
                        const QString u = xml.attributes().value("url").toString().trimmed();
                        if (!u.isEmpty()) thumb = u;
                    }
                }
            } else if (xml.isEndElement() && xml.name() == QLatin1String("entry") && inEntry) {
                inEntry = false;
                if (!vid.isEmpty() && !title.isEmpty() && !seenIds->contains(vid)) {
                    seenIds->insert(vid);
                    if (thumb.isEmpty()) {
                        thumb = QString("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(vid);
                    }
                    const qint64 pubSecs = pubDt.isValid() ? pubDt.toSecsSinceEpoch() : 0;
                    const qint64 ageSecs = pubDt.isValid()
                        ? qMax<qint64>(0, pubDt.secsTo(QDateTime::currentDateTimeUtc()))
                        : std::numeric_limits<qint64>::max();
                    aggregated->append(QVariantMap{
                        {"videoId", vid},
                        {"title", title},
                        {"channelId", cid},
                        {"channelTitle", author},
                        {"thumbnail", thumb},
                        {"duration", ""},
                        {"published", formatAgeLabel(pubDt)},
                        {"publishedSecs", pubSecs},
                        {"views", ""},
                        {"percentWatched", 0},
                        {"ageSeconds", ageSecs},
                    });
                    ++added;
                }
            }
        }
        return added;
    };

    auto queue = std::make_shared<QVariantList>(targetChannels);
    auto inFlight = std::make_shared<int>(0);
    auto startNext = std::make_shared<std::function<void()>>();

    auto fetchOne = std::make_shared<std::function<void(const QString &, const QString &, int)>>();
    *fetchOne = [this, gen, pending, failedCount, parseFeed, publishAggregated, inFlight, startNext, fetchOne]
                (const QString &cid, const QString &chTitle, int attempt) {
        if (gen != m_latestFetchGeneration) {
            return;
        }
        if (cid.isEmpty()) {
            --(*inFlight);
            if (--(*pending) == 0) publishAggregated(true);
            else (*startNext)();
            return;
        }

        QNetworkRequest req(QUrl(QString("https://www.youtube.com/feeds/videos.xml?channel_id=%1").arg(cid)));
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"));
        req.setRawHeader("Accept", "application/atom+xml,application/xml;q=0.9,*/*;q=0.8");
        req.setTransferTimeout(10000);

        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this,
                [this, reply, cid, chTitle, attempt, gen, pending, failedCount, parseFeed, publishAggregated, inFlight, startNext, fetchOne]() {
            const auto err = reply->error();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray body = (err == QNetworkReply::NoError) ? reply->readAll() : QByteArray();
            reply->deleteLater();

            if (gen != m_latestFetchGeneration) {
                return;
            }

            if (err == QNetworkReply::NoError && !body.isEmpty()) {
                if (parseFeed(body, cid, chTitle) > 0) {
                    publishAggregated(false);
                }
            } else if (attempt < 1 && (status == 0 || status == 429 || status >= 500 || err == QNetworkReply::TimeoutError)) {
                // Retry once on transient network/rate-limit error with short backoff
                QTimer::singleShot(450, this, [this, gen, cid, chTitle, attempt, fetchOne]() {
                    if (gen == m_latestFetchGeneration) {
                        (*fetchOne)(cid, chTitle, attempt + 1);
                    }
                });
                return;
            } else {
                ++(*failedCount);
                addLog(QString("Latest RSS failed for %1 (HTTP %2): %3").arg(chTitle).arg(status).arg(reply->errorString()));
            }

            --(*inFlight);
            if (--(*pending) == 0) {
                publishAggregated(true);
            } else {
                (*startNext)();
            }
        });
    };

    // Throttle concurrency to 5 simultaneous RSS requests to avoid YouTube rate-limiting
    constexpr int kMaxConcurrent = 5;
    *startNext = [this, gen, queue, inFlight, pending, publishAggregated, fetchOne]() {
        if (gen != m_latestFetchGeneration) {
            return;
        }
        while (*inFlight < kMaxConcurrent && !queue->isEmpty()) {
            const QVariantMap ch = queue->takeFirst().toMap();
            ++(*inFlight);
            (*fetchOne)(ch.value("id").toString(), ch.value("title").toString(), 0);
        }
        if (queue->isEmpty() && *inFlight == 0 && *pending > 0) {
            *pending = 0;
            publishAggregated(true);
        }
    };
    (*startNext)();
}

void PlayerController::fetchDurationsForVideos(const QStringList &videoIds)
{
    if (!m_nam || videoIds.isEmpty()) {
        return;
    }
    for (const QString &vid : videoIds) {
        QNetworkRequest req(QUrl(QStringLiteral("https://www.youtube.com/youtubei/v1/player?prettyPrint=false")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
        req.setTransferTimeout(8000);

        const QJsonObject body{
            {"videoId", vid},
            {"context", QJsonObject{
                {"client", QJsonObject{
                    {"clientName", "WEB"},
                    {"clientVersion", "2.20241001.00.00"},
                    {"hl", "en"},
                    {"gl", "US"}
                }}
            }}
        };

        QNetworkReply *reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply, vid]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                return;
            }
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            if (!doc.isObject()) {
                return;
            }
            const QString lenStr = doc.object().value("videoDetails").toObject().value("lengthSeconds").toString();
            bool ok = false;
            const double secs = lenStr.toDouble(&ok);
            if (!ok || secs <= 0) {
                return;
            }
            const QString durText = formatTimestamp(secs);
            bool changed = false;
            for (int i = 0; i < m_allChannelVideos.size(); ++i) {
                QVariantMap vm = m_allChannelVideos[i].toMap();
                if (vm.value("videoId").toString() == vid) {
                    if (vm.value("duration").toString() != durText) {
                        vm["duration"] = durText;
                        m_allChannelVideos[i] = vm;
                    }
                    break;
                }
            }
            for (int i = 0; i < m_channelVideos.size(); ++i) {
                QVariantMap vm = m_channelVideos[i].toMap();
                if (vm.value("videoId").toString() == vid) {
                    if (vm.value("duration").toString() != durText) {
                        vm["duration"] = durText;
                        m_channelVideos[i] = vm;
                        changed = true;
                    }
                    break;
                }
            }
            if (changed) {
                if (!m_durationEmitTimer) {
                    m_durationEmitTimer = new QTimer(this);
                    m_durationEmitTimer->setSingleShot(true);
                    m_durationEmitTimer->setInterval(250);
                    connect(m_durationEmitTimer, &QTimer::timeout, this, &PlayerController::channelVideosChanged);
                }
                if (!m_durationEmitTimer->isActive()) {
                    m_durationEmitTimer->start();
                }
            }
        });
    }
}

void PlayerController::refreshCurrentChannelVideos()
{
    if (!m_selectedChannelId.isEmpty()) {
        selectChannel(m_selectedChannelId);
    }
}

void PlayerController::parseChannelVideosJson(const QString &channelId, const QString &jsonStr)
{
    if (channelId != m_selectedChannelId) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    m_channelContinuationToken = extractContinuationToken(obj);
    applyChannelVideos(extractChannelVideos(obj), true);
}

void PlayerController::selectChannel(const QString &channelId)
{
    if (channelId.isEmpty()) {
        return;
    }

    if (videoSearchActive()) {
        clearVideoSearch();
    }

    if (m_selectedChannelId != channelId) {
        m_selectedChannelId = channelId;
        emit selectedChannelIdChanged(channelId);
    }
    saveLastChannelId(channelId);

    m_allChannelVideos.clear();
    m_channelVideos.clear();
    m_channelContinuationToken.clear();
    m_loadingMoreChannelVideos = false;
    m_visibleVideoLimit = 30;
    emit channelVideosChanged();
    m_channelVideosLoading = true;
    emit channelVideosLoadingChanged(true);

    if (channelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
        return;
    }
    if (channelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
        return;
    }
    if (channelId == favoritesChannelId()) {
        applyChannelVideos(m_followedDb ? m_followedDb->loadFavoriteVideos() : QVariantList{}, true);
        return;
    }
    if (channelId == historyChannelId()) {
        applyChannelVideos(m_followedDb ? m_followedDb->loadVideoHistory() : QVariantList{}, true);
        return;
    }
    if (channelId == searchChannelId()) {
        m_channelVideosLoading = false;
        emit channelVideosLoadingChanged(false);
        return;
    }

    QString channelUrl;
    for (const QVariant &v : m_allFollowedChannels) {
        const QVariantMap ch = v.toMap();
        if (ch.value("id").toString() == channelId) {
            channelUrl = ch.value("url").toString();
            break;
        }
    }
    if (channelUrl.startsWith("https://www.youtube.com")) {
        channelUrl = channelUrl.mid(QStringLiteral("https://www.youtube.com").size());
    }
    const int qIdx = channelUrl.indexOf('?');
    if (qIdx != -1) {
        channelUrl = channelUrl.left(qIdx);
    }
    if (channelUrl.isEmpty()) {
        channelUrl = QString("/channel/%1").arg(channelId);
    }
    if (!channelUrl.endsWith("/videos")) {
        if (channelUrl.endsWith('/')) {
            channelUrl.chop(1);
        }
        channelUrl.append("/videos");
    }

    const QString fullUrl = QString("https://www.youtube.com%1").arg(channelUrl);

    QNetworkRequest req((QUrl(fullUrl)));
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, channelId, fullUrl]() {
        reply->deleteLater();
        if (channelId != m_selectedChannelId) {
            return;
        }

        if (reply->error() != QNetworkReply::NoError) {
            addLog(QString("Channel videos HTTP error (%1)").arg(reply->errorString()));
            m_channelVideosLoading = false;
            emit channelVideosLoadingChanged(false);
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());
        const QJsonObject initialData = extractJsonObject(html, "ytInitialData = ");
        if (initialData.isEmpty()) {
            addLog("Channel videos: ytInitialData missing in HTTP response.");
            m_channelVideosLoading = false;
            emit channelVideosLoadingChanged(false);
            return;
        }
        const QVariantList vids = extractChannelVideos(initialData);
        if (vids.isEmpty()) {
            addLog("Channel videos: 0 videos in HTTP response.");
            m_channelVideosLoading = false;
            emit channelVideosLoadingChanged(false);
            return;
        }
        m_channelContinuationToken = extractContinuationToken(initialData);
        applyChannelVideos(vids, true);
    });
}

QVariantList PlayerController::extractSubscribedChannels(const QJsonObject &data)
{
    QVariantList channels;
    QSet<QString> seen;
    static const QStringList rendererKeys = {
        "channelRenderer", "gridChannelRenderer", "compactChannelRenderer", "channelListItemRenderer"
    };

    std::function<void(const QJsonValue &)> walk = [&](const QJsonValue &node) {
        if (node.isObject()) {
            const QJsonObject obj = node.toObject();
            for (const QString &rk : rendererKeys) {
                if (obj.contains(rk) && obj.value(rk).isObject()) {
                    const QJsonObject ch = obj.value(rk).toObject();
                    QString id = ch.value("channelId").toString();
                    if (id.isEmpty()) {
                        id = ch.value("navigationEndpoint").toObject()
                                 .value("browseEndpoint").toObject()
                                 .value("browseId").toString();
                    }
                    QString title = extractJsonText(ch.value("title"));
                    if (title.isEmpty()) {
                        title = ch.value("title").toString();
                    }
                    const QString subs = extractJsonText(ch.value("subscriberCountText"));
                    const QString navUrl = ch.value("navigationEndpoint").toObject()
                                               .value("commandMetadata").toObject()
                                               .value("webCommandMetadata").toObject()
                                               .value("url").toString();
                    QString avatar;
                    const QJsonArray thumbs = ch.value("thumbnail").toObject().value("thumbnails").toArray();
                    if (!thumbs.isEmpty()) {
                        avatar = thumbs.last().toObject().value("url").toString();
                        if (avatar.startsWith("//")) {
                            avatar.prepend("https:");
                        }
                    }
                    if (!id.isEmpty() && !title.isEmpty() && !seen.contains(id)) {
                        seen.insert(id);
                        channels.append(QVariantMap{
                            {"id", id},
                            {"title", title},
                            {"url", navUrl},
                            {"avatar", avatar},
                            {"subscribers", subs},
                        });
                    }
                }
            }
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                walk(it.value());
            }
        } else if (node.isArray()) {
            for (const QJsonValue &v : node.toArray()) {
                walk(v);
            }
        }
    };
    walk(data);
    return channels;
}

QVariantList PlayerController::extractChannelVideos(const QJsonObject &data)
{
    QVariantList videos;
    QSet<QString> seen;
    static const QStringList rendererKeys = {
        "videoRenderer", "gridVideoRenderer", "compactVideoRenderer"
    };

    std::function<void(const QJsonValue &)> walk = [&](const QJsonValue &node) {
        if (node.isObject()) {
            const QJsonObject obj = node.toObject();
            for (const QString &rk : rendererKeys) {
                if (obj.contains(rk) && obj.value(rk).isObject()) {
                    const QJsonObject vr = obj.value(rk).toObject();
                    const QString vid = vr.value("videoId").toString();
                    const QString title = extractJsonText(vr.value("title"));
                    QString dur = extractJsonText(vr.value("lengthText"));
                    const QString pub = extractJsonText(vr.value("publishedTimeText"));
                    const QString views = extractJsonText(vr.value("viewCountText"));
                    int percentWatched = 0;
                    const QJsonArray overlays = vr.value("thumbnailOverlays").toArray();
                    for (const QJsonValue &ov : overlays) {
                        const QJsonObject ovObj = ov.toObject();
                        if (ovObj.contains("thumbnailOverlayResumePlaybackRenderer")) {
                            percentWatched = qMax(percentWatched, ovObj.value("thumbnailOverlayResumePlaybackRenderer").toObject().value("percentDurationWatched").toInt());
                        } else if (ovObj.contains("thumbnailOverlayPlaybackStatusRenderer")) {
                            const QString st = extractJsonText(ovObj.value("thumbnailOverlayPlaybackStatusRenderer").toObject().value("text"));
                            if (st.contains("WATCHED", Qt::CaseInsensitive)) {
                                percentWatched = 100;
                            }
                        } else if (dur.isEmpty() && ovObj.contains("thumbnailOverlayTimeStatusRenderer")) {
                            dur = extractJsonText(ovObj.value("thumbnailOverlayTimeStatusRenderer").toObject().value("text"));
                        }
                    }
                    QString thumb;
                    const QJsonArray thumbs = vr.value("thumbnail").toObject().value("thumbnails").toArray();
                    if (!thumbs.isEmpty()) {
                        thumb = thumbs.last().toObject().value("url").toString();
                        if (thumb.startsWith("//")) {
                            thumb.prepend("https:");
                        }
                    }
                    if (!vid.isEmpty() && !title.isEmpty() && !seen.contains(vid)) {
                        seen.insert(vid);
                        qint64 ageSec = std::numeric_limits<qint64>::max();
                        const QString displayDate = formatPublishedDate(pub, ageSec);
                        videos.append(QVariantMap{
                            {"videoId", vid},
                            {"title", title},
                            {"thumbnail", thumb},
                            {"duration", dur},
                            {"published", displayDate},
                            {"views", views},
                            {"percentWatched", percentWatched},
                            {"ageSeconds", ageSec},
                        });
                    }
                }
            }
            if (obj.contains("lockupViewModel") && obj.value("lockupViewModel").isObject()) {
                const QJsonObject lv = obj.value("lockupViewModel").toObject();
                const QString vid = lv.value("contentId").toString();
                const QString ctype = lv.value("contentType").toString();
                if (!vid.isEmpty() && (ctype.isEmpty() || ctype.contains("VIDEO")) && !seen.contains(vid)) {
                    const QJsonObject meta = lv.value("metadata").toObject().value("lockupMetadataViewModel").toObject();
                    const QString title = meta.value("title").toObject().value("content").toString();
                    QString views;
                    QString pub;
                    const QJsonArray rows = meta.value("metadata").toObject()
                                                .value("contentMetadataViewModel").toObject()
                                                .value("metadataRows").toArray();
                    for (const QJsonValue &rowVal : rows) {
                        const QJsonArray parts = rowVal.toObject().value("metadataParts").toArray();
                        for (const QJsonValue &partVal : parts) {
                            const QString txt = partVal.toObject().value("text").toObject().value("content").toString().trimmed();
                            if (txt.isEmpty()) continue;
                            if (txt.contains("ago", Qt::CaseInsensitive) || txt.contains("just now", Qt::CaseInsensitive)) {
                                pub = txt;
                            } else if (txt.contains("view", Qt::CaseInsensitive)) {
                                views = txt;
                            }
                        }
                    }
                    QString dur;
                    int percentWatched = 0;
                    const QJsonValue thumbModel = lv.value("contentImage").toObject().value("thumbnailViewModel");
                    std::function<void(const QJsonValue &)> walkThumb = [&](const QJsonValue &n) {
                        if (n.isObject()) {
                            const QJsonObject o = n.toObject();
                            if (dur.isEmpty() && o.contains("thumbnailBadgeViewModel")) {
                                const QString txt = o.value("thumbnailBadgeViewModel").toObject().value("text").toString().trimmed();
                                static const QRegularExpression durRe("^\\d+(?::\\d{2})+$");
                                if (durRe.match(txt).hasMatch() || txt.compare("LIVE", Qt::CaseInsensitive) == 0) {
                                    dur = txt;
                                }
                            }
                            if (dur.isEmpty() && o.contains("thumbnailOverlayTimeStatusRenderer")) {
                                const QString txt = extractJsonText(o.value("thumbnailOverlayTimeStatusRenderer").toObject().value("text"));
                                if (!txt.isEmpty()) dur = txt;
                            }
                            if (o.contains("thumbnailOverlayProgressBarViewModel")) {
                                const QJsonObject pb = o.value("thumbnailOverlayProgressBarViewModel").toObject();
                                int pct = pb.value("startPercent").toInt();
                                if (pct <= 0) pct = pb.value("progressPercent").toInt();
                                if (pct <= 0) pct = pb.value("percentage").toInt();
                                if (pct <= 0) pct = pb.value("percentDurationWatched").toInt();
                                percentWatched = qMax(percentWatched, pct);
                            }
                            for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
                                walkThumb(it.value());
                            }
                        } else if (n.isArray()) {
                            for (const QJsonValue &item : n.toArray()) {
                                walkThumb(item);
                            }
                        }
                    };
                    walkThumb(thumbModel);
                    if (dur.isEmpty()) {
                        // Fallback: parse duration from accessibility label if present
                        const QString acc = lv.value("contentImage").toObject()
                                                .value("thumbnailViewModel").toObject()
                                                .value("image").toObject()
                                                .value("accessibilityLabel").toString();
                        static const QRegularExpression accDurRe("(\\d+(?::\\d{2})+)");
                        if (const auto am = accDurRe.match(acc); am.hasMatch()) {
                            dur = am.captured(1);
                        }
                    }
                    QString thumb;
                    const QJsonArray sources = lv.value("contentImage").toObject()
                                                   .value("thumbnailViewModel").toObject()
                                                   .value("image").toObject()
                                                   .value("sources").toArray();
                    if (!sources.isEmpty()) {
                        thumb = sources.last().toObject().value("url").toString();
                        if (thumb.startsWith("//")) {
                            thumb.prepend("https:");
                        }
                    }
                    if (!title.isEmpty()) {
                        seen.insert(vid);
                        qint64 ageSec = std::numeric_limits<qint64>::max();
                        const QString displayDate = formatPublishedDate(pub, ageSec);
                        videos.append(QVariantMap{
                            {"videoId", vid},
                            {"title", title},
                            {"thumbnail", thumb},
                            {"duration", dur},
                            {"published", displayDate},
                            {"views", views},
                            {"percentWatched", percentWatched},
                            {"ageSeconds", ageSec},
                        });
                    }
                }
            }
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                walk(it.value());
            }
        } else if (node.isArray()) {
            for (const QJsonValue &v : node.toArray()) {
                walk(v);
            }
        }
    };
    walk(data);
    std::stable_sort(videos.begin(), videos.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("ageSeconds").toLongLong() < b.toMap().value("ageSeconds").toLongLong();
    });
    return videos;
}

void PlayerController::fetchVideoMetadata(const QString &videoId)
{
    QUrl url(QString("https://www.youtube.com/watch?v=%1").arg(QString::fromUtf8(QUrl::toPercentEncoding(videoId))));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    req.setTransferTimeout(8000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, videoId]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || videoId != m_videoId) {
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());

        QString title;
        QString description;
        const QJsonObject playerResp = extractJsonObject(html, "ytInitialPlayerResponse = ");
        if (!playerResp.isEmpty()) {
            const QJsonObject details = playerResp.value("videoDetails").toObject();
            title = details.value("title").toString();
            description = details.value("shortDescription").toString();
        }
        if (!title.isEmpty() && videoId == m_videoId) {
            m_videoTitle = title;
            emit videoTitleChanged(m_videoTitle);
        }

        QVariantList chapters;
        const QJsonObject initialData = extractJsonObject(html, "ytInitialData = ");
        if (!initialData.isEmpty()) {
            chapters = extractChaptersFromData(initialData);
        }
        if (chapters.isEmpty() && !description.isEmpty()) {
            chapters = extractChaptersFromDescription(description);
        }
        if (!chapters.isEmpty() && videoId == m_videoId) {
            m_chapters = chapters;
            emit chaptersChanged();
            addLog(QString("Loaded %1 chapters for %2").arg(chapters.size()).arg(videoId));
        }
    });
}

QJsonObject PlayerController::extractJsonObject(const QString &html, const QString &marker)
{
    const int idx = html.indexOf(marker);
    if (idx == -1) {
        return {};
    }
    const int start = html.indexOf('{', idx + marker.size());
    if (start == -1) {
        return {};
    }

    // Brace-matching scan (respecting JSON string literals) to isolate the top-level object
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
    const QJsonDocument doc = QJsonDocument::fromJson(html.mid(start, end - start + 1).toUtf8());
    return doc.isObject() ? doc.object() : QJsonObject{};
}

QVariantList PlayerController::extractChaptersFromData(const QJsonObject &data)
{
    QVariantList chapters;
    QSet<double> seenTimes;
    walkForChapters(data, seenTimes, chapters, &PlayerController::parseTimestamp, &PlayerController::formatTimestamp);
    std::sort(chapters.begin(), chapters.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("startTime").toDouble() < b.toMap().value("startTime").toDouble();
    });
    return chapters;
}

QVariantList PlayerController::extractChaptersFromDescription(const QString &description)
{
    static const QRegularExpression lineRe("^\\s*(?:\\[?\\(?(\\d{1,2}(?::\\d{2}){1,2})\\)?\\]?)\\s*(?:[-–—:|]\\s*)?(.+?)\\s*$");
    QVariantList chapters;
    QSet<double> seenTimes;
    const QStringList lines = description.split('\n');
    for (const QString &line : lines) {
        const auto m = lineRe.match(line);
        if (!m.hasMatch()) {
            continue;
        }
        bool ok = false;
        const double sec = parseTimestamp(m.captured(1), &ok);
        QString title = m.captured(2).trimmed();
        while (!title.isEmpty() && QStringLiteral(" -–—:|").contains(title.front())) {
            title.remove(0, 1);
        }
        while (!title.isEmpty() && QStringLiteral(" -–—:|").contains(title.back())) {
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
    std::sort(chapters.begin(), chapters.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("startTime").toDouble() < b.toMap().value("startTime").toDouble();
    });
    if (chapters.size() >= 2 && chapters.first().toMap().value("startTime").toDouble() <= 10.0) {
        return chapters;
    }
    return {};
}

double PlayerController::parseTimestamp(const QString &tsStr, bool *ok)
{
    if (ok) *ok = false;
    const QStringList parts = tsStr.trimmed().split(':');
    if (parts.size() != 2 && parts.size() != 3) {
        return 0.0;
    }
    QList<int> nums;
    for (const QString &p : parts) {
        bool partOk = false;
        const int v = p.toInt(&partOk);
        if (!partOk) {
            return 0.0;
        }
        nums.append(v);
    }
    if (ok) *ok = true;
    if (nums.size() == 2) {
        return nums[0] * 60.0 + nums[1];
    }
    return nums[0] * 3600.0 + nums[1] * 60.0 + nums[2];
}

QString PlayerController::formatTimestamp(double seconds)
{
    const int total = qMax(0, qFloor(seconds));
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0) {
        return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    }
    return QString("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}
