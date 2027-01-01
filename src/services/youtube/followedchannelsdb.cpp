#include "followedchannelsdb.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>
#include <QDebug>

FollowedChannelsDb::FollowedChannelsDb(QObject* parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("sckdin_followed_")
                       + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
}

FollowedChannelsDb::~FollowedChannelsDb() {
    if (m_db.isOpen()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    if (QSqlDatabase::contains(m_connectionName)) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

QString FollowedChannelsDb::defaultDatabasePath() {
    const QString base = QStandardPaths::writableLocation(
        QStandardPaths::GenericDataLocation);
    const QString dir = QDir(base).filePath("SckdIn");
    QDir().mkpath(dir);
    return QDir(dir).filePath("followed_channels.db");
}

QString FollowedChannelsDb::databasePath() const {
    if (!m_customPath.trimmed().isEmpty()) {
        return QDir::cleanPath(m_customPath.trimmed());
    }
    return defaultDatabasePath();
}

bool FollowedChannelsDb::open(const QString& customPath) {
    if (!customPath.trimmed().isEmpty()) {
        m_customPath = QDir::cleanPath(customPath.trimmed());
    }
    if (m_db.isOpen()) {
        return true;
    }

    if (!QSqlDatabase::isDriverAvailable("QSQLITE")) {
        qWarning() << "FollowedChannelsDb: QSQLITE driver is not available!";
        return false;
    }

    const QString targetPath = databasePath();
    QDir().mkpath(QFileInfo(targetPath).absolutePath());

    m_db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
    m_db.setDatabaseName(targetPath);
    if (!m_db.open()) {
        qWarning() << "FollowedChannelsDb: failed to open DB:"
                   << m_db.lastError().text();
        return false;
    }

    return ensureSchema();
}

bool FollowedChannelsDb::setDatabasePath(const QString& newPath,
                                         bool moveExisting,
                                         QString* errorOut) {
    const QString cleaned = QDir::cleanPath(newPath.trimmed());
    if (cleaned.isEmpty()) {
        if (errorOut != nullptr)
            *errorOut = QStringLiteral("Database path cannot be empty.");
        return false;
    }
    const QString oldPath = databasePath();
    if (cleaned == oldPath) {
        return true;
    }

    QFileInfo newInfo(cleaned);
    if (!QDir().mkpath(newInfo.absolutePath())) {
        if (errorOut != nullptr)
            *errorOut = QStringLiteral("Could not create directory: ")
                + newInfo.absolutePath();
        return false;
    }

    if (m_db.isOpen()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    if (QSqlDatabase::contains(m_connectionName)) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }

    if (moveExisting && QFile::exists(oldPath)) {
        if (QFile::exists(cleaned)) {
            if (!QFile::remove(cleaned)) {
                if (errorOut != nullptr)
                    *errorOut = QStringLiteral("Could not replace existing "
                                               "file at destination.");
                open(oldPath);
                return false;
            }
        }
        if (!QFile::copy(oldPath, cleaned)) {
            if (errorOut != nullptr)
                *errorOut = QStringLiteral("Failed to copy database to new "
                                           "location.");
            open(oldPath);
            return false;
        }
        QFile::remove(oldPath);
        QFile::remove(oldPath + "-wal");
        QFile::remove(oldPath + "-shm");
    }

    m_customPath = cleaned;
    if (!open(cleaned)) {
        if (errorOut != nullptr)
            *errorOut = QStringLiteral("Failed to open database at new "
                                       "location.");
        return false;
    }
    return true;
}

bool FollowedChannelsDb::ensureSchema() {
    QSqlQuery q(m_db);
    if (!q.exec("PRAGMA foreign_keys = ON")) {
        qWarning() << "FollowedChannelsDb: PRAGMA foreign_keys failed:"
                   << q.lastError().text();
    }
    const QString dbPath = m_db.databaseName();
    const bool isPortalFuse = dbPath.contains(QLatin1String("/doc/"))
        && dbPath.startsWith(QLatin1String("/run/user/"));
    if (isPortalFuse) {
        qWarning() << "FollowedChannelsDb: XDG document portal path detected; "
                      "using journal_mode=DELETE instead of WAL:"
                   << dbPath;
        q.exec("PRAGMA journal_mode = DELETE");
        q.exec("PRAGMA synchronous = FULL");
    } else if (!q.exec("PRAGMA journal_mode = WAL")) {
        qWarning() << "FollowedChannelsDb: WAL mode unavailable ("
                   << q.lastError().text() << "), falling back to DELETE";
        q.exec("PRAGMA journal_mode = DELETE");
        q.exec("PRAGMA synchronous = FULL");
    } else {
        q.exec("PRAGMA synchronous = NORMAL");
    }

    const QString createChannels = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS followed_channels ("
        "  id TEXT PRIMARY KEY,"
        "  title TEXT NOT NULL,"
        "  url TEXT DEFAULT '',"
        "  avatar TEXT DEFAULT '',"
        "  subscribers TEXT DEFAULT '',"
        "  sort_order INTEGER NOT NULL DEFAULT 0,"
        "  last_published_secs INTEGER NOT NULL DEFAULT 0,"
        "  last_published_label TEXT DEFAULT '',"
        "  added_at INTEGER NOT NULL DEFAULT 0,"
        "  exclude_from_latest INTEGER NOT NULL DEFAULT 0,"
        "  high_volume INTEGER NOT NULL DEFAULT 0"
        ")");
    if (!q.exec(createChannels)) {
        qWarning() << "FollowedChannelsDb: create followed_channels failed:"
                   << q.lastError().text();
        return false;
    }

    // Migrate existing DBs that predate exclude_from_latest / high_volume
    bool hasExcludeCol = false;
    bool hasHighVolumeCol = false;
    if (q.exec("PRAGMA table_info(followed_channels)")) {
        while (q.next()) {
            const QString col = q.value(1).toString();
            if (col == QLatin1String("exclude_from_latest")) {
                hasExcludeCol = true;
            } else if (col == QLatin1String("high_volume")) {
                hasHighVolumeCol = true;
            }
        }
    }
    if (!hasExcludeCol) {
        if (!q.exec("ALTER TABLE followed_channels ADD COLUMN "
                    "exclude_from_latest INTEGER NOT NULL DEFAULT 0")) {
            qWarning() << "FollowedChannelsDb: migrate exclude_from_latest "
                          "failed:"
                       << q.lastError().text();
        }
    }
    if (!hasHighVolumeCol) {
        if (!q.exec("ALTER TABLE followed_channels ADD COLUMN high_volume "
                    "INTEGER NOT NULL DEFAULT 0")) {
            qWarning() << "FollowedChannelsDb: migrate high_volume failed:"
                       << q.lastError().text();
        }
    }

    const QString createTags = QStringLiteral("CREATE TABLE IF NOT EXISTS "
                                              "channel_tags ("
                                              "  channel_id TEXT NOT NULL,"
                                              "  tag TEXT NOT NULL,"
                                              "  PRIMARY KEY (channel_id, tag),"
                                              "  FOREIGN KEY (channel_id) "
                                              "REFERENCES "
                                              "followed_channels(id) ON DELETE "
                                              "CASCADE"
                                              ")");
    if (!q.exec(createTags)) {
        qWarning() << "FollowedChannelsDb: create channel_tags failed:"
                   << q.lastError().text();
        return false;
    }

    const QString createFavorites = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS favorite_videos ("
        "  video_id TEXT PRIMARY KEY,"
        "  title TEXT NOT NULL,"
        "  channel_id TEXT DEFAULT '',"
        "  channel_title TEXT DEFAULT '',"
        "  thumbnail TEXT DEFAULT '',"
        "  duration TEXT DEFAULT '',"
        "  published TEXT DEFAULT '',"
        "  added_at INTEGER NOT NULL DEFAULT 0"
        ")");
    if (!q.exec(createFavorites)) {
        qWarning() << "FollowedChannelsDb: create favorite_videos failed:"
                   << q.lastError().text();
        return false;
    }

    const QString createProgress = QStringLiteral("CREATE TABLE IF NOT EXISTS "
                                                  "video_progress ("
                                                  "  video_id TEXT PRIMARY KEY,"
                                                  "  current_time REAL NOT "
                                                  "NULL DEFAULT 0,"
                                                  "  duration REAL NOT NULL "
                                                  "DEFAULT 0,"
                                                  "  percent_watched INTEGER "
                                                  "NOT NULL DEFAULT 0,"
                                                  "  updated_at INTEGER NOT "
                                                  "NULL DEFAULT 0"
                                                  ")");
    if (!q.exec(createProgress)) {
        qWarning() << "FollowedChannelsDb: create video_progress failed:"
                   << q.lastError().text();
        return false;
    }

    const QString createHistory = QStringLiteral("CREATE TABLE IF NOT EXISTS "
                                                 "video_history ("
                                                 "  video_id TEXT PRIMARY KEY,"
                                                 "  title TEXT NOT NULL "
                                                 "DEFAULT '',"
                                                 "  channel_id TEXT DEFAULT '',"
                                                 "  channel_title TEXT DEFAULT "
                                                 "'',"
                                                 "  thumbnail TEXT DEFAULT '',"
                                                 "  duration TEXT DEFAULT '',"
                                                 "  published_label TEXT "
                                                 "DEFAULT '',"
                                                 "  played_at INTEGER NOT NULL "
                                                 "DEFAULT 0"
                                                 ")");
    if (!q.exec(createHistory)) {
        qWarning() << "FollowedChannelsDb: create video_history failed:"
                   << q.lastError().text();
        return false;
    }

    const QString createAppConfig = QStringLiteral("CREATE TABLE IF NOT EXISTS "
                                                   "app_config ("
                                                   "  key TEXT PRIMARY KEY,"
                                                   "  value TEXT DEFAULT ''"
                                                   ")");
    if (!q.exec(createAppConfig)) {
        qWarning() << "FollowedChannelsDb: create app_config failed:"
                   << q.lastError().text();
        return false;
    }

    // Dedicated AudioAddict tables
    const QStringList aaTables = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS aa_followed_channels ("
                       "  network_key TEXT NOT NULL,"
                       "  channel_id INTEGER NOT NULL,"
                       "  added_at INTEGER NOT NULL DEFAULT 0,"
                       "  PRIMARY KEY (network_key, channel_id)"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS aa_liked_tracks ("
                       "  track_key TEXT PRIMARY KEY,"
                       "  track_id INTEGER NOT NULL DEFAULT 0,"
                       "  title TEXT NOT NULL DEFAULT '',"
                       "  artist TEXT NOT NULL DEFAULT '',"
                       "  network_key TEXT NOT NULL DEFAULT '',"
                       "  network_name TEXT NOT NULL DEFAULT '',"
                       "  channel_id INTEGER NOT NULL DEFAULT 0,"
                       "  channel_key TEXT NOT NULL DEFAULT '',"
                       "  channel_name TEXT NOT NULL DEFAULT '',"
                       "  art TEXT DEFAULT '',"
                       "  liked_at INTEGER NOT NULL DEFAULT 0"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS aa_disliked_tracks ("
                       "  track_key TEXT PRIMARY KEY"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS aa_station_order ("
                       "  network_key TEXT PRIMARY KEY,"
                       "  sort_order INTEGER NOT NULL DEFAULT 0"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS aa_channel_order ("
                       "  network_key TEXT NOT NULL,"
                       "  channel_key TEXT NOT NULL,"
                       "  sort_order INTEGER NOT NULL DEFAULT 0,"
                       "  PRIMARY KEY (network_key, channel_key)"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS aa_selected_category ("
                       "  network_key TEXT PRIMARY KEY,"
                       "  category_id TEXT NOT NULL DEFAULT '__all__'"
                       ")"),
    };
    for (const QString& ddl : aaTables) {
        if (!q.exec(ddl)) {
            qWarning() << "FollowedChannelsDb: create AA table failed:"
                       << q.lastError().text();
            return false;
        }
    }

    const QStringList eqTables = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS eq_presets ("
                       "  name TEXT PRIMARY KEY,"
                       "  gains_json TEXT NOT NULL DEFAULT '[]',"
                       "  preamp_db REAL NOT NULL DEFAULT 0.0,"
                       "  updated_at INTEGER NOT NULL DEFAULT 0"
                       ")"),
    };
    for (const QString& ddl : eqTables) {
        if (!q.exec(ddl)) {
            qWarning() << "FollowedChannelsDb: create EQ table failed:"
                       << q.lastError().text();
            return false;
        }
    }

    const QString createLocalAudio = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS local_audio_tracks ("
        "  file_path TEXT PRIMARY KEY,"
        "  title TEXT NOT NULL DEFAULT '',"
        "  artist TEXT NOT NULL DEFAULT '',"
        "  album TEXT NOT NULL DEFAULT '',"
        "  genre TEXT DEFAULT '',"
        "  track_number INTEGER NOT NULL DEFAULT 0,"
        "  year INTEGER NOT NULL DEFAULT 0,"
        "  duration_secs REAL NOT NULL DEFAULT 0.0,"
        "  bitrate INTEGER NOT NULL DEFAULT 0,"
        "  sample_rate INTEGER NOT NULL DEFAULT 0,"
        "  channels INTEGER NOT NULL DEFAULT 0,"
        "  file_size INTEGER NOT NULL DEFAULT 0,"
        "  mtime INTEGER NOT NULL DEFAULT 0,"
        "  art_path TEXT DEFAULT '',"
        "  art_source TEXT DEFAULT '',"
        "  root_dir TEXT DEFAULT '',"
        "  added_at INTEGER NOT NULL DEFAULT 0"
        ")");
    if (!q.exec(createLocalAudio)) {
        qWarning() << "FollowedChannelsDb: create local_audio_tracks failed:"
                   << q.lastError().text();
        return false;
    }
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_root_dir ON "
           "local_audio_tracks(root_dir)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_artist ON "
           "local_audio_tracks(LOWER(artist))");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_album ON "
           "local_audio_tracks(LOWER(album))");

    // Migrate local_audio_tracks to add primary_artist, file_hash, play_count,
    // last_played_at, last_position_secs if absent
    bool hasPrimaryArtistCol = false;
    bool hasFileHashCol = false;
    bool hasPlayCountCol = false;
    bool hasLastPlayedAtCol = false;
    bool hasLastPositionCol = false;
    if (q.exec("PRAGMA table_info(local_audio_tracks)")) {
        while (q.next()) {
            const QString col = q.value(1).toString();
            if (col == QLatin1String("primary_artist"))
                hasPrimaryArtistCol = true;
            else if (col == QLatin1String("file_hash"))
                hasFileHashCol = true;
            else if (col == QLatin1String("play_count"))
                hasPlayCountCol = true;
            else if (col == QLatin1String("last_played_at"))
                hasLastPlayedAtCol = true;
            else if (col == QLatin1String("last_position_secs"))
                hasLastPositionCol = true;
        }
    }
    if (!hasPrimaryArtistCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN primary_artist TEXT "
               "DEFAULT ''");
    }
    if (!hasFileHashCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN file_hash TEXT "
               "DEFAULT ''");
    }
    if (!hasPlayCountCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN play_count INTEGER "
               "NOT NULL DEFAULT 0");
    }
    if (!hasLastPlayedAtCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN last_played_at "
               "INTEGER NOT NULL DEFAULT 0");
    }
    if (!hasLastPositionCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN last_position_secs "
               "REAL NOT NULL DEFAULT 0.0");
    }
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_primary_artist ON "
           "local_audio_tracks(LOWER(primary_artist))");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_file_size ON "
           "local_audio_tracks(file_size)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_play_count ON "
           "local_audio_tracks(play_count DESC)");

    const QStringList laExtraTables = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS local_audio_playlists ("
                       "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "  name TEXT NOT NULL UNIQUE,"
                       "  created_at INTEGER NOT NULL DEFAULT 0"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS local_audio_playlist_items ("
                       "  playlist_id INTEGER NOT NULL,"
                       "  file_path TEXT NOT NULL,"
                       "  sort_order INTEGER NOT NULL DEFAULT 0,"
                       "  PRIMARY KEY (playlist_id, file_path),"
                       "  FOREIGN KEY (playlist_id) REFERENCES "
                       "local_audio_playlists(id) ON DELETE CASCADE"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS local_audio_genre_map ("
                       "  narrow_genre TEXT PRIMARY KEY,"
                       "  broad_genre TEXT NOT NULL DEFAULT 'Unknown'"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS local_audio_play_queue ("
                       "  sort_order INTEGER PRIMARY KEY,"
                       "  file_path TEXT NOT NULL"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS local_audio_favorites ("
                       "  item_type TEXT NOT NULL,"
                       "  item_key TEXT NOT NULL,"
                       "  artist TEXT DEFAULT '',"
                       "  album TEXT DEFAULT '',"
                       "  title TEXT DEFAULT '',"
                       "  added_at INTEGER NOT NULL DEFAULT 0,"
                       "  PRIMARY KEY (item_type, item_key)"
                       ")"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS global_play_history ("
                       "  service_id TEXT NOT NULL,"
                       "  item_key TEXT NOT NULL,"
                       "  title TEXT NOT NULL DEFAULT '',"
                       "  subtitle TEXT NOT NULL DEFAULT '',"
                       "  thumbnail_url TEXT NOT NULL DEFAULT '',"
                       "  meta_json TEXT NOT NULL DEFAULT '{}',"
                       "  played_at INTEGER NOT NULL DEFAULT 0,"
                       "  PRIMARY KEY (service_id, item_key)"
                       ")"),
    };
    for (const QString& ddl : laExtraTables) {
        if (!q.exec(ddl)) {
            qWarning() << "FollowedChannelsDb: create local audio extra table "
                          "failed:"
                       << q.lastError().text();
            return false;
        }
    }
    q.exec("CREATE INDEX IF NOT EXISTS idx_global_play_history_played_at ON "
           "global_play_history(played_at DESC)");

    // Ensure special non-deletable "Favourites" playlist exists
    {
        QSqlQuery favPl(m_db);
        favPl.prepare("INSERT OR IGNORE INTO local_audio_playlists (name, "
                      "created_at) VALUES (?, ?)");
        favPl.addBindValue(QStringLiteral("Favourites"));
        favPl.addBindValue(QDateTime::currentSecsSinceEpoch());
        favPl.exec();
    }

    return true;
}

QVariantList FollowedChannelsDb::loadChannels() const {
    QVariantList result;
    if (!m_db.isOpen()) {
        return result;
    }

    // Load all tags grouped by channel_id first
    QHash<QString, QStringList> tagsByChannel;
    {
        QSqlQuery tq(m_db);
        if (tq.exec("SELECT channel_id, tag FROM channel_tags ORDER BY "
                    "LOWER(tag) ASC, tag ASC")) {
            while (tq.next()) {
                tagsByChannel[tq.value(0).toString()].append(
                    tq.value(1).toString());
            }
        }
    }

    QSqlQuery q(m_db);
    if (!q.exec("SELECT id, title, url, avatar, subscribers, sort_order, "
                "last_published_secs, last_published_label, "
                "exclude_from_latest, high_volume "
                "FROM followed_channels ORDER BY sort_order ASC, added_at ASC, "
                "LOWER(title) ASC")) {
        qWarning() << "FollowedChannelsDb: loadChannels failed:"
                   << q.lastError().text();
        return result;
    }

    while (q.next()) {
        const QString id = q.value(0).toString();
        result.append(QVariantMap{
            {"id", id},
            {"title", q.value(1).toString()},
            {"url", q.value(2).toString()},
            {"avatar", q.value(3).toString()},
            {"subscribers", q.value(4).toString()},
            {"sortOrder", q.value(5).toInt()},
            {"lastPublishedSecs", q.value(6).toLongLong()},
            {"lastPublishedLabel", q.value(7).toString()},
            {"excludeFromLatest", q.value(8).toInt() != 0},
            {"highVolume", q.value(9).toInt() != 0},
            {"tags", tagsByChannel.value(id)},
            {"isPseudo", false},
        });
    }
    return result;
}

QStringList FollowedChannelsDb::allTags() const {
    QStringList tags;
    if (!m_db.isOpen()) {
        return tags;
    }
    QSqlQuery q(m_db);
    if (q.exec("SELECT tag FROM channel_tags "
               "GROUP BY tag "
               "ORDER BY COUNT(DISTINCT channel_id) DESC, LOWER(tag) ASC, tag "
               "ASC")) {
        while (q.next()) {
            const QString t = q.value(0).toString().trimmed();
            if (!t.isEmpty()) {
                tags.append(t);
            }
        }
    }
    return tags;
}

QStringList FollowedChannelsDb::channelTags(const QString& channelId) const {
    QStringList tags;
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return tags;
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT tag FROM channel_tags WHERE channel_id = ? ORDER BY "
              "LOWER(tag) ASC, tag ASC");
    q.addBindValue(channelId);
    if (q.exec()) {
        while (q.next()) {
            tags.append(q.value(0).toString());
        }
    }
    return tags;
}

bool FollowedChannelsDb::upsertChannel(const QVariantMap& channel) {
    if (!m_db.isOpen()) {
        return false;
    }
    const QString id = channel.value("id").toString().trimmed();
    const QString title = channel.value("title").toString().trimmed();
    if (id.isEmpty() || title.isEmpty()) {
        return false;
    }
    const QString url = channel.value("url").toString().trimmed();
    const QString avatar = channel.value("avatar").toString().trimmed();
    const QString
        subscribers = channel.value("subscribers").toString().trimmed();

    QSqlQuery check(m_db);
    check.prepare("SELECT 1 FROM followed_channels WHERE id = ?");
    check.addBindValue(id);
    const bool exists = check.exec() && check.next();

    if (exists) {
        QSqlQuery upd(m_db);
        upd.prepare("UPDATE followed_channels SET "
                    "title = ?, "
                    "url = CASE WHEN ? != '' THEN ? ELSE url END, "
                    "avatar = CASE WHEN ? != '' THEN ? ELSE avatar END, "
                    "subscribers = CASE WHEN ? != '' THEN ? ELSE subscribers "
                    "END "
                    "WHERE id = ?");
        upd.addBindValue(title);
        upd.addBindValue(url);
        upd.addBindValue(url);
        upd.addBindValue(avatar);
        upd.addBindValue(avatar);
        upd.addBindValue(subscribers);
        upd.addBindValue(subscribers);
        upd.addBindValue(id);
        upd.exec();
        return false;
    }

    int nextOrder = 0;
    QSqlQuery maxQ(m_db);
    if (maxQ.exec("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM "
                  "followed_channels")
        && maxQ.next()) {
        nextOrder = maxQ.value(0).toInt();
    }

    QSqlQuery ins(m_db);
    ins.prepare("INSERT INTO followed_channels "
                "(id, title, url, avatar, subscribers, sort_order, "
                "last_published_secs, last_published_label, added_at) "
                "VALUES (?, ?, ?, ?, ?, ?, 0, '', ?)");
    ins.addBindValue(id);
    ins.addBindValue(title);
    ins.addBindValue(url);
    ins.addBindValue(avatar);
    ins.addBindValue(subscribers);
    ins.addBindValue(nextOrder);
    ins.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!ins.exec()) {
        qWarning() << "FollowedChannelsDb: insert failed:"
                   << ins.lastError().text();
        return false;
    }
    return true;
}

int FollowedChannelsDb::mergeAccountSubscriptions(
    const QVariantList& channels) {
    if (!m_db.isOpen() || channels.isEmpty()) {
        return 0;
    }
    int addedCount = 0;
    m_db.transaction();
    for (const QVariant& v : channels) {
        if (upsertChannel(v.toMap())) {
            ++addedCount;
        }
    }
    m_db.commit();
    return addedCount;
}

bool FollowedChannelsDb::removeChannel(const QString& channelId) {
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM followed_channels WHERE id = ?");
    q.addBindValue(channelId);
    return q.exec();
}

void FollowedChannelsDb::updateChannelTimestamp(
    const QString& channelId,
    qint64 lastPublishedSecs,
    const QString& lastPublishedLabel) {
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET last_published_secs = ?, "
              "last_published_label = ? WHERE id = ?");
    q.addBindValue(lastPublishedSecs);
    q.addBindValue(lastPublishedLabel);
    q.addBindValue(channelId);
    q.exec();
}

void FollowedChannelsDb::updateChannelTitle(const QString& channelId,
                                            const QString& title) {
    const QString cid = channelId.trimmed();
    const QString clean = title.trimmed();
    if (!m_db.isOpen() || cid.isEmpty() || clean.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET title = ? WHERE id = ?");
    q.addBindValue(clean);
    q.addBindValue(cid);
    q.exec();
}

void FollowedChannelsDb::setChannelOrder(const QStringList& orderedChannelIds) {
    if (!m_db.isOpen() || orderedChannelIds.isEmpty()) {
        return;
    }
    m_db.transaction();
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET sort_order = ? WHERE id = ?");
    for (int i = 0; i < orderedChannelIds.size(); ++i) {
        q.addBindValue(i);
        q.addBindValue(orderedChannelIds[i]);
        q.exec();
    }
    m_db.commit();
}

void FollowedChannelsDb::setExcludeFromLatest(const QString& channelId,
                                              bool excluded) {
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET exclude_from_latest = ? WHERE id = "
              "?");
    q.addBindValue(excluded ? 1 : 0);
    q.addBindValue(channelId);
    q.exec();
}

void FollowedChannelsDb::setHighVolume(const QString& channelId,
                                       bool highVolume) {
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET high_volume = ? WHERE id = ?");
    q.addBindValue(highVolume ? 1 : 0);
    q.addBindValue(channelId);
    q.exec();
}

void FollowedChannelsDb::setChannelTags(const QString& channelId,
                                        const QStringList& tags) {
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSet<QString> seen;
    QStringList cleaned;
    for (const QString& raw : tags) {
        const QString t = raw.trimmed();
        const QString key = t.toLower();
        if (!t.isEmpty() && !seen.contains(key)) {
            seen.insert(key);
            cleaned.append(t);
        }
    }

    m_db.transaction();
    QSqlQuery del(m_db);
    del.prepare("DELETE FROM channel_tags WHERE channel_id = ?");
    del.addBindValue(channelId);
    del.exec();

    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR IGNORE INTO channel_tags (channel_id, tag) VALUES "
                "(?, ?)");
    for (const QString& t : cleaned) {
        ins.addBindValue(channelId);
        ins.addBindValue(t);
        ins.exec();
    }
    m_db.commit();
}

void FollowedChannelsDb::addTagToChannel(const QString& channelId,
                                         const QString& tag) {
    const QString t = tag.trimmed();
    if (!m_db.isOpen() || channelId.isEmpty() || t.isEmpty()) {
        return;
    }
    // Avoid case-insensitive duplicates on the same channel
    const QStringList existing = channelTags(channelId);
    for (const QString& e : existing) {
        if (e.compare(t, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR IGNORE INTO channel_tags (channel_id, tag) VALUES "
                "(?, ?)");
    ins.addBindValue(channelId);
    ins.addBindValue(t);
    ins.exec();
}

void FollowedChannelsDb::removeTagFromChannel(const QString& channelId,
                                              const QString& tag) {
    if (!m_db.isOpen() || channelId.isEmpty() || tag.trimmed().isEmpty()) {
        return;
    }
    QSqlQuery del(m_db);
    del.prepare("DELETE FROM channel_tags WHERE channel_id = ? AND LOWER(tag) "
                "= LOWER(?)");
    del.addBindValue(channelId);
    del.addBindValue(tag.trimmed());
    del.exec();
}

QVariantList FollowedChannelsDb::loadFavoriteVideos() const {
    QVariantList result;
    if (!m_db.isOpen()) {
        return result;
    }
    QSqlQuery q(m_db);
    if (!q.exec("SELECT video_id, title, channel_id, channel_title, thumbnail, "
                "duration, published, added_at "
                "FROM favorite_videos ORDER BY added_at DESC")) {
        qWarning() << "FollowedChannelsDb: loadFavoriteVideos failed:"
                   << q.lastError().text();
        return result;
    }
    while (q.next()) {
        const QString vid = q.value(0).toString();
        QString thumb = q.value(4).toString();
        if (thumb.isEmpty()) {
            thumb = QString("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(vid);
        }
        result.append(QVariantMap{
            {"videoId", vid},
            {"title", q.value(1).toString()},
            {"channelId", q.value(2).toString()},
            {"channelTitle", q.value(3).toString()},
            {"thumbnail", thumb},
            {"duration", q.value(5).toString()},
            {"published", q.value(6).toString()},
            {"addedAt", q.value(7).toLongLong()},
            {"percentWatched", 0},
        });
    }
    return result;
}

bool FollowedChannelsDb::isFavoriteVideo(const QString& videoId) const {
    if (!m_db.isOpen() || videoId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT 1 FROM favorite_videos WHERE video_id = ?");
    q.addBindValue(videoId.trimmed());
    return q.exec() && q.next();
}

bool FollowedChannelsDb::addFavoriteVideo(const QVariantMap& video) {
    if (!m_db.isOpen()) {
        return false;
    }
    const QString vid = video.value("videoId").toString().trimmed();
    if (vid.isEmpty()) {
        return false;
    }
    QString title = video.value("title").toString().trimmed();
    if (title.isEmpty()) {
        title = QString("YouTube Video (%1)").arg(vid);
    }
    QString thumb = video.value("thumbnail").toString().trimmed();
    if (thumb.isEmpty()) {
        thumb = QString("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(vid);
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO favorite_videos "
              "(video_id, title, channel_id, channel_title, thumbnail, "
              "duration, published, added_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(vid);
    q.addBindValue(title);
    q.addBindValue(video.value("channelId").toString().trimmed());
    q.addBindValue(video.value("channelTitle").toString().trimmed());
    q.addBindValue(thumb);
    q.addBindValue(video.value("duration").toString().trimmed());
    q.addBindValue(video.value("published").toString().trimmed());
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!q.exec()) {
        qWarning() << "FollowedChannelsDb: addFavoriteVideo failed:"
                   << q.lastError().text();
        return false;
    }
    return true;
}

bool FollowedChannelsDb::removeFavoriteVideo(const QString& videoId) {
    if (!m_db.isOpen() || videoId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM favorite_videos WHERE video_id = ?");
    q.addBindValue(videoId.trimmed());
    return q.exec();
}

void FollowedChannelsDb::saveVideoProgress(const QString& videoId,
                                           double currentTime,
                                           double duration,
                                           int percentWatched) {
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return;
    }
    const int pct = qBound(0, percentWatched, 100);
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO video_progress "
              "(video_id, current_time, duration, percent_watched, updated_at) "
              "VALUES (?, ?, ?, ?, ?)");
    q.addBindValue(vid);
    q.addBindValue(qMax(0.0, currentTime));
    q.addBindValue(qMax(0.0, duration));
    q.addBindValue(pct);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!q.exec()) {
        return;
    }
    // Keep only the last 1000 most recently updated video progress entries
    QSqlQuery prune(m_db);
    prune.exec("DELETE FROM video_progress WHERE video_id NOT IN ("
               "SELECT video_id FROM video_progress ORDER BY updated_at DESC "
               "LIMIT 1000)");
}

bool FollowedChannelsDb::deleteVideoProgress(const QString& videoId) {
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM video_progress WHERE video_id = ?");
    q.addBindValue(vid);
    return q.exec();
}

QVariantList FollowedChannelsDb::loadVideoHistory() const {
    QVariantList list;
    if (!m_db.isOpen()) {
        return list;
    }
    QSqlQuery q(m_db);
    if (!q.exec("SELECT vh.video_id, vh.title, vh.channel_id, "
                "CASE WHEN vh.channel_title != '' THEN vh.channel_title ELSE "
                "COALESCE(fc.title, '') END, "
                "vh.thumbnail, vh.duration, vh.published_label, vh.played_at "
                "FROM video_history vh "
                "LEFT JOIN followed_channels fc ON fc.id = vh.channel_id "
                "ORDER BY vh.played_at DESC LIMIT 20")) {
        return list;
    }
    while (q.next()) {
        const QString vid = q.value(0).toString();
        list.append(QVariantMap{
            {"videoId", vid},
            {"title", q.value(1).toString()},
            {"channelId", q.value(2).toString()},
            {"channelTitle", q.value(3).toString()},
            {"thumbnail",
             q.value(4).toString().isEmpty()
                 ? QString("https://i.ytimg.com/vi/%1/mqdefault.jpg").arg(vid)
                 : q.value(4).toString()},
            {"duration", q.value(5).toString()},
            {"publishedLabel", q.value(6).toString()},
            {"playedAt", q.value(7).toLongLong()},
            {"percentWatched", 0},
        });
    }
    return list;
}

bool FollowedChannelsDb::addVideoHistoryEntry(const QVariantMap& video) {
    const QString
        vid = video.value(QStringLiteral("videoId")).toString().trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO video_history "
              "(video_id, title, channel_id, channel_title, thumbnail, "
              "duration, published_label, played_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(vid);
    q.addBindValue(video.value(QStringLiteral("title")).toString());
    q.addBindValue(video.value(QStringLiteral("channelId")).toString());
    q.addBindValue(video.value(QStringLiteral("channelTitle")).toString());
    const QString thumb = video.value(QStringLiteral("thumbnail")).toString();
    q.addBindValue(
        thumb.isEmpty()
            ? QString("https://i.ytimg.com/vi/%1/mqdefault.jpg").arg(vid)
            : thumb);
    q.addBindValue(video.value(QStringLiteral("duration")).toString());
    q.addBindValue(video.value(QStringLiteral("publishedLabel")).toString());
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!q.exec()) {
        qWarning() << "FollowedChannelsDb: addVideoHistoryEntry failed:"
                   << q.lastError().text();
        return false;
    }
    // Cap history at the 20 most recently played entries
    QSqlQuery prune(m_db);
    prune.exec("DELETE FROM video_history WHERE video_id NOT IN ("
               "SELECT video_id FROM video_history ORDER BY played_at DESC "
               "LIMIT 20)");
    return true;
}

bool FollowedChannelsDb::updateVideoHistoryMetadata(
    const QString& videoId,
    const QString& title,
    const QString& channelId,
    const QString& channelTitle) {
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return false;
    }
    if (title.trimmed().isEmpty() && channelId.trimmed().isEmpty()
        && channelTitle.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE video_history SET "
              "title = CASE WHEN ? != '' THEN ? ELSE title END, "
              "channel_id = CASE WHEN ? != '' THEN ? ELSE channel_id END, "
              "channel_title = CASE WHEN ? != '' THEN ? ELSE channel_title END "
              "WHERE video_id = ?");
    const QString t = title.trimmed();
    const QString cid = channelId.trimmed();
    const QString ctitle = channelTitle.trimmed();
    q.addBindValue(t);
    q.addBindValue(t);
    q.addBindValue(cid);
    q.addBindValue(cid);
    q.addBindValue(ctitle);
    q.addBindValue(ctitle);
    q.addBindValue(vid);
    if (!q.exec()) {
        qWarning() << "FollowedChannelsDb: updateVideoHistoryMetadata failed:"
                   << q.lastError().text();
        return false;
    }
    return q.numRowsAffected() > 0;
}

bool FollowedChannelsDb::removeVideoHistoryEntry(const QString& videoId) {
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM video_history WHERE video_id = ?");
    q.addBindValue(vid);
    return q.exec();
}

QHash<QString, int> FollowedChannelsDb::loadAllVideoProgress() const {
    QHash<QString, int> map;
    if (!m_db.isOpen()) {
        return map;
    }
    QSqlQuery q(m_db);
    if (q.exec("SELECT video_id, percent_watched FROM video_progress")) {
        while (q.next()) {
            map.insert(q.value(0).toString(), q.value(1).toInt());
        }
    }
    return map;
}

QHash<QString, double> FollowedChannelsDb::loadAllVideoProgressTimes() const {
    QHash<QString, double> map;
    if (!m_db.isOpen()) {
        return map;
    }
    QSqlQuery q(m_db);
    if (q.exec("SELECT video_id, current_time FROM video_progress")) {
        while (q.next()) {
            map.insert(q.value(0).toString(), q.value(1).toDouble());
        }
    }
    return map;
}

int FollowedChannelsDb::videoProgressPercent(const QString& videoId) const {
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return 0;
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT percent_watched FROM video_progress WHERE video_id = ?");
    q.addBindValue(vid);
    if (q.exec() && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

QString FollowedChannelsDb::getConfigValue(const QString& key,
                                           const QString& defaultValue) const {
    const QString k = key.trimmed();
    if (!m_db.isOpen() || k.isEmpty()) {
        return defaultValue;
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT value FROM app_config WHERE key = ?");
    q.addBindValue(k);
    if (q.exec() && q.next()) {
        return q.value(0).toString();
    }
    return defaultValue;
}

void FollowedChannelsDb::setConfigValue(const QString& key,
                                        const QString& value) {
    const QString k = key.trimmed();
    if (!m_db.isOpen() || k.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO app_config (key, value) VALUES (?, ?)");
    q.addBindValue(k);
    q.addBindValue(value);
    q.exec();
}

QSet<QString> FollowedChannelsDb::loadAaFollowedChannels() const {
    QSet<QString> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT network_key, channel_id FROM aa_followed_channels")) {
        while (q.next()) {
            const QString nk = q.value(0).toString().trimmed();
            const int cid = q.value(1).toInt();
            if (!nk.isEmpty() && cid > 0) {
                out.insert(QString("%1:%2").arg(nk).arg(cid));
            }
        }
    }
    return out;
}

void FollowedChannelsDb::setAaChannelFollowed(const QString& networkKey,
                                              int channelId,
                                              bool followed) {
    if (!m_db.isOpen() || networkKey.trimmed().isEmpty() || channelId <= 0)
        return;
    QSqlQuery q(m_db);
    if (followed) {
        q.prepare("INSERT OR IGNORE INTO aa_followed_channels (network_key, "
                  "channel_id, added_at) VALUES (?, ?, ?)");
        q.addBindValue(networkKey.trimmed());
        q.addBindValue(channelId);
        q.addBindValue(QDateTime::currentSecsSinceEpoch());
    } else {
        q.prepare("DELETE FROM aa_followed_channels WHERE network_key = ? AND "
                  "channel_id = ?");
        q.addBindValue(networkKey.trimmed());
        q.addBindValue(channelId);
    }
    q.exec();
}

QVariantList FollowedChannelsDb::loadAaLikedTracks() const {
    QVariantList out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT track_key, track_id, title, artist, network_key, "
               "network_name, "
               "channel_id, channel_key, channel_name, art, liked_at "
               "FROM aa_liked_tracks ORDER BY liked_at DESC")) {
        while (q.next()) {
            out.append(QVariantMap{
                {"trackKey", q.value(0).toString()},
                {"trackId", q.value(1).toInt()},
                {"title", q.value(2).toString()},
                {"artist", q.value(3).toString()},
                {"networkKey", q.value(4).toString()},
                {"networkName", q.value(5).toString()},
                {"channelId", q.value(6).toInt()},
                {"channelKey", q.value(7).toString()},
                {"channelName", q.value(8).toString()},
                {"art", q.value(9).toString()},
                {"likedAt", q.value(10).toLongLong()},
            });
        }
    }
    return out;
}

void FollowedChannelsDb::upsertAaLikedTrack(const QVariantMap& track) {
    const QString key = track.value("trackKey").toString().trimmed();
    if (!m_db.isOpen() || key.isEmpty())
        return;
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO aa_liked_tracks "
              "(track_key, track_id, title, artist, network_key, network_name, "
              " channel_id, channel_key, channel_name, art, liked_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(key);
    q.addBindValue(track.value("trackId").toInt());
    q.addBindValue(track.value("title").toString());
    q.addBindValue(track.value("artist").toString());
    q.addBindValue(track.value("networkKey").toString());
    q.addBindValue(track.value("networkName").toString());
    q.addBindValue(track.value("channelId").toInt());
    q.addBindValue(track.value("channelKey").toString());
    q.addBindValue(track.value("channelName").toString());
    q.addBindValue(track.value("art").toString());
    q.addBindValue(track.value("likedAt").toLongLong());
    q.exec();
}

void FollowedChannelsDb::removeAaLikedTrack(const QString& trackKey) {
    if (!m_db.isOpen() || trackKey.trimmed().isEmpty())
        return;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM aa_liked_tracks WHERE track_key = ?");
    q.addBindValue(trackKey.trimmed());
    q.exec();
}

QSet<QString> FollowedChannelsDb::loadAaDislikedTracks() const {
    QSet<QString> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT track_key FROM aa_disliked_tracks")) {
        while (q.next()) {
            const QString k = q.value(0).toString().trimmed();
            if (!k.isEmpty())
                out.insert(k);
        }
    }
    return out;
}

void FollowedChannelsDb::setAaTrackDisliked(const QString& trackKey,
                                            bool disliked) {
    if (!m_db.isOpen() || trackKey.trimmed().isEmpty())
        return;
    QSqlQuery q(m_db);
    if (disliked) {
        q.prepare("INSERT OR IGNORE INTO aa_disliked_tracks (track_key) VALUES "
                  "(?)");
    } else {
        q.prepare("DELETE FROM aa_disliked_tracks WHERE track_key = ?");
    }
    q.addBindValue(trackKey.trimmed());
    q.exec();
}

QStringList FollowedChannelsDb::loadAaStationOrder() const {
    QStringList out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT network_key FROM aa_station_order ORDER BY sort_order "
               "ASC")) {
        while (q.next()) {
            const QString nk = q.value(0).toString().trimmed();
            if (!nk.isEmpty())
                out.append(nk);
        }
    }
    return out;
}

void FollowedChannelsDb::saveAaStationOrder(
    const QStringList& orderedNetworkKeys) {
    if (!m_db.isOpen())
        return;
    m_db.transaction();
    QSqlQuery del(m_db);
    del.exec("DELETE FROM aa_station_order");
    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR REPLACE INTO aa_station_order (network_key, "
                "sort_order) VALUES (?, ?)");
    for (int i = 0; i < orderedNetworkKeys.size(); ++i) {
        ins.addBindValue(orderedNetworkKeys.at(i));
        ins.addBindValue(i);
        ins.exec();
    }
    m_db.commit();
}

QHash<QString, QStringList> FollowedChannelsDb::loadAaChannelOrder() const {
    QHash<QString, QStringList> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT network_key, channel_key FROM aa_channel_order ORDER BY "
               "network_key ASC, sort_order ASC")) {
        while (q.next()) {
            const QString nk = q.value(0).toString().trimmed();
            const QString ck = q.value(1).toString().trimmed();
            if (!nk.isEmpty() && !ck.isEmpty())
                out[nk].append(ck);
        }
    }
    return out;
}

void FollowedChannelsDb::saveAaChannelOrder(
    const QString& networkKey,
    const QStringList& orderedChannelKeys) {
    if (!m_db.isOpen() || networkKey.trimmed().isEmpty())
        return;
    m_db.transaction();
    QSqlQuery del(m_db);
    del.prepare("DELETE FROM aa_channel_order WHERE network_key = ?");
    del.addBindValue(networkKey.trimmed());
    del.exec();
    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR REPLACE INTO aa_channel_order (network_key, "
                "channel_key, sort_order) VALUES (?, ?, ?)");
    for (int i = 0; i < orderedChannelKeys.size(); ++i) {
        ins.addBindValue(networkKey.trimmed());
        ins.addBindValue(orderedChannelKeys.at(i));
        ins.addBindValue(i);
        ins.exec();
    }
    m_db.commit();
}

QHash<QString, QString> FollowedChannelsDb::loadAaSelectedCategories() const {
    QHash<QString, QString> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT network_key, category_id FROM aa_selected_category")) {
        while (q.next()) {
            const QString nk = q.value(0).toString().trimmed();
            const QString cid = q.value(1).toString().trimmed();
            if (!nk.isEmpty() && !cid.isEmpty())
                out.insert(nk, cid);
        }
    }
    return out;
}

void FollowedChannelsDb::saveAaSelectedCategory(const QString& networkKey,
                                                const QString& categoryId) {
    if (!m_db.isOpen() || networkKey.trimmed().isEmpty())
        return;
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO aa_selected_category (network_key, "
              "category_id) VALUES (?, ?)");
    q.addBindValue(networkKey.trimmed());
    q.addBindValue(categoryId.trimmed().isEmpty() ? QStringLiteral("__all__")
                                                  : categoryId.trimmed());
    q.exec();
}

QVariantList FollowedChannelsDb::loadEqPresets() const {
    QVariantList list;
    if (!m_db.isOpen()) {
        return list;
    }
    QSqlQuery q(m_db);
    if (q.exec("SELECT name, gains_json, preamp_db FROM eq_presets ORDER BY "
               "LOWER(name) ASC, name ASC")) {
        while (q.next()) {
            list.append(QVariantMap{
                {"name", q.value(0).toString()},
                {"gainsJson", q.value(1).toString()},
                {"preampDb", q.value(2).toDouble()},
            });
        }
    }
    return list;
}

bool FollowedChannelsDb::upsertEqPreset(const QString& name,
                                        const QString& gainsJson,
                                        double preampDb) {
    const QString clean = name.trimmed();
    if (!m_db.isOpen() || clean.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO eq_presets (name, gains_json, preamp_db, "
              "updated_at) VALUES (?, ?, ?, ?)");
    q.addBindValue(clean);
    q.addBindValue(gainsJson);
    q.addBindValue(preampDb);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    return q.exec();
}

bool FollowedChannelsDb::deleteEqPreset(const QString& name) {
    const QString clean = name.trimmed();
    if (!m_db.isOpen() || clean.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM eq_presets WHERE name = ?");
    q.addBindValue(clean);
    return q.exec();
}
