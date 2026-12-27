#include "localaudioservice.h"
#include "../youtube/followedchannelsdb.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSaveFile>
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
        if (f.ID3v2Tag()) {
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
        if (f.tag()) {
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
    if (!m_db || filePath.trimmed().isEmpty())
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
    if (!m_db || m_cleanupIssues.isEmpty())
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

void LocalAudioService::removeDuplicateFromDb(const QString& filePath) {
    if (!m_db || filePath.trimmed().isEmpty())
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
    if (!m_db || m_duplicateGroups.isEmpty())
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
