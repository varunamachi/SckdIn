#include "localaudioservice.h"
#include "../youtube/followedchannelsdb.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>
#include <QUrl>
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

namespace {
constexpr const char* kLocalAudioDirKey = "local_audio_dir";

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

QString LocalAudioService::artDiskPath(const QString& cacheKey) const {
    if (m_artCacheDir.isEmpty() || cacheKey.isEmpty()) {
        return {};
    }
    const QByteArray hash = QCryptographicHash::hash(cacheKey.toUtf8(),
                                                     QCryptographicHash::Sha256)
                                .toHex();
    return QDir(m_artCacheDir)
        .filePath(QString::fromLatin1(hash) + QStringLiteral(".img"));
}

QString LocalAudioService::saveArtBytesToDisk(const QString& cacheKey,
                                              const QByteArray& bytes) const {
    if (bytes.size() < 64) {
        return {};
    }
    const QString path = artDiskPath(cacheKey);
    if (path.isEmpty()) {
        return {};
    }
    QDir().mkpath(m_artCacheDir);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()
        || !f.commit()) {
        return {};
    }
    return path;
}

QString LocalAudioService::findFolderArt(const QString& fileDir) const {
    static const QStringList kNames = {QStringLiteral("cover.jpg"),
                                       QStringLiteral("cover.png"),
                                       QStringLiteral("cover.jpeg"),
                                       QStringLiteral("folder.jpg"),
                                       QStringLiteral("folder.png"),
                                       QStringLiteral("front.jpg"),
                                       QStringLiteral("front.png"),
                                       QStringLiteral("album.jpg"),
                                       QStringLiteral("album.png")};
    QDir dir(fileDir);
    for (const QString& n : kNames) {
        const QString p = dir.filePath(n);
        if (QFile::exists(p)) {
            return p;
        }
    }
    return {};
}

QString LocalAudioService::extractEmbeddedArt(const QString& filePath) const {
#ifdef HAVE_TAGLIB
    const QString ext = QFileInfo(filePath).suffix().toLower();
    const QByteArray pathBytes = QFile::encodeName(filePath);
    QByteArray artData;

    if (ext == QLatin1String("mp3")) {
        TagLib::MPEG::File f(pathBytes.constData());
        if (f.ID3v2Tag() != nullptr) {
            const auto frames = f.ID3v2Tag()->frameListMap()["APIC"];
            if (!frames.isEmpty()) {
                if (auto* apic = dynamic_cast<
                        TagLib::ID3v2::AttachedPictureFrame*>(frames.front())) {
                    const TagLib::ByteVector bv = apic->picture();
                    artData = QByteArray(bv.data(),
                                         static_cast<int>(bv.size()));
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
    } else if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4")
               || ext == QLatin1String("aac")) {
        TagLib::MP4::File f(pathBytes.constData());
        if (f.tag() != nullptr) {
            const auto itemMap = f.tag()->itemMap();
            if (itemMap.contains("covr")) {
                const TagLib::MP4::CoverArtList list = itemMap["covr"]
                                                           .toCoverArtList();
                if (!list.isEmpty()) {
                    const TagLib::ByteVector bv = list.front().data();
                    artData = QByteArray(bv.data(),
                                         static_cast<int>(bv.size()));
                }
            }
        }
    } else if (ext == QLatin1String("opus")) {
        TagLib::Ogg::Opus::File f(pathBytes.constData());
        if (f.tag() != nullptr) {
            const auto pics = f.tag()->pictureList();
            if (!pics.isEmpty()) {
                const TagLib::ByteVector bv = pics.front()->data();
                artData = QByteArray(bv.data(), static_cast<int>(bv.size()));
            }
        }
    } else if (ext == QLatin1String("ogg")) {
        TagLib::Ogg::Vorbis::File f(pathBytes.constData());
        if (f.tag() != nullptr) {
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

void LocalAudioService::guessMetadataFromPath(const QString& filePath,
                                              const QString& rootDir,
                                              QString& title,
                                              QString& artist,
                                              QString& album,
                                              int& trackNo) const {
    const QFileInfo fi(filePath);
    QString baseName = cleanString(fi.completeBaseName());

    // Extract leading track number ("01 - Title", "01. Title", "01 Title")
    static const QRegularExpression leadNumRe(QStringLiteral("^(\\d{1,3})\\s*[-"
                                                             "._]\\s*(.+)$"));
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
    const QStringList parts = relDir.split(QLatin1Char('/'),
                                           Qt::SkipEmptyParts);
    if (parts.size() >= 2) {
        if (album.isEmpty())
            album = cleanString(parts.last());
        if (artist.isEmpty())
            artist = cleanString(parts.at(parts.size() - 2));
    } else if (parts.size() == 1) {
        if (album.isEmpty())
            album = cleanString(parts.first());
    }

    if (artist.isEmpty())
        artist = QStringLiteral("Unknown Artist");
    if (album.isEmpty())
        album = QStringLiteral("Unknown Album");
}

QVariantMap LocalAudioService::parseTrackFile(const QString& filePath,
                                              const QString& rootDir) const {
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
        if (TagLib::Tag* t = ref.tag()) {
            title = QString::fromStdString(t->title().to8Bit(true)).trimmed();
            artist = QString::fromStdString(t->artist().to8Bit(true)).trimmed();
            album = QString::fromStdString(t->album().to8Bit(true)).trimmed();
            genre = QString::fromStdString(t->genre().to8Bit(true)).trimmed();
            trackNo = static_cast<int>(t->track());
            year = static_cast<int>(t->year());
        }
        if (TagLib::AudioProperties* ap = ref.audioProperties()) {
            durationSecs = static_cast<double>(ap->lengthInMilliseconds())
                / 1000.0;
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

QString LocalAudioService::albumFavKey(const QString& artist,
                                       const QString& album) {
    return artist.trimmed() + QStringLiteral("\t") + album.trimmed();
}

QString LocalAudioService::formatFromPath(const QString& filePath) {
    return QFileInfo(filePath).suffix().toUpper();
}

QString LocalAudioService::computePrimaryArtist(const QString& artist) {
    QString s = cleanString(artist);
    if (s.isEmpty())
        return QStringLiteral("Unknown Artist");

    while (s.size() >= 2
           && ((s.startsWith('"') && s.endsWith('"'))
               || (s.startsWith('\'') && s.endsWith('\'')))) {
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
        QStringLiteral("\\s*[\\(\\[]\\s*(?:feat\\.?|ft\\.?|featuring|with)\\b[^"
                       "\\)\\]]*[\\)\\]]"),
        QRegularExpression::CaseInsensitiveOption);
    s.remove(parenFeatRe);

    static const QRegularExpression splitRe(
        QStringLiteral("\\s+(?:feat\\.?|ft\\.?|featuring|with|pres\\.?|"
                       "presents|vs\\.?|x)\\s+|\\s*[,;/|\\\\]\\s*"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = splitRe.match(s);
    if (m.hasMatch() && m.capturedStart() > 0) {
        s = s.left(m.capturedStart()).trimmed();
    }

    while (!s.isEmpty()
           && (s.endsWith(',') || s.endsWith(';') || s.endsWith('/')
               || s.endsWith('|') || s.endsWith(':') || s.endsWith('-'))) {
        s.chop(1);
        s = s.trimmed();
    }

    return s.isEmpty() ? QStringLiteral("Unknown Artist") : s;
}

QString LocalAudioService::normalizeGroupKey(const QString& name) {
    return cleanString(name).toLower();
}

QString LocalAudioService::computeFileSha256(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    if (!hasher.addData(&f))
        return {};
    return QString::fromLatin1(hasher.result().toHex());
}

QVariantMap LocalAudioService::detectCleanupIssue(const QVariantMap& track) {
    const QString fp = track.value(QStringLiteral("filePath")).toString();
    const QString
        artist = track.value(QStringLiteral("artist")).toString().trimmed();
    const QString
        album = track.value(QStringLiteral("album")).toString().trimmed();
    const QString
        title = track.value(QStringLiteral("title")).toString().trimmed();
    const QString rootDir = track.value(QStringLiteral("rootDir")).toString();

    static const QRegularExpression digitsOnlyRe(QStringLiteral("^\\d+$"));
    static const QRegularExpression leadNumRe(QStringLiteral("^\\d+\\s+([A-Za-"
                                                             "z].+)$"));
    static const QRegularExpression spamRe(
        QStringLiteral("(www\\.|\\.com\\b|\\.org\\b|\\.net\\b|:::|®)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QSet<QString> kPlaceholders = {QStringLiteral("unknown"),
                                                QStringLiteral("unknown "
                                                               "artist"),
                                                QStringLiteral("artist"),
                                                QStringLiteral("various"),
                                                QStringLiteral("various "
                                                               "artists"),
                                                QStringLiteral("va"),
                                                QStringLiteral("none"),
                                                QStringLiteral("track"),
                                                QStringLiteral("audio"),
                                                QStringLiteral("null"),
                                                QStringLiteral("na"),
                                                QStringLiteral("n/a")};

    QStringList reasons;
    if (digitsOnlyRe.match(artist).hasMatch()) {
        reasons.append(QStringLiteral("Numeric artist"));
    } else if (artist.size() <= 1) {
        reasons.append(QStringLiteral("Single-char artist"));
    }
    if (kPlaceholders.contains(artist.toLower())) {
        reasons.append(QStringLiteral("Placeholder artist"));
    }
    if (spamRe.match(artist).hasMatch() || spamRe.match(album).hasMatch()
        || spamRe.match(title).hasMatch()) {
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

    // Suggest artist/album from folder path (handles e.g. ".../sunheri
    // yadein/01 Shamshad Begum/song.mp3")
    QString suggestedArtist = cleanString(artist);
    QString suggestedAlbum = cleanString(album);
    if (spamRe.match(suggestedArtist).hasMatch()) {
        suggestedArtist = suggestedArtist
                              .left(
                                  spamRe.match(suggestedArtist).capturedStart())
                              .trimmed();
        while (suggestedArtist.endsWith(QLatin1Char(':'))
               || suggestedArtist.endsWith(QLatin1Char('-'))) {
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
    const QStringList parts = relDir.split(QLatin1Char('/'),
                                           Qt::SkipEmptyParts);
    if ((digitsOnlyRe.match(artist).hasMatch() || artist.size() <= 1
         || kPlaceholders.contains(artist.toLower()))
        && !parts.isEmpty()) {
        static const QRegularExpression stripLeadNumRe(QStringLiteral("^\\d{1,"
                                                                      "3}\\s*[-"
                                                                      "._ "
                                                                      "]\\s*(.+"
                                                                      ")$"));
        QString folderName = cleanString(parts.last());
        if (auto fm = stripLeadNumRe.match(folderName); fm.hasMatch()) {
            folderName = cleanString(fm.captured(1));
        }
        if (!folderName.isEmpty()) {
            suggestedArtist = folderName;
        }
        if (parts.size() >= 2
            && (suggestedAlbum.isEmpty()
                || suggestedAlbum == QLatin1String("Unknown Album"))) {
            suggestedAlbum = cleanString(parts.at(parts.size() - 2));
        }
    }

    return QVariantMap{
        {"filePath", fp},
        {"title", title},
        {"artist", artist},
        {"album", album},
        {"reason", reasons.join(QStringLiteral(", "))},
        {"suggestedArtist",
         suggestedArtist.isEmpty() ? artist : suggestedArtist},
        {"suggestedAlbum", suggestedAlbum.isEmpty() ? album : suggestedAlbum},
    };
}

void LocalAudioService::optimizeDatabase() {
    if (m_optimizing || m_scanning || (m_db == nullptr)) {
        return;
    }
    m_optimizing = true;
    m_optimizeSummary = QStringLiteral("Optimizing library database...");
    emit optimizeChanged();
    updateStatusMessage(m_optimizeSummary);

    const QVariantList snapshot = m_allTracks;
    const QString dbPath = m_db->databasePath();

    if (m_optimizeThread != nullptr) {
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

        for (const QVariant& v : snapshot) {
            const QVariantMap m = v.toMap();
            const QString fp = m.value(QStringLiteral("filePath")).toString();
            const qint64 sz = m.value(QStringLiteral("fileSize")).toLongLong();
            const double dur = m.value(QStringLiteral("duration")).toDouble();
            if (fp.isEmpty() || !QFile::exists(fp) || sz <= 0 || dur <= 0.0) {
                if (!fp.isEmpty())
                    missingPaths.append(fp);
                continue;
            }
            validTracks.append(m);

            const QString origArtist = m.value(QStringLiteral("artist"))
                                           .toString();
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

        // 2. Compute SHA-256 hash for ALL tracks missing a stored hash, then
        // group exact duplicates
        QHash<QString, QString> hashUpdates;
        QHash<QString, QStringList> dupBuckets;
        QHash<QString, qint64> sizeByHash;
        for (const QVariant& v : validTracks) {
            const QVariantMap m = v.toMap();
            const QString fp = m.value(QStringLiteral("filePath")).toString();
            const qint64 sz = m.value(QStringLiteral("fileSize")).toLongLong();
            QString digest = m.value(QStringLiteral("fileHash"))
                                 .toString()
                                 .trimmed();
            if (digest.isEmpty()) {
                digest = computeFileSha256(fp);
                if (!digest.isEmpty()) {
                    hashUpdates.insert(fp, digest);
                }
            }
            if (digest.isEmpty())
                continue;
            const QString key = QString::number(sz) + QLatin1Char(':') + digest;
            dupBuckets[key].append(fp);
            sizeByHash.insert(key, sz);
        }

        QVariantList dupGroups;
        qint64 wastedBytes = 0;
        int extraFiles = 0;
        for (auto it = dupBuckets.constBegin(); it != dupBuckets.constEnd();
             ++it) {
            if (it.value().size() < 2)
                continue;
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
        const QStringList baks = dbDir.entryList(
            {dbi.fileName() + QStringLiteral(".bak.*")}, QDir::Files);
        for (const QString& b : baks) {
            if (QFile::remove(dbDir.filePath(b))) {
                ++bakRemoved;
            }
        }

        // 4. Collect up to 50 albums missing art for background lookup
        QHash<QString, QStringList> missingArt;
        for (const QVariant& v : validTracks) {
            const QVariantMap m = v.toMap();
            if (!m.value(QStringLiteral("artPath")).toString().isEmpty())
                continue;
            const QString a = m.value(QStringLiteral("artist")).toString();
            const QString alb = m.value(QStringLiteral("album")).toString();
            if (a != QLatin1String("Unknown Artist") && !alb.isEmpty()) {
                missingArt[a + QStringLiteral("\t") + alb].append(
                    m.value(QStringLiteral("filePath")).toString());
            }
        }

        QMetaObject::invokeMethod(
            this,
            [this,
             missingPaths,
             primaryUpdates,
             hashUpdates,
             dupGroups,
             issues,
             wastedBytes,
             extraFiles,
             bakRemoved,
             missingArt]() {
                if (m_optimizeThread) {
                    m_optimizeThread->wait();
                    delete m_optimizeThread;
                    m_optimizeThread = nullptr;
                }

                int removedBroken = 0;
                if (m_db) {
                    removedBroken = m_db->removeBrokenLocalAudioTracks(
                        missingPaths);
                    m_db->updateLocalAudioPrimaryArtistsBatch(primaryUpdates);
                    m_db->updateLocalAudioHashesBatch(hashUpdates);
                    m_db->deleteConfigKey(
                        QString::fromLatin1(kLocalAudioDirKey));
                    m_db->checkpointAndVacuum();
                }

                m_duplicateGroups = dupGroups;
                m_cleanupIssues = issues;
                m_optimizing = false;
                m_optimizeSummary = QString("Removed %1 broken/missing "
                                            "track(s), %2 old backup(s); "
                                            "mapped %3 multi-artist/primary "
                                            "tag(s); found %4 duplicate "
                                            "group(s) (%5 extra files, %6 MB) "
                                            "and %7 tag cleanup issue(s). DB "
                                            "checkpointed & vacuumed.")
                                        .arg(removedBroken)
                                        .arg(bakRemoved)
                                        .arg(primaryUpdates.size())
                                        .arg(dupGroups.size())
                                        .arg(extraFiles)
                                        .arg(wastedBytes / (1024.0 * 1024.0),
                                             0,
                                             'f',
                                             1)
                                        .arg(issues.size());
                emit optimizeChanged();
                updateStatusMessage(m_optimizeSummary);
                loadFromDb();

                int artQueued = 0;
                for (auto ait = missingArt.constBegin();
                     ait != missingArt.constEnd() && artQueued < 50;
                     ++ait) {
                    const QStringList parts = ait.key().split(
                        QLatin1Char('\t'));
                    if (parts.size() == 2) {
                        fetchOnlineArtForAlbum(
                            parts.at(0), parts.at(1), ait.value());
                        ++artQueued;
                    }
                }
            },
            Qt::QueuedConnection);
    });
    m_optimizeThread->start();
}

void LocalAudioService::applyCleanupFix(const QString& filePath,
                                        const QString& artist,
                                        const QString& album) {
    if ((m_db == nullptr) || filePath.trimmed().isEmpty())
        return;
    const QString cleanArtist = artist.trimmed();
    const QString cleanAlbum = album.trimmed();
    const QString prim = computePrimaryArtist(cleanArtist);
    if (m_db->updateLocalAudioTrackFix(
            filePath, cleanArtist, cleanAlbum, prim)) {
        for (int i = m_cleanupIssues.size() - 1; i >= 0; --i) {
            if (m_cleanupIssues.at(i)
                    .toMap()
                    .value(QStringLiteral("filePath"))
                    .toString()
                == filePath) {
                m_cleanupIssues.removeAt(i);
            }
        }
        emit optimizeChanged();
        loadFromDb();
    }
}

void LocalAudioService::applyAllCleanupFixes() {
    if ((m_db == nullptr) || m_cleanupIssues.isEmpty())
        return;
    for (const QVariant& v : m_cleanupIssues) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        const QString sa = m.value(QStringLiteral("suggestedArtist"))
                               .toString();
        const QString salb = m.value(QStringLiteral("suggestedAlbum"))
                                 .toString();
        m_db->updateLocalAudioTrackFix(fp, sa, salb, computePrimaryArtist(sa));
    }
    m_cleanupIssues.clear();
    emit optimizeChanged();
    loadFromDb();
    updateStatusMessage(QStringLiteral("Applied all suggested metadata fixes "
                                       "in database."));
}

QString LocalAudioService::suggestBroadGenre(const QString& narrowGenre) {
    const QString g = narrowGenre.trimmed().toLower();
    if (g.isEmpty() || g == QLatin1String("unknown")
        || g == QLatin1String("none") || g == QLatin1String("n/a")
        || g == QLatin1String("untagged")) {
        return QStringLiteral("Unknown");
    }
    auto hasAny = [&g](std::initializer_list<const char*> keys) {
        for (const char* k : keys) {
            if (g.contains(QLatin1String(k))) {
                return true;
            }
        }
        return false;
    };
    if (hasAny({"rock",
                "metal",
                "punk",
                "grunge",
                "indie",
                "shoegaze",
                "emo",
                "hardcore",
                "prog",
                "psychedelic",
                "alt"})) {
        return QStringLiteral("Rock");
    }
    if (hasAny({"electronic",
                "techno",
                "house",
                "trance",
                "dnb",
                "drum and bass",
                "dubstep",
                "edm",
                "synth",
                "ambient",
                "idm",
                "downtempo",
                "chillout",
                "psy",
                "breaks",
                "garage",
                "disco",
                "electro",
                "jungle"})) {
        return QStringLiteral("Electronic");
    }
    if (hasAny({"jazz", "swing", "bebop", "fusion", "bossa", "big band"})) {
        return QStringLiteral("Jazz");
    }
    if (hasAny({"classical",
                "baroque",
                "romantic",
                "symphony",
                "orchestral",
                "opera",
                "chamber",
                "piano",
                "violin",
                "choral",
                "concerto",
                "sonata"})) {
        return QStringLiteral("Classical");
    }
    if (hasAny({"hip hop",
                "hip-hop",
                "rap",
                "trap",
                "lo-fi",
                "lofi",
                "boom bap",
                "grime"})) {
        return QStringLiteral("Hip-Hop");
    }
    if (hasAny(
            {"r&b", "rnb", "soul", "funk", "motown", "neo-soul", "gospel"})) {
        return QStringLiteral("R&B / Soul");
    }
    if (hasAny({"blues"})) {
        return QStringLiteral("Blues");
    }
    if (hasAny({"folk",
                "acoustic",
                "bluegrass",
                "americana",
                "singer-songwriter",
                "celtic",
                "country"})) {
        return QStringLiteral("Folk / Acoustic");
    }
    if (hasAny({"reggae", "dub", "ska", "dancehall", "rocksteady"})) {
        return QStringLiteral("Reggae / Dub");
    }
    if (hasAny({"soundtrack",
                "ost",
                "score",
                "film",
                "game",
                "cinematic",
                "anime"})) {
        return QStringLiteral("Soundtrack");
    }
    if (hasAny({"world",
                "latin",
                "salsa",
                "afrobeat",
                "bollywood",
                "indian",
                "hindustani",
                "carnatic",
                "flamenco",
                "middle eastern"})) {
        return QStringLiteral("World");
    }
    if (hasAny({"podcast", "audiobook", "spoken", "comedy", "talk"})) {
        return QStringLiteral("Spoken / Podcast");
    }
    if (hasAny({"pop", "k-pop", "j-pop", "vocal"})) {
        return QStringLiteral("Pop");
    }
    return QStringLiteral("Other");
}

bool LocalAudioService::writeTagsToFile(const QString& filePath,
                                        const QString& title,
                                        const QString& artist,
                                        const QString& album,
                                        const QString& genre,
                                        int year,
                                        int trackNumber) {
#ifdef HAVE_TAGLIB
    if (filePath.trimmed().isEmpty() || !QFile::exists(filePath)) {
        return false;
    }
    TagLib::FileRef ref(QFile::encodeName(filePath).constData());
    if (ref.isNull() || (ref.tag() == nullptr)) {
        return false;
    }
    TagLib::Tag* t = ref.tag();
    t->setTitle(TagLib::String(title.trimmed().toUtf8().constData(),
                               TagLib::String::UTF8));
    t->setArtist(TagLib::String(artist.trimmed().toUtf8().constData(),
                                TagLib::String::UTF8));
    t->setAlbum(TagLib::String(album.trimmed().toUtf8().constData(),
                               TagLib::String::UTF8));
    t->setGenre(TagLib::String(genre.trimmed().toUtf8().constData(),
                               TagLib::String::UTF8));
    if (year >= 0) {
        t->setYear(static_cast<unsigned int>(year));
    }
    if (trackNumber >= 0) {
        t->setTrack(static_cast<unsigned int>(trackNumber));
    }
    return ref.save();
#else
    Q_UNUSED(filePath);
    Q_UNUSED(title);
    Q_UNUSED(artist);
    Q_UNUSED(album);
    Q_UNUSED(genre);
    Q_UNUSED(year);
    Q_UNUSED(trackNumber);
    return false;
#endif
}

bool LocalAudioService::writeGenreTagToFile(const QString& filePath,
                                            const QString& genre) {
#ifdef HAVE_TAGLIB
    if (filePath.trimmed().isEmpty() || !QFile::exists(filePath)) {
        return false;
    }
    TagLib::FileRef ref(QFile::encodeName(filePath).constData());
    if (ref.isNull() || (ref.tag() == nullptr)) {
        return false;
    }
    ref.tag()->setGenre(TagLib::String(genre.trimmed().toUtf8().constData(),
                                       TagLib::String::UTF8));
    return ref.save();
#else
    Q_UNUSED(filePath);
    Q_UNUSED(genre);
    return false;
#endif
}

bool LocalAudioService::writeArtistTagToFile(const QString& filePath,
                                             const QString& artist) {
#ifdef HAVE_TAGLIB
    if (filePath.trimmed().isEmpty() || !QFile::exists(filePath)) {
        return false;
    }
    TagLib::FileRef ref(QFile::encodeName(filePath).constData());
    if (ref.isNull() || (ref.tag() == nullptr)) {
        return false;
    }
    ref.tag()->setArtist(TagLib::String(artist.trimmed().toUtf8().constData(),
                                        TagLib::String::UTF8));
    return ref.save();
#else
    Q_UNUSED(filePath);
    Q_UNUSED(artist);
    return false;
#endif
}

bool LocalAudioService::writeAlbumTagToFile(const QString& filePath,
                                            const QString& album) {
#ifdef HAVE_TAGLIB
    if (filePath.trimmed().isEmpty() || !QFile::exists(filePath)) {
        return false;
    }
    TagLib::FileRef ref(QFile::encodeName(filePath).constData());
    if (ref.isNull() || (ref.tag() == nullptr)) {
        return false;
    }
    ref.tag()->setAlbum(TagLib::String(album.trimmed().toUtf8().constData(),
                                       TagLib::String::UTF8));
    return ref.save();
#else
    Q_UNUSED(filePath);
    Q_UNUSED(album);
    return false;
#endif
}

QStringList LocalAudioService::allArtistNames() const {
    QMap<QString, QString> byLower;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        const QString prim = m.value(QStringLiteral("primaryArtist"))
                                 .toString()
                                 .trimmed();
        const QString artist = prim.isEmpty()
            ? m.value(QStringLiteral("artist")).toString().trimmed()
            : prim;
        if (artist.isEmpty()) {
            continue;
        }
        const QString key = artist.toLower();
        if (!byLower.contains(key)) {
            byLower.insert(key, artist);
        }
    }
    QStringList out = byLower.values();
    std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return out;
}

QStringList LocalAudioService::allAlbumNames() const {
    QMap<QString, QString> byLower;
    for (const QVariant& v : m_allTracks) {
        const QString album = v.toMap()
                                  .value(QStringLiteral("album"))
                                  .toString()
                                  .trimmed();
        if (album.isEmpty()) {
            continue;
        }
        const QString key = album.toLower();
        if (!byLower.contains(key)) {
            byLower.insert(key, album);
        }
    }
    QStringList out = byLower.values();
    std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return out;
}

void LocalAudioService::rebuildGenres() {
    if (m_db != nullptr) {
        m_db->seedDefaultLocalAudioGenreMapIfEmpty();
        m_genreMap = m_db->loadLocalAudioGenreMap();
    }
    if (m_getConfig) {
        const QString rawCustom = m_getConfig(QStringLiteral("local_audio_"
                                                             "custom_broad_"
                                                             "genres"),
                                              QString());
        m_customBroadGenres.clear();
        for (const QString& part : rawCustom.split('\n', Qt::SkipEmptyParts)) {
            const QString bg = part.trimmed();
            if (!bg.isEmpty()
                && !m_customBroadGenres.contains(bg, Qt::CaseInsensitive)) {
                m_customBroadGenres.append(bg);
            }
        }
    }

    QMap<QString, int> broadCounts;
    QMap<QString, int> narrowCounts;
    QMap<QString, QString> narrowDisplay;
    QMap<QString, QString> narrowToBroad;
    QSet<QString> newMappings;

    for (const QString& customBg : m_customBroadGenres) {
        broadCounts.insert(customBg, 0);
    }

    for (const QVariant& v : m_allTracks) {
        const QString
            raw = v.toMap().value(QStringLiteral("genre")).toString().trimmed();
        const QString narrow = raw.isEmpty() ? QStringLiteral("Unknown") : raw;
        const QString narrowKey = narrow.toLower();
        if (!m_genreMap.contains(narrowKey)) {
            const QString suggested = suggestBroadGenre(narrow);
            m_genreMap.insert(narrowKey, suggested);
            newMappings.insert(narrowKey);
        }
        const QString broad = m_genreMap.value(narrowKey);
        broadCounts[broad] += 1;
        if (!narrowDisplay.contains(narrowKey)) {
            narrowDisplay.insert(narrowKey, narrow);
            narrowToBroad.insert(narrowKey, broad);
        }
        narrowCounts[narrowKey] += 1;
    }

    if ((m_db != nullptr) && !newMappings.isEmpty()) {
        for (const QString& k : newMappings) {
            m_db->setLocalAudioGenreMapping(k, m_genreMap.value(k));
        }
    }

    QStringList sortedBroad = broadCounts.keys();
    std::sort(sortedBroad.begin(),
              sortedBroad.end(),
              [&broadCounts](const QString& a, const QString& b) {
                  if (a == QLatin1String("Unknown"))
                      return false;
                  if (b == QLatin1String("Unknown"))
                      return true;
                  if (broadCounts[a] != broadCounts[b])
                      return broadCounts[a] > broadCounts[b];
                  return a.compare(b, Qt::CaseInsensitive) < 0;
              });

    m_allBroadGenreNames = sortedBroad;
    m_broadGenres.clear();
    m_broadGenres.append(QVariantMap{
        {"name", QStringLiteral("All")},
        {"count", m_allTracks.size()},
        {"isAll", true},
    });
    for (const QString& bg : sortedBroad) {
        m_broadGenres.append(QVariantMap{
            {"name", bg},
            {"count", broadCounts.value(bg)},
            {"isAll", false},
        });
    }

    QStringList narrowKeys = narrowCounts.keys();
    std::sort(
        narrowKeys.begin(),
        narrowKeys.end(),
        [&narrowCounts, &narrowDisplay](const QString& a, const QString& b) {
            if (narrowCounts[a] != narrowCounts[b])
                return narrowCounts[a] > narrowCounts[b];
            return narrowDisplay[a].compare(narrowDisplay[b],
                                            Qt::CaseInsensitive)
                < 0;
        });

    m_allNarrowGenreNames.clear();
    m_narrowGenres.clear();
    m_genreMappings.clear();
    int filteredTotal = 0;
    QVariantList narrowEntries;
    for (const QString& nk : narrowKeys) {
        const QString disp = narrowDisplay.value(nk);
        const QString bg = narrowToBroad.value(nk);
        m_allNarrowGenreNames.append(disp);
        m_genreMappings.append(QVariantMap{
            {"narrowGenre", disp},
            {"broadGenre", bg},
            {"count", narrowCounts.value(nk)},
        });
        if (m_selectedBroadGenre != QLatin1String("All")
            && bg.compare(m_selectedBroadGenre, Qt::CaseInsensitive) != 0) {
            continue;
        }
        filteredTotal += narrowCounts.value(nk);
        narrowEntries.append(QVariantMap{
            {"name", disp},
            {"broadGenre", bg},
            {"count", narrowCounts.value(nk)},
            {"isAll", false},
        });
    }
    m_narrowGenres.append(QVariantMap{
        {"name", QStringLiteral("All")},
        {"broadGenre", m_selectedBroadGenre},
        {"count", filteredTotal},
        {"isAll", true},
    });
    for (const QVariant& ne : narrowEntries) {
        m_narrowGenres.append(ne);
    }

    emit genresChanged();
}

void LocalAudioService::selectBroadGenre(const QString& broadGenre) {
    const QString clean = broadGenre.trimmed().isEmpty() ? QStringLiteral("All")
                                                         : broadGenre.trimmed();
    m_selectedBroadGenre = clean;
    m_selectedNarrowGenre = QStringLiteral("All");
    saveSelectionState();
    rebuildGenres();
    rebuildTracks();
}

void LocalAudioService::selectNarrowGenre(const QString& narrowGenre) {
    const QString clean = narrowGenre.trimmed().isEmpty()
        ? QStringLiteral("All")
        : narrowGenre.trimmed();
    m_selectedNarrowGenre = clean;
    saveSelectionState();
    emit genresChanged();
    rebuildTracks();
}

void LocalAudioService::addBroadGenre(const QString& name) {
    const QString clean = name.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    if (!m_customBroadGenres.contains(clean, Qt::CaseInsensitive)) {
        m_customBroadGenres.append(clean);
        if (m_setConfig) {
            m_setConfig(QStringLiteral("local_audio_custom_broad_genres"),
                        m_customBroadGenres.join('\n'));
        }
    }
    rebuildGenres();
    updateStatusMessage(QString("Added broad genre '%1'.").arg(clean));
}

void LocalAudioService::setGenreMapping(const QString& narrowGenre,
                                        const QString& broadGenre) {
    const QString key = narrowGenre.trimmed().toLower();
    const QString val = broadGenre.trimmed();
    if (key.isEmpty() || val.isEmpty()) {
        return;
    }
    m_genreMap.insert(key, val);
    if (m_db != nullptr) {
        m_db->setLocalAudioGenreMapping(key, val);
    }
    rebuildGenres();
    if (m_viewMode == QLatin1String("genres")) {
        rebuildTracks();
    }
    updateStatusMessage(
        QString("Mapped genre '%1' to '%2'.").arg(narrowGenre, val));
}

void LocalAudioService::renameNarrowGenre(const QString& oldGenre,
                                          const QString& newGenre) {
    const QString oldTrim = oldGenre.trimmed();
    const QString oldKey = oldTrim.toLower();
    const QString newTrim = newGenre.trimmed();
    if (oldKey.isEmpty() || newTrim.isEmpty() || m_genreRenaming) {
        return;
    }
    if (oldTrim == newTrim) {
        return;
    }

    QStringList matchingPaths;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        const QString
            raw = m.value(QStringLiteral("genre")).toString().trimmed();
        const QString eff = raw.isEmpty() ? QStringLiteral("Unknown") : raw;
        if (eff.compare(oldTrim, Qt::CaseInsensitive) == 0) {
            const QString fp = m.value(QStringLiteral("filePath")).toString();
            if (!fp.isEmpty()) {
                matchingPaths.append(fp);
            }
        }
    }

    m_genreRenaming = true;
    m_genreRenameStatus = QString("Renaming '%1' → '%2' (%3 track(s))...")
                              .arg(oldTrim, newTrim)
                              .arg(matchingPaths.size());
    emit genresChanged();

    auto* worker = QThread::create([this, oldTrim, newTrim, matchingPaths]() {
        int taggedOk = 0;
        int taggedFail = 0;
        for (int i = 0; i < matchingPaths.size(); ++i) {
            if (writeGenreTagToFile(matchingPaths[i], newTrim)) {
                ++taggedOk;
            } else {
                ++taggedFail;
            }
            if ((i + 1) % 10 == 0 || i + 1 == matchingPaths.size()) {
                const int done = i + 1;
                const int total = matchingPaths.size();
                QMetaObject::invokeMethod(
                    this,
                    [this, oldTrim, newTrim, done, total]() {
                        m_genreRenameStatus = QString("Updating tags: %1 / %2 "
                                                      "('%3' → '%4')...")
                                                  .arg(done)
                                                  .arg(total)
                                                  .arg(oldTrim, newTrim);
                        emit genresChanged();
                    },
                    Qt::QueuedConnection);
            }
        }

        QMetaObject::invokeMethod(
            this,
            [this, oldTrim, newTrim, taggedOk, taggedFail]() {
                if (m_db) {
                    m_db->renameLocalAudioGenre(oldTrim, newTrim);
                }
                for (int i = 0; i < m_allTracks.size(); ++i) {
                    QVariantMap m = m_allTracks[i].toMap();
                    const QString raw = m.value(QStringLiteral("genre"))
                                            .toString()
                                            .trimmed();
                    const QString eff = raw.isEmpty() ? QStringLiteral("Unknow"
                                                                       "n")
                                                      : raw;
                    if (eff.compare(oldTrim, Qt::CaseInsensitive) == 0) {
                        m.insert(QStringLiteral("genre"), newTrim);
                        m_allTracks[i] = m;
                    }
                }
                if (m_selectedNarrowGenre.compare(oldTrim, Qt::CaseInsensitive)
                    == 0) {
                    m_selectedNarrowGenre = newTrim;
                    saveSelectionState();
                }
                m_genreRenaming = false;
                m_genreRenameStatus = QString("Renamed '%1' → '%2' (%3 tag(s) "
                                              "updated, %4 not writable).")
                                          .arg(oldTrim, newTrim)
                                          .arg(taggedOk)
                                          .arg(taggedFail);
                rebuildGenres();
                rebuildTracks();
                updateStatusMessage(m_genreRenameStatus);
            },
            Qt::QueuedConnection);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

int LocalAudioService::renameBroadGenre(const QString& oldBroad,
                                        const QString& newBroad) {
    const QString oldTrim = oldBroad.trimmed();
    const QString newTrim = newBroad.trimmed();
    if (oldTrim.isEmpty() || newTrim.isEmpty()
        || oldTrim.compare(newTrim, Qt::CaseInsensitive) == 0
        || oldTrim.compare(QLatin1String("All"), Qt::CaseInsensitive) == 0) {
        return 0;
    }

    int updated = 0;
    if (m_db != nullptr) {
        updated = m_db->renameLocalAudioBroadGenre(oldTrim, newTrim);
    }

    // Update any narrow genres currently mapped to oldTrim in memory (including
    // default-suggested mappings that were not yet persisted in SQLite).
    for (const QVariant& mv : m_genreMappings) {
        const QVariantMap mm = mv.toMap();
        const QString narrow = mm.value(QStringLiteral("narrowGenre"))
                                   .toString()
                                   .trimmed();
        const QString
            broad = mm.value(QStringLiteral("broadGenre")).toString().trimmed();
        if (!narrow.isEmpty()
            && broad.compare(oldTrim, Qt::CaseInsensitive) == 0) {
            if (m_db != nullptr) {
                m_db->setLocalAudioGenreMapping(narrow, newTrim);
            }
            m_genreMap.insert(narrow.toLower(), newTrim);
            ++updated;
        }
    }

    // Replace/remove oldTrim in custom broad genres list and ensure newTrim
    // exists if it was custom.
    bool customChanged = false;
    for (int i = m_customBroadGenres.size() - 1; i >= 0; --i) {
        if (m_customBroadGenres[i].compare(oldTrim, Qt::CaseInsensitive) == 0) {
            m_customBroadGenres.removeAt(i);
            customChanged = true;
        }
    }
    if (!m_customBroadGenres.contains(newTrim, Qt::CaseInsensitive)
        && !m_allBroadGenreNames.contains(newTrim, Qt::CaseInsensitive)) {
        m_customBroadGenres.append(newTrim);
        customChanged = true;
    }
    if (customChanged && m_setConfig) {
        m_setConfig(QStringLiteral("local_audio_custom_broad_genres"),
                    m_customBroadGenres.join(QLatin1Char('\n')));
    }

    if (m_selectedBroadGenre.compare(oldTrim, Qt::CaseInsensitive) == 0) {
        m_selectedBroadGenre = newTrim;
    }
    rebuildGenres();
    rebuildTracks();
    updateStatusMessage(QString("Renamed/merged broad genre '%1' into '%2'.")
                            .arg(oldTrim, newTrim));
    return qMax(1, updated);
}

bool LocalAudioService::updateTrackMetadata(const QString& filePath,
                                            const QString& title,
                                            const QString& artist,
                                            const QString& album,
                                            const QString& genre,
                                            int year,
                                            int trackNumber) {
    const QString fp = filePath.trimmed();
    if (fp.isEmpty()) {
        return false;
    }
    const QString prim = computePrimaryArtist(artist.trimmed());
    const bool tagOk = writeTagsToFile(
        fp, title, artist, album, genre, year, trackNumber);
    bool dbOk = false;
    if (m_db != nullptr) {
        dbOk = m_db->updateLocalAudioTrackMetadata(
            fp, title, artist, prim, album, genre, year, trackNumber);
    }
    if (!dbOk && !tagOk) {
        updateStatusMessage(QStringLiteral("Failed to update track metadata."));
        return false;
    }
    const int idx = m_trackIndexByPath.value(fp, -1);
    if (idx >= 0 && idx < m_allTracks.size()) {
        QVariantMap m = m_allTracks[idx].toMap();
        m.insert(QStringLiteral("title"), title.trimmed());
        m.insert(QStringLiteral("artist"), artist.trimmed());
        m.insert(QStringLiteral("primaryArtist"), prim);
        m.insert(QStringLiteral("album"), album.trimmed());
        m.insert(QStringLiteral("genre"), genre.trimmed());
        m.insert(QStringLiteral("year"), qMax(0, year));
        m.insert(QStringLiteral("trackNumber"), qMax(0, trackNumber));
        m_allTracks[idx] = m;
    }
    if (m_currentTrackPath == fp) {
        m_currentTrackTitle = title.trimmed();
        m_currentTrackArtist = artist.trimmed();
        m_currentTrackAlbum = album.trimmed();
        emit currentTrackChanged();
    }
    rebuildArtists();
    rebuildAlbums();
    rebuildGenres();
    rebuildTracks();
    updateStatusMessage(tagOk ? QStringLiteral("Updated track tags and "
                                               "database.")
                              : QStringLiteral("Updated track in database "
                                               "(file tags not writable)."));
    return true;
}

bool LocalAudioService::assignGenreToTrack(const QString& filePath,
                                           const QString& genre) {
    const QString fp = filePath.trimmed();
    const QString g = genre.trimmed();
    if (fp.isEmpty()) {
        return false;
    }
    const bool tagOk = writeGenreTagToFile(fp, g);
    bool dbOk = false;
    if (m_db != nullptr) {
        dbOk = m_db->updateLocalAudioTrackGenre(fp, g);
    }
    if (!dbOk && !tagOk) {
        updateStatusMessage(QStringLiteral("Failed to assign genre."));
        return false;
    }
    const int idx = m_trackIndexByPath.value(fp, -1);
    if (idx >= 0 && idx < m_allTracks.size()) {
        QVariantMap m = m_allTracks[idx].toMap();
        m.insert(QStringLiteral("genre"), g);
        m_allTracks[idx] = m;
    }
    rebuildGenres();
    rebuildTracks();
    updateStatusMessage(tagOk
                            ? QString("Assigned genre '%1' (tag + DB).").arg(g)
                            : QString("Assigned genre '%1' in DB (file tag "
                                      "not writable).")
                                  .arg(g));
    return true;
}

int LocalAudioService::assignGenreToAlbum(const QString& artist,
                                          const QString& album,
                                          const QString& genre) {
    const QString g = genre.trimmed();
    const QVariantList tracks = tracksMatchingAlbum(artist, album);
    if (tracks.isEmpty()) {
        return 0;
    }
    int updated = 0;
    int taggedOk = 0;
    for (const QVariant& v : tracks) {
        const QString fp = v.toMap()
                               .value(QStringLiteral("filePath"))
                               .toString()
                               .trimmed();
        if (fp.isEmpty()) {
            continue;
        }
        const bool tagOk = writeGenreTagToFile(fp, g);
        if (tagOk) {
            ++taggedOk;
        }
        bool dbOk = false;
        if (m_db != nullptr) {
            dbOk = m_db->updateLocalAudioTrackGenre(fp, g);
        }
        if (dbOk || tagOk) {
            const int idx = m_trackIndexByPath.value(fp, -1);
            if (idx >= 0 && idx < m_allTracks.size()) {
                QVariantMap m = m_allTracks[idx].toMap();
                m.insert(QStringLiteral("genre"), g);
                m_allTracks[idx] = m;
            }
            ++updated;
        }
    }
    rebuildGenres();
    rebuildTracks();
    updateStatusMessage(QString("Assigned genre '%1' to %2 track(s) in '%3' "
                                "(%4 file tag(s) updated).")
                            .arg(g)
                            .arg(updated)
                            .arg(album.trimmed())
                            .arg(taggedOk));
    return updated;
}

int LocalAudioService::assignGenreToArtist(const QString& artist,
                                           const QString& genre) {
    const QString g = genre.trimmed();
    const QVariantList tracks = tracksMatchingArtist(artist);
    if (tracks.isEmpty()) {
        return 0;
    }
    int updated = 0;
    int taggedOk = 0;
    for (const QVariant& v : tracks) {
        const QString fp = v.toMap()
                               .value(QStringLiteral("filePath"))
                               .toString()
                               .trimmed();
        if (fp.isEmpty()) {
            continue;
        }
        const bool tagOk = writeGenreTagToFile(fp, g);
        if (tagOk) {
            ++taggedOk;
        }
        bool dbOk = false;
        if (m_db != nullptr) {
            dbOk = m_db->updateLocalAudioTrackGenre(fp, g);
        }
        if (dbOk || tagOk) {
            const int idx = m_trackIndexByPath.value(fp, -1);
            if (idx >= 0 && idx < m_allTracks.size()) {
                QVariantMap m = m_allTracks[idx].toMap();
                m.insert(QStringLiteral("genre"), g);
                m_allTracks[idx] = m;
            }
            ++updated;
        }
    }
    rebuildGenres();
    rebuildTracks();
    updateStatusMessage(QString("Assigned genre '%1' to %2 track(s) by '%3' "
                                "(%4 file tag(s) updated).")
                            .arg(g)
                            .arg(updated)
                            .arg(artist.trimmed())
                            .arg(taggedOk));
    return updated;
}

int LocalAudioService::renameArtist(const QString& oldArtist,
                                    const QString& newArtist) {
    const QString oldTrim = oldArtist.trimmed();
    const QString newTrim = newArtist.trimmed();
    if (oldTrim.isEmpty() || newTrim.isEmpty()) {
        return 0;
    }
    const QString prim = computePrimaryArtist(newTrim);
    const QVariantList tracks = tracksMatchingArtist(oldTrim);
    if (tracks.isEmpty()) {
        return 0;
    }
    int updated = 0;
    int taggedOk = 0;
    for (const QVariant& v : tracks) {
        const QString fp = v.toMap()
                               .value(QStringLiteral("filePath"))
                               .toString()
                               .trimmed();
        if (fp.isEmpty()) {
            continue;
        }
        const bool tagOk = writeArtistTagToFile(fp, newTrim);
        if (tagOk) {
            ++taggedOk;
        }
        bool dbOk = false;
        if (m_db != nullptr) {
            dbOk = m_db->updateLocalAudioTrackArtist(fp, newTrim, prim);
        }
        if (dbOk || tagOk) {
            const int idx = m_trackIndexByPath.value(fp, -1);
            if (idx >= 0 && idx < m_allTracks.size()) {
                QVariantMap m = m_allTracks[idx].toMap();
                m.insert(QStringLiteral("artist"), newTrim);
                m.insert(QStringLiteral("primaryArtist"), prim);
                m_allTracks[idx] = m;
            }
            if (m_currentTrackPath == fp) {
                m_currentTrackArtist = newTrim;
                emit currentTrackChanged();
            }
            ++updated;
        }
    }
    if (m_selectedArtist.compare(oldTrim, Qt::CaseInsensitive) == 0) {
        m_selectedArtist = prim;
    }
    rebuildArtists();
    rebuildAlbums();
    rebuildTracks();
    saveSelectionState();
    updateStatusMessage(QString("Renamed artist '%1' to '%2' across %3 "
                                "track(s) (%4 file tag(s) updated).")
                            .arg(oldTrim, newTrim)
                            .arg(updated)
                            .arg(taggedOk));
    return updated;
}

int LocalAudioService::renameAlbum(const QString& artist,
                                   const QString& oldAlbum,
                                   const QString& newAlbum) {
    const QString oldTrim = oldAlbum.trimmed();
    const QString newTrim = newAlbum.trimmed();
    if (oldTrim.isEmpty() || newTrim.isEmpty()) {
        return 0;
    }
    const QVariantList tracks = tracksMatchingAlbum(artist, oldTrim);
    if (tracks.isEmpty()) {
        return 0;
    }
    int updated = 0;
    int taggedOk = 0;
    for (const QVariant& v : tracks) {
        const QString fp = v.toMap()
                               .value(QStringLiteral("filePath"))
                               .toString()
                               .trimmed();
        if (fp.isEmpty()) {
            continue;
        }
        const bool tagOk = writeAlbumTagToFile(fp, newTrim);
        if (tagOk) {
            ++taggedOk;
        }
        bool dbOk = false;
        if (m_db != nullptr) {
            dbOk = m_db->updateLocalAudioTrackAlbum(fp, newTrim);
        }
        if (dbOk || tagOk) {
            const int idx = m_trackIndexByPath.value(fp, -1);
            if (idx >= 0 && idx < m_allTracks.size()) {
                QVariantMap m = m_allTracks[idx].toMap();
                m.insert(QStringLiteral("album"), newTrim);
                m_allTracks[idx] = m;
            }
            if (m_currentTrackPath == fp) {
                m_currentTrackAlbum = newTrim;
                emit currentTrackChanged();
            }
            ++updated;
        }
    }
    if (m_selectedAlbum.compare(oldTrim, Qt::CaseInsensitive) == 0) {
        m_selectedAlbum = newTrim;
    }
    rebuildAlbums();
    rebuildTracks();
    saveSelectionState();
    updateStatusMessage(QString("Renamed album '%1' to '%2' across %3 "
                                "track(s) (%4 file tag(s) updated).")
                            .arg(oldTrim, newTrim)
                            .arg(updated)
                            .arg(taggedOk));
    return updated;
}

int LocalAudioService::changeAlbumArtist(const QString& artist,
                                         const QString& album,
                                         const QString& newArtist) {
    const QString albumTrim = album.trimmed();
    const QString newTrim = newArtist.trimmed();
    if (albumTrim.isEmpty() || newTrim.isEmpty()) {
        return 0;
    }
    const QString prim = computePrimaryArtist(newTrim);
    const QVariantList tracks = tracksMatchingAlbum(artist, albumTrim);
    if (tracks.isEmpty()) {
        return 0;
    }
    int updated = 0;
    int taggedOk = 0;
    for (const QVariant& v : tracks) {
        const QString fp = v.toMap()
                               .value(QStringLiteral("filePath"))
                               .toString()
                               .trimmed();
        if (fp.isEmpty()) {
            continue;
        }
        const bool tagOk = writeArtistTagToFile(fp, newTrim);
        if (tagOk) {
            ++taggedOk;
        }
        bool dbOk = false;
        if (m_db != nullptr) {
            dbOk = m_db->updateLocalAudioTrackArtist(fp, newTrim, prim);
        }
        if (dbOk || tagOk) {
            const int idx = m_trackIndexByPath.value(fp, -1);
            if (idx >= 0 && idx < m_allTracks.size()) {
                QVariantMap m = m_allTracks[idx].toMap();
                m.insert(QStringLiteral("artist"), newTrim);
                m.insert(QStringLiteral("primaryArtist"), prim);
                m_allTracks[idx] = m;
            }
            if (m_currentTrackPath == fp) {
                m_currentTrackArtist = newTrim;
                emit currentTrackChanged();
            }
            ++updated;
        }
    }
    if (m_selectedAlbum.compare(albumTrim, Qt::CaseInsensitive) == 0) {
        m_selectedArtist = prim;
    }
    rebuildArtists();
    rebuildAlbums();
    rebuildTracks();
    saveSelectionState();
    updateStatusMessage(QString("Changed artist of album '%1' to '%2' across "
                                "%3 track(s) (%4 file tag(s) updated).")
                            .arg(albumTrim, newTrim)
                            .arg(updated)
                            .arg(taggedOk));
    return updated;
}

int LocalAudioService::removeAlbumArt(const QString& artist,
                                      const QString& album) {
    const QString albumTrim = album.trimmed();
    const QVariantList tracks = tracksMatchingAlbum(artist, albumTrim);
    if (tracks.isEmpty()) {
        return 0;
    }

    const QString cachePrefix = m_artCacheDir.isEmpty()
        ? QString()
        : (QDir::cleanPath(m_artCacheDir) + QLatin1Char('/'));
    QSet<QString> removedCacheFiles;
    int updated = 0;

    for (const QVariant& v : tracks) {
        const QVariantMap tm = v.toMap();
        const QString
            fp = tm.value(QStringLiteral("filePath")).toString().trimmed();
        if (fp.isEmpty()) {
            continue;
        }
        const QString oldArt = QDir::cleanPath(
            tm.value(QStringLiteral("artPath")).toString().trimmed());
        // Only delete cached art inside our own app cache directory; never
        // delete user-owned folder art (e.g. cover.jpg / folder.jpg).
        if (!cachePrefix.isEmpty() && oldArt.startsWith(cachePrefix)
            && !removedCacheFiles.contains(oldArt) && QFile::exists(oldArt)) {
            QFile::remove(oldArt);
            removedCacheFiles.insert(oldArt);
        }
        if (m_db != nullptr) {
            m_db->updateLocalAudioArt(fp, QString(), QString());
        }
        const int idx = m_trackIndexByPath.value(fp, -1);
        if (idx >= 0 && idx < m_allTracks.size()) {
            QVariantMap m = m_allTracks[idx].toMap();
            m.insert(QStringLiteral("artPath"), QString());
            m.insert(QStringLiteral("artUrl"), QString());
            m_allTracks[idx] = m;
        }
        if (m_currentTrackPath == fp) {
            m_currentTrackArtUrl.clear();
            emit currentTrackChanged();
        }
        ++updated;
    }

    rebuildAlbums();
    rebuildTracks();
    updateStatusMessage(QString("Removed album art for '%1' (%2 track(s)).")
                            .arg(albumTrim)
                            .arg(updated));
    return updated;
}

QVariantList LocalAudioService::tracksMatchingBroadGenre(
    const QString& broadGenre) const {
    const QString target = broadGenre.trimmed();
    QVariantList out;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        if (target.isEmpty() || target == QLatin1String("All")) {
            out.append(m);
            continue;
        }
        const QString
            raw = m.value(QStringLiteral("genre")).toString().trimmed();
        const QString narrow = raw.isEmpty() ? QStringLiteral("Unknown") : raw;
        const QString broad = m_genreMap.value(narrow.toLower(),
                                               suggestBroadGenre(narrow));
        if (broad.compare(target, Qt::CaseInsensitive) == 0) {
            out.append(m);
        }
    }
    return out;
}

QVariantList LocalAudioService::tracksMatchingNarrowGenre(
    const QString& narrowGenre) const {
    const QString target = narrowGenre.trimmed();
    QVariantList out;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        if (target.isEmpty() || target == QLatin1String("All")) {
            out.append(m);
            continue;
        }
        const QString
            raw = m.value(QStringLiteral("genre")).toString().trimmed();
        const QString narrow = raw.isEmpty() ? QStringLiteral("Unknown") : raw;
        if (narrow.compare(target, Qt::CaseInsensitive) == 0) {
            out.append(m);
        }
    }
    return out;
}

void LocalAudioService::replaceQueueWithBroadGenre(const QString& broadGenre) {
    const QVariantList matches = tracksMatchingBroadGenre(broadGenre);
    if (matches.isEmpty())
        return;
    m_playQueuePaths.clear();
    m_playQueue.clear();
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (m_playQueuePaths.isEmpty())
        return;
    int startIdx = 0;
    if (m_shuffleEnabled && m_playQueuePaths.size() > 1) {
        startIdx = 0;
        resetShufflePool(startIdx);
    }
    playTrackInQueueInternal(startIdx, false);
}

void LocalAudioService::playBroadGenreNow(const QString& broadGenre) {
    const QVariantList matches = tracksMatchingBroadGenre(broadGenre);
    if (matches.isEmpty())
        return;
    int firstAdded = -1;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        if (firstAdded < 0)
            firstAdded = m_playQueuePaths.size();
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (firstAdded >= 0) {
        m_shuffleRemaining.clear();
        playTrackInQueue(firstAdded);
    }
}

void LocalAudioService::enqueueBroadGenre(const QString& broadGenre) {
    const QVariantList matches = tracksMatchingBroadGenre(broadGenre);
    int added = 0;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
        ++added;
    }
    if (added > 0) {
        if (m_playQueueIndex < 0)
            m_playQueueIndex = 0;
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(QString("Queued %1 track(s) from broad genre '%2'.")
                                .arg(added)
                                .arg(broadGenre));
    }
}

void LocalAudioService::replaceQueueWithNarrowGenre(
    const QString& narrowGenre) {
    const QVariantList matches = tracksMatchingNarrowGenre(narrowGenre);
    if (matches.isEmpty())
        return;
    m_playQueuePaths.clear();
    m_playQueue.clear();
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (m_playQueuePaths.isEmpty())
        return;
    int startIdx = 0;
    if (m_shuffleEnabled && m_playQueuePaths.size() > 1) {
        startIdx = 0;
        resetShufflePool(startIdx);
    }
    playTrackInQueueInternal(startIdx, false);
}

void LocalAudioService::playNarrowGenreNow(const QString& narrowGenre) {
    const QVariantList matches = tracksMatchingNarrowGenre(narrowGenre);
    if (matches.isEmpty())
        return;
    int firstAdded = -1;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        if (firstAdded < 0)
            firstAdded = m_playQueuePaths.size();
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (firstAdded >= 0) {
        m_shuffleRemaining.clear();
        playTrackInQueue(firstAdded);
    }
}

void LocalAudioService::enqueueNarrowGenre(const QString& narrowGenre) {
    const QVariantList matches = tracksMatchingNarrowGenre(narrowGenre);
    int added = 0;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
        ++added;
    }
    if (added > 0) {
        if (m_playQueueIndex < 0)
            m_playQueueIndex = 0;
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(QString("Queued %1 track(s) from genre '%2'.")
                                .arg(added)
                                .arg(narrowGenre));
    }
}

void LocalAudioService::removeDuplicateFromDb(const QString& filePath) {
    if ((m_db == nullptr) || filePath.trimmed().isEmpty())
        return;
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

void LocalAudioService::removeAllDuplicatesFromDb() {
    if ((m_db == nullptr) || m_duplicateGroups.isEmpty())
        return;
    int removed = 0;
    for (const QVariant& v : m_duplicateGroups) {
        const QStringList
            paths = v.toMap().value(QStringLiteral("paths")).toStringList();
        // Keep the first copy; remove all remaining duplicate rows from DB only
        for (int i = 1; i < paths.size(); ++i) {
            if (m_db->deleteLocalAudioTrackByPath(paths.at(i))) {
                ++removed;
            }
        }
    }
    m_duplicateGroups.clear();
    m_optimizeSummary = QString("Removed %1 duplicate track entry(s) from "
                                "database (files on disk kept intact).")
                            .arg(removed);
    emit optimizeChanged();
    loadFromDb();
    updateStatusMessage(m_optimizeSummary);
}

void LocalAudioService::deleteDuplicateFile(const QString& filePath) {
    if (filePath.trimmed().isEmpty())
        return;
    if (QFile::exists(filePath)) {
        QFile::remove(filePath);
    }
    removeDuplicateFromDb(filePath);
}
