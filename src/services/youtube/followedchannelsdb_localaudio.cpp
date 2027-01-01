#include "followedchannelsdb.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

QVariantList FollowedChannelsDb::loadLocalAudioTracks(
    const QString& rootDir) const {
    QVariantList list;
    if (!m_db.isOpen()) {
        return list;
    }
    QSqlQuery q(m_db);
    if (rootDir.trimmed().isEmpty()) {
        q.prepare("SELECT file_path, title, artist, album, genre, "
                  "track_number, year, duration_secs, "
                  "bitrate, sample_rate, channels, file_size, mtime, art_path, "
                  "art_source, root_dir, added_at, "
                  "primary_artist, file_hash, play_count, last_played_at, "
                  "last_position_secs "
                  "FROM local_audio_tracks ORDER BY LOWER(artist), "
                  "LOWER(album), track_number, LOWER(title)");
    } else {
        q.prepare("SELECT file_path, title, artist, album, genre, "
                  "track_number, year, duration_secs, "
                  "bitrate, sample_rate, channels, file_size, mtime, art_path, "
                  "art_source, root_dir, added_at, "
                  "primary_artist, file_hash, play_count, last_played_at, "
                  "last_position_secs "
                  "FROM local_audio_tracks WHERE root_dir = ? "
                  "ORDER BY LOWER(artist), LOWER(album), track_number, "
                  "LOWER(title)");
        q.addBindValue(rootDir.trimmed());
    }
    if (!q.exec()) {
        return list;
    }
    while (q.next()) {
        list.append(QVariantMap{
            {"filePath", q.value(0).toString()},
            {"title", q.value(1).toString()},
            {"artist", q.value(2).toString()},
            {"album", q.value(3).toString()},
            {"genre", q.value(4).toString()},
            {"trackNumber", q.value(5).toInt()},
            {"year", q.value(6).toInt()},
            {"duration", q.value(7).toDouble()},
            {"bitrate", q.value(8).toInt()},
            {"sampleRate", q.value(9).toInt()},
            {"channels", q.value(10).toInt()},
            {"fileSize", q.value(11).toLongLong()},
            {"mtime", q.value(12).toLongLong()},
            {"artPath", q.value(13).toString()},
            {"artSource", q.value(14).toString()},
            {"rootDir", q.value(15).toString()},
            {"addedAt", q.value(16).toLongLong()},
            {"primaryArtist", q.value(17).toString()},
            {"fileHash", q.value(18).toString()},
            {"playCount", q.value(19).toInt()},
            {"lastPlayedAt", q.value(20).toLongLong()},
            {"lastPosition", q.value(21).toDouble()},
        });
    }
    return list;
}

bool FollowedChannelsDb::upsertLocalAudioTrack(const QVariantMap& track) {
    const QString
        fp = track.value(QStringLiteral("filePath")).toString().trimmed();
    if (!m_db.isOpen() || fp.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO local_audio_tracks "
              "(file_path, title, artist, album, genre, track_number, year, "
              "duration_secs, "
              "bitrate, sample_rate, channels, file_size, mtime, art_path, "
              "art_source, root_dir, added_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(fp);
    q.addBindValue(track.value(QStringLiteral("title")).toString());
    q.addBindValue(track.value(QStringLiteral("artist")).toString());
    q.addBindValue(track.value(QStringLiteral("album")).toString());
    q.addBindValue(track.value(QStringLiteral("genre")).toString());
    q.addBindValue(track.value(QStringLiteral("trackNumber")).toInt());
    q.addBindValue(track.value(QStringLiteral("year")).toInt());
    q.addBindValue(track.value(QStringLiteral("duration")).toDouble());
    q.addBindValue(track.value(QStringLiteral("bitrate")).toInt());
    q.addBindValue(track.value(QStringLiteral("sampleRate")).toInt());
    q.addBindValue(track.value(QStringLiteral("channels")).toInt());
    q.addBindValue(track.value(QStringLiteral("fileSize")).toLongLong());
    q.addBindValue(track.value(QStringLiteral("mtime")).toLongLong());
    q.addBindValue(track.value(QStringLiteral("artPath")).toString());
    q.addBindValue(track.value(QStringLiteral("artSource")).toString());
    q.addBindValue(track.value(QStringLiteral("rootDir")).toString());
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    return q.exec();
}

bool FollowedChannelsDb::replaceLocalAudioTracksForDir(
    const QString& rootDir,
    const QVariantList& tracks) {
    const QString cleanRoot = rootDir.trimmed();
    if (!m_db.isOpen() || cleanRoot.isEmpty()) {
        return false;
    }

    if (!m_db.transaction()) {
        qWarning() << "FollowedChannelsDb: failed to begin transaction for "
                      "local audio dir:"
                   << m_db.lastError().text();
        return false;
    }

    // Preserve play stats and playback progress across directory rescans
    struct SavedTrackStats {
        int playCount = 0;
        qint64 lastPlayedAt = 0;
        double lastPosition = 0.0;
    };
    QHash<QString, SavedTrackStats> savedStats;
    {
        QSqlQuery prev(m_db);
        prev.prepare("SELECT file_path, play_count, last_played_at, "
                     "last_position_secs "
                     "FROM local_audio_tracks WHERE root_dir = ? AND "
                     "(play_count > 0 OR last_position_secs > 0)");
        prev.addBindValue(cleanRoot);
        if (prev.exec()) {
            while (prev.next()) {
                SavedTrackStats st;
                st.playCount = prev.value(1).toInt();
                st.lastPlayedAt = prev.value(2).toLongLong();
                st.lastPosition = prev.value(3).toDouble();
                savedStats.insert(prev.value(0).toString(), st);
            }
        }
    }

    QSqlQuery del(m_db);
    del.prepare("DELETE FROM local_audio_tracks WHERE root_dir = ?");
    del.addBindValue(cleanRoot);
    if (!del.exec()) {
        qWarning() << "FollowedChannelsDb: failed to clear local audio dir:"
                   << del.lastError().text();
        m_db.rollback();
        return false;
    }

    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR REPLACE INTO local_audio_tracks "
                "(file_path, title, artist, album, genre, track_number, year, "
                "duration_secs, "
                "bitrate, sample_rate, channels, file_size, mtime, art_path, "
                "art_source, root_dir, added_at, "
                "primary_artist, file_hash, play_count, last_played_at, "
                "last_position_secs) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
                "?, ?, ?, ?)");
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();

    for (const QVariant& v : tracks) {
        const QVariantMap track = v.toMap();
        const QString
            fp = track.value(QStringLiteral("filePath")).toString().trimmed();
        if (fp.isEmpty()) {
            continue;
        }
        const SavedTrackStats st = savedStats.value(fp);
        ins.bindValue(0, fp);
        ins.bindValue(1, track.value(QStringLiteral("title")).toString());
        ins.bindValue(2, track.value(QStringLiteral("artist")).toString());
        ins.bindValue(3, track.value(QStringLiteral("album")).toString());
        ins.bindValue(4, track.value(QStringLiteral("genre")).toString());
        ins.bindValue(5, track.value(QStringLiteral("trackNumber")).toInt());
        ins.bindValue(6, track.value(QStringLiteral("year")).toInt());
        ins.bindValue(7, track.value(QStringLiteral("duration")).toDouble());
        ins.bindValue(8, track.value(QStringLiteral("bitrate")).toInt());
        ins.bindValue(9, track.value(QStringLiteral("sampleRate")).toInt());
        ins.bindValue(10, track.value(QStringLiteral("channels")).toInt());
        ins.bindValue(11, track.value(QStringLiteral("fileSize")).toLongLong());
        ins.bindValue(12, track.value(QStringLiteral("mtime")).toLongLong());
        ins.bindValue(13, track.value(QStringLiteral("artPath")).toString());
        ins.bindValue(14, track.value(QStringLiteral("artSource")).toString());
        ins.bindValue(15, cleanRoot);
        ins.bindValue(16, nowSecs);
        ins.bindValue(17,
                      track.value(QStringLiteral("primaryArtist")).toString());
        ins.bindValue(18, track.value(QStringLiteral("fileHash")).toString());
        ins.bindValue(19, st.playCount);
        ins.bindValue(20, st.lastPlayedAt);
        ins.bindValue(21, st.lastPosition);
        if (!ins.exec()) {
            qWarning() << "FollowedChannelsDb: batch insert failed for" << fp
                       << ":" << ins.lastError().text();
        }
    }

    if (!m_db.commit()) {
        qWarning() << "FollowedChannelsDb: failed to commit local audio batch:"
                   << m_db.lastError().text();
        m_db.rollback();
        return false;
    }
    return true;
}

void FollowedChannelsDb::clearLocalAudioTracks(const QString& rootDir) {
    if (!m_db.isOpen()) {
        return;
    }
    QSqlQuery q(m_db);
    if (rootDir.trimmed().isEmpty()) {
        q.exec("DELETE FROM local_audio_tracks");
    } else {
        q.prepare("DELETE FROM local_audio_tracks WHERE root_dir = ?");
        q.addBindValue(rootDir.trimmed());
        q.exec();
    }
}

void FollowedChannelsDb::updateLocalAudioArt(const QString& filePath,
                                             const QString& artPath,
                                             const QString& artSource) {
    if (!m_db.isOpen() || filePath.trimmed().isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET art_path = ?, art_source = ? "
              "WHERE file_path = ?");
    q.addBindValue(artPath);
    q.addBindValue(artSource);
    q.addBindValue(filePath.trimmed());
    q.exec();
}

bool FollowedChannelsDb::deleteLocalAudioTrackByPath(const QString& filePath) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM local_audio_tracks WHERE file_path = ?");
    q.addBindValue(fp);
    return q.exec();
}

bool FollowedChannelsDb::updateLocalAudioTrackFix(
    const QString& filePath,
    const QString& artist,
    const QString& album,
    const QString& primaryArtist) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET artist = ?, album = ?, "
              "primary_artist = ? WHERE file_path = ?");
    q.addBindValue(artist);
    q.addBindValue(album);
    q.addBindValue(primaryArtist);
    q.addBindValue(fp);
    return q.exec();
}

bool FollowedChannelsDb::updateLocalAudioTrackMetadata(
    const QString& filePath,
    const QString& title,
    const QString& artist,
    const QString& primaryArtist,
    const QString& album,
    const QString& genre,
    int year,
    int trackNumber) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET title = ?, artist = ?, "
              "primary_artist = ?, album = ?, genre = ?, year = ?, "
              "track_number = ? WHERE file_path = ?");
    q.addBindValue(title.trimmed());
    q.addBindValue(artist.trimmed());
    q.addBindValue(primaryArtist.trimmed());
    q.addBindValue(album.trimmed());
    q.addBindValue(genre.trimmed());
    q.addBindValue(qMax(0, year));
    q.addBindValue(qMax(0, trackNumber));
    q.addBindValue(fp);
    return q.exec();
}

bool FollowedChannelsDb::updateLocalAudioTrackGenre(const QString& filePath,
                                                    const QString& genre) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET genre = ? WHERE file_path = ?");
    q.addBindValue(genre.trimmed());
    q.addBindValue(fp);
    return q.exec();
}

bool FollowedChannelsDb::updateLocalAudioTrackArtist(
    const QString& filePath,
    const QString& artist,
    const QString& primaryArtist) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET artist = ?, primary_artist = ? "
              "WHERE file_path = ?");
    q.addBindValue(artist.trimmed());
    q.addBindValue(primaryArtist.trimmed());
    q.addBindValue(fp);
    return q.exec();
}

bool FollowedChannelsDb::updateLocalAudioTrackAlbum(const QString& filePath,
                                                    const QString& album) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET album = ? WHERE file_path = ?");
    q.addBindValue(album.trimmed());
    q.addBindValue(fp);
    return q.exec();
}

QHash<QString, QString> FollowedChannelsDb::loadLocalAudioGenreMap() const {
    QHash<QString, QString> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT narrow_genre, broad_genre FROM local_audio_genre_map")) {
        while (q.next()) {
            const QString narrow = q.value(0).toString().trimmed().toLower();
            const QString broad = q.value(1).toString().trimmed();
            if (!narrow.isEmpty() && !broad.isEmpty()) {
                out.insert(narrow, broad);
            }
        }
    }
    return out;
}

bool FollowedChannelsDb::seedDefaultLocalAudioGenreMapIfEmpty() {
    if (!m_db.isOpen()) {
        return false;
    }
    QSqlQuery countQ(m_db);
    if (!countQ.exec("SELECT COUNT(*) FROM local_audio_genre_map")
        || !countQ.next()) {
        return false;
    }
    if (countQ.value(0).toInt() > 0) {
        return false;
    }

    static const QList<QPair<QLatin1String, QLatin1String>> kDefaults = {
        {QLatin1String("albums"), QLatin1String("Blues")},
        {QLatin1String("blues"), QLatin1String("Blues")},
        {QLatin1String("instrumental"), QLatin1String("Blues")},
        {QLatin1String("meditative"), QLatin1String("Blues")},
        {QLatin1String("carnatic classical"), QLatin1String("Classical")},
        {QLatin1String("classical"), QLatin1String("Classical")},
        {QLatin1String("concerto"), QLatin1String("Classical")},
        {QLatin1String("ambient"), QLatin1String("Electronic")},
        {QLatin1String("big beat"), QLatin1String("Electronic")},
        {QLatin1String("club"), QLatin1String("Electronic")},
        {QLatin1String("disco"), QLatin1String("Electronic")},
        {QLatin1String("downtempo"), QLatin1String("Electronic")},
        {QLatin1String("electronic"), QLatin1String("Electronic")},
        {QLatin1String("electronica"), QLatin1String("Electronic")},
        {QLatin1String("ethno-lounge electronica"),
         QLatin1String("Electronic")},
        {QLatin1String("euro house"), QLatin1String("Electronic")},
        {QLatin1String("fast"), QLatin1String("Electronic")},
        {QLatin1String("goa"), QLatin1String("Electronic")},
        {QLatin1String("house"), QLatin1String("Electronic")},
        {QLatin1String("pop electronica"), QLatin1String("Electronic")},
        {QLatin1String("psychill"), QLatin1String("Electronic")},
        {QLatin1String("psytrance"), QLatin1String("Electronic")},
        {QLatin1String("synth pop"), QLatin1String("Electronic")},
        {QLatin1String("techno"), QLatin1String("Electronic")},
        {QLatin1String("techno-industrial"), QLatin1String("Electronic")},
        {QLatin1String("trance"), QLatin1String("Electronic")},
        {QLatin1String("trip-hop"), QLatin1String("Electronic")},
        {QLatin1String("acoustic"), QLatin1String("Folk / Acoustic")},
        {QLatin1String("country"), QLatin1String("Folk / Acoustic")},
        {QLatin1String("folk"), QLatin1String("Folk / Acoustic")},
        {QLatin1String("folk pop"), QLatin1String("Folk / Acoustic")},
        {QLatin1String("bollywood"), QLatin1String("Hindi")},
        {QLatin1String("remix hindi"), QLatin1String("Hindi")},
        {QLatin1String("gangsta"), QLatin1String("Hip-Hop")},
        {QLatin1String("hip-hop"), QLatin1String("Hip-Hop")},
        {QLatin1String("lo-fi"), QLatin1String("Hip-Hop")},
        {QLatin1String("rap"), QLatin1String("Hip-Hop")},
        {QLatin1String("rap & hip-hop"), QLatin1String("Hip-Hop")},
        {QLatin1String("acid jazz"), QLatin1String("Jazz")},
        {QLatin1String("easy listening"), QLatin1String("Jazz")},
        {QLatin1String("fusion"), QLatin1String("Jazz")},
        {QLatin1String("jam bands"), QLatin1String("Jazz")},
        {QLatin1String("jazz"), QLatin1String("Jazz")},
        {QLatin1String("jazz-funk"), QLatin1String("Jazz")},
        {QLatin1String("bhavageethe"), QLatin1String("Kannada")},
        {QLatin1String("album"), QLatin1String("Other")},
        {QLatin1String("breat"), QLatin1String("Other")},
        {QLatin1String("genre"), QLatin1String("Other")},
        {QLatin1String("misc"), QLatin1String("Other")},
        {QLatin1String("other"), QLatin1String("Other")},
        {QLatin1String("brit pop"), QLatin1String("Pop")},
        {QLatin1String("britpop"), QLatin1String("Pop")},
        {QLatin1String("dance"), QLatin1String("Pop")},
        {QLatin1String("general pop vocal"), QLatin1String("Pop")},
        {QLatin1String("instrumental pop"), QLatin1String("Pop")},
        {QLatin1String("pop"), QLatin1String("Pop")},
        {QLatin1String("vocal"), QLatin1String("Pop")},
        {QLatin1String("gospel"), QLatin1String("R&B / Soul")},
        {QLatin1String("rhythmic soul"), QLatin1String("R&B / Soul")},
        {QLatin1String("soul & hip pop"), QLatin1String("R&B / Soul")},
        {QLatin1String("yoga dub"), QLatin1String("Reggae / Dub")},
        {QLatin1String("adult alternative pop"), QLatin1String("Rock")},
        {QLatin1String("adult alternative rock"), QLatin1String("Rock")},
        {QLatin1String("alternative"), QLatin1String("Rock")},
        {QLatin1String("alternative & punk"), QLatin1String("Rock")},
        {QLatin1String("alternative country"), QLatin1String("Rock")},
        {QLatin1String("alternative metal"), QLatin1String("Rock")},
        {QLatin1String("alternative musik"), QLatin1String("Rock")},
        {QLatin1String("alternative rock"), QLatin1String("Rock")},
        {QLatin1String("alternative-metal"), QLatin1String("Rock")},
        {QLatin1String("alternative-rock"), QLatin1String("Rock")},
        {QLatin1String("alternative/indie"), QLatin1String("Rock")},
        {QLatin1String("blues rock"), QLatin1String("Rock")},
        {QLatin1String("brit rock"), QLatin1String("Rock")},
        {QLatin1String("classic soft rock"), QLatin1String("Rock")},
        {QLatin1String("death metal"), QLatin1String("Rock")},
        {QLatin1String("folk rock"), QLatin1String("Rock")},
        {QLatin1String("general alternative rock"), QLatin1String("Rock")},
        {QLatin1String("general indie pop"), QLatin1String("Rock")},
        {QLatin1String("general mainstream rock"), QLatin1String("Rock")},
        {QLatin1String("gothic"), QLatin1String("Rock")},
        {QLatin1String("gothic rock"), QLatin1String("Rock")},
        {QLatin1String("groove metal"), QLatin1String("Rock")},
        {QLatin1String("grunge"), QLatin1String("Rock")},
        {QLatin1String("hard rock"), QLatin1String("Rock")},
        {QLatin1String("heavy metal"), QLatin1String("Rock")},
        {QLatin1String("indie rock"), QLatin1String("Rock")},
        {QLatin1String("industrial"), QLatin1String("Rock")},
        {QLatin1String("instrumental rock"), QLatin1String("Rock")},
        {QLatin1String("metal"), QLatin1String("Rock")},
        {QLatin1String("nu-metal"), QLatin1String("Rock")},
        {QLatin1String("pop-rock"), QLatin1String("Rock")},
        {QLatin1String("post rock"), QLatin1String("Rock")},
        {QLatin1String("post-grunge alternative rock"), QLatin1String("Rock")},
        {QLatin1String("progre"), QLatin1String("Rock")},
        {QLatin1String("progressive"), QLatin1String("Rock")},
        {QLatin1String("progressive  metal"), QLatin1String("Rock")},
        {QLatin1String("progressive death metal"), QLatin1String("Rock")},
        {QLatin1String("progressive metal"), QLatin1String("Rock")},
        {QLatin1String("progressive rock"), QLatin1String("Rock")},
        {QLatin1String("psychedelic"), QLatin1String("Rock")},
        {QLatin1String("punk rock"), QLatin1String("Rock")},
        {QLatin1String("rock"), QLatin1String("Rock")},
        {QLatin1String("rock & roll"), QLatin1String("Rock")},
        {QLatin1String("rock/pop"), QLatin1String("Rock")},
        {QLatin1String("symphonic rock"), QLatin1String("Rock")},
        {QLatin1String("thrash metal"), QLatin1String("Rock")},
        {QLatin1String("showtunes"), QLatin1String("Soundtrack")},
        {QLatin1String("unknown"), QLatin1String("Unknown")},
        {QLatin1String("carnatic vocal"), QLatin1String("World")},
        {QLatin1String("ethnic"), QLatin1String("World")},
        {QLatin1String("general new age"), QLatin1String("World")},
        {QLatin1String("international"), QLatin1String("World")},
        {QLatin1String("latin"), QLatin1String("World")},
        {QLatin1String("native american"), QLatin1String("World")},
        {QLatin1String("nepali"), QLatin1String("World")},
        {QLatin1String("new age"), QLatin1String("World")},
        {QLatin1String("tribal"), QLatin1String("World")},
        {QLatin1String("world"), QLatin1String("World")},
    };

    m_db.transaction();
    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR IGNORE INTO local_audio_genre_map "
                "(narrow_genre, broad_genre) VALUES (?, ?)");
    for (const auto& pair : kDefaults) {
        ins.addBindValue(QString(pair.first));
        ins.addBindValue(QString(pair.second));
        if (!ins.exec()) {
            m_db.rollback();
            return false;
        }
    }
    return m_db.commit();
}

bool FollowedChannelsDb::setLocalAudioGenreMapping(const QString& narrowGenre,
                                                   const QString& broadGenre) {
    const QString key = narrowGenre.trimmed().toLower();
    const QString val = broadGenre.trimmed();
    if (!m_db.isOpen() || key.isEmpty() || val.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO local_audio_genre_map "
              "(narrow_genre, broad_genre) VALUES (?, ?)");
    q.addBindValue(key);
    q.addBindValue(val);
    return q.exec();
}

int FollowedChannelsDb::renameLocalAudioGenre(const QString& oldGenre,
                                              const QString& newGenre) {
    const QString oldTrim = oldGenre.trimmed();
    const QString oldKey = oldTrim.toLower();
    const QString newVal = newGenre.trimmed();
    const QString newKey = newVal.toLower();
    if (!m_db.isOpen() || oldKey.isEmpty() || newVal.isEmpty()) {
        return 0;
    }

    int updated = 0;
    m_db.transaction();
    {
        QSqlQuery q(m_db);
        if (oldKey == QLatin1String("unknown")) {
            q.prepare("UPDATE local_audio_tracks SET genre = ? WHERE "
                      "TRIM(COALESCE(genre, '')) = '' OR LOWER(TRIM(genre)) = "
                      "'unknown'");
            q.addBindValue(newVal);
        } else {
            q.prepare("UPDATE local_audio_tracks SET genre = ? WHERE "
                      "LOWER(TRIM(genre)) = ?");
            q.addBindValue(newVal);
            q.addBindValue(oldKey);
        }
        if (q.exec()) {
            updated = qMax(0, q.numRowsAffected());
        }
    }
    if (oldKey != newKey) {
        QString existingBroad;
        {
            QSqlQuery sel(m_db);
            sel.prepare("SELECT broad_genre FROM local_audio_genre_map WHERE "
                        "narrow_genre = ?");
            sel.addBindValue(oldKey);
            if (sel.exec() && sel.next()) {
                existingBroad = sel.value(0).toString().trimmed();
            }
        }
        if (!existingBroad.isEmpty()) {
            QSqlQuery ins(m_db);
            ins.prepare("INSERT OR IGNORE INTO local_audio_genre_map "
                        "(narrow_genre, broad_genre) VALUES (?, ?)");
            ins.addBindValue(newKey);
            ins.addBindValue(existingBroad);
            ins.exec();
        }
        QSqlQuery del(m_db);
        del.prepare("DELETE FROM local_audio_genre_map WHERE narrow_genre = ?");
        del.addBindValue(oldKey);
        del.exec();
    }
    m_db.commit();
    return updated;
}

int FollowedChannelsDb::renameLocalAudioBroadGenre(const QString& oldBroad,
                                                   const QString& newBroad) {
    const QString oldTrim = oldBroad.trimmed();
    const QString newTrim = newBroad.trimmed();
    if (!m_db.isOpen() || oldTrim.isEmpty() || newTrim.isEmpty()) {
        return 0;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_genre_map SET broad_genre = ? WHERE "
              "LOWER(TRIM(broad_genre)) = ?");
    q.addBindValue(newTrim);
    q.addBindValue(oldTrim.toLower());
    if (!q.exec()) {
        return 0;
    }
    return qMax(0, q.numRowsAffected());
}

int FollowedChannelsDb::removeBrokenLocalAudioTracks(
    const QStringList& missingPaths) {
    if (!m_db.isOpen())
        return 0;
    int removed = 0;
    QSqlQuery q(m_db);
    if (q.exec("DELETE FROM local_audio_tracks WHERE file_size <= 0 OR "
               "duration_secs <= 0")) {
        removed += qMax(0, q.numRowsAffected());
    }
    if (!missingPaths.isEmpty() && m_db.transaction()) {
        QSqlQuery del(m_db);
        del.prepare("DELETE FROM local_audio_tracks WHERE file_path = ?");
        for (const QString& fp : missingPaths) {
            del.bindValue(0, fp);
            if (del.exec()) {
                removed += qMax(0, del.numRowsAffected());
            }
        }
        m_db.commit();
    }
    return removed;
}

void FollowedChannelsDb::updateLocalAudioPrimaryArtistsBatch(
    const QHash<QString, QString>& primaryByPath) {
    if (!m_db.isOpen() || primaryByPath.isEmpty())
        return;
    if (!m_db.transaction())
        return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET primary_artist = ? WHERE "
              "file_path = ?");
    for (auto it = primaryByPath.constBegin(); it != primaryByPath.constEnd();
         ++it) {
        q.bindValue(0, it.value());
        q.bindValue(1, it.key());
        q.exec();
    }
    m_db.commit();
}

void FollowedChannelsDb::updateLocalAudioHashesBatch(
    const QHash<QString, QString>& hashByPath) {
    if (!m_db.isOpen() || hashByPath.isEmpty())
        return;
    if (!m_db.transaction())
        return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET file_hash = ? WHERE file_path = "
              "?");
    for (auto it = hashByPath.constBegin(); it != hashByPath.constEnd(); ++it) {
        q.bindValue(0, it.value());
        q.bindValue(1, it.key());
        q.exec();
    }
    m_db.commit();
}

void FollowedChannelsDb::updateLocalAudioTrackProgress(const QString& filePath,
                                                       double positionSecs) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET last_position_secs = ? WHERE "
              "file_path = ?");
    q.addBindValue(qMax(0.0, positionSecs));
    q.addBindValue(fp);
    q.exec();
}

void FollowedChannelsDb::resetLocalAudioTrackProgress(const QString& filePath) {
    updateLocalAudioTrackProgress(filePath, 0.0);
}

void FollowedChannelsDb::resetAllLocalAudioTrackProgress() {
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.exec("UPDATE local_audio_tracks SET last_position_secs = 0");
}

QVariantMap FollowedChannelsDb::loadLocalAudioTrackProgress(
    const QString& filePath) const {
    QVariantMap out;
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT last_position_secs, duration_secs FROM "
              "local_audio_tracks WHERE file_path = ?");
    q.addBindValue(fp);
    if (q.exec() && q.next()) {
        out.insert(QStringLiteral("currentTime"),
                   qMax(0.0, q.value(0).toDouble()));
        out.insert(QStringLiteral("duration"),
                   qMax(0.0, q.value(1).toDouble()));
    }
    return out;
}

QVariantMap FollowedChannelsDb::loadVideoProgressEntry(
    const QString& videoId) const {
    QVariantMap out;
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty())
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT current_time, duration, percent_watched FROM "
              "video_progress WHERE video_id = ?");
    q.addBindValue(vid);
    if (q.exec() && q.next()) {
        out.insert(QStringLiteral("currentTime"),
                   qMax(0.0, q.value(0).toDouble()));
        out.insert(QStringLiteral("duration"),
                   qMax(0.0, q.value(1).toDouble()));
        out.insert(QStringLiteral("percent"),
                   qBound(0, q.value(2).toInt(), 100));
    }
    return out;
}

void FollowedChannelsDb::incrementLocalAudioTrackPlayCount(
    const QString& filePath) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty())
        return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET play_count = play_count + 1, "
              "last_played_at = ? WHERE file_path = ?");
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.addBindValue(fp);
    q.exec();
}

void FollowedChannelsDb::deleteConfigKey(const QString& key) {
    if (!m_db.isOpen() || key.trimmed().isEmpty())
        return;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM app_config WHERE key = ?");
    q.addBindValue(key.trimmed());
    q.exec();
}

void FollowedChannelsDb::checkpointAndVacuum() {
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.exec("PRAGMA wal_checkpoint(TRUNCATE)");
    q.exec("VACUUM");
}

QVariantList FollowedChannelsDb::loadLocalAudioPlaylists() const {
    QVariantList out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT p.id, p.name, p.created_at, COUNT(i.file_path) "
               "FROM local_audio_playlists p "
               "LEFT JOIN local_audio_playlist_items i ON i.playlist_id = p.id "
               "GROUP BY p.id ORDER BY CASE WHEN LOWER(p.name)='favourites' "
               "THEN 0 ELSE 1 END, LOWER(p.name) ASC, p.name ASC")) {
        while (q.next()) {
            const QString name = q.value(1).toString();
            const bool isSystem = (name.compare(QStringLiteral("Favourites"),
                                                Qt::CaseInsensitive)
                                   == 0);
            out.append(QVariantMap{
                {"id", q.value(0).toInt()},
                {"name", name},
                {"createdAt", q.value(2).toLongLong()},
                {"count", q.value(3).toInt()},
                {"isSystem", isSystem},
            });
        }
    }
    return out;
}

int FollowedChannelsDb::createLocalAudioPlaylist(const QString& name) {
    const QString clean = name.trimmed();
    if (!m_db.isOpen() || clean.isEmpty())
        return -1;
    QSqlQuery q(m_db);
    q.prepare("INSERT OR IGNORE INTO local_audio_playlists (name, created_at) "
              "VALUES (?, ?)");
    q.addBindValue(clean);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();

    QSqlQuery sel(m_db);
    sel.prepare("SELECT id FROM local_audio_playlists WHERE name = ?");
    sel.addBindValue(clean);
    if (sel.exec() && sel.next()) {
        return sel.value(0).toInt();
    }
    return -1;
}

bool FollowedChannelsDb::renameLocalAudioPlaylist(int playlistId,
                                                  const QString& newName) {
    const QString clean = newName.trimmed();
    if (!m_db.isOpen() || playlistId <= 0 || clean.isEmpty())
        return false;
    QSqlQuery chk(m_db);
    chk.prepare("SELECT name FROM local_audio_playlists WHERE id = ?");
    chk.addBindValue(playlistId);
    if (chk.exec() && chk.next()
        && chk.value(0).toString().compare(QStringLiteral("Favourites"),
                                           Qt::CaseInsensitive)
            == 0) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_playlists SET name = ? WHERE id = ?");
    q.addBindValue(clean);
    q.addBindValue(playlistId);
    return q.exec();
}

bool FollowedChannelsDb::deleteLocalAudioPlaylist(int playlistId) {
    if (!m_db.isOpen() || playlistId <= 0)
        return false;
    QSqlQuery chk(m_db);
    chk.prepare("SELECT name FROM local_audio_playlists WHERE id = ?");
    chk.addBindValue(playlistId);
    if (chk.exec() && chk.next()
        && chk.value(0).toString().compare(QStringLiteral("Favourites"),
                                           Qt::CaseInsensitive)
            == 0) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM local_audio_playlists WHERE id = ?");
    q.addBindValue(playlistId);
    return q.exec();
}

QStringList FollowedChannelsDb::loadLocalAudioPlaylistPaths(
    int playlistId) const {
    QStringList out;
    if (!m_db.isOpen() || playlistId <= 0)
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT file_path FROM local_audio_playlist_items WHERE "
              "playlist_id = ? ORDER BY sort_order ASC");
    q.addBindValue(playlistId);
    if (q.exec()) {
        while (q.next()) {
            out.append(q.value(0).toString());
        }
    }
    return out;
}

bool FollowedChannelsDb::addLocalAudioPlaylistItem(int playlistId,
                                                   const QString& filePath) {
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || playlistId <= 0 || fp.isEmpty())
        return false;
    int nextOrder = 0;
    QSqlQuery mq(m_db);
    mq.prepare("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM "
               "local_audio_playlist_items WHERE playlist_id = ?");
    mq.addBindValue(playlistId);
    if (mq.exec() && mq.next()) {
        nextOrder = mq.value(0).toInt();
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR IGNORE INTO local_audio_playlist_items (playlist_id, "
              "file_path, sort_order) VALUES (?, ?, ?)");
    q.addBindValue(playlistId);
    q.addBindValue(fp);
    q.addBindValue(nextOrder);
    return q.exec();
}

bool FollowedChannelsDb::removeLocalAudioPlaylistItem(int playlistId,
                                                      const QString& filePath) {
    if (!m_db.isOpen() || playlistId <= 0 || filePath.trimmed().isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM local_audio_playlist_items WHERE playlist_id = ? "
              "AND file_path = ?");
    q.addBindValue(playlistId);
    q.addBindValue(filePath.trimmed());
    return q.exec();
}

QStringList FollowedChannelsDb::loadLocalAudioPlayQueue() const {
    QStringList out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT file_path FROM local_audio_play_queue ORDER BY "
               "sort_order ASC")) {
        while (q.next()) {
            out.append(q.value(0).toString());
        }
    }
    return out;
}

void FollowedChannelsDb::saveLocalAudioPlayQueue(const QStringList& filePaths) {
    if (!m_db.isOpen())
        return;
    if (!m_db.transaction())
        return;
    QSqlQuery del(m_db);
    del.exec("DELETE FROM local_audio_play_queue");
    QSqlQuery ins(m_db);
    ins.prepare("INSERT INTO local_audio_play_queue (sort_order, file_path) "
                "VALUES (?, ?)");
    for (int i = 0; i < filePaths.size(); ++i) {
        ins.bindValue(0, i);
        ins.bindValue(1, filePaths.at(i));
        ins.exec();
    }
    m_db.commit();
}

QVariantList FollowedChannelsDb::loadLocalAudioFavorites() const {
    QVariantList out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT item_type, item_key, artist, album, title, added_at "
               "FROM local_audio_favorites ORDER BY added_at DESC")) {
        while (q.next()) {
            out.append(QVariantMap{
                {"itemType", q.value(0).toString()},
                {"itemKey", q.value(1).toString()},
                {"artist", q.value(2).toString()},
                {"album", q.value(3).toString()},
                {"title", q.value(4).toString()},
                {"addedAt", q.value(5).toLongLong()},
            });
        }
    }
    return out;
}

void FollowedChannelsDb::setLocalAudioFavorite(const QString& itemType,
                                               const QString& itemKey,
                                               const QString& artist,
                                               const QString& album,
                                               const QString& title,
                                               bool favorite) {
    if (!m_db.isOpen() || itemType.trimmed().isEmpty()
        || itemKey.trimmed().isEmpty())
        return;
    QSqlQuery q(m_db);
    if (favorite) {
        q.prepare("INSERT OR REPLACE INTO local_audio_favorites (item_type, "
                  "item_key, artist, album, title, added_at) VALUES (?, ?, ?, "
                  "?, ?, ?)");
        q.addBindValue(itemType.trimmed());
        q.addBindValue(itemKey.trimmed());
        q.addBindValue(artist);
        q.addBindValue(album);
        q.addBindValue(title);
        q.addBindValue(QDateTime::currentSecsSinceEpoch());
    } else {
        q.prepare("DELETE FROM local_audio_favorites WHERE item_type = ? AND "
                  "item_key = ?");
        q.addBindValue(itemType.trimmed());
        q.addBindValue(itemKey.trimmed());
    }
    q.exec();
}

QVariantList FollowedChannelsDb::loadGlobalHistory(int maxAgeDays) const {
    QVariantList out;
    if (!m_db.isOpen())
        return out;
    const qint64 cutoff = QDateTime::currentSecsSinceEpoch()
        - (qint64(qMax(1, maxAgeDays)) * 86400);
    {
        QSqlQuery prune(m_db);
        prune.prepare("DELETE FROM global_play_history WHERE played_at < ?");
        prune.addBindValue(cutoff);
        prune.exec();
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT service_id, item_key, title, subtitle, thumbnail_url, "
              "meta_json, played_at "
              "FROM global_play_history WHERE played_at >= ? ORDER BY "
              "played_at DESC, rowid DESC");
    q.addBindValue(cutoff);
    if (!q.exec())
        return out;
    while (q.next()) {
        out.append(QVariantMap{
            {"serviceId", q.value(0).toString()},
            {"itemKey", q.value(1).toString()},
            {"title", q.value(2).toString()},
            {"subtitle", q.value(3).toString()},
            {"thumbnailUrl", q.value(4).toString()},
            {"metaJson", q.value(5).toString()},
            {"playedAt", q.value(6).toLongLong()},
        });
    }
    return out;
}

void FollowedChannelsDb::recordGlobalHistory(const QString& serviceId,
                                             const QString& itemKey,
                                             const QString& title,
                                             const QString& subtitle,
                                             const QString& thumbnailUrl,
                                             const QString& metaJson) {
    const QString sid = serviceId.trimmed();
    const QString key = itemKey.trimmed();
    if (!m_db.isOpen() || sid.isEmpty() || key.isEmpty())
        return;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 cutoff = now - (qint64(30) * 86400);
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO global_play_history "
              "(service_id, item_key, title, subtitle, thumbnail_url, "
              "meta_json, played_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(sid);
    q.addBindValue(key);
    q.addBindValue(title.trimmed());
    q.addBindValue(subtitle.trimmed());
    q.addBindValue(thumbnailUrl.trimmed());
    q.addBindValue(metaJson.isEmpty() ? QStringLiteral("{}") : metaJson);
    q.addBindValue(now);
    q.exec();

    QSqlQuery prune(m_db);
    prune.prepare("DELETE FROM global_play_history WHERE played_at < ?");
    prune.addBindValue(cutoff);
    prune.exec();
}

void FollowedChannelsDb::removeGlobalHistoryItem(const QString& serviceId,
                                                 const QString& itemKey) {
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM global_play_history WHERE service_id = ? AND "
              "item_key = ?");
    q.addBindValue(serviceId.trimmed());
    q.addBindValue(itemKey.trimmed());
    q.exec();
}

void FollowedChannelsDb::clearGlobalHistory() {
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.exec("DELETE FROM global_play_history");
}
