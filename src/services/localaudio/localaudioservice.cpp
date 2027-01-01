#include "localaudioservice.h"
#include "../../core/debuglog.h"
#include "../youtube/followedchannelsdb.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QtMath>
#include <algorithm>

#ifdef HAVE_TAGLIB
    #include <attachedpictureframe.h>
    #include <fileref.h>
    #include <flacfile.h>
    #include <flacpicture.h>
    #include <id3v2tag.h>
    #include <mp4coverart.h>
    #include <mp4file.h>
    #include <mp4tag.h>
    #include <mpegfile.h>
    #include <oggfile.h>
    #include <opusfile.h>
    #include <tag.h>
    #include <vorbisfile.h>
    #include <xiphcomment.h>
#endif

#ifdef HAVE_LIBMPV
    #include <clocale>
namespace {
void onLaMpvWakeup(void* ctx) {
    auto* svc = static_cast<LocalAudioService*>(ctx);
    QMetaObject::invokeMethod(svc, "onMpvEvents", Qt::QueuedConnection);
}
} // namespace
#endif

namespace {
constexpr const char* kLocalAudioDirKey = "local_audio_dir";
constexpr const char* kLocalAudioDirsKey = "local_audio_dirs";
constexpr const char* kAllPseudo = "All";

QString cleanString(const QString& s) {
    QString out = s.trimmed();
    out.replace(QLatin1Char('_'), QLatin1Char(' '));
    static const QRegularExpression multiSpace(QStringLiteral("\\s+"));
    out.replace(multiSpace, QStringLiteral(" "));
    return out.trimmed();
}

QString toLocalUrl(const QString& path) {
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString();
}
} // namespace

LocalAudioService::LocalAudioService(QObject* parent)
    : ServiceInterface(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_trackModel(new TrackListModel(this))
    , m_queueModel(new TrackListModel(this)) {
    const QString cacheBase = QStandardPaths::writableLocation(
        QStandardPaths::CacheLocation);
    m_artCacheDir = QDir(cacheBase).filePath(QStringLiteral("local_art"));
    QDir().mkpath(m_artCacheDir);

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
        mpv_set_option_string(m_mpv, "pause", "yes");
        double vol = static_cast<double>(m_volume);
        mpv_set_option(m_mpv, "volume", MPV_FORMAT_DOUBLE, &vol);
        mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
        mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
        mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
        mpv_set_wakeup_callback(m_mpv, onLaMpvWakeup, this);
        if (mpv_initialize(m_mpv) < 0) {
            mpv_terminate_destroy(m_mpv);
            m_mpv = nullptr;
        }
    }
#endif
}

LocalAudioService::~LocalAudioService() {
    saveCurrentTrackProgress(true);
    if (m_artFetchTimer != nullptr) {
        m_artFetchTimer->stop();
    }
    m_cancelScan.store(true);
    if (m_scanThread != nullptr) {
        m_scanThread->wait();
        delete m_scanThread;
        m_scanThread = nullptr;
    }
    if (m_optimizeThread != nullptr) {
        m_optimizeThread->wait();
        delete m_optimizeThread;
        m_optimizeThread = nullptr;
    }
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

void LocalAudioService::setDatabase(FollowedChannelsDb* db) {
    m_db = db;
    loadFromDb();
}

void LocalAudioService::setConfigStore(ConfigGetter getter,
                                       ConfigSetter setter) {
    m_getConfig = std::move(getter);
    m_setConfig = std::move(setter);
    m_savedDirectories.clear();
    if (m_getConfig) {
        const QString rawArr = m_getConfig(
                                   QString::fromLatin1(kLocalAudioDirsKey),
                                   QString())
                                   .trimmed();
        if (!rawArr.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(rawArr.toUtf8());
            if (doc.isArray()) {
                for (const QJsonValue& v : doc.array()) {
                    const QString d = v.toString().trimmed();
                    if (!d.isEmpty() && !m_savedDirectories.contains(d)) {
                        m_savedDirectories.append(d);
                    }
                }
            }
        }
        const QString legacy = m_getConfig(
                                   QString::fromLatin1(kLocalAudioDirKey),
                                   QString())
                                   .trimmed();
        if (!legacy.isEmpty() && !m_savedDirectories.contains(legacy)) {
            m_savedDirectories.append(legacy);
            saveDirectories();
        }
        m_rootDirectory = m_savedDirectories.isEmpty()
            ? QString()
            : m_savedDirectories.first();
    }
    loadFromDb();
}

void LocalAudioService::saveDirectories() const {
    if (!m_setConfig) {
        return;
    }
    QJsonArray arr;
    for (const QString& d : m_savedDirectories) {
        arr.append(d);
    }
    m_setConfig(
        QString::fromLatin1(kLocalAudioDirsKey),
        QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    if (m_db != nullptr) {
        m_db->deleteConfigKey(QString::fromLatin1(kLocalAudioDirKey));
    }
}

QVariantMap LocalAudioService::diagnostics() const {
    return {
        {"rootDirectory", m_rootDirectory},
        {"trackCount", m_allTracks.size()},
        {"artistCount", qMax(0, m_artists.size() - 1)},
        {"albumCount", qMax(0, m_albums.size() - 1)},
        {"isPlaying", m_isPlaying},
        {"currentTrack", m_currentTrackTitle},
    };
}

bool LocalAudioService::isSupportedAudioExtension(const QString& ext) {
    static const QSet<QString> kExts = {QStringLiteral("mp3"),
                                        QStringLiteral("flac"),
                                        QStringLiteral("ogg"),
                                        QStringLiteral("opus"),
                                        QStringLiteral("m4a"),
                                        QStringLiteral("mp4"),
                                        QStringLiteral("aac"),
                                        QStringLiteral("wav"),
                                        QStringLiteral("wma"),
                                        QStringLiteral("ape"),
                                        QStringLiteral("wv"),
                                        QStringLiteral("mka"),
                                        QStringLiteral("aiff"),
                                        QStringLiteral("aif")};
    return kExts.contains(ext.toLower());
}

void LocalAudioService::loadFromDb() {
    m_allTracks.clear();
    m_trackIndexByPath.clear();
    if (m_db != nullptr) {
        QVariantList rows = m_db->loadLocalAudioTracks();
        for (int i = 0; i < rows.size(); ++i) {
            QVariantMap m = rows[i].toMap();
            const QString fp = m.value(QStringLiteral("filePath")).toString();
            const QString ap = m.value(QStringLiteral("artPath")).toString();
            m.insert(QStringLiteral("artUrl"), toLocalUrl(ap));
            m.insert(QStringLiteral("format"), formatFromPath(fp));
            rows[i] = m;
            if (!fp.isEmpty()) {
                m_trackIndexByPath.insert(fp, i);
            }
        }
        m_allTracks = rows;
    }
    reloadPlaylists();
    reloadFavorites();
    reloadPlayQueue();
    recomputeMostPlayedCount();
    restoreSelectionState();
    rebuildArtists();
    rebuildAlbums();
    rebuildGenres();
    rebuildTracks();
    emit libraryChanged();
    emit playStatsChanged();
    emit diagnosticsChanged();
}

void LocalAudioService::saveSelectionState() const {
    if (!m_setConfig)
        return;
    m_setConfig(QStringLiteral("local_audio_view_mode"), m_viewMode);
    m_setConfig(QStringLiteral("local_audio_selected_playlist_id"),
                QString::number(m_selectedPlaylistId));
    m_setConfig(QStringLiteral("local_audio_selected_artist"),
                m_selectedArtist);
    m_setConfig(QStringLiteral("local_audio_selected_album"), m_selectedAlbum);
    m_setConfig(QStringLiteral("local_audio_selected_broad_genre"),
                m_selectedBroadGenre);
    m_setConfig(QStringLiteral("local_audio_selected_narrow_genre"),
                m_selectedNarrowGenre);
}

void LocalAudioService::restoreSelectionState() {
    if (m_selectionRestored || !m_getConfig || m_allTracks.isEmpty())
        return;
    m_selectionRestored = true;

    const QString savedMode = m_getConfig(QStringLiteral("local_audio_view_"
                                                         "mode"),
                                          QStringLiteral("library"))
                                  .trimmed()
                                  .toLower();
    const int savedPid = m_getConfig(QStringLiteral("local_audio_selected_"
                                                    "playlist_id"),
                                     QStringLiteral("-1"))
                             .toInt();
    const QString savedArtist = m_getConfig(QStringLiteral("local_audio_"
                                                           "selected_artist"),
                                            QString::fromLatin1(kAllPseudo))
                                    .trimmed();
    const QString savedAlbum = m_getConfig(QStringLiteral("local_audio_"
                                                          "selected_album"),
                                           QString::fromLatin1(kAllPseudo))
                                   .trimmed();
    const QString savedBroad = m_getConfig(QStringLiteral("local_audio_"
                                                          "selected_broad_"
                                                          "genre"),
                                           QString::fromLatin1(kAllPseudo))
                                   .trimmed();
    const QString savedNarrow = m_getConfig(QStringLiteral("local_audio_"
                                                           "selected_narrow_"
                                                           "genre"),
                                            QString::fromLatin1(kAllPseudo))
                                    .trimmed();

    m_selectedArtist = savedArtist.isEmpty() ? QString::fromLatin1(kAllPseudo)
                                             : savedArtist;
    m_selectedAlbum = savedAlbum.isEmpty() ? QString::fromLatin1(kAllPseudo)
                                           : savedAlbum;
    m_selectedBroadGenre = savedBroad.isEmpty()
        ? QString::fromLatin1(kAllPseudo)
        : savedBroad;
    m_selectedNarrowGenre = savedNarrow.isEmpty()
        ? QString::fromLatin1(kAllPseudo)
        : savedNarrow;

    if (savedMode == QLatin1String("playlist") && savedPid > 0) {
        bool exists = false;
        for (const QVariant& v : m_playlists) {
            if (v.toMap().value(QStringLiteral("id")).toInt() == savedPid) {
                exists = true;
                break;
            }
        }
        if (exists) {
            m_viewMode = QStringLiteral("playlist");
            m_selectedPlaylistId = savedPid;
            if (m_db != nullptr) {
                m_activePlaylistPaths = m_db->loadLocalAudioPlaylistPaths(
                    savedPid);
            }
        } else {
            m_viewMode = QStringLiteral("library");
            m_selectedPlaylistId = -1;
        }
    } else if (savedMode == QLatin1String("library")
               || savedMode == QLatin1String("genres")
               || savedMode == QLatin1String("mostplayed")
               || savedMode == QLatin1String("favorites")
               || savedMode == QLatin1String("queue")
               || savedMode == QLatin1String("cleanup")) {
        m_viewMode = savedMode;
        m_selectedPlaylistId = -1;
    } else {
        m_viewMode = QStringLiteral("library");
        m_selectedPlaylistId = -1;
    }
    emit viewModeChanged();
    emit selectionChanged();
}

void LocalAudioService::reloadAfterImport() {
    m_savedDirectories.clear();
    if (m_getConfig) {
        const QString rawArr = m_getConfig(
                                   QString::fromLatin1(kLocalAudioDirsKey),
                                   QString())
                                   .trimmed();
        if (!rawArr.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(rawArr.toUtf8());
            if (doc.isArray()) {
                for (const QJsonValue& v : doc.array()) {
                    const QString d = v.toString().trimmed();
                    if (!d.isEmpty() && !m_savedDirectories.contains(d)) {
                        m_savedDirectories.append(d);
                    }
                }
            }
        }
        m_rootDirectory = m_savedDirectories.isEmpty()
            ? QString()
            : m_savedDirectories.first();
    }
    loadFromDb();
}

void LocalAudioService::addDirectory(const QString& dirPathOrUrl) {
    scanDirectory(dirPathOrUrl);
}

void LocalAudioService::removeDirectory(const QString& dirPath) {
    const QString clean = dirPath.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    m_savedDirectories.removeAll(clean);
    m_rootDirectory = m_savedDirectories.isEmpty() ? QString()
                                                   : m_savedDirectories.first();
    saveDirectories();
    if (m_db != nullptr) {
        m_db->clearLocalAudioTracks(clean);
    }
    loadFromDb();
    updateStatusMessage(
        QString("Removed directory %1.").arg(QFileInfo(clean).fileName()));
}

void LocalAudioService::rescanDirectory(const QString& dirPath) {
    scanDirectory(dirPath);
}

void LocalAudioService::rescanAllDirectories() {
    if (m_savedDirectories.isEmpty()) {
        return;
    }
    const QStringList dirs = m_savedDirectories;
    for (const QString& d : dirs) {
        scanDirectory(d);
    }
}

void LocalAudioService::clearAllTracks() {
    m_cancelScan.store(true);
    m_scanQueue.clear();
    if (!m_scanning) {
        m_scanCurrentDir.clear();
        m_scanCurrentFile.clear();
        m_scanProgressCurrent = 0;
        m_scanProgressTotal = 0;
        emit scanProgressChanged();
    }
    emit scanningChanged(m_scanning);

    stop();
    m_currentTrackPath.clear();
    m_currentTrackTitle.clear();
    m_currentTrackArtist.clear();
    m_currentTrackAlbum.clear();
    m_currentTrackArtUrl.clear();
    m_duration = 0.0;
    m_currentTime = 0.0;
    emit currentTrackChanged();
    emit playbackProgressChanged();

    m_savedDirectories.clear();
    m_rootDirectory.clear();
    m_selectedArtist = QString::fromLatin1(kAllPseudo);
    m_selectedAlbum = QString::fromLatin1(kAllPseudo);
    saveDirectories();
    if (m_db != nullptr) {
        m_db->clearLocalAudioTracks();
    }
    emit selectionChanged();
    loadFromDb();
    updateStatusMessage(QStringLiteral("Removed all local audio tracks."));
}

void LocalAudioService::scanDirectory(const QString& dirPathOrUrl) {
    QString path = dirPathOrUrl.trimmed();
    if (path.startsWith(QStringLiteral("file://"))) {
        path = QUrl(path).toLocalFile();
    }
    QFileInfo dirInfo(path);
    if (path.isEmpty() || !dirInfo.exists() || !dirInfo.isDir()) {
        updateErrorMessage(QStringLiteral("Invalid local audio directory."));
        return;
    }

    const QString canonicalRoot = dirInfo.canonicalFilePath().isEmpty()
        ? dirInfo.absoluteFilePath()
        : dirInfo.canonicalFilePath();
    SCKD_LOG_INFO() << "[LocalAudio] Scanning directory:" << canonicalRoot;

    // Ensure saved immediately so Settings reflects queued directories too
    if (!m_savedDirectories.contains(canonicalRoot)) {
        m_savedDirectories.append(canonicalRoot);
        if (m_rootDirectory.isEmpty()) {
            m_rootDirectory = canonicalRoot;
        }
        saveDirectories();
        emit libraryChanged();
    }

    // Deduplicate: ignore if already scanning this directory or already queued
    if ((m_scanning && m_scanCurrentDir == canonicalRoot)
        || m_scanQueue.contains(canonicalRoot)) {
        updateStatusMessage(QString("Already scanning or queued: %1")
                                .arg(QFileInfo(canonicalRoot).fileName()));
        return;
    }

    m_scanQueue.append(canonicalRoot);
    emit scanningChanged(m_scanning);
    if (m_scanning) {
        updateStatusMessage(QString("Queued %1 (%2 in queue).")
                                .arg(QFileInfo(canonicalRoot).fileName())
                                .arg(m_scanQueue.size()));
    } else {
        startNextScan();
    }
}

void LocalAudioService::startNextScan() {
    if (m_scanning || m_scanQueue.isEmpty()) {
        return;
    }

    const QString canonicalRoot = m_scanQueue.takeFirst();
    m_cancelScan.store(false);
    m_scanning = true;
    m_scanCurrentDir = canonicalRoot;
    m_scanCurrentFile = QStringLiteral("Discovering audio files...");
    m_scanProgressCurrent = 0;
    m_scanProgressTotal = 0;
    m_rootDirectory = canonicalRoot;
    saveDirectories();
    emit scanningChanged(true);
    emit scanProgressChanged();
    updateErrorMessage({});
    updateStatusMessage(
        QString("Scanning %1...").arg(QFileInfo(canonicalRoot).fileName()));

    // Snapshot existing DB rows on GUI thread so the worker never touches
    // QSqlDatabase directly
    QHash<QString, QVariantMap> existing;
    if (m_db != nullptr) {
        for (const QVariant& v : m_db->loadLocalAudioTracks(canonicalRoot)) {
            const QVariantMap m = v.toMap();
            existing.insert(m.value(QStringLiteral("filePath")).toString(), m);
        }
    }

    if (m_scanThread != nullptr) {
        m_scanThread->wait();
        delete m_scanThread;
        m_scanThread = nullptr;
    }

    m_scanThread = QThread::create([this, canonicalRoot, existing]() {
        // Phase 1: discover supported audio files
        QStringList files;
        QDirIterator it(canonicalRoot,
                        QDir::Files | QDir::Readable,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            if (m_cancelScan.load()) {
                QMetaObject::invokeMethod(
                    this,
                    [this, canonicalRoot]() {
                        onScanFinished(canonicalRoot, {}, {}, true);
                    },
                    Qt::QueuedConnection);
                return;
            }
            const QString fp = it.next();
            const QFileInfo fi(fp);
            if (isSupportedAudioExtension(fi.suffix())) {
                files.append(fi.absoluteFilePath());
            }
        }

        const int total = files.size();
        QMetaObject::invokeMethod(
            this,
            [this, canonicalRoot, total]() {
                onScanProgress(canonicalRoot,
                               total > 0 ? QStringLiteral("Reading metadata...")
                                         : QStringLiteral("No audio files "
                                                          "found."),
                               0,
                               total);
            },
            Qt::QueuedConnection);

        // Phase 2: parse tags/art (skipping unchanged files)
        QVariantList scanned;
        scanned.reserve(total);
        QHash<QString, QStringList> albumsNeedingArt;

        for (int i = 0; i < total; ++i) {
            if (m_cancelScan.load()) {
                QMetaObject::invokeMethod(
                    this,
                    [this, canonicalRoot]() {
                        onScanFinished(canonicalRoot, {}, {}, true);
                    },
                    Qt::QueuedConnection);
                return;
            }

            const QString& absPath = files.at(i);
            const QFileInfo fi(absPath);
            if (fi.size() <= 0) {
                continue;
            }
            QVariantMap track;
            const auto exIt = existing.constFind(absPath);
            if (exIt != existing.constEnd()
                && exIt->value(QStringLiteral("fileSize")).toLongLong()
                    == fi.size()
                && exIt->value(QStringLiteral("mtime")).toLongLong()
                    == fi.lastModified().toSecsSinceEpoch()) {
                track = *exIt;
                track.insert(
                    QStringLiteral("artUrl"),
                    toLocalUrl(
                        track.value(QStringLiteral("artPath")).toString()));
                if (track.value(QStringLiteral("fileHash"))
                        .toString()
                        .trimmed()
                        .isEmpty()) {
                    track.insert(QStringLiteral("fileHash"),
                                 computeFileSha256(absPath));
                }
                if (track.value(QStringLiteral("primaryArtist"))
                        .toString()
                        .trimmed()
                        .isEmpty()) {
                    track.insert(
                        QStringLiteral("primaryArtist"),
                        computePrimaryArtist(
                            track.value(QStringLiteral("artist")).toString()));
                }
            } else {
                track = parseTrackFile(absPath, canonicalRoot);
            }
            scanned.append(track);

            if (track.value(QStringLiteral("artPath")).toString().isEmpty()) {
                const QString artist = track.value(QStringLiteral("artist"))
                                           .toString();
                const QString album = track.value(QStringLiteral("album"))
                                          .toString();
                if (artist != QLatin1String("Unknown Artist")
                    && !album.isEmpty()) {
                    albumsNeedingArt[artist + QStringLiteral("\t") + album]
                        .append(absPath);
                }
            }

            const int current = i + 1;
            if (total <= 100 || current == 1 || current == total
                || (current % 10 == 0)) {
                const QString name = fi.fileName();
                QMetaObject::invokeMethod(
                    this,
                    [this, canonicalRoot, name, current, total]() {
                        onScanProgress(canonicalRoot, name, current, total);
                    },
                    Qt::QueuedConnection);
            }
        }

        QMetaObject::invokeMethod(
            this,
            [this, canonicalRoot, scanned, albumsNeedingArt]() {
                onScanFinished(canonicalRoot, scanned, albumsNeedingArt, false);
            },
            Qt::QueuedConnection);
    });
    m_scanThread->start();
}

void LocalAudioService::onScanProgress(const QString& dir,
                                       const QString& currentFile,
                                       int current,
                                       int total) {
    m_scanCurrentDir = dir;
    m_scanCurrentFile = currentFile;
    m_scanProgressCurrent = current;
    m_scanProgressTotal = total;
    emit scanProgressChanged();
}

void LocalAudioService::onScanFinished(
    const QString& canonicalRoot,
    const QVariantList& scanned,
    const QHash<QString, QStringList>& albumsNeedingArt,
    bool cancelled) {
    if (m_scanThread != nullptr) {
        m_scanThread->wait();
        delete m_scanThread;
        m_scanThread = nullptr;
    }

    if (!cancelled && (m_db != nullptr)
        && m_savedDirectories.contains(canonicalRoot)) {
        m_db->replaceLocalAudioTracksForDir(canonicalRoot, scanned);
    }

    m_scanning = false;
    m_scanCurrentDir.clear();
    m_scanCurrentFile.clear();
    m_scanProgressCurrent = 0;
    m_scanProgressTotal = 0;
    emit scanProgressChanged();
    emit scanningChanged(false);

    if (!cancelled) {
        loadFromDb();
        updateStatusMessage(QString("Scanned %1: %2 track(s).")
                                .arg(QFileInfo(canonicalRoot).fileName())
                                .arg(scanned.size()));

        // Trigger online album art lookups for albums without embedded/folder
        // art
        for (auto ait = albumsNeedingArt.constBegin();
             ait != albumsNeedingArt.constEnd();
             ++ait) {
            const QStringList parts = ait.key().split(QLatin1Char('\t'));
            if (parts.size() == 2) {
                fetchOnlineArtForAlbum(parts.at(0), parts.at(1), ait.value());
            }
        }
    }

    if (!m_scanQueue.isEmpty()) {
        startNextScan();
    }
}

void LocalAudioService::rescanCurrentDirectory() {
    if (!m_rootDirectory.isEmpty()) {
        scanDirectory(m_rootDirectory);
    }
}

void LocalAudioService::startFetchAllMissingArt() {
    if (m_fetchingArt) {
        return;
    }
    QHash<QString, QPair<QString, QPair<QString, QStringList>>> grouped;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("artPath")).toString().isEmpty()) {
            continue;
        }
        const QString rawArtist = m.value(QStringLiteral("primaryArtist"))
                                      .toString()
                                      .trimmed()
                                      .isEmpty()
            ? computePrimaryArtist(m.value(QStringLiteral("artist")).toString())
            : m.value(QStringLiteral("primaryArtist")).toString().trimmed();
        const QString
            album = m.value(QStringLiteral("album")).toString().trimmed();
        if (rawArtist.isEmpty() || rawArtist == QLatin1String("Unknown Artist")
            || album.isEmpty() || album == QLatin1String("Unknown Album")) {
            continue;
        }
        const QString key = (rawArtist + QLatin1Char('\t') + album).toLower();
        if (!grouped.contains(key)) {
            grouped.insert(key, {rawArtist, {album, {}}});
        }
        grouped[key].second.second.append(
            m.value(QStringLiteral("filePath")).toString());
    }

    m_artFetchQueue.clear();
    for (auto it = grouped.constBegin(); it != grouped.constEnd(); ++it) {
        m_artFetchQueue.append(it.value());
    }

    if (m_artFetchQueue.isEmpty()) {
        m_artFetchStatus = QStringLiteral("All albums already have artwork.");
        emit artFetchChanged();
        return;
    }

    if (m_artFetchTimer == nullptr) {
        m_artFetchTimer = new QTimer(this);
        m_artFetchTimer->setSingleShot(true);
        connect(m_artFetchTimer,
                &QTimer::timeout,
                this,
                &LocalAudioService::processNextArtFetch);
    }

    m_fetchingArt = true;
    m_artFetchCurrent = 0;
    m_artFetchTotal = m_artFetchQueue.size();
    m_artFetchStatus = QString("Fetching album art (0 / %1)...")
                           .arg(m_artFetchTotal);
    emit artFetchChanged();
    processNextArtFetch();
}

void LocalAudioService::stopFetchAllMissingArt() {
    if (m_artFetchTimer != nullptr) {
        m_artFetchTimer->stop();
    }
    m_artFetchQueue.clear();
    if (m_fetchingArt) {
        m_fetchingArt = false;
        m_artFetchStatus = QString("Stopped (%1 / %2 processed).")
                               .arg(m_artFetchCurrent)
                               .arg(m_artFetchTotal);
        emit artFetchChanged();
    }
}

void LocalAudioService::processNextArtFetch() {
    if (!m_fetchingArt) {
        return;
    }
    if (m_artFetchQueue.isEmpty()) {
        m_fetchingArt = false;
        m_artFetchStatus = QString("Completed album art fetch (%1 / %2 "
                                   "albums).")
                               .arg(m_artFetchCurrent)
                               .arg(m_artFetchTotal);
        emit artFetchChanged();
        return;
    }

    const auto item = m_artFetchQueue.takeFirst();
    const QString artist = item.first;
    const QString album = item.second.first;
    const QStringList paths = item.second.second;
    ++m_artFetchCurrent;
    m_artFetchStatus = QString("(%1 / %2) %3 — %4")
                           .arg(m_artFetchCurrent)
                           .arg(m_artFetchTotal)
                           .arg(artist, album);
    emit artFetchChanged();

    fetchOnlineArtForAlbum(artist, album, paths);

    // Respect MusicBrainz 1 req/sec rate limit cleanly
    if ((m_artFetchTimer != nullptr) && m_fetchingArt) {
        m_artFetchTimer->start(1100);
    }
}

void LocalAudioService::applyDownloadedAlbumArt(const QString& key,
                                                const QByteArray& bytes,
                                                const QStringList& filePaths) {
    const QString saved = saveArtBytesToDisk(QStringLiteral("online:") + key,
                                             bytes);
    if (saved.isEmpty()) {
        return;
    }
    const QString artUrl = toLocalUrl(saved);
    bool anyUpdated = false;
    for (int i = 0; i < m_allTracks.size(); ++i) {
        QVariantMap m = m_allTracks[i].toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (filePaths.contains(fp)) {
            m["artPath"] = saved;
            m["artUrl"] = artUrl;
            m["artSource"] = QStringLiteral("online");
            m_allTracks[i] = m;
            if (m_db != nullptr) {
                m_db->updateLocalAudioArt(fp, saved, QStringLiteral("online"));
            }
            if (fp == m_currentTrackPath) {
                m_currentTrackArtUrl = artUrl;
                emit currentTrackChanged();
            }
            anyUpdated = true;
        }
    }
    if (anyUpdated) {
        rebuildAlbums();
        rebuildTracks();
    }
}

void LocalAudioService::fetchMusicBrainzArtFallback(
    const QString& artist,
    const QString& album,
    const QString& key,
    const QStringList& filePaths) {
    const QString cleanArtist = computePrimaryArtist(artist);
    QUrl mbUrl(QStringLiteral("https://musicbrainz.org/ws/2/release/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"),
                   QStringLiteral("artist:\"%1\" AND release:\"%2\"")
                       .arg(cleanArtist, album));
    q.addQueryItem(QStringLiteral("fmt"), QStringLiteral("json"));
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
    mbUrl.setQuery(q);

    QNetworkRequest req(mbUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("SckdIn/1.0 (https://github.com/sckdin)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(10000);
    QNetworkReply* reply = m_nam->get(req);
    connect(
        reply, &QNetworkReply::finished, this, [this, reply, key, filePaths]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                m_pendingArtLookups.remove(key);
                m_failedArtLookups.insert(key, QStringLiteral("mb_err"));
                return;
            }
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonArray releases = doc.object()
                                            .value(QStringLiteral("releases"))
                                            .toArray();
            if (releases.isEmpty()) {
                m_pendingArtLookups.remove(key);
                m_failedArtLookups.insert(key, QStringLiteral("none"));
                return;
            }
            const QJsonObject rel = releases.first().toObject();
            const QString
                mbid = rel.value(QStringLiteral("id")).toString().trimmed();
            if (mbid.isEmpty()) {
                m_pendingArtLookups.remove(key);
                m_failedArtLookups.insert(key, QStringLiteral("no_mbid"));
                return;
            }

            const QString relDate = rel.value(QStringLiteral("date"))
                                        .toString();
            const int relYear = (relDate.size() >= 4) ? relDate.left(4).toInt()
                                                      : 0;
            if (relYear > 1900 && relYear < 2100) {
                for (int i = 0; i < m_allTracks.size(); ++i) {
                    QVariantMap m = m_allTracks[i].toMap();
                    if (filePaths.contains(
                            m.value(QStringLiteral("filePath")).toString())
                        && m.value(QStringLiteral("year")).toInt() <= 0) {
                        m["year"] = relYear;
                        m_allTracks[i] = m;
                    }
                }
            }

            const QUrl caaUrl(QStringLiteral("https://coverartarchive.org/"
                                             "release/%1/front-500")
                                  .arg(mbid));
            QNetworkRequest imgReq(caaUrl);
            imgReq.setHeader(QNetworkRequest::UserAgentHeader,
                             QStringLiteral("SckdIn/1.0 "
                                            "(https://github.com/sckdin)"));
            imgReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                QNetworkRequest::NoLessSafeRedirectPolicy);
            imgReq.setTransferTimeout(12000);
            QNetworkReply* imgReply = m_nam->get(imgReq);
            connect(imgReply,
                    &QNetworkReply::finished,
                    this,
                    [this, imgReply, key, filePaths]() {
                        imgReply->deleteLater();
                        m_pendingArtLookups.remove(key);
                        if (imgReply->error() != QNetworkReply::NoError) {
                            m_failedArtLookups.insert(key,
                                                      QStringLiteral("caa_"
                                                                     "none"));
                            return;
                        }
                        applyDownloadedAlbumArt(
                            key, imgReply->readAll(), filePaths);
                    });
        });
}

void LocalAudioService::fetchOnlineArtForAlbum(const QString& artist,
                                               const QString& album,
                                               const QStringList& filePaths) {
    const QString key = (computePrimaryArtist(artist) + QLatin1Char('|')
                         + album)
                            .toLower();
    if (m_pendingArtLookups.contains(key) || m_failedArtLookups.contains(key)) {
        return;
    }

    const QString cached = artDiskPath(QStringLiteral("online:") + key);
    if (!cached.isEmpty() && QFile::exists(cached)) {
        const QString artUrl = toLocalUrl(cached);
        for (int i = 0; i < m_allTracks.size(); ++i) {
            QVariantMap m = m_allTracks[i].toMap();
            if (filePaths.contains(
                    m.value(QStringLiteral("filePath")).toString())) {
                m["artPath"] = cached;
                m["artUrl"] = artUrl;
                m["artSource"] = QStringLiteral("online");
                m_allTracks[i] = m;
                if (m_db != nullptr)
                    m_db->updateLocalAudioArt(m.value("filePath").toString(),
                                              cached,
                                              QStringLiteral("online"));
            }
        }
        rebuildAlbums();
        rebuildTracks();
        return;
    }

    m_pendingArtLookups.insert(key);
    QUrl url(QStringLiteral("https://itunes.apple.com/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("term"),
                   computePrimaryArtist(artist) + QLatin1Char(' ') + album);
    q.addQueryItem(QStringLiteral("entity"), QStringLiteral("album"));
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("SckdIn/1.0"));
    req.setTransferTimeout(8000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply,
            &QNetworkReply::finished,
            this,
            [this, reply, artist, album, key, filePaths]() {
                reply->deleteLater();
                if (reply->error() != QNetworkReply::NoError) {
                    fetchMusicBrainzArtFallback(artist, album, key, filePaths);
                    return;
                }
                const QJsonDocument doc = QJsonDocument::fromJson(
                    reply->readAll());
                const QJsonArray results = doc.object()
                                               .value(QStringLiteral("results"))
                                               .toArray();
                if (results.isEmpty()) {
                    fetchMusicBrainzArtFallback(artist, album, key, filePaths);
                    return;
                }
                QString artRemote = results.first()
                                        .toObject()
                                        .value(QStringLiteral("artworkUrl100"))
                                        .toString();
                if (artRemote.isEmpty()) {
                    fetchMusicBrainzArtFallback(artist, album, key, filePaths);
                    return;
                }
                artRemote.replace(QStringLiteral("100x100bb"),
                                  QStringLiteral("300x300bb"));

                QNetworkRequest imgReq((QUrl(artRemote)));
                imgReq.setTransferTimeout(10000);
                QNetworkReply* imgReply = m_nam->get(imgReq);
                connect(imgReply,
                        &QNetworkReply::finished,
                        this,
                        [this, imgReply, artist, album, key, filePaths]() {
                            imgReply->deleteLater();
                            if (imgReply->error() != QNetworkReply::NoError) {
                                fetchMusicBrainzArtFallback(
                                    artist, album, key, filePaths);
                                return;
                            }
                            m_pendingArtLookups.remove(key);
                            applyDownloadedAlbumArt(
                                key, imgReply->readAll(), filePaths);
                        });
            });
}

void LocalAudioService::setArtistSort(const QString& field, bool ascending) {
    const QString f = (field == QLatin1String("count")) ? QStringLiteral("coun"
                                                                         "t")
                                                        : QStringLiteral("nam"
                                                                         "e");
    if (m_artistSortField != f || m_artistSortAsc != ascending) {
        m_artistSortField = f;
        m_artistSortAsc = ascending;
        emit sortChanged();
        rebuildArtists();
    }
}

void LocalAudioService::setAlbumSort(const QString& field, bool ascending) {
    const QString f = (field == QLatin1String("count")) ? QStringLiteral("coun"
                                                                         "t")
                                                        : QStringLiteral("nam"
                                                                         "e");
    if (m_albumSortField != f || m_albumSortAsc != ascending) {
        m_albumSortField = f;
        m_albumSortAsc = ascending;
        emit sortChanged();
        rebuildAlbums();
    }
}

void LocalAudioService::selectArtist(const QString& artist) {
    QString clean = artist.trimmed().isEmpty() ? QString::fromLatin1(kAllPseudo)
                                               : artist.trimmed();
    if (clean != QLatin1String(kAllPseudo)) {
        const QString key = normalizeGroupKey(clean);
        for (const QVariant& v : m_artists) {
            const QString
                name = v.toMap().value(QStringLiteral("name")).toString();
            if (normalizeGroupKey(name) == key) {
                clean = name;
                break;
            }
        }
    }
    if (m_selectedArtist != clean
        || m_selectedAlbum != QLatin1String(kAllPseudo)) {
        m_selectedArtist = clean;
        m_selectedAlbum = QString::fromLatin1(kAllPseudo);
        saveSelectionState();
        emit selectionChanged();
        rebuildAlbums();
        rebuildTracks();
    }
}

void LocalAudioService::selectAlbum(const QString& album) {
    QString clean = album.trimmed().isEmpty() ? QString::fromLatin1(kAllPseudo)
                                              : album.trimmed();
    if (clean != QLatin1String(kAllPseudo)) {
        const QString key = normalizeGroupKey(clean);
        for (const QVariant& v : m_albums) {
            const QString
                name = v.toMap().value(QStringLiteral("name")).toString();
            if (normalizeGroupKey(name) == key) {
                clean = name;
                break;
            }
        }
    }
    if (m_selectedAlbum != clean) {
        m_selectedAlbum = clean;
        saveSelectionState();
        emit selectionChanged();
        rebuildTracks();
    }
}

void LocalAudioService::setSearchFilter(const QString& query) {
    const QString clean = query.trimmed();
    if (m_searchQuery != clean) {
        m_searchQuery = clean;
        emit searchQueryChanged(m_searchQuery);
        rebuildTracks();
    }
}

void LocalAudioService::rebuildArtists() {
    QHash<QString, int> counts;
    QHash<QString, QHash<QString, int>> displayVotes;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist"))
                           .toString()
                           .trimmed();
        if (prim.isEmpty()) {
            prim = computePrimaryArtist(
                m.value(QStringLiteral("artist")).toString());
        }
        const QString key = normalizeGroupKey(prim);
        counts[key]++;
        displayVotes[key][cleanString(prim)]++;
    }
    QHash<QString, QString> bestName;
    for (auto it = displayVotes.constBegin(); it != displayVotes.constEnd();
         ++it) {
        QString winner;
        int maxVotes = -1;
        for (auto vit = it.value().constBegin(); vit != it.value().constEnd();
             ++vit) {
            if (vit.value() > maxVotes) {
                maxVotes = vit.value();
                winner = vit.key();
            }
        }
        bestName.insert(it.key(),
                        winner.isEmpty() ? QStringLiteral("Unknown Artist")
                                         : winner);
    }
    QStringList names = bestName.values();
    std::sort(names.begin(),
              names.end(),
              [this, &counts](const QString& a, const QString& b) {
                  if (m_artistSortField == QLatin1String("count")) {
                      const int ca = counts.value(normalizeGroupKey(a));
                      const int cb = counts.value(normalizeGroupKey(b));
                      if (ca != cb)
                          return m_artistSortAsc ? (ca < cb) : (ca > cb);
                  }
                  const int cmp = a.compare(b, Qt::CaseInsensitive);
                  return m_artistSortAsc ? (cmp < 0) : (cmp > 0);
              });

    QVariantList out;
    out.append(QVariantMap{{"name", QString::fromLatin1(kAllPseudo)},
                           {"count", m_allTracks.size()},
                           {"isPseudo", true}});
    for (const QString& n : names) {
        out.append(QVariantMap{{"name", n},
                               {"count", counts.value(normalizeGroupKey(n))},
                               {"isPseudo", false}});
    }
    m_artists = out;
    emit artistsChanged();
}

void LocalAudioService::rebuildAlbums() {
    const QString selArtistKey = normalizeGroupKey(m_selectedArtist);
    QHash<QString, int> counts;
    QHash<QString, QString> artByAlbum;
    QHash<QString, QHash<QString, int>> displayVotes;
    int total = 0;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist"))
                           .toString()
                           .trimmed();
        if (prim.isEmpty()) {
            prim = computePrimaryArtist(
                m.value(QStringLiteral("artist")).toString());
        }
        if (m_selectedArtist != QLatin1String(kAllPseudo)
            && normalizeGroupKey(prim) != selArtistKey) {
            continue;
        }
        const QString alb = cleanString(
            m.value(QStringLiteral("album")).toString());
        const QString effAlb = alb.isEmpty() ? QStringLiteral("Unknown Album")
                                             : alb;
        const QString key = normalizeGroupKey(effAlb);
        counts[key]++;
        displayVotes[key][effAlb]++;
        if (!artByAlbum.contains(key)) {
            const QString au = m.value(QStringLiteral("artUrl")).toString();
            if (!au.isEmpty()) {
                artByAlbum.insert(key, au);
            }
        }
        ++total;
    }
    QHash<QString, QString> bestName;
    for (auto it = displayVotes.constBegin(); it != displayVotes.constEnd();
         ++it) {
        QString winner;
        int maxVotes = -1;
        for (auto vit = it.value().constBegin(); vit != it.value().constEnd();
             ++vit) {
            if (vit.value() > maxVotes) {
                maxVotes = vit.value();
                winner = vit.key();
            }
        }
        bestName.insert(it.key(),
                        winner.isEmpty() ? QStringLiteral("Unknown Album")
                                         : winner);
    }
    QStringList names = bestName.values();
    std::sort(names.begin(),
              names.end(),
              [this, &counts](const QString& a, const QString& b) {
                  if (m_albumSortField == QLatin1String("count")) {
                      const int ca = counts.value(normalizeGroupKey(a));
                      const int cb = counts.value(normalizeGroupKey(b));
                      if (ca != cb)
                          return m_albumSortAsc ? (ca < cb) : (ca > cb);
                  }
                  const int cmp = a.compare(b, Qt::CaseInsensitive);
                  return m_albumSortAsc ? (cmp < 0) : (cmp > 0);
              });

    QVariantList out;
    out.append(QVariantMap{{"name", QString::fromLatin1(kAllPseudo)},
                           {"count", total},
                           {"isPseudo", true},
                           {"artUrl", QString()}});
    for (const QString& n : names) {
        const QString key = normalizeGroupKey(n);
        out.append(QVariantMap{
            {"name", n},
            {"count", counts.value(key)},
            {"isPseudo", false},
            {"artUrl", artByAlbum.value(key)},
        });
    }
    m_albums = out;
    emit albumsChanged();
}

void LocalAudioService::rebuildTracks() {
    QVariantList source = m_allTracks;
    if (m_viewMode == QLatin1String("playlist") && m_selectedPlaylistId > 0) {
        source.clear();
        for (const QString& fp : m_activePlaylistPaths) {
            QVariantMap m = trackByPath(fp);
            if (!m.isEmpty()) {
                source.append(m);
            } else if (QFile::exists(fp)) {
                source.append(QVariantMap{
                    {"filePath", fp},
                    {"title", QFileInfo(fp).completeBaseName()},
                    {"artist", QStringLiteral("Unknown Artist")},
                    {"album", QStringLiteral("Unknown Album")},
                    {"format", formatFromPath(fp)},
                });
            }
        }
    } else if (m_viewMode == QLatin1String("favorites")) {
        source = m_favoriteTracks;
    } else if (m_viewMode == QLatin1String("mostplayed")) {
        source.clear();
        for (const QVariant& v : m_allTracks) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("playCount")).toInt() > 0) {
                source.append(m);
            }
        }
        std::sort(
            source.begin(),
            source.end(),
            [](const QVariant& a, const QVariant& b) {
                const QVariantMap ma = a.toMap();
                const QVariantMap mb = b.toMap();
                const int ca = ma.value(QStringLiteral("playCount")).toInt();
                const int cb = mb.value(QStringLiteral("playCount")).toInt();
                if (ca != cb)
                    return ca > cb;
                return ma.value(QStringLiteral("lastPlayedAt")).toLongLong()
                    > mb.value(QStringLiteral("lastPlayedAt")).toLongLong();
            });
    }

    QVariantList out;
    for (const QVariant& v : source) {
        const QVariantMap m = v.toMap();
        const QString artist = m.value(QStringLiteral("artist")).toString();
        const QString album = m.value(QStringLiteral("album")).toString();
        if (m_viewMode == QLatin1String("library")) {
            QString prim = m.value(QStringLiteral("primaryArtist"))
                               .toString()
                               .trimmed();
            if (prim.isEmpty())
                prim = computePrimaryArtist(artist);
            if (m_selectedArtist != QLatin1String(kAllPseudo)
                && normalizeGroupKey(prim)
                    != normalizeGroupKey(m_selectedArtist)) {
                continue;
            }
            if (m_selectedAlbum != QLatin1String(kAllPseudo)
                && normalizeGroupKey(album)
                    != normalizeGroupKey(m_selectedAlbum)) {
                continue;
            }
        } else if (m_viewMode == QLatin1String("genres")) {
            const QString rawGenre = m.value(QStringLiteral("genre"))
                                         .toString()
                                         .trimmed();
            const QString narrow = rawGenre.isEmpty() ? QStringLiteral("Unknow"
                                                                       "n")
                                                      : rawGenre;
            const QString broad = m_genreMap.value(narrow.toLower(),
                                                   suggestBroadGenre(narrow));
            if (m_selectedBroadGenre != QLatin1String(kAllPseudo)
                && broad.compare(m_selectedBroadGenre, Qt::CaseInsensitive)
                    != 0) {
                continue;
            }
            if (m_selectedNarrowGenre != QLatin1String(kAllPseudo)
                && narrow.compare(m_selectedNarrowGenre, Qt::CaseInsensitive)
                    != 0) {
                continue;
            }
        }
        if (!m_searchQuery.isEmpty()) {
            const QString title = m.value(QStringLiteral("title")).toString();
            const QString genre = m.value(QStringLiteral("genre")).toString();
            if (!title.contains(m_searchQuery, Qt::CaseInsensitive)
                && !artist.contains(m_searchQuery, Qt::CaseInsensitive)
                && !album.contains(m_searchQuery, Qt::CaseInsensitive)
                && !genre.contains(m_searchQuery, Qt::CaseInsensitive)) {
                continue;
            }
        }
        out.append(m);
    }
    m_filteredTracks = out;
    if (m_trackModel != nullptr) {
        m_trackModel->setTracksFromVariantList(m_filteredTracks,
                                               m_favTrackPaths);
    }
    emit tracksChanged();
}

void LocalAudioService::recomputeMostPlayedCount() {
    int count = 0;
    for (const QVariant& v : m_allTracks) {
        if (v.toMap().value(QStringLiteral("playCount")).toInt() > 0) {
            ++count;
        }
    }
    m_mostPlayedCount = count;
}

void LocalAudioService::saveCurrentTrackProgress(bool force) {
    if ((m_db == nullptr) || m_currentTrackPath.isEmpty()) {
        return;
    }
    const double pos = qMax(0.0, m_currentTime);
    if (!force && m_lastSavedPosition >= 0.0
        && qFabs(pos - m_lastSavedPosition) < 5.0) {
        return;
    }
    m_lastSavedPosition = pos;
    const double saved = (m_duration > 0.0 && pos >= m_duration - 3.0) ? 0.0
                                                                       : pos;
    m_db->updateLocalAudioTrackProgress(m_currentTrackPath, saved);
    const int idx = m_trackIndexByPath.value(m_currentTrackPath, -1);
    if (idx >= 0 && idx < m_allTracks.size()) {
        QVariantMap m = m_allTracks[idx].toMap();
        m.insert(QStringLiteral("lastPosition"), saved);
        m_allTracks[idx] = m;
    }
    if (m_trackModel != nullptr)
        m_trackModel->updateProgress(m_currentTrackPath, saved);
    if (m_queueModel != nullptr)
        m_queueModel->updateProgress(m_currentTrackPath, saved);
}

void LocalAudioService::resetTrackProgress(const QString& filePath) {
    const QString fp = filePath.trimmed();
    if (fp.isEmpty())
        return;
    if (m_db != nullptr) {
        m_db->resetLocalAudioTrackProgress(fp);
    }
    const int idx = m_trackIndexByPath.value(fp, -1);
    if (idx >= 0 && idx < m_allTracks.size()) {
        QVariantMap m = m_allTracks[idx].toMap();
        m.insert(QStringLiteral("lastPosition"), 0.0);
        m_allTracks[idx] = m;
    }
    if (m_currentTrackPath == fp) {
        m_lastSavedPosition = 0.0;
    }
    if (m_trackModel != nullptr)
        m_trackModel->updateProgress(fp, 0.0);
    if (m_queueModel != nullptr)
        m_queueModel->updateProgress(fp, 0.0);
    emit tracksChanged();
}

void LocalAudioService::syncExternalPlaybackProgress(const QString& filePath,
                                                     double positionSecs,
                                                     double durationSecs,
                                                     bool forceSave) {
    const QString fp = filePath.trimmed();
    if (fp.isEmpty() || fp != m_currentTrackPath) {
        return;
    }
    if (durationSecs > 0.0) {
        m_duration = durationSecs;
    }
    m_currentTime = qMax(0.0, positionSecs);
    saveCurrentTrackProgress(forceSave);
    if (forceSave || m_lastEmittedTime < 0.0
        || qFabs(m_currentTime - m_lastEmittedTime) >= 0.3) {
        m_lastEmittedTime = m_currentTime;
        emit playbackProgressChanged();
    }
}

void LocalAudioService::resetAllTrackProgress() {
    if (m_db != nullptr) {
        m_db->resetAllLocalAudioTrackProgress();
    }
    for (int i = 0; i < m_allTracks.size(); ++i) {
        QVariantMap m = m_allTracks[i].toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        m.insert(QStringLiteral("lastPosition"), 0.0);
        m_allTracks[i] = m;
        if (m_trackModel != nullptr)
            m_trackModel->updateProgress(fp, 0.0);
        if (m_queueModel != nullptr)
            m_queueModel->updateProgress(fp, 0.0);
    }
    for (int i = 0; i < m_playQueue.size(); ++i) {
        QVariantMap m = m_playQueue[i].toMap();
        m.insert(QStringLiteral("lastPosition"), 0.0);
        m_playQueue[i] = m;
    }
    m_lastSavedPosition = 0.0;
    m_pendingResumePos = 0.0;
    emit tracksChanged();
    emit playQueueChanged();
    updateStatusMessage(QStringLiteral("Reset progress for all tracks."));
}

void LocalAudioService::playTrack(const QString& filePath) {
    playTrackInternal(filePath, true);
}

void LocalAudioService::playTrackInternal(const QString& filePath,
                                          bool useSavedProgress) {
    const QString fp = filePath.trimmed();
    if (fp.isEmpty() || !QFile::exists(fp)) {
        return;
    }
    // Persist outgoing track's progress before switching
    if (!m_currentTrackPath.isEmpty() && m_currentTrackPath != fp) {
        saveCurrentTrackProgress(true);
    }

    QVariantMap m = trackByPath(fp);
    m_currentTrackPath = fp;
    m_currentTrackTitle = m.value(QStringLiteral("title")).toString();
    if (m_currentTrackTitle.isEmpty()) {
        m_currentTrackTitle = QFileInfo(fp).completeBaseName();
    }
    m_currentTrackArtist = m.value(QStringLiteral("artist")).toString();
    m_currentTrackAlbum = m.value(QStringLiteral("album")).toString();
    m_currentTrackArtUrl = m.value(QStringLiteral("artUrl")).toString();
    m_currentTrackFormat = m.value(QStringLiteral("format")).toString();
    if (m_currentTrackFormat.isEmpty()) {
        m_currentTrackFormat = formatFromPath(fp);
    }
    m_currentTrackBitrate = m.value(QStringLiteral("bitrate")).toInt();
    m_duration = m.value(QStringLiteral("duration")).toDouble();

    // Reset progress when a completed track is played again; resume saved
    // position only when explicitly clicked/played and not yet finished.
    const double savedPos = m.value(QStringLiteral("lastPosition")).toDouble();
    const bool isCompleted = m_duration > 0.0 && savedPos >= m_duration - 5.0;
    if (isCompleted) {
        resetTrackProgress(fp);
        m_currentTime = 0.0;
        m_pendingResumePos = 0.0;
    } else if (useSavedProgress && savedPos >= 5.0) {
        m_currentTime = savedPos;
        m_pendingResumePos = savedPos;
    } else {
        m_currentTime = 0.0;
        m_pendingResumePos = 0.0;
    }
    m_lastEmittedTime = -1.0;
    m_lastSavedPosition = m_currentTime;

    // Increment play count and last_played_at
    if (m_db != nullptr) {
        m_db->incrementLocalAudioTrackPlayCount(fp);
    }
    const int tIdx = m_trackIndexByPath.value(fp, -1);
    if (tIdx >= 0 && tIdx < m_allTracks.size()) {
        QVariantMap updated = m_allTracks[tIdx].toMap();
        const int newCount = updated.value(QStringLiteral("playCount")).toInt()
            + 1;
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        updated.insert(QStringLiteral("playCount"), newCount);
        updated.insert(QStringLiteral("lastPlayedAt"), nowTs);
        m_allTracks[tIdx] = updated;
        m = updated;
        if (m_trackModel != nullptr)
            m_trackModel->updatePlayStats(fp, newCount, nowTs);
        if (m_queueModel != nullptr)
            m_queueModel->updatePlayStats(fp, newCount, nowTs);
    }
    recomputeMostPlayedCount();
    emit playStatsChanged();
    if (m_viewMode == QLatin1String("mostplayed")) {
        rebuildTracks();
    }

    // Ensure current track is represented in the persisted play queue
    const int qIdx = m_playQueuePaths.indexOf(fp);
    if (qIdx >= 0) {
        m_playQueueIndex = qIdx;
    } else {
        if (m.isEmpty()) {
            m.insert(QStringLiteral("filePath"), fp);
            m.insert(QStringLiteral("title"), m_currentTrackTitle);
            m.insert(QStringLiteral("format"), m_currentTrackFormat);
        }
        const int insertAt = (m_playQueueIndex >= 0
                              && m_playQueueIndex < m_playQueuePaths.size())
            ? (m_playQueueIndex + 1)
            : 0;
        m_playQueuePaths.insert(insertAt, fp);
        m_playQueue.insert(insertAt, m);
        m_playQueueIndex = insertAt;
    }
    persistPlayQueue();
    if (m_queueModel != nullptr) {
        m_queueModel->setTracksFromVariantList(m_playQueue, m_favTrackPaths);
    }
    emit playQueueChanged();
    emit currentTrackChanged();
    emit playbackProgressChanged();
    emit playbackStarted();

#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        updateErrorMessage(QStringLiteral("libmpv failed to initialize."));
        return;
    }
    const QByteArray af = m_audioFilter.toUtf8();
    const char* afPtr = af.constData();
    mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &afPtr);

    const QByteArray utf8 = fp.toUtf8();
    const char* cmd[] = {"loadfile", utf8.constData(), "replace", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    int pauseFlag = 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    m_mpvFileLoaded = true;
#endif
    m_isPlaying = true;
    emit isPlayingChanged(true);
    updateStatusMessage(QString("Playing %1").arg(m_currentTrackTitle));
}

void LocalAudioService::togglePlayPause() {
    if (m_currentTrackPath.isEmpty()) {
        if (!m_filteredTracks.isEmpty()) {
            playTrack(m_filteredTracks.first()
                          .toMap()
                          .value(QStringLiteral("filePath"))
                          .toString());
        }
        return;
    }
    if (!m_mpvFileLoaded) {
        playTrack(m_currentTrackPath);
        return;
    }
    const bool nextPlay = !m_isPlaying;
    m_isPlaying = nextPlay;
    emit isPlayingChanged(nextPlay);
    if (nextPlay) {
        emit playbackStarted();
    }
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        int pauseFlag = nextPlay ? 0 : 1;
        mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    }
#endif
}

void LocalAudioService::pausePlayback() {
    saveCurrentTrackProgress(true);
    if (m_isPlaying) {
        m_isPlaying = false;
        emit isPlayingChanged(false);
#ifdef HAVE_LIBMPV
        if (m_mpv != nullptr) {
            int pauseFlag = 1;
            mpv_set_property_async(
                m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
        }
#endif
    }
}

void LocalAudioService::stop() {
    saveCurrentTrackProgress(true);
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const char* cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#endif
    m_isPlaying = false;
    m_mpvFileLoaded = false;
    m_currentTime = 0.0;
    emit isPlayingChanged(false);
    emit playbackProgressChanged();
}

void LocalAudioService::seek(double seconds) {
    m_currentTime = qMax(0.0, seconds);
    m_pendingResumePos = 0.0;
    saveCurrentTrackProgress(true);
    emit playbackProgressChanged();
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const QByteArray pos = QString::number(m_currentTime, 'f', 2).toUtf8();
        const char* cmd[] = {"seek", pos.constData(), "absolute", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#endif
}

void LocalAudioService::nextTrack(bool autoAdvance) {
    if (autoAdvance && m_repeatMode == QLatin1String("one")
        && !m_currentTrackPath.isEmpty()) {
        seek(0.0);
        if (!m_isPlaying)
            togglePlayPause();
        return;
    }
    if (!m_playQueuePaths.isEmpty()) {
        if (m_shuffleEnabled) {
            if (m_shuffleRemaining.isEmpty()) {
                if (autoAdvance && m_repeatMode == QLatin1String("off")) {
                    stop();
                    return;
                }
                resetShufflePool(m_playQueueIndex);
                if (m_shuffleRemaining.isEmpty()) {
                    if (m_repeatMode == QLatin1String("all") || !autoAdvance) {
                        playTrackInQueueInternal(0, false);
                    } else {
                        stop();
                    }
                    return;
                }
            }
            const int nextIdx = m_shuffleRemaining.takeFirst();
            playTrackInQueueInternal(nextIdx, false);
            return;
        }
        const int nextIdx = m_playQueueIndex + 1;
        if (nextIdx >= m_playQueuePaths.size()) {
            if (autoAdvance && m_repeatMode == QLatin1String("off")) {
                stop();
                return;
            }
            playTrackInQueueInternal(0, false);
            return;
        }
        playTrackInQueueInternal(nextIdx, false);
        return;
    }
    if (m_filteredTracks.isEmpty())
        return;
    int idx = -1;
    for (int i = 0; i < m_filteredTracks.size(); ++i) {
        if (m_filteredTracks[i]
                .toMap()
                .value(QStringLiteral("filePath"))
                .toString()
            == m_currentTrackPath) {
            idx = i;
            break;
        }
    }
    const int nextIdx = (idx + 1) % m_filteredTracks.size();
    playTrackInternal(m_filteredTracks[nextIdx]
                          .toMap()
                          .value(QStringLiteral("filePath"))
                          .toString(),
                      false);
}

void LocalAudioService::previousTrack() {
    if (m_currentTime > 3.0) {
        seek(0.0);
        return;
    }
    if (!m_playQueuePaths.isEmpty()) {
        const int prevIdx = (m_playQueueIndex <= 0)
            ? (m_playQueuePaths.size() - 1)
            : (m_playQueueIndex - 1);
        playTrackInQueueInternal(prevIdx, false);
        return;
    }
    if (m_filteredTracks.isEmpty())
        return;
    int idx = -1;
    for (int i = 0; i < m_filteredTracks.size(); ++i) {
        if (m_filteredTracks[i]
                .toMap()
                .value(QStringLiteral("filePath"))
                .toString()
            == m_currentTrackPath) {
            idx = i;
            break;
        }
    }
    const int prevIdx = (idx <= 0) ? (m_filteredTracks.size() - 1) : (idx - 1);
    playTrackInternal(m_filteredTracks[prevIdx]
                          .toMap()
                          .value(QStringLiteral("filePath"))
                          .toString(),
                      false);
}

void LocalAudioService::setVolume(int vol) {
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

void LocalAudioService::setAudioFilter(const QString& af) {
    m_audioFilter = af;
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const QByteArray utf8 = m_audioFilter.toUtf8();
        const char* str = utf8.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &str);
    }
#endif
}

void LocalAudioService::onMpvEvents() {
#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr)
        return;
    while (m_mpv != nullptr) {
        mpv_event* event = mpv_wait_event(m_mpv, 0);
        if ((event == nullptr) || event->event_id == MPV_EVENT_NONE)
            break;
        handleMpvEvent(event);
    }
#endif
}

#ifdef HAVE_LIBMPV
void LocalAudioService::handleMpvEvent(mpv_event* event) {
    if (event == nullptr)
        return;
    if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
        auto* prop = static_cast<mpv_event_property*>(event->data);
        if ((prop == nullptr) || (prop->name == nullptr))
            return;
        const QByteArray name(prop->name);
        if (name == "pause" && prop->format == MPV_FORMAT_FLAG) {
            const bool playing = m_mpvFileLoaded
                && (*static_cast<int*>(prop->data) == 0);
            if (m_isPlaying != playing) {
                m_isPlaying = playing;
                emit isPlayingChanged(playing);
            }
        } else if (name == "time-pos" && prop->format == MPV_FORMAT_DOUBLE) {
            m_currentTime = *static_cast<double*>(prop->data);
            if (m_lastEmittedTime < 0.0
                || qFabs(m_currentTime - m_lastEmittedTime) >= 0.3) {
                m_lastEmittedTime = m_currentTime;
                emit playbackProgressChanged();
            }
            saveCurrentTrackProgress(false);
        } else if (name == "duration" && prop->format == MPV_FORMAT_DOUBLE) {
            m_duration = *static_cast<double*>(prop->data);
            emit playbackProgressChanged();
        }
    } else if (event->event_id == MPV_EVENT_FILE_LOADED) {
        if (m_pendingResumePos >= 5.0 && (m_mpv != nullptr)) {
            const QByteArray pos = QString::number(m_pendingResumePos, 'f', 2)
                                       .toUtf8();
            m_pendingResumePos = 0.0;
            const char* cmd[] = {"seek", pos.constData(), "absolute", nullptr};
            mpv_command_async(m_mpv, 0, cmd);
        }
    } else if (event->event_id == MPV_EVENT_END_FILE) {
        auto* ef = static_cast<mpv_event_end_file*>(event->data);
        if ((ef != nullptr) && ef->reason == MPV_END_FILE_REASON_EOF) {
            if (m_duration > 0.0) {
                m_currentTime = m_duration;
            }
            saveCurrentTrackProgress(true);
            nextTrack(true);
        }
    }
}
#endif
