#include "localaudioservice.h"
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
void onLaMpvWakeup(void *ctx)
{
    auto *svc = static_cast<LocalAudioService *>(ctx);
    QMetaObject::invokeMethod(svc, "onMpvEvents", Qt::QueuedConnection);
}
} // namespace
#endif

namespace {
constexpr const char *kLocalAudioDirKey = "local_audio_dir";
constexpr const char *kLocalAudioDirsKey = "local_audio_dirs";
constexpr const char *kAllPseudo = "All";

QString cleanString(const QString &s)
{
    QString out = s.trimmed();
    out.replace(QLatin1Char('_'), QLatin1Char(' '));
    static const QRegularExpression multiSpace(QStringLiteral("\\s+"));
    out.replace(multiSpace, QStringLiteral(" "));
    return out.trimmed();
}

QString toLocalUrl(const QString &path)
{
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString();
}
} // namespace

LocalAudioService::LocalAudioService(QObject *parent)
    : ServiceInterface(parent)
    , m_nam(new QNetworkAccessManager(this))
{
    const QString cacheBase = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    m_artCacheDir = QDir(cacheBase).filePath(QStringLiteral("local_art"));
    QDir().mkpath(m_artCacheDir);

#ifdef HAVE_LIBMPV
    std::setlocale(LC_NUMERIC, "C");
    m_mpv = mpv_create();
    if (m_mpv) {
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

LocalAudioService::~LocalAudioService()
{
    saveCurrentTrackProgress(true);
    m_cancelScan.store(true);
    if (m_scanThread) {
        m_scanThread->wait();
        delete m_scanThread;
        m_scanThread = nullptr;
    }
    if (m_optimizeThread) {
        m_optimizeThread->wait();
        delete m_optimizeThread;
        m_optimizeThread = nullptr;
    }
#ifdef HAVE_LIBMPV
    if (m_mpv) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

void LocalAudioService::setDatabase(FollowedChannelsDb *db)
{
    m_db = db;
    loadFromDb();
}

void LocalAudioService::setConfigStore(ConfigGetter getter, ConfigSetter setter)
{
    m_getConfig = std::move(getter);
    m_setConfig = std::move(setter);
    m_savedDirectories.clear();
    if (m_getConfig) {
        const QString rawArr = m_getConfig(QString::fromLatin1(kLocalAudioDirsKey), QString()).trimmed();
        if (!rawArr.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(rawArr.toUtf8());
            if (doc.isArray()) {
                for (const QJsonValue &v : doc.array()) {
                    const QString d = v.toString().trimmed();
                    if (!d.isEmpty() && !m_savedDirectories.contains(d)) {
                        m_savedDirectories.append(d);
                    }
                }
            }
        }
        const QString legacy = m_getConfig(QString::fromLatin1(kLocalAudioDirKey), QString()).trimmed();
        if (!legacy.isEmpty() && !m_savedDirectories.contains(legacy)) {
            m_savedDirectories.append(legacy);
            saveDirectories();
        }
        m_rootDirectory = m_savedDirectories.isEmpty() ? QString() : m_savedDirectories.first();
    }
    loadFromDb();
}

void LocalAudioService::saveDirectories() const
{
    if (!m_setConfig) {
        return;
    }
    QJsonArray arr;
    for (const QString &d : m_savedDirectories) {
        arr.append(d);
    }
    m_setConfig(QString::fromLatin1(kLocalAudioDirsKey),
                QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    if (m_db) {
        m_db->deleteConfigKey(QString::fromLatin1(kLocalAudioDirKey));
    }
}

QVariantMap LocalAudioService::diagnostics() const
{
    return {
        {"rootDirectory", m_rootDirectory},
        {"trackCount", m_allTracks.size()},
        {"artistCount", qMax(0, m_artists.size() - 1)},
        {"albumCount", qMax(0, m_albums.size() - 1)},
        {"isPlaying", m_isPlaying},
        {"currentTrack", m_currentTrackTitle},
    };
}

bool LocalAudioService::isSupportedAudioExtension(const QString &ext)
{
    static const QSet<QString> kExts = {
        QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"),
        QStringLiteral("opus"), QStringLiteral("m4a"), QStringLiteral("mp4"),
        QStringLiteral("aac"), QStringLiteral("wav"), QStringLiteral("wma"),
        QStringLiteral("ape"), QStringLiteral("wv"), QStringLiteral("mka"),
        QStringLiteral("aiff"), QStringLiteral("aif")
    };
    return kExts.contains(ext.toLower());
}

QString LocalAudioService::artDiskPath(const QString &cacheKey) const
{
    if (m_artCacheDir.isEmpty() || cacheKey.isEmpty()) {
        return {};
    }
    const QByteArray hash = QCryptographicHash::hash(cacheKey.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(m_artCacheDir).filePath(QString::fromLatin1(hash) + QStringLiteral(".img"));
}

QString LocalAudioService::saveArtBytesToDisk(const QString &cacheKey, const QByteArray &bytes) const
{
    if (bytes.size() < 64) {
        return {};
    }
    const QString path = artDiskPath(cacheKey);
    if (path.isEmpty()) {
        return {};
    }
    QDir().mkpath(m_artCacheDir);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        return {};
    }
    return path;
}

QString LocalAudioService::findFolderArt(const QString &fileDir) const
{
    static const QStringList kNames = {
        QStringLiteral("cover.jpg"), QStringLiteral("cover.png"), QStringLiteral("cover.jpeg"),
        QStringLiteral("folder.jpg"), QStringLiteral("folder.png"),
        QStringLiteral("front.jpg"), QStringLiteral("front.png"),
        QStringLiteral("album.jpg"), QStringLiteral("album.png")
    };
    QDir dir(fileDir);
    for (const QString &n : kNames) {
        const QString p = dir.filePath(n);
        if (QFile::exists(p)) {
            return p;
        }
    }
    return {};
}

QString LocalAudioService::extractEmbeddedArt(const QString &filePath) const
{
#ifdef HAVE_TAGLIB
    const QString ext = QFileInfo(filePath).suffix().toLower();
    const QByteArray pathBytes = QFile::encodeName(filePath);
    QByteArray artData;

    if (ext == QLatin1String("mp3")) {
        TagLib::MPEG::File f(pathBytes.constData());
        if (f.ID3v2Tag()) {
            const auto frames = f.ID3v2Tag()->frameListMap()["APIC"];
            if (!frames.isEmpty()) {
                if (auto *apic = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frames.front())) {
                    const TagLib::ByteVector bv = apic->picture();
                    artData = QByteArray(bv.data(), static_cast<int>(bv.size()));
                }
            }
        }
    } else if (ext == QLatin1String("flac")) {
        TagLib::FLAC::File f(pathBytes.constData());
        const auto pics = f.pictureList();
        if (!pics.isEmpty()) {
            const TagLib::ByteVector bv = pics.front()->data();
            artData = QByteArray(bv.data(), static_cast<int>(bv.size()));
        }
    } else if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4") || ext == QLatin1String("aac")) {
        TagLib::MP4::File f(pathBytes.constData());
        if (f.tag()) {
            const auto itemMap = f.tag()->itemMap();
            if (itemMap.contains("covr")) {
                const TagLib::MP4::CoverArtList list = itemMap["covr"].toCoverArtList();
                if (!list.isEmpty()) {
                    const TagLib::ByteVector bv = list.front().data();
                    artData = QByteArray(bv.data(), static_cast<int>(bv.size()));
                }
            }
        }
    } else if (ext == QLatin1String("opus")) {
        TagLib::Ogg::Opus::File f(pathBytes.constData());
        if (f.tag()) {
            const auto pics = f.tag()->pictureList();
            if (!pics.isEmpty()) {
                const TagLib::ByteVector bv = pics.front()->data();
                artData = QByteArray(bv.data(), static_cast<int>(bv.size()));
            }
        }
    } else if (ext == QLatin1String("ogg")) {
        TagLib::Ogg::Vorbis::File f(pathBytes.constData());
        if (f.tag()) {
            const auto pics = f.tag()->pictureList();
            if (!pics.isEmpty()) {
                const TagLib::ByteVector bv = pics.front()->data();
                artData = QByteArray(bv.data(), static_cast<int>(bv.size()));
            }
        }
    }

    if (!artData.isEmpty()) {
        return saveArtBytesToDisk(QStringLiteral("tag:") + filePath, artData);
    }
#else
    Q_UNUSED(filePath);
#endif
    return {};
}

void LocalAudioService::guessMetadataFromPath(const QString &filePath, const QString &rootDir,
                                              QString &title, QString &artist, QString &album, int &trackNo) const
{
    const QFileInfo fi(filePath);
    QString baseName = cleanString(fi.completeBaseName());

    // Extract leading track number ("01 - Title", "01. Title", "01 Title")
    static const QRegularExpression leadNumRe(QStringLiteral("^(\\d{1,3})\\s*[-._]\\s*(.+)$"));
    if (const auto m = leadNumRe.match(baseName); m.hasMatch()) {
        if (trackNo <= 0) {
            trackNo = m.captured(1).toInt();
        }
        baseName = cleanString(m.captured(2));
    }

    // Parse "Artist - Title" from filename if artist tag is empty
    if (artist.isEmpty()) {
        const int dashIdx = baseName.indexOf(QStringLiteral(" - "));
        if (dashIdx > 0) {
            artist = cleanString(baseName.left(dashIdx));
            if (title.isEmpty()) {
                title = cleanString(baseName.mid(dashIdx + 3));
            }
        }
    }

    if (title.isEmpty()) {
        title = baseName;
    }

    // Inspect relative directory segments: .../<Artist>/<Album>/<file>
    QString relDir = fi.absolutePath();
    if (!rootDir.isEmpty() && relDir.startsWith(rootDir)) {
        relDir = relDir.mid(rootDir.size());
    }
    const QStringList parts = relDir.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() >= 2) {
        if (album.isEmpty()) album = cleanString(parts.last());
        if (artist.isEmpty()) artist = cleanString(parts.at(parts.size() - 2));
    } else if (parts.size() == 1) {
        if (album.isEmpty()) album = cleanString(parts.first());
    }

    if (artist.isEmpty()) artist = QStringLiteral("Unknown Artist");
    if (album.isEmpty()) album = QStringLiteral("Unknown Album");
}

QVariantMap LocalAudioService::parseTrackFile(const QString &filePath, const QString &rootDir) const
{
    const QFileInfo fi(filePath);
    QString title;
    QString artist;
    QString album;
    QString genre;
    int trackNo = 0;
    int year = 0;
    double durationSecs = 0.0;
    int bitrate = 0;
    int sampleRate = 0;
    int channels = 0;

#ifdef HAVE_TAGLIB
    TagLib::FileRef ref(QFile::encodeName(filePath).constData());
    if (!ref.isNull()) {
        if (TagLib::Tag *t = ref.tag()) {
            title = QString::fromStdString(t->title().to8Bit(true)).trimmed();
            artist = QString::fromStdString(t->artist().to8Bit(true)).trimmed();
            album = QString::fromStdString(t->album().to8Bit(true)).trimmed();
            genre = QString::fromStdString(t->genre().to8Bit(true)).trimmed();
            trackNo = static_cast<int>(t->track());
            year = static_cast<int>(t->year());
        }
        if (TagLib::AudioProperties *ap = ref.audioProperties()) {
            durationSecs = static_cast<double>(ap->lengthInMilliseconds()) / 1000.0;
            bitrate = ap->bitrate();
            sampleRate = ap->sampleRate();
            channels = ap->channels();
        }
    }
#endif

    guessMetadataFromPath(filePath, rootDir, title, artist, album, trackNo);

    QString artPath = extractEmbeddedArt(filePath);
    QString artSource = artPath.isEmpty() ? QString() : QStringLiteral("tag");
    if (artPath.isEmpty()) {
        artPath = findFolderArt(fi.absolutePath());
        if (!artPath.isEmpty()) {
            artSource = QStringLiteral("folder");
        }
    }

    return QVariantMap{
        {"filePath", fi.absoluteFilePath()},
        {"title", title},
        {"artist", artist},
        {"primaryArtist", computePrimaryArtist(artist)},
        {"album", album},
        {"genre", genre},
        {"trackNumber", trackNo},
        {"year", year},
        {"duration", durationSecs},
        {"bitrate", bitrate},
        {"sampleRate", sampleRate},
        {"channels", channels},
        {"fileSize", fi.size()},
        {"mtime", fi.lastModified().toSecsSinceEpoch()},
        {"fileHash", computeFileSha256(fi.absoluteFilePath())},
        {"artPath", artPath},
        {"artUrl", toLocalUrl(artPath)},
        {"artSource", artSource},
        {"rootDir", rootDir},
    };
}

void LocalAudioService::loadFromDb()
{
    m_allTracks.clear();
    m_trackIndexByPath.clear();
    if (m_db) {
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
    rebuildTracks();
    emit libraryChanged();
    emit playStatsChanged();
    emit diagnosticsChanged();
}

void LocalAudioService::saveSelectionState() const
{
    if (!m_setConfig) return;
    m_setConfig(QStringLiteral("local_audio_view_mode"), m_viewMode);
    m_setConfig(QStringLiteral("local_audio_selected_playlist_id"), QString::number(m_selectedPlaylistId));
    m_setConfig(QStringLiteral("local_audio_selected_artist"), m_selectedArtist);
    m_setConfig(QStringLiteral("local_audio_selected_album"), m_selectedAlbum);
}

void LocalAudioService::restoreSelectionState()
{
    if (m_selectionRestored || !m_getConfig || m_allTracks.isEmpty()) return;
    m_selectionRestored = true;

    const QString savedMode = m_getConfig(QStringLiteral("local_audio_view_mode"), QStringLiteral("library")).trimmed().toLower();
    const int savedPid = m_getConfig(QStringLiteral("local_audio_selected_playlist_id"), QStringLiteral("-1")).toInt();
    const QString savedArtist = m_getConfig(QStringLiteral("local_audio_selected_artist"), QString::fromLatin1(kAllPseudo)).trimmed();
    const QString savedAlbum = m_getConfig(QStringLiteral("local_audio_selected_album"), QString::fromLatin1(kAllPseudo)).trimmed();

    m_selectedArtist = savedArtist.isEmpty() ? QString::fromLatin1(kAllPseudo) : savedArtist;
    m_selectedAlbum = savedAlbum.isEmpty() ? QString::fromLatin1(kAllPseudo) : savedAlbum;

    if (savedMode == QLatin1String("playlist") && savedPid > 0) {
        bool exists = false;
        for (const QVariant &v : m_playlists) {
            if (v.toMap().value(QStringLiteral("id")).toInt() == savedPid) {
                exists = true;
                break;
            }
        }
        if (exists) {
            m_viewMode = QStringLiteral("playlist");
            m_selectedPlaylistId = savedPid;
            if (m_db) {
                m_activePlaylistPaths = m_db->loadLocalAudioPlaylistPaths(savedPid);
            }
        } else {
            m_viewMode = QStringLiteral("library");
            m_selectedPlaylistId = -1;
        }
    } else if (savedMode == QLatin1String("library")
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

void LocalAudioService::reloadAfterImport()
{
    m_savedDirectories.clear();
    if (m_getConfig) {
        const QString rawArr = m_getConfig(QString::fromLatin1(kLocalAudioDirsKey), QString()).trimmed();
        if (!rawArr.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(rawArr.toUtf8());
            if (doc.isArray()) {
                for (const QJsonValue &v : doc.array()) {
                    const QString d = v.toString().trimmed();
                    if (!d.isEmpty() && !m_savedDirectories.contains(d)) {
                        m_savedDirectories.append(d);
                    }
                }
            }
        }
        m_rootDirectory = m_savedDirectories.isEmpty() ? QString() : m_savedDirectories.first();
    }
    loadFromDb();
}

QString LocalAudioService::albumFavKey(const QString &artist, const QString &album)
{
    return artist.trimmed() + QStringLiteral("\t") + album.trimmed();
}

QString LocalAudioService::formatFromPath(const QString &filePath)
{
    return QFileInfo(filePath).suffix().toUpper();
}

QString LocalAudioService::computePrimaryArtist(const QString &artist)
{
    QString s = cleanString(artist);
    if (s.isEmpty()) return QStringLiteral("Unknown Artist");

    while (s.size() >= 2 && ((s.startsWith('"') && s.endsWith('"')) || (s.startsWith('\'') && s.endsWith('\'')))) {
        s = s.mid(1, s.size() - 2).trimmed();
    }

    static const QSet<QString> kKeepSlash = {
        QStringLiteral("ac/dc"),
        QStringLiteral("g/r/e/a/t"),
    };
    if (kKeepSlash.contains(s.toLower())) {
        return s;
    }

    static const QRegularExpression parenFeatRe(
        QStringLiteral("\\s*[\\(\\[]\\s*(?:feat\\.?|ft\\.?|featuring|with)\\b[^\\)\\]]*[\\)\\]]"),
        QRegularExpression::CaseInsensitiveOption);
    s.remove(parenFeatRe);

    static const QRegularExpression splitRe(
        QStringLiteral("\\s+(?:feat\\.?|ft\\.?|featuring|with|pres\\.?|presents|vs\\.?|x)\\s+|\\s*[,;/|\\\\]\\s*"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = splitRe.match(s);
    if (m.hasMatch() && m.capturedStart() > 0) {
        s = s.left(m.capturedStart()).trimmed();
    }

    while (!s.isEmpty() && (s.endsWith(',') || s.endsWith(';') || s.endsWith('/') || s.endsWith('|') || s.endsWith(':') || s.endsWith('-'))) {
        s.chop(1);
        s = s.trimmed();
    }

    return s.isEmpty() ? QStringLiteral("Unknown Artist") : s;
}

QString LocalAudioService::normalizeGroupKey(const QString &name)
{
    return cleanString(name).toLower();
}

QString LocalAudioService::computeFileSha256(const QString &filePath)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    if (!hasher.addData(&f)) return {};
    return QString::fromLatin1(hasher.result().toHex());
}

QVariantMap LocalAudioService::detectCleanupIssue(const QVariantMap &track)
{
    const QString fp = track.value(QStringLiteral("filePath")).toString();
    const QString artist = track.value(QStringLiteral("artist")).toString().trimmed();
    const QString album = track.value(QStringLiteral("album")).toString().trimmed();
    const QString title = track.value(QStringLiteral("title")).toString().trimmed();
    const QString rootDir = track.value(QStringLiteral("rootDir")).toString();

    static const QRegularExpression digitsOnlyRe(QStringLiteral("^\\d+$"));
    static const QRegularExpression leadNumRe(QStringLiteral("^\\d+\\s+([A-Za-z].+)$"));
    static const QRegularExpression spamRe(QStringLiteral("(www\\.|\\.com\\b|\\.org\\b|\\.net\\b|:::|®)"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QSet<QString> kPlaceholders = {
        QStringLiteral("unknown"), QStringLiteral("unknown artist"),
        QStringLiteral("artist"), QStringLiteral("various"),
        QStringLiteral("various artists"), QStringLiteral("va"),
        QStringLiteral("none"), QStringLiteral("track"), QStringLiteral("audio"),
        QStringLiteral("null"), QStringLiteral("na"), QStringLiteral("n/a")
    };

    QStringList reasons;
    if (digitsOnlyRe.match(artist).hasMatch()) {
        reasons.append(QStringLiteral("Numeric artist"));
    } else if (artist.size() <= 1) {
        reasons.append(QStringLiteral("Single-char artist"));
    }
    if (kPlaceholders.contains(artist.toLower())) {
        reasons.append(QStringLiteral("Placeholder artist"));
    }
    if (spamRe.match(artist).hasMatch() || spamRe.match(album).hasMatch() || spamRe.match(title).hasMatch()) {
        reasons.append(QStringLiteral("URL/spam in tags"));
    }
    if (leadNumRe.match(artist).hasMatch()) {
        reasons.append(QStringLiteral("Track number in artist"));
    }
    if (artist.contains(QLatin1Char('_'))) {
        reasons.append(QStringLiteral("Underscores in artist"));
    }
    if (reasons.isEmpty()) {
        return {};
    }

    // Suggest artist/album from folder path (handles e.g. ".../sunheri yadein/01 Shamshad Begum/song.mp3")
    QString suggestedArtist = cleanString(artist);
    QString suggestedAlbum = cleanString(album);
    if (spamRe.match(suggestedArtist).hasMatch()) {
        suggestedArtist = suggestedArtist.left(spamRe.match(suggestedArtist).capturedStart()).trimmed();
        while (suggestedArtist.endsWith(QLatin1Char(':')) || suggestedArtist.endsWith(QLatin1Char('-'))) {
            suggestedArtist.chop(1);
            suggestedArtist = suggestedArtist.trimmed();
        }
    }
    if (auto lm = leadNumRe.match(suggestedArtist); lm.hasMatch()) {
        suggestedArtist = cleanString(lm.captured(1));
    }

    const QFileInfo fi(fp);
    QString relDir = fi.absolutePath();
    if (!rootDir.isEmpty() && relDir.startsWith(rootDir)) {
        relDir = relDir.mid(rootDir.size());
    }
    const QStringList parts = relDir.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if ((digitsOnlyRe.match(artist).hasMatch() || artist.size() <= 1 || kPlaceholders.contains(artist.toLower()))
        && !parts.isEmpty()) {
        static const QRegularExpression stripLeadNumRe(QStringLiteral("^\\d{1,3}\\s*[-._ ]\\s*(.+)$"));
        QString folderName = cleanString(parts.last());
        if (auto fm = stripLeadNumRe.match(folderName); fm.hasMatch()) {
            folderName = cleanString(fm.captured(1));
        }
        if (!folderName.isEmpty()) {
            suggestedArtist = folderName;
        }
        if (parts.size() >= 2 && (suggestedAlbum.isEmpty() || suggestedAlbum == QLatin1String("Unknown Album"))) {
            suggestedAlbum = cleanString(parts.at(parts.size() - 2));
        }
    }

    return QVariantMap{
        {"filePath", fp},
        {"title", title},
        {"artist", artist},
        {"album", album},
        {"reason", reasons.join(QStringLiteral(", "))},
        {"suggestedArtist", suggestedArtist.isEmpty() ? artist : suggestedArtist},
        {"suggestedAlbum", suggestedAlbum.isEmpty() ? album : suggestedAlbum},
    };
}

void LocalAudioService::optimizeDatabase()
{
    if (m_optimizing || m_scanning || !m_db) {
        return;
    }
    m_optimizing = true;
    m_optimizeSummary = QStringLiteral("Optimizing library database...");
    emit optimizeChanged();
    updateStatusMessage(m_optimizeSummary);

    const QVariantList snapshot = m_allTracks;
    const QString dbPath = m_db->databasePath();

    if (m_optimizeThread) {
        m_optimizeThread->wait();
        delete m_optimizeThread;
        m_optimizeThread = nullptr;
    }

    m_optimizeThread = QThread::create([this, snapshot, dbPath]() {
        // 1. Find missing/0-byte tracks
        QStringList missingPaths;
        QHash<QString, QString> primaryUpdates;
        QHash<qint64, QStringList> sizeBuckets;
        QVariantList validTracks;
        QVariantList issues;

        for (const QVariant &v : snapshot) {
            const QVariantMap m = v.toMap();
            const QString fp = m.value(QStringLiteral("filePath")).toString();
            const qint64 sz = m.value(QStringLiteral("fileSize")).toLongLong();
            const double dur = m.value(QStringLiteral("duration")).toDouble();
            if (fp.isEmpty() || !QFile::exists(fp) || sz <= 0 || dur <= 0.0) {
                if (!fp.isEmpty()) missingPaths.append(fp);
                continue;
            }
            validTracks.append(m);

            const QString origArtist = m.value(QStringLiteral("artist")).toString();
            const QString prim = computePrimaryArtist(origArtist);
            if (m.value(QStringLiteral("primaryArtist")).toString() != prim) {
                primaryUpdates.insert(fp, prim);
            }

            sizeBuckets[sz].append(fp);

            const QVariantMap issue = detectCleanupIssue(m);
            if (!issue.isEmpty()) {
                issues.append(issue);
            }
        }

        // 2. Compute SHA-256 hash for ALL tracks missing a stored hash, then group exact duplicates
        QHash<QString, QString> hashUpdates;
        QHash<QString, QStringList> dupBuckets;
        QHash<QString, qint64> sizeByHash;
        for (const QVariant &v : validTracks) {
            const QVariantMap m = v.toMap();
            const QString fp = m.value(QStringLiteral("filePath")).toString();
            const qint64 sz = m.value(QStringLiteral("fileSize")).toLongLong();
            QString digest = m.value(QStringLiteral("fileHash")).toString().trimmed();
            if (digest.isEmpty()) {
                digest = computeFileSha256(fp);
                if (!digest.isEmpty()) {
                    hashUpdates.insert(fp, digest);
                }
            }
            if (digest.isEmpty()) continue;
            const QString key = QString::number(sz) + QLatin1Char(':') + digest;
            dupBuckets[key].append(fp);
            sizeByHash.insert(key, sz);
        }

        QVariantList dupGroups;
        qint64 wastedBytes = 0;
        int extraFiles = 0;
        for (auto it = dupBuckets.constBegin(); it != dupBuckets.constEnd(); ++it) {
            if (it.value().size() < 2) continue;
            const qint64 sz = sizeByHash.value(it.key());
            wastedBytes += sz * (it.value().size() - 1);
            extraFiles += (it.value().size() - 1);
            dupGroups.append(QVariantMap{
                {"hash", it.key().section(QLatin1Char(':'), 1)},
                {"fileSize", sz},
                {"sizeMb", QString::number(sz / (1024.0 * 1024.0), 'f', 1)},
                {"paths", it.value()},
            });
        }

        // 3. Remove old *.bak.* backup files beside the DB
        int bakRemoved = 0;
        const QFileInfo dbi(dbPath);
        const QDir dbDir = dbi.absoluteDir();
        const QStringList baks = dbDir.entryList({dbi.fileName() + QStringLiteral(".bak.*")}, QDir::Files);
        for (const QString &b : baks) {
            if (QFile::remove(dbDir.filePath(b))) {
                ++bakRemoved;
            }
        }

        // 4. Collect up to 50 albums missing art for background lookup
        QHash<QString, QStringList> missingArt;
        for (const QVariant &v : validTracks) {
            const QVariantMap m = v.toMap();
            if (!m.value(QStringLiteral("artPath")).toString().isEmpty()) continue;
            const QString a = m.value(QStringLiteral("artist")).toString();
            const QString alb = m.value(QStringLiteral("album")).toString();
            if (a != QLatin1String("Unknown Artist") && !alb.isEmpty()) {
                missingArt[a + QStringLiteral("\t") + alb].append(m.value(QStringLiteral("filePath")).toString());
            }
        }

        QMetaObject::invokeMethod(this, [this, missingPaths, primaryUpdates, hashUpdates, dupGroups,
                                           issues, wastedBytes, extraFiles, bakRemoved, missingArt]() {
            if (m_optimizeThread) {
                m_optimizeThread->wait();
                delete m_optimizeThread;
                m_optimizeThread = nullptr;
            }

            int removedBroken = 0;
            if (m_db) {
                removedBroken = m_db->removeBrokenLocalAudioTracks(missingPaths);
                m_db->updateLocalAudioPrimaryArtistsBatch(primaryUpdates);
                m_db->updateLocalAudioHashesBatch(hashUpdates);
                m_db->deleteConfigKey(QString::fromLatin1(kLocalAudioDirKey));
                m_db->checkpointAndVacuum();
            }

            m_duplicateGroups = dupGroups;
            m_cleanupIssues = issues;
            m_optimizing = false;
            m_optimizeSummary = QString("Removed %1 broken/missing track(s), %2 old backup(s); mapped %3 multi-artist/primary tag(s); found %4 duplicate group(s) (%5 extra files, %6 MB) and %7 tag cleanup issue(s). DB checkpointed & vacuumed.")
                .arg(removedBroken)
                .arg(bakRemoved)
                .arg(primaryUpdates.size())
                .arg(dupGroups.size())
                .arg(extraFiles)
                .arg(wastedBytes / (1024.0 * 1024.0), 0, 'f', 1)
                .arg(issues.size());
            emit optimizeChanged();
            updateStatusMessage(m_optimizeSummary);
            loadFromDb();

            int artQueued = 0;
            for (auto ait = missingArt.constBegin(); ait != missingArt.constEnd() && artQueued < 50; ++ait) {
                const QStringList parts = ait.key().split(QLatin1Char('\t'));
                if (parts.size() == 2) {
                    fetchOnlineArtForAlbum(parts.at(0), parts.at(1), ait.value());
                    ++artQueued;
                }
            }
        }, Qt::QueuedConnection);
    });
    m_optimizeThread->start();
}

void LocalAudioService::applyCleanupFix(const QString &filePath, const QString &artist, const QString &album)
{
    if (!m_db || filePath.trimmed().isEmpty()) return;
    const QString cleanArtist = artist.trimmed();
    const QString cleanAlbum = album.trimmed();
    const QString prim = computePrimaryArtist(cleanArtist);
    if (m_db->updateLocalAudioTrackFix(filePath, cleanArtist, cleanAlbum, prim)) {
        for (int i = m_cleanupIssues.size() - 1; i >= 0; --i) {
            if (m_cleanupIssues.at(i).toMap().value(QStringLiteral("filePath")).toString() == filePath) {
                m_cleanupIssues.removeAt(i);
            }
        }
        emit optimizeChanged();
        loadFromDb();
    }
}

void LocalAudioService::applyAllCleanupFixes()
{
    if (!m_db || m_cleanupIssues.isEmpty()) return;
    for (const QVariant &v : m_cleanupIssues) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        const QString sa = m.value(QStringLiteral("suggestedArtist")).toString();
        const QString salb = m.value(QStringLiteral("suggestedAlbum")).toString();
        m_db->updateLocalAudioTrackFix(fp, sa, salb, computePrimaryArtist(sa));
    }
    m_cleanupIssues.clear();
    emit optimizeChanged();
    loadFromDb();
    updateStatusMessage(QStringLiteral("Applied all suggested metadata fixes in database."));
}

void LocalAudioService::removeDuplicateFromDb(const QString &filePath)
{
    if (!m_db || filePath.trimmed().isEmpty()) return;
    m_db->deleteLocalAudioTrackByPath(filePath);
    for (int i = m_duplicateGroups.size() - 1; i >= 0; --i) {
        QVariantMap g = m_duplicateGroups.at(i).toMap();
        QStringList paths = g.value(QStringLiteral("paths")).toStringList();
        paths.removeAll(filePath);
        if (paths.size() < 2) {
            m_duplicateGroups.removeAt(i);
        } else {
            g.insert(QStringLiteral("paths"), paths);
            m_duplicateGroups[i] = g;
        }
    }
    emit optimizeChanged();
    loadFromDb();
}

void LocalAudioService::removeAllDuplicatesFromDb()
{
    if (!m_db || m_duplicateGroups.isEmpty()) return;
    int removed = 0;
    for (const QVariant &v : m_duplicateGroups) {
        const QStringList paths = v.toMap().value(QStringLiteral("paths")).toStringList();
        // Keep the first copy; remove all remaining duplicate rows from DB only
        for (int i = 1; i < paths.size(); ++i) {
            if (m_db->deleteLocalAudioTrackByPath(paths.at(i))) {
                ++removed;
            }
        }
    }
    m_duplicateGroups.clear();
    m_optimizeSummary = QString("Removed %1 duplicate track entry(s) from database (files on disk kept intact).").arg(removed);
    emit optimizeChanged();
    loadFromDb();
    updateStatusMessage(m_optimizeSummary);
}

void LocalAudioService::deleteDuplicateFile(const QString &filePath)
{
    if (filePath.trimmed().isEmpty()) return;
    if (QFile::exists(filePath)) {
        QFile::remove(filePath);
    }
    removeDuplicateFromDb(filePath);
}

QVariantMap LocalAudioService::trackByPath(const QString &filePath) const
{
    const auto it = m_trackIndexByPath.constFind(filePath);
    if (it != m_trackIndexByPath.constEnd() && it.value() >= 0 && it.value() < m_allTracks.size()) {
        return m_allTracks.at(it.value()).toMap();
    }
    return {};
}

bool LocalAudioService::isArtistFavorite(const QString &artist) const
{
    return m_favArtistKeys.contains(artist.trimmed());
}

bool LocalAudioService::isAlbumFavorite(const QString &artist, const QString &album) const
{
    return m_favAlbumKeys.contains(albumFavKey(artist, album));
}

bool LocalAudioService::isTrackFavorite(const QString &filePath) const
{
    return m_favTrackPaths.contains(filePath.trimmed());
}

void LocalAudioService::setViewMode(const QString &mode)
{
    const QString clean = mode.trimmed().toLower();
    if (clean.isEmpty()) return;
    if (clean != QLatin1String("playlist")) {
        m_selectedPlaylistId = -1;
    }
    if (m_viewMode != clean) {
        m_viewMode = clean;
        saveSelectionState();
        emit viewModeChanged();
        emit selectionChanged();
    }
    rebuildTracks();
}

void LocalAudioService::reloadPlaylists()
{
    m_playlists.clear();
    if (m_db) {
        // Ensure special "Favourites" playlist exists
        m_db->createLocalAudioPlaylist(QStringLiteral("Favourites"));
        m_playlists = m_db->loadLocalAudioPlaylists();
        if (m_selectedPlaylistId > 0) {
            m_activePlaylistPaths = m_db->loadLocalAudioPlaylistPaths(m_selectedPlaylistId);
        } else {
            m_activePlaylistPaths.clear();
        }
    }
    emit playlistsChanged();
}

void LocalAudioService::selectPlaylist(int playlistId)
{
    m_selectedPlaylistId = playlistId;
    if (playlistId > 0) {
        m_viewMode = QStringLiteral("playlist");
        if (m_db) {
            m_activePlaylistPaths = m_db->loadLocalAudioPlaylistPaths(playlistId);
        }
    } else {
        m_viewMode = QStringLiteral("library");
        m_activePlaylistPaths.clear();
    }
    saveSelectionState();
    emit viewModeChanged();
    emit selectionChanged();
    rebuildTracks();
}

int LocalAudioService::createPlaylist(const QString &name)
{
    if (!m_db) return -1;
    const int id = m_db->createLocalAudioPlaylist(name);
    reloadPlaylists();
    return id;
}

void LocalAudioService::renamePlaylist(int playlistId, const QString &newName)
{
    if (!m_db) return;
    if (m_db->renameLocalAudioPlaylist(playlistId, newName)) {
        reloadPlaylists();
    }
}

void LocalAudioService::deletePlaylist(int playlistId)
{
    if (!m_db) return;
    if (m_db->deleteLocalAudioPlaylist(playlistId)) {
        if (m_selectedPlaylistId == playlistId) {
            m_selectedPlaylistId = -1;
            m_activePlaylistPaths.clear();
            m_viewMode = QStringLiteral("library");
            emit viewModeChanged();
            emit selectionChanged();
        }
        reloadPlaylists();
        rebuildTracks();
    }
}

void LocalAudioService::addTrackToPlaylist(int playlistId, const QString &filePath)
{
    if (!m_db || playlistId <= 0 || filePath.trimmed().isEmpty()) return;
    m_db->addLocalAudioPlaylistItem(playlistId, filePath);
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
}

void LocalAudioService::addAlbumToPlaylist(int playlistId, const QString &artist, const QString &album)
{
    if (!m_db || playlistId <= 0) return;
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    for (const QVariant &v : matches) {
        const QString fp = v.toMap().value(QStringLiteral("filePath")).toString();
        if (!fp.isEmpty()) {
            m_db->addLocalAudioPlaylistItem(playlistId, fp);
        }
    }
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
    updateStatusMessage(QString("Added %1 track(s) from %2 to playlist.").arg(matches.size()).arg(album));
}

void LocalAudioService::addArtistToPlaylist(int playlistId, const QString &artist)
{
    if (!m_db || playlistId <= 0) return;
    const QVariantList matches = tracksMatchingArtist(artist);
    for (const QVariant &v : matches) {
        const QString fp = v.toMap().value(QStringLiteral("filePath")).toString();
        if (!fp.isEmpty()) {
            m_db->addLocalAudioPlaylistItem(playlistId, fp);
        }
    }
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
    updateStatusMessage(QString("Added %1 track(s) by %2 to playlist.").arg(matches.size()).arg(artist));
}

void LocalAudioService::removeTrackFromPlaylist(int playlistId, const QString &filePath)
{
    if (!m_db || playlistId <= 0) return;
    m_db->removeLocalAudioPlaylistItem(playlistId, filePath);
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
}

void LocalAudioService::reloadPlayQueue()
{
    m_playQueuePaths.clear();
    m_playQueue.clear();
    if (m_db) {
        const QStringList raw = m_db->loadLocalAudioPlayQueue();
        for (const QString &fp : raw) {
            if (!QFile::exists(fp)) continue;
            m_playQueuePaths.append(fp);
            QVariantMap m = trackByPath(fp);
            if (m.isEmpty()) {
                m.insert(QStringLiteral("filePath"), fp);
                m.insert(QStringLiteral("title"), QFileInfo(fp).completeBaseName());
                m.insert(QStringLiteral("artist"), QStringLiteral("Unknown Artist"));
                m.insert(QStringLiteral("album"), QString());
                m.insert(QStringLiteral("format"), formatFromPath(fp));
            }
            m_playQueue.append(m);
        }
    }
    if (m_getConfig) {
        bool ok = false;
        const int savedIdx = m_getConfig(QStringLiteral("local_audio_queue_index"), QStringLiteral("-1")).toInt(&ok);
        if (ok && savedIdx >= 0 && savedIdx < m_playQueuePaths.size()) {
            m_playQueueIndex = savedIdx;
        } else {
            m_playQueueIndex = m_playQueuePaths.isEmpty() ? -1 : 0;
        }
        if (m_getConfig) {
            m_shuffleEnabled = (m_getConfig(QStringLiteral("local_audio_shuffle"), QStringLiteral("0")) == QLatin1String("1"));
            const QString rep = m_getConfig(QStringLiteral("local_audio_repeat"), QStringLiteral("off")).trimmed().toLower();
            if (rep == QLatin1String("all") || rep == QLatin1String("one") || rep == QLatin1String("off")) {
                m_repeatMode = rep;
            }
            emit queueModeChanged();
        }
        // Restore currently selected track metadata (paused) so user sees last played track on launch
        if (m_currentTrackPath.isEmpty() && m_playQueueIndex >= 0 && m_playQueueIndex < m_playQueue.size()) {
            const QVariantMap cur = m_playQueue.at(m_playQueueIndex).toMap();
            m_currentTrackPath = cur.value(QStringLiteral("filePath")).toString();
            m_currentTrackTitle = cur.value(QStringLiteral("title")).toString();
            m_currentTrackArtist = cur.value(QStringLiteral("artist")).toString();
            m_currentTrackAlbum = cur.value(QStringLiteral("album")).toString();
            m_currentTrackArtUrl = cur.value(QStringLiteral("artUrl")).toString();
            m_currentTrackFormat = cur.value(QStringLiteral("format")).toString();
            if (m_currentTrackFormat.isEmpty()) m_currentTrackFormat = formatFromPath(m_currentTrackPath);
            m_currentTrackBitrate = cur.value(QStringLiteral("bitrate")).toInt();
            m_duration = cur.value(QStringLiteral("duration")).toDouble();
            const double savedPos = cur.value(QStringLiteral("lastPosition")).toDouble();
            m_currentTime = (savedPos >= 1.0 && (m_duration <= 0.0 || savedPos < m_duration - 3.0)) ? savedPos : 0.0;
            m_mpvFileLoaded = false;
            emit currentTrackChanged();
            emit playbackProgressChanged();
        }
    }
    emit playQueueChanged();
}

void LocalAudioService::persistPlayQueue() const
{
    if (m_db) {
        m_db->saveLocalAudioPlayQueue(m_playQueuePaths);
    }
    if (m_setConfig) {
        m_setConfig(QStringLiteral("local_audio_queue_index"), QString::number(m_playQueueIndex));
        m_setConfig(QStringLiteral("local_audio_queue_current"), m_currentTrackPath);
        m_setConfig(QStringLiteral("local_audio_shuffle"), m_shuffleEnabled ? QStringLiteral("1") : QStringLiteral("0"));
        m_setConfig(QStringLiteral("local_audio_repeat"), m_repeatMode);
    }
}

void LocalAudioService::resetShufflePool(int excludeIndex)
{
    m_shuffleRemaining.clear();
    for (int i = 0; i < m_playQueuePaths.size(); ++i) {
        if (i != excludeIndex) {
            m_shuffleRemaining.append(i);
        }
    }
    auto *rng = QRandomGenerator::global();
    for (int i = m_shuffleRemaining.size() - 1; i > 0; --i) {
        const int j = rng->bounded(i + 1);
        m_shuffleRemaining.swapItemsAt(i, j);
    }
}

QVariantList LocalAudioService::tracksMatchingArtist(const QString &artist) const
{
    const QString targetKey = normalizeGroupKey(artist);
    QVariantList out;
    for (const QVariant &v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist")).toString().trimmed();
        if (prim.isEmpty()) prim = computePrimaryArtist(m.value(QStringLiteral("artist")).toString());
        if (normalizeGroupKey(prim) == targetKey) {
            out.append(m);
        }
    }
    return out;
}

QVariantList LocalAudioService::tracksMatchingAlbum(const QString &artist, const QString &album) const
{
    const QString aKey = normalizeGroupKey(artist);
    const QString albKey = normalizeGroupKey(album);
    const bool anyArtist = (artist.trimmed().isEmpty() || artist == QLatin1String(kAllPseudo));
    QVariantList out;
    for (const QVariant &v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist")).toString().trimmed();
        if (prim.isEmpty()) prim = computePrimaryArtist(m.value(QStringLiteral("artist")).toString());
        if (!anyArtist && normalizeGroupKey(prim) != aKey) continue;
        if (normalizeGroupKey(m.value(QStringLiteral("album")).toString()) == albKey) {
            out.append(m);
        }
    }
    return out;
}

void LocalAudioService::playAlbumNow(const QString &artist, const QString &album)
{
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    if (matches.isEmpty()) return;
    int firstAdded = -1;
    for (const QVariant &v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp)) continue;
        if (firstAdded < 0) firstAdded = m_playQueuePaths.size();
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (firstAdded >= 0) {
        m_shuffleRemaining.clear();
        playTrackInQueue(firstAdded);
    }
}

void LocalAudioService::playArtistNow(const QString &artist)
{
    const QVariantList matches = tracksMatchingArtist(artist);
    if (matches.isEmpty()) return;
    int firstAdded = -1;
    for (const QVariant &v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp)) continue;
        if (firstAdded < 0) firstAdded = m_playQueuePaths.size();
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (firstAdded >= 0) {
        m_shuffleRemaining.clear();
        playTrackInQueue(firstAdded);
    }
}

void LocalAudioService::replaceQueueWithAlbum(const QString &artist, const QString &album)
{
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    if (matches.isEmpty()) return;
    m_playQueuePaths.clear();
    m_playQueue.clear();
    for (const QVariant &v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp)) continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (m_playQueuePaths.isEmpty()) return;
    int startIdx = 0;
    if (m_shuffleEnabled) {
        startIdx = QRandomGenerator::global()->bounded(m_playQueuePaths.size());
        resetShufflePool(startIdx);
    } else {
        m_shuffleRemaining.clear();
    }
    playTrackInQueue(startIdx);
}

void LocalAudioService::replaceQueueWithArtist(const QString &artist)
{
    const QVariantList matches = tracksMatchingArtist(artist);
    if (matches.isEmpty()) return;
    m_playQueuePaths.clear();
    m_playQueue.clear();
    for (const QVariant &v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp)) continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (m_playQueuePaths.isEmpty()) return;
    int startIdx = 0;
    if (m_shuffleEnabled) {
        startIdx = QRandomGenerator::global()->bounded(m_playQueuePaths.size());
        resetShufflePool(startIdx);
    } else {
        m_shuffleRemaining.clear();
    }
    playTrackInQueue(startIdx);
}

void LocalAudioService::setShuffleEnabled(bool enabled)
{
    if (m_shuffleEnabled == enabled) return;
    m_shuffleEnabled = enabled;
    if (m_shuffleEnabled) {
        resetShufflePool(m_playQueueIndex);
    } else {
        m_shuffleRemaining.clear();
    }
    persistPlayQueue();
    emit queueModeChanged();
}

void LocalAudioService::toggleShuffle()
{
    setShuffleEnabled(!m_shuffleEnabled);
}

void LocalAudioService::setRepeatMode(const QString &mode)
{
    const QString clean = mode.trimmed().toLower();
    if (clean != QLatin1String("off") && clean != QLatin1String("all") && clean != QLatin1String("one")) {
        return;
    }
    if (m_repeatMode == clean) return;
    m_repeatMode = clean;
    persistPlayQueue();
    emit queueModeChanged();
}

void LocalAudioService::cycleRepeatMode()
{
    if (m_repeatMode == QLatin1String("off")) {
        setRepeatMode(QStringLiteral("all"));
    } else if (m_repeatMode == QLatin1String("all")) {
        setRepeatMode(QStringLiteral("one"));
    } else {
        setRepeatMode(QStringLiteral("off"));
    }
}

void LocalAudioService::enqueueTrack(const QString &filePath)
{
    const QString fp = filePath.trimmed();
    if (fp.isEmpty() || !QFile::exists(fp)) return;
    m_playQueuePaths.append(fp);
    QVariantMap m = trackByPath(fp);
    if (m.isEmpty()) {
        m.insert(QStringLiteral("filePath"), fp);
        m.insert(QStringLiteral("title"), QFileInfo(fp).completeBaseName());
        m.insert(QStringLiteral("format"), formatFromPath(fp));
    }
    m_playQueue.append(m);
    if (m_playQueueIndex < 0) m_playQueueIndex = 0;
    persistPlayQueue();
    emit playQueueChanged();
    updateStatusMessage(QString("Added to queue: %1").arg(m.value(QStringLiteral("title")).toString()));
}

void LocalAudioService::enqueueTrackNext(const QString &filePath)
{
    const QString fp = filePath.trimmed();
    if (fp.isEmpty() || !QFile::exists(fp)) return;
    const int insertAt = (m_playQueueIndex >= 0 && m_playQueueIndex < m_playQueuePaths.size())
                             ? (m_playQueueIndex + 1)
                             : 0;
    m_playQueuePaths.insert(insertAt, fp);
    QVariantMap m = trackByPath(fp);
    if (m.isEmpty()) {
        m.insert(QStringLiteral("filePath"), fp);
        m.insert(QStringLiteral("title"), QFileInfo(fp).completeBaseName());
        m.insert(QStringLiteral("format"), formatFromPath(fp));
    }
    m_playQueue.insert(insertAt, m);
    if (m_playQueueIndex < 0) m_playQueueIndex = 0;
    persistPlayQueue();
    emit playQueueChanged();
    updateStatusMessage(QString("Queued next: %1").arg(m.value(QStringLiteral("title")).toString()));
}

void LocalAudioService::enqueueAlbum(const QString &artist, const QString &album)
{
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    int added = 0;
    for (const QVariant &v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (QFile::exists(fp)) {
            m_playQueuePaths.append(fp);
            m_playQueue.append(m);
            ++added;
        }
    }
    if (added > 0) {
        if (m_playQueueIndex < 0) m_playQueueIndex = 0;
        if (m_shuffleEnabled) resetShufflePool(m_playQueueIndex);
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(QString("Queued %1 track(s) from %2.").arg(added).arg(album));
    }
}

void LocalAudioService::enqueueArtist(const QString &artist)
{
    const QVariantList matches = tracksMatchingArtist(artist);
    int added = 0;
    for (const QVariant &v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (QFile::exists(fp)) {
            m_playQueuePaths.append(fp);
            m_playQueue.append(m);
            ++added;
        }
    }
    if (added > 0) {
        if (m_playQueueIndex < 0) m_playQueueIndex = 0;
        if (m_shuffleEnabled) resetShufflePool(m_playQueueIndex);
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(QString("Queued %1 track(s) by %2.").arg(added).arg(artist));
    }
}

void LocalAudioService::enqueuePlaylist(int playlistId)
{
    if (!m_db || playlistId <= 0) return;
    int added = 0;
    for (const QString &fp : m_db->loadLocalAudioPlaylistPaths(playlistId)) {
        if (!QFile::exists(fp)) continue;
        m_playQueuePaths.append(fp);
        QVariantMap m = trackByPath(fp);
        if (m.isEmpty()) {
            m.insert(QStringLiteral("filePath"), fp);
            m.insert(QStringLiteral("title"), QFileInfo(fp).completeBaseName());
            m.insert(QStringLiteral("format"), formatFromPath(fp));
        }
        m_playQueue.append(m);
        ++added;
    }
    if (added > 0) {
        if (m_playQueueIndex < 0) m_playQueueIndex = 0;
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(QString("Queued %1 track(s) from playlist.").arg(added));
    }
}

void LocalAudioService::playTrackInQueue(int index)
{
    if (index < 0 || index >= m_playQueuePaths.size()) return;
    m_playQueueIndex = index;
    if (m_shuffleEnabled) {
        m_shuffleRemaining.removeAll(index);
    }
    const QString fp = m_playQueuePaths.at(index);
    persistPlayQueue();
    emit playQueueChanged();
    playTrack(fp);
}

void LocalAudioService::removeFromQueue(int index)
{
    if (index < 0 || index >= m_playQueuePaths.size()) return;
    m_playQueuePaths.removeAt(index);
    m_playQueue.removeAt(index);
    if (m_playQueuePaths.isEmpty()) {
        m_playQueueIndex = -1;
    } else if (index < m_playQueueIndex) {
        m_playQueueIndex -= 1;
    } else if (m_playQueueIndex >= m_playQueuePaths.size()) {
        m_playQueueIndex = m_playQueuePaths.size() - 1;
    }
    if (m_shuffleEnabled) {
        resetShufflePool(m_playQueueIndex);
    }
    persistPlayQueue();
    emit playQueueChanged();
}

void LocalAudioService::clearQueue()
{
    m_playQueuePaths.clear();
    m_playQueue.clear();
    m_shuffleRemaining.clear();
    m_playQueueIndex = -1;
    persistPlayQueue();
    emit playQueueChanged();
}

void LocalAudioService::reloadFavorites()
{
    m_favArtistKeys.clear();
    m_favAlbumKeys.clear();
    m_favTrackPaths.clear();
    m_favoriteArtists.clear();
    m_favoriteAlbums.clear();
    m_favoriteTracks.clear();
    if (m_db) {
        for (const QVariant &v : m_db->loadLocalAudioFavorites()) {
            const QVariantMap fm = v.toMap();
            const QString type = fm.value(QStringLiteral("itemType")).toString();
            const QString key = fm.value(QStringLiteral("itemKey")).toString();
            if (type == QLatin1String("artist")) {
                m_favArtistKeys.insert(key);
                m_favoriteArtists.append(fm);
            } else if (type == QLatin1String("album")) {
                m_favAlbumKeys.insert(key);
                m_favoriteAlbums.append(fm);
            } else if (type == QLatin1String("track")) {
                m_favTrackPaths.insert(key);
                QVariantMap t = trackByPath(key);
                if (!t.isEmpty()) {
                    m_favoriteTracks.append(t);
                } else if (QFile::exists(key)) {
                    m_favoriteTracks.append(QVariantMap{
                        {"filePath", key},
                        {"title", fm.value(QStringLiteral("title")).toString()},
                        {"artist", fm.value(QStringLiteral("artist")).toString()},
                        {"album", fm.value(QStringLiteral("album")).toString()},
                        {"format", formatFromPath(key)},
                    });
                }
            }
        }
    }
    emit favoritesChanged();
}

void LocalAudioService::toggleFavoriteArtist(const QString &artist)
{
    const QString clean = artist.trimmed();
    if (!m_db || clean.isEmpty() || clean == QLatin1String(kAllPseudo)) return;
    const bool next = !m_favArtistKeys.contains(clean);
    m_db->setLocalAudioFavorite(QStringLiteral("artist"), clean, clean, QString(), QString(), next);
    reloadFavorites();
}

void LocalAudioService::toggleFavoriteAlbum(const QString &artist, const QString &album)
{
    const QString a = artist.trimmed();
    const QString alb = album.trimmed();
    if (!m_db || alb.isEmpty() || alb == QLatin1String(kAllPseudo)) return;
    const QString key = albumFavKey(a, alb);
    const bool next = !m_favAlbumKeys.contains(key);
    m_db->setLocalAudioFavorite(QStringLiteral("album"), key, a, alb, QString(), next);
    reloadFavorites();
}

void LocalAudioService::toggleFavoriteTrack(const QString &filePath)
{
    const QString fp = filePath.trimmed();
    if (!m_db || fp.isEmpty()) return;
    const bool next = !m_favTrackPaths.contains(fp);
    const QVariantMap t = trackByPath(fp);
    m_db->setLocalAudioFavorite(QStringLiteral("track"), fp,
                                t.value(QStringLiteral("artist")).toString(),
                                t.value(QStringLiteral("album")).toString(),
                                t.value(QStringLiteral("title")).toString(),
                                next);
    // Keep special non-deletable "Favourites" playlist in sync with starred tracks
    const int favPlId = m_db->createLocalAudioPlaylist(QStringLiteral("Favourites"));
    if (favPlId > 0) {
        if (next) {
            m_db->addLocalAudioPlaylistItem(favPlId, fp);
        } else {
            m_db->removeLocalAudioPlaylistItem(favPlId, fp);
        }
        reloadPlaylists();
        if (m_selectedPlaylistId == favPlId) {
            rebuildTracks();
        }
    }
    reloadFavorites();
}

void LocalAudioService::addDirectory(const QString &dirPathOrUrl)
{
    scanDirectory(dirPathOrUrl);
}

void LocalAudioService::removeDirectory(const QString &dirPath)
{
    const QString clean = dirPath.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    m_savedDirectories.removeAll(clean);
    m_rootDirectory = m_savedDirectories.isEmpty() ? QString() : m_savedDirectories.first();
    saveDirectories();
    if (m_db) {
        m_db->clearLocalAudioTracks(clean);
    }
    loadFromDb();
    updateStatusMessage(QString("Removed directory %1.").arg(QFileInfo(clean).fileName()));
}

void LocalAudioService::rescanDirectory(const QString &dirPath)
{
    scanDirectory(dirPath);
}

void LocalAudioService::rescanAllDirectories()
{
    if (m_savedDirectories.isEmpty()) {
        return;
    }
    const QStringList dirs = m_savedDirectories;
    for (const QString &d : dirs) {
        scanDirectory(d);
    }
}

void LocalAudioService::clearAllTracks()
{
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
    if (m_db) {
        m_db->clearLocalAudioTracks();
    }
    emit selectionChanged();
    loadFromDb();
    updateStatusMessage(QStringLiteral("Removed all local audio tracks."));
}

void LocalAudioService::scanDirectory(const QString &dirPathOrUrl)
{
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
    if ((m_scanning && m_scanCurrentDir == canonicalRoot) || m_scanQueue.contains(canonicalRoot)) {
        updateStatusMessage(QString("Already scanning or queued: %1").arg(QFileInfo(canonicalRoot).fileName()));
        return;
    }

    m_scanQueue.append(canonicalRoot);
    emit scanningChanged(m_scanning);
    if (m_scanning) {
        updateStatusMessage(QString("Queued %1 (%2 in queue).").arg(QFileInfo(canonicalRoot).fileName()).arg(m_scanQueue.size()));
    } else {
        startNextScan();
    }
}

void LocalAudioService::startNextScan()
{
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
    updateStatusMessage(QString("Scanning %1...").arg(QFileInfo(canonicalRoot).fileName()));

    // Snapshot existing DB rows on GUI thread so the worker never touches QSqlDatabase directly
    QHash<QString, QVariantMap> existing;
    if (m_db) {
        for (const QVariant &v : m_db->loadLocalAudioTracks(canonicalRoot)) {
            const QVariantMap m = v.toMap();
            existing.insert(m.value(QStringLiteral("filePath")).toString(), m);
        }
    }

    if (m_scanThread) {
        m_scanThread->wait();
        delete m_scanThread;
        m_scanThread = nullptr;
    }
    if (m_optimizeThread) {
        m_optimizeThread->wait();
        delete m_optimizeThread;
        m_optimizeThread = nullptr;
    }

    m_scanThread = QThread::create([this, canonicalRoot, existing]() {
        // Phase 1: discover supported audio files
        QStringList files;
        QDirIterator it(canonicalRoot, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            if (m_cancelScan.load()) {
                QMetaObject::invokeMethod(this, [this, canonicalRoot]() {
                    onScanFinished(canonicalRoot, {}, {}, true);
                }, Qt::QueuedConnection);
                return;
            }
            const QString fp = it.next();
            const QFileInfo fi(fp);
            if (isSupportedAudioExtension(fi.suffix())) {
                files.append(fi.absoluteFilePath());
            }
        }

        const int total = files.size();
        QMetaObject::invokeMethod(this, [this, canonicalRoot, total]() {
            onScanProgress(canonicalRoot, total > 0 ? QStringLiteral("Reading metadata...") : QStringLiteral("No audio files found."), 0, total);
        }, Qt::QueuedConnection);

        // Phase 2: parse tags/art (skipping unchanged files)
        QVariantList scanned;
        scanned.reserve(total);
        QHash<QString, QStringList> albumsNeedingArt;

        for (int i = 0; i < total; ++i) {
            if (m_cancelScan.load()) {
                QMetaObject::invokeMethod(this, [this, canonicalRoot]() {
                    onScanFinished(canonicalRoot, {}, {}, true);
                }, Qt::QueuedConnection);
                return;
            }

            const QString &absPath = files.at(i);
            const QFileInfo fi(absPath);
            if (fi.size() <= 0) {
                continue;
            }
            QVariantMap track;
            const auto exIt = existing.constFind(absPath);
            if (exIt != existing.constEnd()
                && exIt->value(QStringLiteral("fileSize")).toLongLong() == fi.size()
                && exIt->value(QStringLiteral("mtime")).toLongLong() == fi.lastModified().toSecsSinceEpoch()) {
                track = *exIt;
                track.insert(QStringLiteral("artUrl"), toLocalUrl(track.value(QStringLiteral("artPath")).toString()));
                if (track.value(QStringLiteral("fileHash")).toString().trimmed().isEmpty()) {
                    track.insert(QStringLiteral("fileHash"), computeFileSha256(absPath));
                }
                if (track.value(QStringLiteral("primaryArtist")).toString().trimmed().isEmpty()) {
                    track.insert(QStringLiteral("primaryArtist"), computePrimaryArtist(track.value(QStringLiteral("artist")).toString()));
                }
            } else {
                track = parseTrackFile(absPath, canonicalRoot);
            }
            scanned.append(track);

            if (track.value(QStringLiteral("artPath")).toString().isEmpty()) {
                const QString artist = track.value(QStringLiteral("artist")).toString();
                const QString album = track.value(QStringLiteral("album")).toString();
                if (artist != QLatin1String("Unknown Artist") && !album.isEmpty()) {
                    albumsNeedingArt[artist + QStringLiteral("\t") + album].append(absPath);
                }
            }

            const int current = i + 1;
            if (total <= 100 || current == 1 || current == total || (current % 10 == 0)) {
                const QString name = fi.fileName();
                QMetaObject::invokeMethod(this, [this, canonicalRoot, name, current, total]() {
                    onScanProgress(canonicalRoot, name, current, total);
                }, Qt::QueuedConnection);
            }
        }

        QMetaObject::invokeMethod(this, [this, canonicalRoot, scanned, albumsNeedingArt]() {
            onScanFinished(canonicalRoot, scanned, albumsNeedingArt, false);
        }, Qt::QueuedConnection);
    });
    m_scanThread->start();
}

void LocalAudioService::onScanProgress(const QString &dir, const QString &currentFile, int current, int total)
{
    m_scanCurrentDir = dir;
    m_scanCurrentFile = currentFile;
    m_scanProgressCurrent = current;
    m_scanProgressTotal = total;
    emit scanProgressChanged();
}

void LocalAudioService::onScanFinished(const QString &canonicalRoot,
                                       const QVariantList &scanned,
                                       const QHash<QString, QStringList> &albumsNeedingArt,
                                       bool cancelled)
{
    if (m_scanThread) {
        m_scanThread->wait();
        delete m_scanThread;
        m_scanThread = nullptr;
    }
    if (m_optimizeThread) {
        m_optimizeThread->wait();
        delete m_optimizeThread;
        m_optimizeThread = nullptr;
    }

    if (!cancelled && m_db && m_savedDirectories.contains(canonicalRoot)) {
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
        updateStatusMessage(QString("Scanned %1: %2 track(s).").arg(QFileInfo(canonicalRoot).fileName()).arg(scanned.size()));

        // Trigger online album art lookups for albums without embedded/folder art
        for (auto ait = albumsNeedingArt.constBegin(); ait != albumsNeedingArt.constEnd(); ++ait) {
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

void LocalAudioService::rescanCurrentDirectory()
{
    if (!m_rootDirectory.isEmpty()) {
        scanDirectory(m_rootDirectory);
    }
}

void LocalAudioService::startFetchAllMissingArt()
{
    if (m_fetchingArt) {
        return;
    }
    QHash<QString, QPair<QString, QPair<QString, QStringList>>> grouped;
    for (const QVariant &v : m_allTracks) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("artPath")).toString().isEmpty()) {
            continue;
        }
        const QString rawArtist = m.value(QStringLiteral("primaryArtist")).toString().trimmed().isEmpty()
                                      ? computePrimaryArtist(m.value(QStringLiteral("artist")).toString())
                                      : m.value(QStringLiteral("primaryArtist")).toString().trimmed();
        const QString album = m.value(QStringLiteral("album")).toString().trimmed();
        if (rawArtist.isEmpty() || rawArtist == QLatin1String("Unknown Artist")
            || album.isEmpty() || album == QLatin1String("Unknown Album")) {
            continue;
        }
        const QString key = (rawArtist + QLatin1Char('\t') + album).toLower();
        if (!grouped.contains(key)) {
            grouped.insert(key, {rawArtist, {album, {}}});
        }
        grouped[key].second.second.append(m.value(QStringLiteral("filePath")).toString());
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

    if (!m_artFetchTimer) {
        m_artFetchTimer = new QTimer(this);
        m_artFetchTimer->setSingleShot(true);
        connect(m_artFetchTimer, &QTimer::timeout, this, &LocalAudioService::processNextArtFetch);
    }

    m_fetchingArt = true;
    m_artFetchCurrent = 0;
    m_artFetchTotal = m_artFetchQueue.size();
    m_artFetchStatus = QString("Fetching album art (0 / %1)...").arg(m_artFetchTotal);
    emit artFetchChanged();
    processNextArtFetch();
}

void LocalAudioService::stopFetchAllMissingArt()
{
    if (m_artFetchTimer) {
        m_artFetchTimer->stop();
    }
    m_artFetchQueue.clear();
    if (m_fetchingArt) {
        m_fetchingArt = false;
        m_artFetchStatus = QString("Stopped (%1 / %2 processed).").arg(m_artFetchCurrent).arg(m_artFetchTotal);
        emit artFetchChanged();
    }
}

void LocalAudioService::processNextArtFetch()
{
    if (!m_fetchingArt) {
        return;
    }
    if (m_artFetchQueue.isEmpty()) {
        m_fetchingArt = false;
        m_artFetchStatus = QString("Completed album art fetch (%1 / %2 albums).").arg(m_artFetchCurrent).arg(m_artFetchTotal);
        emit artFetchChanged();
        return;
    }

    const auto item = m_artFetchQueue.takeFirst();
    const QString artist = item.first;
    const QString album = item.second.first;
    const QStringList paths = item.second.second;
    ++m_artFetchCurrent;
    m_artFetchStatus = QString("(%1 / %2) %3 — %4").arg(m_artFetchCurrent).arg(m_artFetchTotal).arg(artist, album);
    emit artFetchChanged();

    fetchOnlineArtForAlbum(artist, album, paths);

    // Respect MusicBrainz 1 req/sec rate limit cleanly
    if (m_artFetchTimer && m_fetchingArt) {
        m_artFetchTimer->start(1100);
    }
}

void LocalAudioService::applyDownloadedAlbumArt(const QString &key, const QByteArray &bytes, const QStringList &filePaths)
{
    const QString saved = saveArtBytesToDisk(QStringLiteral("online:") + key, bytes);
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
            if (m_db) {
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

void LocalAudioService::fetchMusicBrainzArtFallback(const QString &artist, const QString &album,
                                                    const QString &key, const QStringList &filePaths)
{
    const QString cleanArtist = computePrimaryArtist(artist);
    QUrl mbUrl(QStringLiteral("https://musicbrainz.org/ws/2/release/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"),
                   QStringLiteral("artist:\"%1\" AND release:\"%2\"").arg(cleanArtist, album));
    q.addQueryItem(QStringLiteral("fmt"), QStringLiteral("json"));
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
    mbUrl.setQuery(q);

    QNetworkRequest req(mbUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SckdIn/1.0 (https://github.com/sckdin)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(10000);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, filePaths]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_pendingArtLookups.remove(key);
            m_failedArtLookups.insert(key, QStringLiteral("mb_err"));
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QJsonArray releases = doc.object().value(QStringLiteral("releases")).toArray();
        if (releases.isEmpty()) {
            m_pendingArtLookups.remove(key);
            m_failedArtLookups.insert(key, QStringLiteral("none"));
            return;
        }
        const QJsonObject rel = releases.first().toObject();
        const QString mbid = rel.value(QStringLiteral("id")).toString().trimmed();
        if (mbid.isEmpty()) {
            m_pendingArtLookups.remove(key);
            m_failedArtLookups.insert(key, QStringLiteral("no_mbid"));
            return;
        }

        const QString relDate = rel.value(QStringLiteral("date")).toString();
        const int relYear = (relDate.size() >= 4) ? relDate.left(4).toInt() : 0;
        if (relYear > 1900 && relYear < 2100) {
            for (int i = 0; i < m_allTracks.size(); ++i) {
                QVariantMap m = m_allTracks[i].toMap();
                if (filePaths.contains(m.value(QStringLiteral("filePath")).toString())
                    && m.value(QStringLiteral("year")).toInt() <= 0) {
                    m["year"] = relYear;
                    m_allTracks[i] = m;
                }
            }
        }

        const QUrl caaUrl(QStringLiteral("https://coverartarchive.org/release/%1/front-500").arg(mbid));
        QNetworkRequest imgReq(caaUrl);
        imgReq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SckdIn/1.0 (https://github.com/sckdin)"));
        imgReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        imgReq.setTransferTimeout(12000);
        QNetworkReply *imgReply = m_nam->get(imgReq);
        connect(imgReply, &QNetworkReply::finished, this, [this, imgReply, key, filePaths]() {
            imgReply->deleteLater();
            m_pendingArtLookups.remove(key);
            if (imgReply->error() != QNetworkReply::NoError) {
                m_failedArtLookups.insert(key, QStringLiteral("caa_none"));
                return;
            }
            applyDownloadedAlbumArt(key, imgReply->readAll(), filePaths);
        });
    });
}

void LocalAudioService::fetchOnlineArtForAlbum(const QString &artist, const QString &album, const QStringList &filePaths)
{
    const QString key = (computePrimaryArtist(artist) + QLatin1Char('|') + album).toLower();
    if (m_pendingArtLookups.contains(key) || m_failedArtLookups.contains(key)) {
        return;
    }

    const QString cached = artDiskPath(QStringLiteral("online:") + key);
    if (!cached.isEmpty() && QFile::exists(cached)) {
        const QString artUrl = toLocalUrl(cached);
        for (int i = 0; i < m_allTracks.size(); ++i) {
            QVariantMap m = m_allTracks[i].toMap();
            if (filePaths.contains(m.value(QStringLiteral("filePath")).toString())) {
                m["artPath"] = cached;
                m["artUrl"] = artUrl;
                m["artSource"] = QStringLiteral("online");
                m_allTracks[i] = m;
                if (m_db) m_db->updateLocalAudioArt(m.value("filePath").toString(), cached, QStringLiteral("online"));
            }
        }
        rebuildAlbums();
        rebuildTracks();
        return;
    }

    m_pendingArtLookups.insert(key);
    QUrl url(QStringLiteral("https://itunes.apple.com/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("term"), computePrimaryArtist(artist) + QLatin1Char(' ') + album);
    q.addQueryItem(QStringLiteral("entity"), QStringLiteral("album"));
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SckdIn/1.0"));
    req.setTransferTimeout(8000);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, artist, album, key, filePaths]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            fetchMusicBrainzArtFallback(artist, album, key, filePaths);
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QJsonArray results = doc.object().value(QStringLiteral("results")).toArray();
        if (results.isEmpty()) {
            fetchMusicBrainzArtFallback(artist, album, key, filePaths);
            return;
        }
        QString artRemote = results.first().toObject().value(QStringLiteral("artworkUrl100")).toString();
        if (artRemote.isEmpty()) {
            fetchMusicBrainzArtFallback(artist, album, key, filePaths);
            return;
        }
        artRemote.replace(QStringLiteral("100x100bb"), QStringLiteral("300x300bb"));

        QNetworkRequest imgReq((QUrl(artRemote)));
        imgReq.setTransferTimeout(10000);
        QNetworkReply *imgReply = m_nam->get(imgReq);
        connect(imgReply, &QNetworkReply::finished, this, [this, imgReply, artist, album, key, filePaths]() {
            imgReply->deleteLater();
            if (imgReply->error() != QNetworkReply::NoError) {
                fetchMusicBrainzArtFallback(artist, album, key, filePaths);
                return;
            }
            m_pendingArtLookups.remove(key);
            applyDownloadedAlbumArt(key, imgReply->readAll(), filePaths);
        });
    });
}

void LocalAudioService::setArtistSort(const QString &field, bool ascending)
{
    const QString f = (field == QLatin1String("count")) ? QStringLiteral("count") : QStringLiteral("name");
    if (m_artistSortField != f || m_artistSortAsc != ascending) {
        m_artistSortField = f;
        m_artistSortAsc = ascending;
        emit sortChanged();
        rebuildArtists();
    }
}

void LocalAudioService::setAlbumSort(const QString &field, bool ascending)
{
    const QString f = (field == QLatin1String("count")) ? QStringLiteral("count") : QStringLiteral("name");
    if (m_albumSortField != f || m_albumSortAsc != ascending) {
        m_albumSortField = f;
        m_albumSortAsc = ascending;
        emit sortChanged();
        rebuildAlbums();
    }
}

void LocalAudioService::selectArtist(const QString &artist)
{
    const QString clean = artist.trimmed().isEmpty() ? QString::fromLatin1(kAllPseudo) : artist.trimmed();
    if (m_selectedArtist != clean || m_selectedAlbum != QLatin1String(kAllPseudo)) {
        m_selectedArtist = clean;
        m_selectedAlbum = QString::fromLatin1(kAllPseudo);
        saveSelectionState();
        emit selectionChanged();
        rebuildAlbums();
        rebuildTracks();
    }
}

void LocalAudioService::selectAlbum(const QString &album)
{
    const QString clean = album.trimmed().isEmpty() ? QString::fromLatin1(kAllPseudo) : album.trimmed();
    if (m_selectedAlbum != clean) {
        m_selectedAlbum = clean;
        saveSelectionState();
        emit selectionChanged();
        rebuildTracks();
    }
}

void LocalAudioService::setSearchFilter(const QString &query)
{
    const QString clean = query.trimmed();
    if (m_searchQuery != clean) {
        m_searchQuery = clean;
        emit searchQueryChanged(m_searchQuery);
        rebuildTracks();
    }
}

void LocalAudioService::rebuildArtists()
{
    QHash<QString, int> counts;
    QHash<QString, QHash<QString, int>> displayVotes;
    for (const QVariant &v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist")).toString().trimmed();
        if (prim.isEmpty()) {
            prim = computePrimaryArtist(m.value(QStringLiteral("artist")).toString());
        }
        const QString key = normalizeGroupKey(prim);
        counts[key]++;
        displayVotes[key][cleanString(prim)]++;
    }
    QHash<QString, QString> bestName;
    for (auto it = displayVotes.constBegin(); it != displayVotes.constEnd(); ++it) {
        QString winner;
        int maxVotes = -1;
        for (auto vit = it.value().constBegin(); vit != it.value().constEnd(); ++vit) {
            if (vit.value() > maxVotes) {
                maxVotes = vit.value();
                winner = vit.key();
            }
        }
        bestName.insert(it.key(), winner.isEmpty() ? QStringLiteral("Unknown Artist") : winner);
    }
    QStringList names = bestName.values();
    std::sort(names.begin(), names.end(), [this, &counts](const QString &a, const QString &b) {
        if (m_artistSortField == QLatin1String("count")) {
            const int ca = counts.value(normalizeGroupKey(a));
            const int cb = counts.value(normalizeGroupKey(b));
            if (ca != cb) return m_artistSortAsc ? (ca < cb) : (ca > cb);
        }
        const int cmp = a.compare(b, Qt::CaseInsensitive);
        return m_artistSortAsc ? (cmp < 0) : (cmp > 0);
    });

    QVariantList out;
    out.append(QVariantMap{{"name", QString::fromLatin1(kAllPseudo)}, {"count", m_allTracks.size()}, {"isPseudo", true}});
    for (const QString &n : names) {
        out.append(QVariantMap{{"name", n}, {"count", counts.value(normalizeGroupKey(n))}, {"isPseudo", false}});
    }
    m_artists = out;
    emit artistsChanged();
}

void LocalAudioService::rebuildAlbums()
{
    const QString selArtistKey = normalizeGroupKey(m_selectedArtist);
    QHash<QString, int> counts;
    QHash<QString, QString> artByAlbum;
    QHash<QString, QHash<QString, int>> displayVotes;
    int total = 0;
    for (const QVariant &v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist")).toString().trimmed();
        if (prim.isEmpty()) {
            prim = computePrimaryArtist(m.value(QStringLiteral("artist")).toString());
        }
        if (m_selectedArtist != QLatin1String(kAllPseudo) && normalizeGroupKey(prim) != selArtistKey) {
            continue;
        }
        const QString alb = cleanString(m.value(QStringLiteral("album")).toString());
        const QString effAlb = alb.isEmpty() ? QStringLiteral("Unknown Album") : alb;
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
    for (auto it = displayVotes.constBegin(); it != displayVotes.constEnd(); ++it) {
        QString winner;
        int maxVotes = -1;
        for (auto vit = it.value().constBegin(); vit != it.value().constEnd(); ++vit) {
            if (vit.value() > maxVotes) {
                maxVotes = vit.value();
                winner = vit.key();
            }
        }
        bestName.insert(it.key(), winner.isEmpty() ? QStringLiteral("Unknown Album") : winner);
    }
    QStringList names = bestName.values();
    std::sort(names.begin(), names.end(), [this, &counts](const QString &a, const QString &b) {
        if (m_albumSortField == QLatin1String("count")) {
            const int ca = counts.value(normalizeGroupKey(a));
            const int cb = counts.value(normalizeGroupKey(b));
            if (ca != cb) return m_albumSortAsc ? (ca < cb) : (ca > cb);
        }
        const int cmp = a.compare(b, Qt::CaseInsensitive);
        return m_albumSortAsc ? (cmp < 0) : (cmp > 0);
    });

    QVariantList out;
    out.append(QVariantMap{{"name", QString::fromLatin1(kAllPseudo)}, {"count", total}, {"isPseudo", true}, {"artUrl", QString()}});
    for (const QString &n : names) {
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

void LocalAudioService::rebuildTracks()
{
    QVariantList source = m_allTracks;
    if (m_viewMode == QLatin1String("playlist") && m_selectedPlaylistId > 0) {
        source.clear();
        for (const QString &fp : m_activePlaylistPaths) {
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
        for (const QVariant &v : m_allTracks) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("playCount")).toInt() > 0) {
                source.append(m);
            }
        }
        std::sort(source.begin(), source.end(), [](const QVariant &a, const QVariant &b) {
            const QVariantMap ma = a.toMap();
            const QVariantMap mb = b.toMap();
            const int ca = ma.value(QStringLiteral("playCount")).toInt();
            const int cb = mb.value(QStringLiteral("playCount")).toInt();
            if (ca != cb) return ca > cb;
            return ma.value(QStringLiteral("lastPlayedAt")).toLongLong() > mb.value(QStringLiteral("lastPlayedAt")).toLongLong();
        });
    }

    QVariantList out;
    for (const QVariant &v : source) {
        const QVariantMap m = v.toMap();
        const QString artist = m.value(QStringLiteral("artist")).toString();
        const QString album = m.value(QStringLiteral("album")).toString();
        if (m_viewMode == QLatin1String("library")) {
            QString prim = m.value(QStringLiteral("primaryArtist")).toString().trimmed();
            if (prim.isEmpty()) prim = computePrimaryArtist(artist);
            if (m_selectedArtist != QLatin1String(kAllPseudo) && normalizeGroupKey(prim) != normalizeGroupKey(m_selectedArtist)) {
                continue;
            }
            if (m_selectedAlbum != QLatin1String(kAllPseudo) && normalizeGroupKey(album) != normalizeGroupKey(m_selectedAlbum)) {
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
    emit tracksChanged();
}

void LocalAudioService::recomputeMostPlayedCount()
{
    int count = 0;
    for (const QVariant &v : m_allTracks) {
        if (v.toMap().value(QStringLiteral("playCount")).toInt() > 0) {
            ++count;
        }
    }
    m_mostPlayedCount = count;
}

void LocalAudioService::saveCurrentTrackProgress(bool force)
{
    if (!m_db || m_currentTrackPath.isEmpty()) {
        return;
    }
    const double pos = qMax(0.0, m_currentTime);
    if (!force && m_lastSavedPosition >= 0.0 && qFabs(pos - m_lastSavedPosition) < 5.0) {
        return;
    }
    m_lastSavedPosition = pos;
    const double saved = (m_duration > 0.0 && pos >= m_duration - 3.0) ? 0.0 : pos;
    m_db->updateLocalAudioTrackProgress(m_currentTrackPath, saved);
    const int idx = m_trackIndexByPath.value(m_currentTrackPath, -1);
    if (idx >= 0 && idx < m_allTracks.size()) {
        QVariantMap m = m_allTracks[idx].toMap();
        m.insert(QStringLiteral("lastPosition"), saved);
        m_allTracks[idx] = m;
    }
}

void LocalAudioService::resetTrackProgress(const QString &filePath)
{
    const QString fp = filePath.trimmed();
    if (fp.isEmpty()) return;
    if (m_db) {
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
    rebuildTracks();
}

void LocalAudioService::syncExternalPlaybackProgress(const QString &filePath, double positionSecs,
                                                     double durationSecs, bool forceSave)
{
    const QString fp = filePath.trimmed();
    if (fp.isEmpty() || fp != m_currentTrackPath) {
        return;
    }
    if (durationSecs > 0.0) {
        m_duration = durationSecs;
    }
    m_currentTime = qMax(0.0, positionSecs);
    saveCurrentTrackProgress(forceSave);
    if (forceSave || m_lastEmittedTime < 0.0 || qFabs(m_currentTime - m_lastEmittedTime) >= 0.3) {
        m_lastEmittedTime = m_currentTime;
        emit playbackProgressChanged();
    }
}

void LocalAudioService::playTrack(const QString &filePath)
{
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

    // Resume saved track position if meaningful
    const double savedPos = m.value(QStringLiteral("lastPosition")).toDouble();
    if (savedPos >= 5.0 && (m_duration <= 0.0 || savedPos < m_duration - 5.0)) {
        m_currentTime = savedPos;
        m_pendingResumePos = savedPos;
    } else {
        m_currentTime = 0.0;
        m_pendingResumePos = 0.0;
    }
    m_lastEmittedTime = -1.0;
    m_lastSavedPosition = m_currentTime;

    // Increment play count and last_played_at
    if (m_db) {
        m_db->incrementLocalAudioTrackPlayCount(fp);
    }
    const int tIdx = m_trackIndexByPath.value(fp, -1);
    if (tIdx >= 0 && tIdx < m_allTracks.size()) {
        QVariantMap updated = m_allTracks[tIdx].toMap();
        const int newCount = updated.value(QStringLiteral("playCount")).toInt() + 1;
        updated.insert(QStringLiteral("playCount"), newCount);
        updated.insert(QStringLiteral("lastPlayedAt"), QDateTime::currentSecsSinceEpoch());
        m_allTracks[tIdx] = updated;
        m = updated;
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
        const int insertAt = (m_playQueueIndex >= 0 && m_playQueueIndex < m_playQueuePaths.size())
                                 ? (m_playQueueIndex + 1)
                                 : 0;
        m_playQueuePaths.insert(insertAt, fp);
        m_playQueue.insert(insertAt, m);
        m_playQueueIndex = insertAt;
    }
    persistPlayQueue();
    emit playQueueChanged();
    emit currentTrackChanged();
    emit playbackProgressChanged();
    emit playbackStarted();

#ifdef HAVE_LIBMPV
    if (!m_mpv) {
        updateErrorMessage(QStringLiteral("libmpv failed to initialize."));
        return;
    }
    const QByteArray af = m_audioFilter.toUtf8();
    const char *afPtr = af.constData();
    mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &afPtr);

    const QByteArray utf8 = fp.toUtf8();
    const char *cmd[] = {"loadfile", utf8.constData(), "replace", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    int pauseFlag = 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    m_mpvFileLoaded = true;
#endif
    m_isPlaying = true;
    emit isPlayingChanged(true);
    updateStatusMessage(QString("Playing %1").arg(m_currentTrackTitle));
}

void LocalAudioService::togglePlayPause()
{
    if (m_currentTrackPath.isEmpty()) {
        if (!m_filteredTracks.isEmpty()) {
            playTrack(m_filteredTracks.first().toMap().value(QStringLiteral("filePath")).toString());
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
    if (m_mpv) {
        int pauseFlag = nextPlay ? 0 : 1;
        mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    }
#endif
}

void LocalAudioService::pausePlayback()
{
    saveCurrentTrackProgress(true);
    if (m_isPlaying) {
        m_isPlaying = false;
        emit isPlayingChanged(false);
#ifdef HAVE_LIBMPV
        if (m_mpv) {
            int pauseFlag = 1;
            mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
        }
#endif
    }
}

void LocalAudioService::stop()
{
    saveCurrentTrackProgress(true);
#ifdef HAVE_LIBMPV
    if (m_mpv) {
        const char *cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#endif
    m_isPlaying = false;
    m_mpvFileLoaded = false;
    m_currentTime = 0.0;
    emit isPlayingChanged(false);
    emit playbackProgressChanged();
}

void LocalAudioService::seek(double seconds)
{
    m_currentTime = qMax(0.0, seconds);
    m_pendingResumePos = 0.0;
    saveCurrentTrackProgress(true);
    emit playbackProgressChanged();
#ifdef HAVE_LIBMPV
    if (m_mpv) {
        const QByteArray pos = QString::number(m_currentTime, 'f', 2).toUtf8();
        const char *cmd[] = {"seek", pos.constData(), "absolute", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#endif
}

void LocalAudioService::nextTrack(bool autoAdvance)
{
    if (autoAdvance && m_repeatMode == QLatin1String("one") && !m_currentTrackPath.isEmpty()) {
        seek(0.0);
        if (!m_isPlaying) togglePlayPause();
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
                        playTrackInQueue(0);
                    } else {
                        stop();
                    }
                    return;
                }
            }
            const int nextIdx = m_shuffleRemaining.takeFirst();
            playTrackInQueue(nextIdx);
            return;
        }
        const int nextIdx = m_playQueueIndex + 1;
        if (nextIdx >= m_playQueuePaths.size()) {
            if (autoAdvance && m_repeatMode == QLatin1String("off")) {
                stop();
                return;
            }
            playTrackInQueue(0);
            return;
        }
        playTrackInQueue(nextIdx);
        return;
    }
    if (m_filteredTracks.isEmpty()) return;
    int idx = -1;
    for (int i = 0; i < m_filteredTracks.size(); ++i) {
        if (m_filteredTracks[i].toMap().value(QStringLiteral("filePath")).toString() == m_currentTrackPath) {
            idx = i;
            break;
        }
    }
    const int nextIdx = (idx + 1) % m_filteredTracks.size();
    playTrack(m_filteredTracks[nextIdx].toMap().value(QStringLiteral("filePath")).toString());
}

void LocalAudioService::previousTrack()
{
    if (m_currentTime > 3.0) {
        seek(0.0);
        return;
    }
    if (!m_playQueuePaths.isEmpty()) {
        const int prevIdx = (m_playQueueIndex <= 0) ? (m_playQueuePaths.size() - 1) : (m_playQueueIndex - 1);
        playTrackInQueue(prevIdx);
        return;
    }
    if (m_filteredTracks.isEmpty()) return;
    int idx = -1;
    for (int i = 0; i < m_filteredTracks.size(); ++i) {
        if (m_filteredTracks[i].toMap().value(QStringLiteral("filePath")).toString() == m_currentTrackPath) {
            idx = i;
            break;
        }
    }
    const int prevIdx = (idx <= 0) ? (m_filteredTracks.size() - 1) : (idx - 1);
    playTrack(m_filteredTracks[prevIdx].toMap().value(QStringLiteral("filePath")).toString());
}

void LocalAudioService::setVolume(int vol)
{
    const int clamped = qBound(0, vol, 100);
    if (m_volume != clamped) {
        m_volume = clamped;
#ifdef HAVE_LIBMPV
        if (m_mpv) {
            double d = static_cast<double>(m_volume);
            mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &d);
        }
#endif
        emit volumeChanged(m_volume);
    }
}

void LocalAudioService::setAudioFilter(const QString &af)
{
    m_audioFilter = af;
#ifdef HAVE_LIBMPV
    if (m_mpv) {
        const QByteArray utf8 = m_audioFilter.toUtf8();
        const char *str = utf8.constData();
        mpv_set_property_async(m_mpv, 0, "af", MPV_FORMAT_STRING, &str);
    }
#endif
}

void LocalAudioService::onMpvEvents()
{
#ifdef HAVE_LIBMPV
    if (!m_mpv) return;
    while (m_mpv) {
        mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (!event || event->event_id == MPV_EVENT_NONE) break;
        handleMpvEvent(event);
    }
#endif
}

#ifdef HAVE_LIBMPV
void LocalAudioService::handleMpvEvent(mpv_event *event)
{
    if (!event) return;
    if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
        auto *prop = static_cast<mpv_event_property *>(event->data);
        if (!prop || !prop->name) return;
        const QByteArray name(prop->name);
        if (name == "pause" && prop->format == MPV_FORMAT_FLAG) {
            const bool playing = m_mpvFileLoaded && (*static_cast<int *>(prop->data) == 0);
            if (m_isPlaying != playing) {
                m_isPlaying = playing;
                emit isPlayingChanged(playing);
            }
        } else if (name == "time-pos" && prop->format == MPV_FORMAT_DOUBLE) {
            m_currentTime = *static_cast<double *>(prop->data);
            if (m_lastEmittedTime < 0.0 || qFabs(m_currentTime - m_lastEmittedTime) >= 0.3) {
                m_lastEmittedTime = m_currentTime;
                emit playbackProgressChanged();
            }
            saveCurrentTrackProgress(false);
        } else if (name == "duration" && prop->format == MPV_FORMAT_DOUBLE) {
            m_duration = *static_cast<double *>(prop->data);
            emit playbackProgressChanged();
        }
    } else if (event->event_id == MPV_EVENT_FILE_LOADED) {
        if (m_pendingResumePos >= 5.0 && m_mpv) {
            const QByteArray pos = QString::number(m_pendingResumePos, 'f', 2).toUtf8();
            m_pendingResumePos = 0.0;
            const char *cmd[] = {"seek", pos.constData(), "absolute", nullptr};
            mpv_command_async(m_mpv, 0, cmd);
        }
    } else if (event->event_id == MPV_EVENT_END_FILE) {
        auto *ef = static_cast<mpv_event_end_file *>(event->data);
        if (ef && ef->reason == MPV_END_FILE_REASON_EOF) {
            resetTrackProgress(m_currentTrackPath);
            nextTrack(true);
        }
    }
}
#endif
