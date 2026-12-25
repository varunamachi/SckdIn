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

FollowedChannelsDb::FollowedChannelsDb(QObject *parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("sckdin_followed_") + QUuid::createUuid().toString(QUuid::WithoutBraces))
{
}

FollowedChannelsDb::~FollowedChannelsDb()
{
    if (m_db.isOpen()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    if (QSqlDatabase::contains(m_connectionName)) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

QString FollowedChannelsDb::defaultDatabasePath()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString dir = QDir(base).filePath("SckdIn");
    QDir().mkpath(dir);
    return QDir(dir).filePath("followed_channels.db");
}

QString FollowedChannelsDb::databasePath() const
{
    if (!m_customPath.trimmed().isEmpty()) {
        return QDir::cleanPath(m_customPath.trimmed());
    }
    return defaultDatabasePath();
}

bool FollowedChannelsDb::open(const QString &customPath)
{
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
        qWarning() << "FollowedChannelsDb: failed to open DB:" << m_db.lastError().text();
        return false;
    }

    return ensureSchema();
}

bool FollowedChannelsDb::setDatabasePath(const QString &newPath, bool moveExisting, QString *errorOut)
{
    const QString cleaned = QDir::cleanPath(newPath.trimmed());
    if (cleaned.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Database path cannot be empty.");
        return false;
    }
    const QString oldPath = databasePath();
    if (cleaned == oldPath) {
        return true;
    }

    QFileInfo newInfo(cleaned);
    if (!QDir().mkpath(newInfo.absolutePath())) {
        if (errorOut) *errorOut = QStringLiteral("Could not create directory: ") + newInfo.absolutePath();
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
                if (errorOut) *errorOut = QStringLiteral("Could not replace existing file at destination.");
                open(oldPath);
                return false;
            }
        }
        if (!QFile::copy(oldPath, cleaned)) {
            if (errorOut) *errorOut = QStringLiteral("Failed to copy database to new location.");
            open(oldPath);
            return false;
        }
        QFile::remove(oldPath);
        QFile::remove(oldPath + "-wal");
        QFile::remove(oldPath + "-shm");
    }

    m_customPath = cleaned;
    if (!open(cleaned)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open database at new location.");
        return false;
    }
    return true;
}

bool FollowedChannelsDb::ensureSchema()
{
    QSqlQuery q(m_db);
    if (!q.exec("PRAGMA foreign_keys = ON")) {
        qWarning() << "FollowedChannelsDb: PRAGMA foreign_keys failed:" << q.lastError().text();
    }
    q.exec("PRAGMA journal_mode = WAL");
    q.exec("PRAGMA synchronous = NORMAL");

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
        ")"
    );
    if (!q.exec(createChannels)) {
        qWarning() << "FollowedChannelsDb: create followed_channels failed:" << q.lastError().text();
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
        if (!q.exec("ALTER TABLE followed_channels ADD COLUMN exclude_from_latest INTEGER NOT NULL DEFAULT 0")) {
            qWarning() << "FollowedChannelsDb: migrate exclude_from_latest failed:" << q.lastError().text();
        }
    }
    if (!hasHighVolumeCol) {
        if (!q.exec("ALTER TABLE followed_channels ADD COLUMN high_volume INTEGER NOT NULL DEFAULT 0")) {
            qWarning() << "FollowedChannelsDb: migrate high_volume failed:" << q.lastError().text();
        }
    }

    const QString createTags = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS channel_tags ("
        "  channel_id TEXT NOT NULL,"
        "  tag TEXT NOT NULL,"
        "  PRIMARY KEY (channel_id, tag),"
        "  FOREIGN KEY (channel_id) REFERENCES followed_channels(id) ON DELETE CASCADE"
        ")"
    );
    if (!q.exec(createTags)) {
        qWarning() << "FollowedChannelsDb: create channel_tags failed:" << q.lastError().text();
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
        ")"
    );
    if (!q.exec(createFavorites)) {
        qWarning() << "FollowedChannelsDb: create favorite_videos failed:" << q.lastError().text();
        return false;
    }

    const QString createProgress = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS video_progress ("
        "  video_id TEXT PRIMARY KEY,"
        "  current_time REAL NOT NULL DEFAULT 0,"
        "  duration REAL NOT NULL DEFAULT 0,"
        "  percent_watched INTEGER NOT NULL DEFAULT 0,"
        "  updated_at INTEGER NOT NULL DEFAULT 0"
        ")"
    );
    if (!q.exec(createProgress)) {
        qWarning() << "FollowedChannelsDb: create video_progress failed:" << q.lastError().text();
        return false;
    }

    const QString createHistory = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS video_history ("
        "  video_id TEXT PRIMARY KEY,"
        "  title TEXT NOT NULL DEFAULT '',"
        "  channel_id TEXT DEFAULT '',"
        "  channel_title TEXT DEFAULT '',"
        "  thumbnail TEXT DEFAULT '',"
        "  duration TEXT DEFAULT '',"
        "  published_label TEXT DEFAULT '',"
        "  played_at INTEGER NOT NULL DEFAULT 0"
        ")"
    );
    if (!q.exec(createHistory)) {
        qWarning() << "FollowedChannelsDb: create video_history failed:" << q.lastError().text();
        return false;
    }

    const QString createAppConfig = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS app_config ("
        "  key TEXT PRIMARY KEY,"
        "  value TEXT DEFAULT ''"
        ")"
    );
    if (!q.exec(createAppConfig)) {
        qWarning() << "FollowedChannelsDb: create app_config failed:" << q.lastError().text();
        return false;
    }

    // Dedicated AudioAddict tables
    const QStringList aaTables = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS aa_followed_channels ("
            "  network_key TEXT NOT NULL,"
            "  channel_id INTEGER NOT NULL,"
            "  added_at INTEGER NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (network_key, channel_id)"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS aa_liked_tracks ("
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
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS aa_disliked_tracks ("
            "  track_key TEXT PRIMARY KEY"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS aa_station_order ("
            "  network_key TEXT PRIMARY KEY,"
            "  sort_order INTEGER NOT NULL DEFAULT 0"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS aa_channel_order ("
            "  network_key TEXT NOT NULL,"
            "  channel_key TEXT NOT NULL,"
            "  sort_order INTEGER NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (network_key, channel_key)"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS aa_selected_category ("
            "  network_key TEXT PRIMARY KEY,"
            "  category_id TEXT NOT NULL DEFAULT '__all__'"
            ")"),
    };
    for (const QString &ddl : aaTables) {
        if (!q.exec(ddl)) {
            qWarning() << "FollowedChannelsDb: create AA table failed:" << q.lastError().text();
            return false;
        }
    }

    const QStringList eqTables = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS eq_presets ("
            "  name TEXT PRIMARY KEY,"
            "  gains_json TEXT NOT NULL DEFAULT '[]',"
            "  preamp_db REAL NOT NULL DEFAULT 0.0,"
            "  updated_at INTEGER NOT NULL DEFAULT 0"
            ")"),
    };
    for (const QString &ddl : eqTables) {
        if (!q.exec(ddl)) {
            qWarning() << "FollowedChannelsDb: create EQ table failed:" << q.lastError().text();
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
        qWarning() << "FollowedChannelsDb: create local_audio_tracks failed:" << q.lastError().text();
        return false;
    }
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_root_dir ON local_audio_tracks(root_dir)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_artist ON local_audio_tracks(LOWER(artist))");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_album ON local_audio_tracks(LOWER(album))");

    // Migrate local_audio_tracks to add primary_artist, file_hash, play_count, last_played_at, last_position_secs if absent
    bool hasPrimaryArtistCol = false;
    bool hasFileHashCol = false;
    bool hasPlayCountCol = false;
    bool hasLastPlayedAtCol = false;
    bool hasLastPositionCol = false;
    if (q.exec("PRAGMA table_info(local_audio_tracks)")) {
        while (q.next()) {
            const QString col = q.value(1).toString();
            if (col == QLatin1String("primary_artist")) hasPrimaryArtistCol = true;
            else if (col == QLatin1String("file_hash")) hasFileHashCol = true;
            else if (col == QLatin1String("play_count")) hasPlayCountCol = true;
            else if (col == QLatin1String("last_played_at")) hasLastPlayedAtCol = true;
            else if (col == QLatin1String("last_position_secs")) hasLastPositionCol = true;
        }
    }
    if (!hasPrimaryArtistCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN primary_artist TEXT DEFAULT ''");
    }
    if (!hasFileHashCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN file_hash TEXT DEFAULT ''");
    }
    if (!hasPlayCountCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN play_count INTEGER NOT NULL DEFAULT 0");
    }
    if (!hasLastPlayedAtCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN last_played_at INTEGER NOT NULL DEFAULT 0");
    }
    if (!hasLastPositionCol) {
        q.exec("ALTER TABLE local_audio_tracks ADD COLUMN last_position_secs REAL NOT NULL DEFAULT 0.0");
    }
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_primary_artist ON local_audio_tracks(LOWER(primary_artist))");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_file_size ON local_audio_tracks(file_size)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_local_audio_play_count ON local_audio_tracks(play_count DESC)");

    const QStringList laExtraTables = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS local_audio_playlists ("
            "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "  name TEXT NOT NULL UNIQUE,"
            "  created_at INTEGER NOT NULL DEFAULT 0"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS local_audio_playlist_items ("
            "  playlist_id INTEGER NOT NULL,"
            "  file_path TEXT NOT NULL,"
            "  sort_order INTEGER NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (playlist_id, file_path),"
            "  FOREIGN KEY (playlist_id) REFERENCES local_audio_playlists(id) ON DELETE CASCADE"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS local_audio_play_queue ("
            "  sort_order INTEGER PRIMARY KEY,"
            "  file_path TEXT NOT NULL"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS local_audio_favorites ("
            "  item_type TEXT NOT NULL,"
            "  item_key TEXT NOT NULL,"
            "  artist TEXT DEFAULT '',"
            "  album TEXT DEFAULT '',"
            "  title TEXT DEFAULT '',"
            "  added_at INTEGER NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (item_type, item_key)"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS global_play_history ("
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
    for (const QString &ddl : laExtraTables) {
        if (!q.exec(ddl)) {
            qWarning() << "FollowedChannelsDb: create local audio extra table failed:" << q.lastError().text();
            return false;
        }
    }
    q.exec("CREATE INDEX IF NOT EXISTS idx_global_play_history_played_at ON global_play_history(played_at DESC)");

    // Ensure special non-deletable "Favourites" playlist exists
    {
        QSqlQuery favPl(m_db);
        favPl.prepare("INSERT OR IGNORE INTO local_audio_playlists (name, created_at) VALUES (?, ?)");
        favPl.addBindValue(QStringLiteral("Favourites"));
        favPl.addBindValue(QDateTime::currentSecsSinceEpoch());
        favPl.exec();
    }

    return true;
}

QVariantList FollowedChannelsDb::loadChannels() const
{
    QVariantList result;
    if (!m_db.isOpen()) {
        return result;
    }

    // Load all tags grouped by channel_id first
    QHash<QString, QStringList> tagsByChannel;
    {
        QSqlQuery tq(m_db);
        if (tq.exec("SELECT channel_id, tag FROM channel_tags ORDER BY LOWER(tag) ASC, tag ASC")) {
            while (tq.next()) {
                tagsByChannel[tq.value(0).toString()].append(tq.value(1).toString());
            }
        }
    }

    QSqlQuery q(m_db);
    if (!q.exec("SELECT id, title, url, avatar, subscribers, sort_order, last_published_secs, last_published_label, exclude_from_latest, high_volume "
                "FROM followed_channels ORDER BY sort_order ASC, added_at ASC, LOWER(title) ASC")) {
        qWarning() << "FollowedChannelsDb: loadChannels failed:" << q.lastError().text();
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

QStringList FollowedChannelsDb::allTags() const
{
    QStringList tags;
    if (!m_db.isOpen()) {
        return tags;
    }
    QSqlQuery q(m_db);
    if (q.exec("SELECT tag FROM channel_tags "
               "GROUP BY tag "
               "ORDER BY COUNT(DISTINCT channel_id) DESC, LOWER(tag) ASC, tag ASC")) {
        while (q.next()) {
            const QString t = q.value(0).toString().trimmed();
            if (!t.isEmpty()) {
                tags.append(t);
            }
        }
    }
    return tags;
}

QStringList FollowedChannelsDb::channelTags(const QString &channelId) const
{
    QStringList tags;
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return tags;
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT tag FROM channel_tags WHERE channel_id = ? ORDER BY LOWER(tag) ASC, tag ASC");
    q.addBindValue(channelId);
    if (q.exec()) {
        while (q.next()) {
            tags.append(q.value(0).toString());
        }
    }
    return tags;
}

bool FollowedChannelsDb::upsertChannel(const QVariantMap &channel)
{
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
    const QString subscribers = channel.value("subscribers").toString().trimmed();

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
                    "subscribers = CASE WHEN ? != '' THEN ? ELSE subscribers END "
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
    if (maxQ.exec("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM followed_channels") && maxQ.next()) {
        nextOrder = maxQ.value(0).toInt();
    }

    QSqlQuery ins(m_db);
    ins.prepare("INSERT INTO followed_channels "
                "(id, title, url, avatar, subscribers, sort_order, last_published_secs, last_published_label, added_at) "
                "VALUES (?, ?, ?, ?, ?, ?, 0, '', ?)");
    ins.addBindValue(id);
    ins.addBindValue(title);
    ins.addBindValue(url);
    ins.addBindValue(avatar);
    ins.addBindValue(subscribers);
    ins.addBindValue(nextOrder);
    ins.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!ins.exec()) {
        qWarning() << "FollowedChannelsDb: insert failed:" << ins.lastError().text();
        return false;
    }
    return true;
}

int FollowedChannelsDb::mergeAccountSubscriptions(const QVariantList &channels)
{
    if (!m_db.isOpen() || channels.isEmpty()) {
        return 0;
    }
    int addedCount = 0;
    m_db.transaction();
    for (const QVariant &v : channels) {
        if (upsertChannel(v.toMap())) {
            ++addedCount;
        }
    }
    m_db.commit();
    return addedCount;
}

bool FollowedChannelsDb::removeChannel(const QString &channelId)
{
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM followed_channels WHERE id = ?");
    q.addBindValue(channelId);
    return q.exec();
}

void FollowedChannelsDb::updateChannelTimestamp(const QString &channelId, qint64 lastPublishedSecs, const QString &lastPublishedLabel)
{
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET last_published_secs = ?, last_published_label = ? WHERE id = ?");
    q.addBindValue(lastPublishedSecs);
    q.addBindValue(lastPublishedLabel);
    q.addBindValue(channelId);
    q.exec();
}

void FollowedChannelsDb::setChannelOrder(const QStringList &orderedChannelIds)
{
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

void FollowedChannelsDb::setExcludeFromLatest(const QString &channelId, bool excluded)
{
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET exclude_from_latest = ? WHERE id = ?");
    q.addBindValue(excluded ? 1 : 0);
    q.addBindValue(channelId);
    q.exec();
}

void FollowedChannelsDb::setHighVolume(const QString &channelId, bool highVolume)
{
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE followed_channels SET high_volume = ? WHERE id = ?");
    q.addBindValue(highVolume ? 1 : 0);
    q.addBindValue(channelId);
    q.exec();
}

void FollowedChannelsDb::setChannelTags(const QString &channelId, const QStringList &tags)
{
    if (!m_db.isOpen() || channelId.isEmpty()) {
        return;
    }
    QSet<QString> seen;
    QStringList cleaned;
    for (const QString &raw : tags) {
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
    ins.prepare("INSERT OR IGNORE INTO channel_tags (channel_id, tag) VALUES (?, ?)");
    for (const QString &t : cleaned) {
        ins.addBindValue(channelId);
        ins.addBindValue(t);
        ins.exec();
    }
    m_db.commit();
}

void FollowedChannelsDb::addTagToChannel(const QString &channelId, const QString &tag)
{
    const QString t = tag.trimmed();
    if (!m_db.isOpen() || channelId.isEmpty() || t.isEmpty()) {
        return;
    }
    // Avoid case-insensitive duplicates on the same channel
    const QStringList existing = channelTags(channelId);
    for (const QString &e : existing) {
        if (e.compare(t, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR IGNORE INTO channel_tags (channel_id, tag) VALUES (?, ?)");
    ins.addBindValue(channelId);
    ins.addBindValue(t);
    ins.exec();
}

void FollowedChannelsDb::removeTagFromChannel(const QString &channelId, const QString &tag)
{
    if (!m_db.isOpen() || channelId.isEmpty() || tag.trimmed().isEmpty()) {
        return;
    }
    QSqlQuery del(m_db);
    del.prepare("DELETE FROM channel_tags WHERE channel_id = ? AND LOWER(tag) = LOWER(?)");
    del.addBindValue(channelId);
    del.addBindValue(tag.trimmed());
    del.exec();
}

QVariantList FollowedChannelsDb::loadFavoriteVideos() const
{
    QVariantList result;
    if (!m_db.isOpen()) {
        return result;
    }
    QSqlQuery q(m_db);
    if (!q.exec("SELECT video_id, title, channel_id, channel_title, thumbnail, duration, published, added_at "
                "FROM favorite_videos ORDER BY added_at DESC")) {
        qWarning() << "FollowedChannelsDb: loadFavoriteVideos failed:" << q.lastError().text();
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

bool FollowedChannelsDb::isFavoriteVideo(const QString &videoId) const
{
    if (!m_db.isOpen() || videoId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT 1 FROM favorite_videos WHERE video_id = ?");
    q.addBindValue(videoId.trimmed());
    return q.exec() && q.next();
}

bool FollowedChannelsDb::addFavoriteVideo(const QVariantMap &video)
{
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
              "(video_id, title, channel_id, channel_title, thumbnail, duration, published, added_at) "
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
        qWarning() << "FollowedChannelsDb: addFavoriteVideo failed:" << q.lastError().text();
        return false;
    }
    return true;
}

bool FollowedChannelsDb::removeFavoriteVideo(const QString &videoId)
{
    if (!m_db.isOpen() || videoId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM favorite_videos WHERE video_id = ?");
    q.addBindValue(videoId.trimmed());
    return q.exec();
}

void FollowedChannelsDb::saveVideoProgress(const QString &videoId, double currentTime, double duration, int percentWatched)
{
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
               "SELECT video_id FROM video_progress ORDER BY updated_at DESC LIMIT 1000)");
}

bool FollowedChannelsDb::deleteVideoProgress(const QString &videoId)
{
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM video_progress WHERE video_id = ?");
    q.addBindValue(vid);
    return q.exec();
}

QVariantList FollowedChannelsDb::loadVideoHistory() const
{
    QVariantList list;
    if (!m_db.isOpen()) {
        return list;
    }
    QSqlQuery q(m_db);
    if (!q.exec("SELECT video_id, title, channel_id, channel_title, thumbnail, duration, published_label, played_at "
                "FROM video_history ORDER BY played_at DESC LIMIT 20")) {
        return list;
    }
    while (q.next()) {
        const QString vid = q.value(0).toString();
        list.append(QVariantMap{
            {"videoId", vid},
            {"title", q.value(1).toString()},
            {"channelId", q.value(2).toString()},
            {"channelTitle", q.value(3).toString()},
            {"thumbnail", q.value(4).toString().isEmpty() ? QString("https://i.ytimg.com/vi/%1/mqdefault.jpg").arg(vid) : q.value(4).toString()},
            {"duration", q.value(5).toString()},
            {"publishedLabel", q.value(6).toString()},
            {"playedAt", q.value(7).toLongLong()},
            {"percentWatched", 0},
        });
    }
    return list;
}

bool FollowedChannelsDb::addVideoHistoryEntry(const QVariantMap &video)
{
    const QString vid = video.value(QStringLiteral("videoId")).toString().trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO video_history "
              "(video_id, title, channel_id, channel_title, thumbnail, duration, published_label, played_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(vid);
    q.addBindValue(video.value(QStringLiteral("title")).toString());
    q.addBindValue(video.value(QStringLiteral("channelId")).toString());
    q.addBindValue(video.value(QStringLiteral("channelTitle")).toString());
    const QString thumb = video.value(QStringLiteral("thumbnail")).toString();
    q.addBindValue(thumb.isEmpty() ? QString("https://i.ytimg.com/vi/%1/mqdefault.jpg").arg(vid) : thumb);
    q.addBindValue(video.value(QStringLiteral("duration")).toString());
    q.addBindValue(video.value(QStringLiteral("publishedLabel")).toString());
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!q.exec()) {
        qWarning() << "FollowedChannelsDb: addVideoHistoryEntry failed:" << q.lastError().text();
        return false;
    }
    // Cap history at the 20 most recently played entries
    QSqlQuery prune(m_db);
    prune.exec("DELETE FROM video_history WHERE video_id NOT IN ("
               "SELECT video_id FROM video_history ORDER BY played_at DESC LIMIT 20)");
    return true;
}

bool FollowedChannelsDb::removeVideoHistoryEntry(const QString &videoId)
{
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM video_history WHERE video_id = ?");
    q.addBindValue(vid);
    return q.exec();
}

QHash<QString, int> FollowedChannelsDb::loadAllVideoProgress() const
{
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

QHash<QString, double> FollowedChannelsDb::loadAllVideoProgressTimes() const
{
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

int FollowedChannelsDb::videoProgressPercent(const QString &videoId) const
{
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

QString FollowedChannelsDb::getConfigValue(const QString &key, const QString &defaultValue) const
{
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

void FollowedChannelsDb::setConfigValue(const QString &key, const QString &value)
{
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

QJsonObject FollowedChannelsDb::exportToJson(const QStringList &sections) const
{
    const auto wants = [&sections](const char *key) {
        return sections.isEmpty() || sections.contains(QLatin1String(key));
    };

    QJsonObject root;
    root["version"] = 3;
    root["exported_at"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    root["db_path"] = databasePath();

    if (wants("youtube_channels")) {
        QJsonArray chArr;
        const QVariantList channels = loadChannels();
        for (const QVariant &v : channels) {
            const QVariantMap ch = v.toMap();
            QJsonObject o;
            o["id"] = ch.value("id").toString();
            o["title"] = ch.value("title").toString();
            o["url"] = ch.value("url").toString();
            o["avatar"] = ch.value("avatar").toString();
            o["subscribers"] = ch.value("subscribers").toString();
            o["sort_order"] = ch.value("sortOrder").toInt();
            o["last_published_secs"] = ch.value("lastPublishedSecs").toLongLong();
            o["last_published_label"] = ch.value("lastPublishedLabel").toString();
            o["exclude_from_latest"] = ch.value("excludeFromLatest").toBool();
            o["high_volume"] = ch.value("highVolume").toBool();
            QJsonArray tArr;
            for (const QString &t : ch.value("tags").toStringList()) {
                tArr.append(t);
            }
            o["tags"] = tArr;
            chArr.append(o);
        }
        root["followed_channels"] = chArr;
    }

    if (wants("youtube_favorites")) {
        QJsonArray favArr;
        const QVariantList favs = loadFavoriteVideos();
        for (const QVariant &v : favs) {
            const QVariantMap fm = v.toMap();
            QJsonObject o;
            o["video_id"] = fm.value("videoId").toString();
            o["title"] = fm.value("title").toString();
            o["channel_id"] = fm.value("channelId").toString();
            o["channel_title"] = fm.value("channelTitle").toString();
            o["thumbnail"] = fm.value("thumbnail").toString();
            o["duration"] = fm.value("duration").toString();
            o["published"] = fm.value("published").toString();
            o["added_at"] = fm.value("addedAt").toLongLong();
            favArr.append(o);
        }
        root["favorite_videos"] = favArr;
    }

    if (m_db.isOpen()) {
        if (wants("youtube_progress")) {
            QJsonArray progArr;
            QSqlQuery qp(m_db);
            if (qp.exec("SELECT video_id, current_time, duration, percent_watched, updated_at FROM video_progress")) {
                while (qp.next()) {
                    progArr.append(QJsonObject{
                        {"video_id", qp.value(0).toString()},
                        {"current_time", qp.value(1).toDouble()},
                        {"duration", qp.value(2).toDouble()},
                        {"percent_watched", qp.value(3).toInt()},
                        {"updated_at", qp.value(4).toLongLong()},
                    });
                }
            }
            root["video_progress"] = progArr;
        }

        if (wants("youtube_history")) {
            QJsonArray histArr;
            QSqlQuery qh(m_db);
            if (qh.exec("SELECT video_id, title, channel_id, channel_title, thumbnail, duration, published_label, played_at FROM video_history ORDER BY played_at DESC")) {
                while (qh.next()) {
                    histArr.append(QJsonObject{
                        {"video_id", qh.value(0).toString()},
                        {"title", qh.value(1).toString()},
                        {"channel_id", qh.value(2).toString()},
                        {"channel_title", qh.value(3).toString()},
                        {"thumbnail", qh.value(4).toString()},
                        {"duration", qh.value(5).toString()},
                        {"published_label", qh.value(6).toString()},
                        {"played_at", qh.value(7).toLongLong()},
                    });
                }
            }
            root["video_history"] = histArr;
        }

        if (wants("app_config")) {
            QJsonObject cfgObj;
            QSqlQuery qc(m_db);
            if (qc.exec("SELECT key, value FROM app_config")) {
                while (qc.next()) {
                    cfgObj.insert(qc.value(0).toString(), qc.value(1).toString());
                }
            }
            root["app_config"] = cfgObj;
        }

        if (wants("audioaddict")) {
            QJsonArray aaFollowedArr;
            QSqlQuery qaf(m_db);
            if (qaf.exec("SELECT network_key, channel_id, added_at FROM aa_followed_channels")) {
                while (qaf.next()) {
                    aaFollowedArr.append(QJsonObject{
                        {"network_key", qaf.value(0).toString()},
                        {"channel_id", qaf.value(1).toInt()},
                        {"added_at", qaf.value(2).toLongLong()},
                    });
                }
            }
            root["aa_followed_channels"] = aaFollowedArr;

            QJsonArray aaLikedArr;
            QSqlQuery qal(m_db);
            if (qal.exec("SELECT track_key, track_id, title, artist, network_key, network_name, channel_id, channel_key, channel_name, art, liked_at FROM aa_liked_tracks")) {
                while (qal.next()) {
                    aaLikedArr.append(QJsonObject{
                        {"track_key", qal.value(0).toString()},
                        {"track_id", qal.value(1).toInt()},
                        {"title", qal.value(2).toString()},
                        {"artist", qal.value(3).toString()},
                        {"network_key", qal.value(4).toString()},
                        {"network_name", qal.value(5).toString()},
                        {"channel_id", qal.value(6).toInt()},
                        {"channel_key", qal.value(7).toString()},
                        {"channel_name", qal.value(8).toString()},
                        {"art", qal.value(9).toString()},
                        {"liked_at", qal.value(10).toLongLong()},
                    });
                }
            }
            root["aa_liked_tracks"] = aaLikedArr;

            QJsonArray aaDislikedArr;
            QSqlQuery qad(m_db);
            if (qad.exec("SELECT track_key FROM aa_disliked_tracks")) {
                while (qad.next()) {
                    aaDislikedArr.append(qad.value(0).toString());
                }
            }
            root["aa_disliked_tracks"] = aaDislikedArr;

            QJsonArray aaStOrderArr;
            QSqlQuery qas(m_db);
            if (qas.exec("SELECT network_key, sort_order FROM aa_station_order ORDER BY sort_order ASC")) {
                while (qas.next()) {
                    aaStOrderArr.append(QJsonObject{
                        {"network_key", qas.value(0).toString()},
                        {"sort_order", qas.value(1).toInt()},
                    });
                }
            }
            root["aa_station_order"] = aaStOrderArr;

            QJsonArray aaChOrderArr;
            QSqlQuery qaco(m_db);
            if (qaco.exec("SELECT network_key, channel_key, sort_order FROM aa_channel_order ORDER BY network_key ASC, sort_order ASC")) {
                while (qaco.next()) {
                    aaChOrderArr.append(QJsonObject{
                        {"network_key", qaco.value(0).toString()},
                        {"channel_key", qaco.value(1).toString()},
                        {"sort_order", qaco.value(2).toInt()},
                    });
                }
            }
            root["aa_channel_order"] = aaChOrderArr;

            QJsonObject aaSelCatObj;
            QSqlQuery qasc(m_db);
            if (qasc.exec("SELECT network_key, category_id FROM aa_selected_category")) {
                while (qasc.next()) {
                    aaSelCatObj.insert(qasc.value(0).toString(), qasc.value(1).toString());
                }
            }
            root["aa_selected_category"] = aaSelCatObj;
        }

        if (wants("equalizer")) {
            QJsonArray eqArr;
            QSqlQuery qeq(m_db);
            if (qeq.exec("SELECT name, gains_json, preamp_db, updated_at FROM eq_presets ORDER BY LOWER(name) ASC, name ASC")) {
                while (qeq.next()) {
                    eqArr.append(QJsonObject{
                        {"name", qeq.value(0).toString()},
                        {"gains_json", qeq.value(1).toString()},
                        {"preamp_db", qeq.value(2).toDouble()},
                        {"updated_at", qeq.value(3).toLongLong()},
                    });
                }
            }
            root["eq_presets"] = eqArr;
        }

        if (wants("local_audio")) {
            const QString rawDirs = getConfigValue(QStringLiteral("local_audio_dirs"), QString());
            QJsonArray dirsArr;
            if (!rawDirs.trimmed().isEmpty()) {
                const QJsonDocument ddoc = QJsonDocument::fromJson(rawDirs.toUtf8());
                if (ddoc.isArray()) {
                    dirsArr = ddoc.array();
                }
            }
            root["local_audio_dirs"] = dirsArr;

            QJsonArray plArr;
            for (const QVariant &v : loadLocalAudioPlaylists()) {
                const QVariantMap pm = v.toMap();
                const int pid = pm.value(QStringLiteral("id")).toInt();
                QJsonArray items;
                for (const QString &fp : loadLocalAudioPlaylistPaths(pid)) {
                    items.append(fp);
                }
                plArr.append(QJsonObject{
                    {"name", pm.value(QStringLiteral("name")).toString()},
                    {"tracks", items},
                });
            }
            root["local_audio_playlists"] = plArr;

            QJsonArray laFavArr;
            for (const QVariant &v : loadLocalAudioFavorites()) {
                const QVariantMap fm = v.toMap();
                laFavArr.append(QJsonObject{
                    {"item_type", fm.value(QStringLiteral("itemType")).toString()},
                    {"item_key", fm.value(QStringLiteral("itemKey")).toString()},
                    {"artist", fm.value(QStringLiteral("artist")).toString()},
                    {"album", fm.value(QStringLiteral("album")).toString()},
                    {"title", fm.value(QStringLiteral("title")).toString()},
                    {"added_at", fm.value(QStringLiteral("addedAt")).toLongLong()},
                });
            }
            root["local_audio_favorites"] = laFavArr;

            QJsonArray qArr;
            for (const QString &fp : loadLocalAudioPlayQueue()) {
                qArr.append(fp);
            }
            root["local_audio_play_queue"] = qArr;
        }
    }

    return root;
}

bool FollowedChannelsDb::importFromJson(const QJsonObject &root, int *importedChannels, int *importedFavorites, const QStringList &sections)
{
    if (!m_db.isOpen()) {
        return false;
    }
    const auto wants = [&sections](const char *key) {
        return sections.isEmpty() || sections.contains(QLatin1String(key));
    };

    int chCount = 0;
    int favCount = 0;

    m_db.transaction();
    // Missing sections and unknown/extra keys are intentionally ignored.
    if (wants("youtube_channels") && root.contains("followed_channels") && root.value("followed_channels").isArray()) {
        const QJsonArray chArr = root.value("followed_channels").toArray();
        for (const QJsonValue &val : chArr) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString id = o.value("id").toString().trimmed();
            const QString title = o.value("title").toString().trimmed();
            if (id.isEmpty() || title.isEmpty()) continue;

            QSqlQuery q(m_db);
            q.prepare("INSERT INTO followed_channels "
                      "(id, title, url, avatar, subscribers, sort_order, last_published_secs, last_published_label, added_at, exclude_from_latest, high_volume) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                      "ON CONFLICT(id) DO UPDATE SET "
                      "title = excluded.title, "
                      "url = CASE WHEN excluded.url != '' THEN excluded.url ELSE followed_channels.url END, "
                      "avatar = CASE WHEN excluded.avatar != '' THEN excluded.avatar ELSE followed_channels.avatar END, "
                      "subscribers = CASE WHEN excluded.subscribers != '' THEN excluded.subscribers ELSE followed_channels.subscribers END, "
                      "sort_order = excluded.sort_order, "
                      "exclude_from_latest = excluded.exclude_from_latest, "
                      "high_volume = excluded.high_volume");
            q.addBindValue(id);
            q.addBindValue(title);
            q.addBindValue(o.value("url").toString().trimmed());
            q.addBindValue(o.value("avatar").toString().trimmed());
            q.addBindValue(o.value("subscribers").toString().trimmed());
            q.addBindValue(o.value("sort_order").toInt());
            q.addBindValue(o.value("last_published_secs").toVariant().toLongLong());
            q.addBindValue(o.value("last_published_label").toString().trimmed());
            q.addBindValue(QDateTime::currentSecsSinceEpoch());
            q.addBindValue(o.value("exclude_from_latest").toBool() ? 1 : 0);
            q.addBindValue(o.value("high_volume").toBool() ? 1 : 0);
            if (q.exec()) {
                ++chCount;
                if (o.contains("tags") && o.value("tags").isArray()) {
                    QSqlQuery del(m_db);
                    del.prepare("DELETE FROM channel_tags WHERE channel_id = ?");
                    del.addBindValue(id);
                    del.exec();
                    QSqlQuery ins(m_db);
                    ins.prepare("INSERT OR IGNORE INTO channel_tags (channel_id, tag) VALUES (?, ?)");
                    for (const QJsonValue &tv : o.value("tags").toArray()) {
                        const QString t = tv.toString().trimmed();
                        if (!t.isEmpty()) {
                            ins.addBindValue(id);
                            ins.addBindValue(t);
                            ins.exec();
                        }
                    }
                }
            }
        }
    }

    if (wants("youtube_favorites") && root.contains("favorite_videos") && root.value("favorite_videos").isArray()) {
        const QJsonArray favArr = root.value("favorite_videos").toArray();
        for (const QJsonValue &val : favArr) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString vid = o.value("video_id").toString().trimmed();
            if (vid.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO favorite_videos "
                      "(video_id, title, channel_id, channel_title, thumbnail, duration, published, added_at) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
            q.addBindValue(vid);
            q.addBindValue(o.value("title").toString().trimmed());
            q.addBindValue(o.value("channel_id").toString().trimmed());
            q.addBindValue(o.value("channel_title").toString().trimmed());
            q.addBindValue(o.value("thumbnail").toString().trimmed());
            q.addBindValue(o.value("duration").toString().trimmed());
            q.addBindValue(o.value("published").toString().trimmed());
            const qint64 addedAt = o.value("added_at").toVariant().toLongLong();
            q.addBindValue(addedAt > 0 ? addedAt : QDateTime::currentSecsSinceEpoch());
            if (q.exec()) {
                ++favCount;
            }
        }
    }

    if (wants("youtube_progress") && root.contains("video_progress") && root.value("video_progress").isArray()) {
        for (const QJsonValue &val : root.value("video_progress").toArray()) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString vid = o.value("video_id").toString().trimmed();
            if (vid.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO video_progress (video_id, current_time, duration, percent_watched, updated_at) VALUES (?, ?, ?, ?, ?)");
            q.addBindValue(vid);
            q.addBindValue(qMax(0.0, o.value("current_time").toDouble()));
            q.addBindValue(qMax(0.0, o.value("duration").toDouble()));
            q.addBindValue(qBound(0, o.value("percent_watched").toInt(), 100));
            const qint64 ts = o.value("updated_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("youtube_history") && root.contains("video_history") && root.value("video_history").isArray()) {
        for (const QJsonValue &val : root.value("video_history").toArray()) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString vid = o.value("video_id").toString().trimmed();
            if (vid.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO video_history (video_id, title, channel_id, channel_title, thumbnail, duration, published_label, played_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
            q.addBindValue(vid);
            q.addBindValue(o.value("title").toString().trimmed());
            q.addBindValue(o.value("channel_id").toString().trimmed());
            q.addBindValue(o.value("channel_title").toString().trimmed());
            q.addBindValue(o.value("thumbnail").toString().trimmed());
            q.addBindValue(o.value("duration").toString().trimmed());
            q.addBindValue(o.value("published_label").toString().trimmed());
            const qint64 ts = o.value("played_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("app_config") && root.contains("app_config") && root.value("app_config").isObject()) {
        const QJsonObject cfg = root.value("app_config").toObject();
        for (auto it = cfg.constBegin(); it != cfg.constEnd(); ++it) {
            const QString k = it.key().trimmed();
            if (k.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO app_config (key, value) VALUES (?, ?)");
            q.addBindValue(k);
            q.addBindValue(it.value().toString());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_followed_channels") && root.value("aa_followed_channels").isArray()) {
        for (const QJsonValue &val : root.value("aa_followed_channels").toArray()) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString net = o.value("network_key").toString().trimmed();
            const int cid = o.value("channel_id").toInt();
            if (net.isEmpty() || cid <= 0) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_followed_channels (network_key, channel_id, added_at) VALUES (?, ?, ?)");
            q.addBindValue(net);
            q.addBindValue(cid);
            const qint64 ts = o.value("added_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_liked_tracks") && root.value("aa_liked_tracks").isArray()) {
        for (const QJsonValue &val : root.value("aa_liked_tracks").toArray()) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString tk = o.value("track_key").toString().trimmed();
            if (tk.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_liked_tracks (track_key, track_id, title, artist, network_key, network_name, channel_id, channel_key, channel_name, art, liked_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
            q.addBindValue(tk);
            q.addBindValue(o.value("track_id").toInt());
            q.addBindValue(o.value("title").toString().trimmed());
            q.addBindValue(o.value("artist").toString().trimmed());
            q.addBindValue(o.value("network_key").toString().trimmed());
            q.addBindValue(o.value("network_name").toString().trimmed());
            q.addBindValue(o.value("channel_id").toInt());
            q.addBindValue(o.value("channel_key").toString().trimmed());
            q.addBindValue(o.value("channel_name").toString().trimmed());
            q.addBindValue(o.value("art").toString().trimmed());
            const qint64 ts = o.value("liked_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_disliked_tracks") && root.value("aa_disliked_tracks").isArray()) {
        for (const QJsonValue &val : root.value("aa_disliked_tracks").toArray()) {
            const QString tk = val.toString().trimmed();
            if (tk.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR IGNORE INTO aa_disliked_tracks (track_key) VALUES (?)");
            q.addBindValue(tk);
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_station_order") && root.value("aa_station_order").isArray()) {
        for (const QJsonValue &val : root.value("aa_station_order").toArray()) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString net = o.value("network_key").toString().trimmed();
            if (net.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_station_order (network_key, sort_order) VALUES (?, ?)");
            q.addBindValue(net);
            q.addBindValue(o.value("sort_order").toInt());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_channel_order") && root.value("aa_channel_order").isArray()) {
        for (const QJsonValue &val : root.value("aa_channel_order").toArray()) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString net = o.value("network_key").toString().trimmed();
            const QString ck = o.value("channel_key").toString().trimmed();
            if (net.isEmpty() || ck.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_channel_order (network_key, channel_key, sort_order) VALUES (?, ?, ?)");
            q.addBindValue(net);
            q.addBindValue(ck);
            q.addBindValue(o.value("sort_order").toInt());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_selected_category") && root.value("aa_selected_category").isObject()) {
        const QJsonObject cats = root.value("aa_selected_category").toObject();
        for (auto it = cats.constBegin(); it != cats.constEnd(); ++it) {
            const QString net = it.key().trimmed();
            if (net.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_selected_category (network_key, category_id) VALUES (?, ?)");
            q.addBindValue(net);
            q.addBindValue(it.value().toString().trimmed());
            q.exec();
        }
    }

    if (wants("equalizer") && root.contains("eq_presets") && root.value("eq_presets").isArray()) {
        for (const QJsonValue &val : root.value("eq_presets").toArray()) {
            if (!val.isObject()) continue;
            const QJsonObject o = val.toObject();
            const QString name = o.value("name").toString().trimmed();
            if (name.isEmpty()) continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO eq_presets (name, gains_json, preamp_db, updated_at) VALUES (?, ?, ?, ?)");
            q.addBindValue(name);
            q.addBindValue(o.value("gains_json").toString(QStringLiteral("[]")));
            q.addBindValue(o.value("preamp_db").toDouble(0.0));
            const qint64 ts = o.value("updated_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("local_audio")) {
        if (root.contains("local_audio_dirs") && root.value("local_audio_dirs").isArray()) {
            QJsonArray validDirs;
            for (const QJsonValue &dv : root.value("local_audio_dirs").toArray()) {
                const QString d = dv.toString().trimmed();
                if (!d.isEmpty() && QDir(d).exists()) {
                    validDirs.append(d);
                }
            }
            if (!validDirs.isEmpty()) {
                QSqlQuery q(m_db);
                q.prepare("INSERT OR REPLACE INTO app_config (key, value) VALUES (?, ?)");
                q.addBindValue(QStringLiteral("local_audio_dirs"));
                q.addBindValue(QString::fromUtf8(QJsonDocument(validDirs).toJson(QJsonDocument::Compact)));
                q.exec();
            }
        }

        if (root.contains("local_audio_playlists") && root.value("local_audio_playlists").isArray()) {
            for (const QJsonValue &val : root.value("local_audio_playlists").toArray()) {
                if (!val.isObject()) continue;
                const QJsonObject o = val.toObject();
                const QString name = o.value("name").toString().trimmed();
                if (name.isEmpty()) continue;
                QSqlQuery qpl(m_db);
                qpl.prepare("INSERT OR IGNORE INTO local_audio_playlists (name, created_at) VALUES (?, ?)");
                qpl.addBindValue(name);
                qpl.addBindValue(QDateTime::currentSecsSinceEpoch());
                qpl.exec();

                QSqlQuery qid(m_db);
                qid.prepare("SELECT id FROM local_audio_playlists WHERE name = ?");
                qid.addBindValue(name);
                if (!qid.exec() || !qid.next()) continue;
                const int pid = qid.value(0).toInt();

                QSqlQuery delItems(m_db);
                delItems.prepare("DELETE FROM local_audio_playlist_items WHERE playlist_id = ?");
                delItems.addBindValue(pid);
                delItems.exec();

                int order = 0;
                QSqlQuery insItem(m_db);
                insItem.prepare("INSERT OR IGNORE INTO local_audio_playlist_items (playlist_id, file_path, sort_order) VALUES (?, ?, ?)");
                for (const QJsonValue &tv : o.value("tracks").toArray()) {
                    const QString fp = tv.toString().trimmed();
                    if (fp.isEmpty() || !QFile::exists(fp)) continue;
                    insItem.bindValue(0, pid);
                    insItem.bindValue(1, fp);
                    insItem.bindValue(2, order++);
                    insItem.exec();
                }
            }
        }

        if (root.contains("local_audio_favorites") && root.value("local_audio_favorites").isArray()) {
            for (const QJsonValue &val : root.value("local_audio_favorites").toArray()) {
                if (!val.isObject()) continue;
                const QJsonObject o = val.toObject();
                const QString type = o.value("item_type").toString().trimmed();
                const QString key = o.value("item_key").toString().trimmed();
                if (type.isEmpty() || key.isEmpty()) continue;
                if (type == QLatin1String("track") && !QFile::exists(key)) continue;
                QSqlQuery q(m_db);
                q.prepare("INSERT OR REPLACE INTO local_audio_favorites (item_type, item_key, artist, album, title, added_at) VALUES (?, ?, ?, ?, ?, ?)");
                q.addBindValue(type);
                q.addBindValue(key);
                q.addBindValue(o.value("artist").toString());
                q.addBindValue(o.value("album").toString());
                q.addBindValue(o.value("title").toString());
                const qint64 ts = o.value("added_at").toVariant().toLongLong();
                q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
                q.exec();
            }
        }

        if (root.contains("local_audio_play_queue") && root.value("local_audio_play_queue").isArray()) {
            QSqlQuery delQ(m_db);
            delQ.exec("DELETE FROM local_audio_play_queue");
            int order = 0;
            QSqlQuery insQ(m_db);
            insQ.prepare("INSERT INTO local_audio_play_queue (sort_order, file_path) VALUES (?, ?)");
            for (const QJsonValue &tv : root.value("local_audio_play_queue").toArray()) {
                const QString fp = tv.toString().trimmed();
                if (fp.isEmpty() || !QFile::exists(fp)) continue;
                insQ.bindValue(0, order++);
                insQ.bindValue(1, fp);
                insQ.exec();
            }
        }

        if (root.contains("local_audio_tracks") && root.value("local_audio_tracks").isArray()) {
            for (const QJsonValue &val : root.value("local_audio_tracks").toArray()) {
                if (!val.isObject()) continue;
                const QJsonObject o = val.toObject();
                const QString fp = o.value("file_path").toString().trimmed();
                if (fp.isEmpty() || !QFile::exists(fp)) continue;
                QSqlQuery q(m_db);
                q.prepare("INSERT OR REPLACE INTO local_audio_tracks "
                          "(file_path, title, artist, album, genre, track_number, year, duration_secs, bitrate, sample_rate, channels, file_size, mtime, art_path, art_source, root_dir, added_at) "
                          "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
                q.addBindValue(fp);
                q.addBindValue(o.value("title").toString());
                q.addBindValue(o.value("artist").toString());
                q.addBindValue(o.value("album").toString());
                q.addBindValue(o.value("genre").toString());
                q.addBindValue(o.value("track_number").toInt());
                q.addBindValue(o.value("year").toInt());
                q.addBindValue(o.value("duration_secs").toDouble());
                q.addBindValue(o.value("bitrate").toInt());
                q.addBindValue(o.value("sample_rate").toInt());
                q.addBindValue(o.value("channels").toInt());
                q.addBindValue(o.value("file_size").toVariant().toLongLong());
                q.addBindValue(o.value("mtime").toVariant().toLongLong());
                q.addBindValue(o.value("art_path").toString());
                q.addBindValue(o.value("art_source").toString());
                q.addBindValue(o.value("root_dir").toString());
                const qint64 ts = o.value("added_at").toVariant().toLongLong();
                q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
                q.exec();
            }
        }
    }

    m_db.commit();

    if (importedChannels) *importedChannels = chCount;
    if (importedFavorites) *importedFavorites = favCount;
    return true;
}

// ======== Dedicated AudioAddict Table Accessors ========

QSet<QString> FollowedChannelsDb::loadAaFollowedChannels() const
{
    QSet<QString> out;
    if (!m_db.isOpen()) return out;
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

void FollowedChannelsDb::setAaChannelFollowed(const QString &networkKey, int channelId, bool followed)
{
    if (!m_db.isOpen() || networkKey.trimmed().isEmpty() || channelId <= 0) return;
    QSqlQuery q(m_db);
    if (followed) {
        q.prepare("INSERT OR IGNORE INTO aa_followed_channels (network_key, channel_id, added_at) VALUES (?, ?, ?)");
        q.addBindValue(networkKey.trimmed());
        q.addBindValue(channelId);
        q.addBindValue(QDateTime::currentSecsSinceEpoch());
    } else {
        q.prepare("DELETE FROM aa_followed_channels WHERE network_key = ? AND channel_id = ?");
        q.addBindValue(networkKey.trimmed());
        q.addBindValue(channelId);
    }
    q.exec();
}

QVariantList FollowedChannelsDb::loadAaLikedTracks() const
{
    QVariantList out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT track_key, track_id, title, artist, network_key, network_name, "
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

void FollowedChannelsDb::upsertAaLikedTrack(const QVariantMap &track)
{
    const QString key = track.value("trackKey").toString().trimmed();
    if (!m_db.isOpen() || key.isEmpty()) return;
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

void FollowedChannelsDb::removeAaLikedTrack(const QString &trackKey)
{
    if (!m_db.isOpen() || trackKey.trimmed().isEmpty()) return;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM aa_liked_tracks WHERE track_key = ?");
    q.addBindValue(trackKey.trimmed());
    q.exec();
}

QSet<QString> FollowedChannelsDb::loadAaDislikedTracks() const
{
    QSet<QString> out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT track_key FROM aa_disliked_tracks")) {
        while (q.next()) {
            const QString k = q.value(0).toString().trimmed();
            if (!k.isEmpty()) out.insert(k);
        }
    }
    return out;
}

void FollowedChannelsDb::setAaTrackDisliked(const QString &trackKey, bool disliked)
{
    if (!m_db.isOpen() || trackKey.trimmed().isEmpty()) return;
    QSqlQuery q(m_db);
    if (disliked) {
        q.prepare("INSERT OR IGNORE INTO aa_disliked_tracks (track_key) VALUES (?)");
    } else {
        q.prepare("DELETE FROM aa_disliked_tracks WHERE track_key = ?");
    }
    q.addBindValue(trackKey.trimmed());
    q.exec();
}

QStringList FollowedChannelsDb::loadAaStationOrder() const
{
    QStringList out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT network_key FROM aa_station_order ORDER BY sort_order ASC")) {
        while (q.next()) {
            const QString nk = q.value(0).toString().trimmed();
            if (!nk.isEmpty()) out.append(nk);
        }
    }
    return out;
}

void FollowedChannelsDb::saveAaStationOrder(const QStringList &orderedNetworkKeys)
{
    if (!m_db.isOpen()) return;
    m_db.transaction();
    QSqlQuery del(m_db);
    del.exec("DELETE FROM aa_station_order");
    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR REPLACE INTO aa_station_order (network_key, sort_order) VALUES (?, ?)");
    for (int i = 0; i < orderedNetworkKeys.size(); ++i) {
        ins.addBindValue(orderedNetworkKeys.at(i));
        ins.addBindValue(i);
        ins.exec();
    }
    m_db.commit();
}

QHash<QString, QStringList> FollowedChannelsDb::loadAaChannelOrder() const
{
    QHash<QString, QStringList> out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT network_key, channel_key FROM aa_channel_order ORDER BY network_key ASC, sort_order ASC")) {
        while (q.next()) {
            const QString nk = q.value(0).toString().trimmed();
            const QString ck = q.value(1).toString().trimmed();
            if (!nk.isEmpty() && !ck.isEmpty()) out[nk].append(ck);
        }
    }
    return out;
}

void FollowedChannelsDb::saveAaChannelOrder(const QString &networkKey, const QStringList &orderedChannelKeys)
{
    if (!m_db.isOpen() || networkKey.trimmed().isEmpty()) return;
    m_db.transaction();
    QSqlQuery del(m_db);
    del.prepare("DELETE FROM aa_channel_order WHERE network_key = ?");
    del.addBindValue(networkKey.trimmed());
    del.exec();
    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR REPLACE INTO aa_channel_order (network_key, channel_key, sort_order) VALUES (?, ?, ?)");
    for (int i = 0; i < orderedChannelKeys.size(); ++i) {
        ins.addBindValue(networkKey.trimmed());
        ins.addBindValue(orderedChannelKeys.at(i));
        ins.addBindValue(i);
        ins.exec();
    }
    m_db.commit();
}

QHash<QString, QString> FollowedChannelsDb::loadAaSelectedCategories() const
{
    QHash<QString, QString> out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT network_key, category_id FROM aa_selected_category")) {
        while (q.next()) {
            const QString nk = q.value(0).toString().trimmed();
            const QString cid = q.value(1).toString().trimmed();
            if (!nk.isEmpty() && !cid.isEmpty()) out.insert(nk, cid);
        }
    }
    return out;
}

void FollowedChannelsDb::saveAaSelectedCategory(const QString &networkKey, const QString &categoryId)
{
    if (!m_db.isOpen() || networkKey.trimmed().isEmpty()) return;
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO aa_selected_category (network_key, category_id) VALUES (?, ?)");
    q.addBindValue(networkKey.trimmed());
    q.addBindValue(categoryId.trimmed().isEmpty() ? QStringLiteral("__all__") : categoryId.trimmed());
    q.exec();
}

QVariantList FollowedChannelsDb::loadEqPresets() const
{
    QVariantList list;
    if (!m_db.isOpen()) {
        return list;
    }
    QSqlQuery q(m_db);
    if (q.exec("SELECT name, gains_json, preamp_db FROM eq_presets ORDER BY LOWER(name) ASC, name ASC")) {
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

bool FollowedChannelsDb::upsertEqPreset(const QString &name, const QString &gainsJson, double preampDb)
{
    const QString clean = name.trimmed();
    if (!m_db.isOpen() || clean.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO eq_presets (name, gains_json, preamp_db, updated_at) VALUES (?, ?, ?, ?)");
    q.addBindValue(clean);
    q.addBindValue(gainsJson);
    q.addBindValue(preampDb);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    return q.exec();
}

bool FollowedChannelsDb::deleteEqPreset(const QString &name)
{
    const QString clean = name.trimmed();
    if (!m_db.isOpen() || clean.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM eq_presets WHERE name = ?");
    q.addBindValue(clean);
    return q.exec();
}

QVariantList FollowedChannelsDb::loadLocalAudioTracks(const QString &rootDir) const
{
    QVariantList list;
    if (!m_db.isOpen()) {
        return list;
    }
    QSqlQuery q(m_db);
    if (rootDir.trimmed().isEmpty()) {
        q.prepare("SELECT file_path, title, artist, album, genre, track_number, year, duration_secs, "
                  "bitrate, sample_rate, channels, file_size, mtime, art_path, art_source, root_dir, added_at, "
                  "primary_artist, file_hash, play_count, last_played_at, last_position_secs "
                  "FROM local_audio_tracks ORDER BY LOWER(artist), LOWER(album), track_number, LOWER(title)");
    } else {
        q.prepare("SELECT file_path, title, artist, album, genre, track_number, year, duration_secs, "
                  "bitrate, sample_rate, channels, file_size, mtime, art_path, art_source, root_dir, added_at, "
                  "primary_artist, file_hash, play_count, last_played_at, last_position_secs "
                  "FROM local_audio_tracks WHERE root_dir = ? "
                  "ORDER BY LOWER(artist), LOWER(album), track_number, LOWER(title)");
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

bool FollowedChannelsDb::upsertLocalAudioTrack(const QVariantMap &track)
{
    const QString fp = track.value(QStringLiteral("filePath")).toString().trimmed();
    if (!m_db.isOpen() || fp.isEmpty()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO local_audio_tracks "
              "(file_path, title, artist, album, genre, track_number, year, duration_secs, "
              "bitrate, sample_rate, channels, file_size, mtime, art_path, art_source, root_dir, added_at) "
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

bool FollowedChannelsDb::replaceLocalAudioTracksForDir(const QString &rootDir, const QVariantList &tracks)
{
    const QString cleanRoot = rootDir.trimmed();
    if (!m_db.isOpen() || cleanRoot.isEmpty()) {
        return false;
    }

    if (!m_db.transaction()) {
        qWarning() << "FollowedChannelsDb: failed to begin transaction for local audio dir:" << m_db.lastError().text();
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
        prev.prepare("SELECT file_path, play_count, last_played_at, last_position_secs "
                     "FROM local_audio_tracks WHERE root_dir = ? AND (play_count > 0 OR last_position_secs > 0)");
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
        qWarning() << "FollowedChannelsDb: failed to clear local audio dir:" << del.lastError().text();
        m_db.rollback();
        return false;
    }

    QSqlQuery ins(m_db);
    ins.prepare("INSERT OR REPLACE INTO local_audio_tracks "
                "(file_path, title, artist, album, genre, track_number, year, duration_secs, "
                "bitrate, sample_rate, channels, file_size, mtime, art_path, art_source, root_dir, added_at, "
                "primary_artist, file_hash, play_count, last_played_at, last_position_secs) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();

    for (const QVariant &v : tracks) {
        const QVariantMap track = v.toMap();
        const QString fp = track.value(QStringLiteral("filePath")).toString().trimmed();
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
        ins.bindValue(17, track.value(QStringLiteral("primaryArtist")).toString());
        ins.bindValue(18, track.value(QStringLiteral("fileHash")).toString());
        ins.bindValue(19, st.playCount);
        ins.bindValue(20, st.lastPlayedAt);
        ins.bindValue(21, st.lastPosition);
        if (!ins.exec()) {
            qWarning() << "FollowedChannelsDb: batch insert failed for" << fp << ":" << ins.lastError().text();
        }
    }

    if (!m_db.commit()) {
        qWarning() << "FollowedChannelsDb: failed to commit local audio batch:" << m_db.lastError().text();
        m_db.rollback();
        return false;
    }
    return true;
}

void FollowedChannelsDb::clearLocalAudioTracks(const QString &rootDir)
{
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

void FollowedChannelsDb::updateLocalAudioArt(const QString &filePath, const QString &artPath, const QString &artSource)
{
    if (!m_db.isOpen() || filePath.trimmed().isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET art_path = ?, art_source = ? WHERE file_path = ?");
    q.addBindValue(artPath);
    q.addBindValue(artSource);
    q.addBindValue(filePath.trimmed());
    q.exec();
}

bool FollowedChannelsDb::deleteLocalAudioTrackByPath(const QString &filePath)
{
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty()) return false;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM local_audio_tracks WHERE file_path = ?");
    q.addBindValue(fp);
    return q.exec();
}

bool FollowedChannelsDb::updateLocalAudioTrackFix(const QString &filePath, const QString &artist,
                                                  const QString &album, const QString &primaryArtist)
{
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty()) return false;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET artist = ?, album = ?, primary_artist = ? WHERE file_path = ?");
    q.addBindValue(artist);
    q.addBindValue(album);
    q.addBindValue(primaryArtist);
    q.addBindValue(fp);
    return q.exec();
}

int FollowedChannelsDb::removeBrokenLocalAudioTracks(const QStringList &missingPaths)
{
    if (!m_db.isOpen()) return 0;
    int removed = 0;
    QSqlQuery q(m_db);
    if (q.exec("DELETE FROM local_audio_tracks WHERE file_size <= 0 OR duration_secs <= 0")) {
        removed += qMax(0, q.numRowsAffected());
    }
    if (!missingPaths.isEmpty() && m_db.transaction()) {
        QSqlQuery del(m_db);
        del.prepare("DELETE FROM local_audio_tracks WHERE file_path = ?");
        for (const QString &fp : missingPaths) {
            del.bindValue(0, fp);
            if (del.exec()) {
                removed += qMax(0, del.numRowsAffected());
            }
        }
        m_db.commit();
    }
    return removed;
}

void FollowedChannelsDb::updateLocalAudioPrimaryArtistsBatch(const QHash<QString, QString> &primaryByPath)
{
    if (!m_db.isOpen() || primaryByPath.isEmpty()) return;
    if (!m_db.transaction()) return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET primary_artist = ? WHERE file_path = ?");
    for (auto it = primaryByPath.constBegin(); it != primaryByPath.constEnd(); ++it) {
        q.bindValue(0, it.value());
        q.bindValue(1, it.key());
        q.exec();
    }
    m_db.commit();
}

void FollowedChannelsDb::updateLocalAudioHashesBatch(const QHash<QString, QString> &hashByPath)
{
    if (!m_db.isOpen() || hashByPath.isEmpty()) return;
    if (!m_db.transaction()) return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET file_hash = ? WHERE file_path = ?");
    for (auto it = hashByPath.constBegin(); it != hashByPath.constEnd(); ++it) {
        q.bindValue(0, it.value());
        q.bindValue(1, it.key());
        q.exec();
    }
    m_db.commit();
}

void FollowedChannelsDb::updateLocalAudioTrackProgress(const QString &filePath, double positionSecs)
{
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty()) return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET last_position_secs = ? WHERE file_path = ?");
    q.addBindValue(qMax(0.0, positionSecs));
    q.addBindValue(fp);
    q.exec();
}

void FollowedChannelsDb::resetLocalAudioTrackProgress(const QString &filePath)
{
    updateLocalAudioTrackProgress(filePath, 0.0);
}

QVariantMap FollowedChannelsDb::loadLocalAudioTrackProgress(const QString &filePath) const
{
    QVariantMap out;
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty()) return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT last_position_secs, duration_secs FROM local_audio_tracks WHERE file_path = ?");
    q.addBindValue(fp);
    if (q.exec() && q.next()) {
        out.insert(QStringLiteral("currentTime"), qMax(0.0, q.value(0).toDouble()));
        out.insert(QStringLiteral("duration"), qMax(0.0, q.value(1).toDouble()));
    }
    return out;
}

QVariantMap FollowedChannelsDb::loadVideoProgressEntry(const QString &videoId) const
{
    QVariantMap out;
    const QString vid = videoId.trimmed();
    if (!m_db.isOpen() || vid.isEmpty()) return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT current_time, duration, percent_watched FROM video_progress WHERE video_id = ?");
    q.addBindValue(vid);
    if (q.exec() && q.next()) {
        out.insert(QStringLiteral("currentTime"), qMax(0.0, q.value(0).toDouble()));
        out.insert(QStringLiteral("duration"), qMax(0.0, q.value(1).toDouble()));
        out.insert(QStringLiteral("percent"), qBound(0, q.value(2).toInt(), 100));
    }
    return out;
}

void FollowedChannelsDb::incrementLocalAudioTrackPlayCount(const QString &filePath)
{
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || fp.isEmpty()) return;
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_tracks SET play_count = play_count + 1, last_played_at = ? WHERE file_path = ?");
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.addBindValue(fp);
    q.exec();
}

void FollowedChannelsDb::deleteConfigKey(const QString &key)
{
    if (!m_db.isOpen() || key.trimmed().isEmpty()) return;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM app_config WHERE key = ?");
    q.addBindValue(key.trimmed());
    q.exec();
}

void FollowedChannelsDb::checkpointAndVacuum()
{
    if (!m_db.isOpen()) return;
    QSqlQuery q(m_db);
    q.exec("PRAGMA wal_checkpoint(TRUNCATE)");
    q.exec("VACUUM");
}

QVariantList FollowedChannelsDb::loadLocalAudioPlaylists() const
{
    QVariantList out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT p.id, p.name, p.created_at, COUNT(i.file_path) "
               "FROM local_audio_playlists p "
               "LEFT JOIN local_audio_playlist_items i ON i.playlist_id = p.id "
               "GROUP BY p.id ORDER BY CASE WHEN LOWER(p.name)='favourites' THEN 0 ELSE 1 END, LOWER(p.name) ASC, p.name ASC")) {
        while (q.next()) {
            const QString name = q.value(1).toString();
            const bool isSystem = (name.compare(QStringLiteral("Favourites"), Qt::CaseInsensitive) == 0);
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

int FollowedChannelsDb::createLocalAudioPlaylist(const QString &name)
{
    const QString clean = name.trimmed();
    if (!m_db.isOpen() || clean.isEmpty()) return -1;
    QSqlQuery q(m_db);
    q.prepare("INSERT OR IGNORE INTO local_audio_playlists (name, created_at) VALUES (?, ?)");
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

bool FollowedChannelsDb::renameLocalAudioPlaylist(int playlistId, const QString &newName)
{
    const QString clean = newName.trimmed();
    if (!m_db.isOpen() || playlistId <= 0 || clean.isEmpty()) return false;
    QSqlQuery chk(m_db);
    chk.prepare("SELECT name FROM local_audio_playlists WHERE id = ?");
    chk.addBindValue(playlistId);
    if (chk.exec() && chk.next() && chk.value(0).toString().compare(QStringLiteral("Favourites"), Qt::CaseInsensitive) == 0) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("UPDATE local_audio_playlists SET name = ? WHERE id = ?");
    q.addBindValue(clean);
    q.addBindValue(playlistId);
    return q.exec();
}

bool FollowedChannelsDb::deleteLocalAudioPlaylist(int playlistId)
{
    if (!m_db.isOpen() || playlistId <= 0) return false;
    QSqlQuery chk(m_db);
    chk.prepare("SELECT name FROM local_audio_playlists WHERE id = ?");
    chk.addBindValue(playlistId);
    if (chk.exec() && chk.next() && chk.value(0).toString().compare(QStringLiteral("Favourites"), Qt::CaseInsensitive) == 0) {
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM local_audio_playlists WHERE id = ?");
    q.addBindValue(playlistId);
    return q.exec();
}

QStringList FollowedChannelsDb::loadLocalAudioPlaylistPaths(int playlistId) const
{
    QStringList out;
    if (!m_db.isOpen() || playlistId <= 0) return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT file_path FROM local_audio_playlist_items WHERE playlist_id = ? ORDER BY sort_order ASC");
    q.addBindValue(playlistId);
    if (q.exec()) {
        while (q.next()) {
            out.append(q.value(0).toString());
        }
    }
    return out;
}

bool FollowedChannelsDb::addLocalAudioPlaylistItem(int playlistId, const QString &filePath)
{
    const QString fp = filePath.trimmed();
    if (!m_db.isOpen() || playlistId <= 0 || fp.isEmpty()) return false;
    int nextOrder = 0;
    QSqlQuery mq(m_db);
    mq.prepare("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM local_audio_playlist_items WHERE playlist_id = ?");
    mq.addBindValue(playlistId);
    if (mq.exec() && mq.next()) {
        nextOrder = mq.value(0).toInt();
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT OR IGNORE INTO local_audio_playlist_items (playlist_id, file_path, sort_order) VALUES (?, ?, ?)");
    q.addBindValue(playlistId);
    q.addBindValue(fp);
    q.addBindValue(nextOrder);
    return q.exec();
}

bool FollowedChannelsDb::removeLocalAudioPlaylistItem(int playlistId, const QString &filePath)
{
    if (!m_db.isOpen() || playlistId <= 0 || filePath.trimmed().isEmpty()) return false;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM local_audio_playlist_items WHERE playlist_id = ? AND file_path = ?");
    q.addBindValue(playlistId);
    q.addBindValue(filePath.trimmed());
    return q.exec();
}

QStringList FollowedChannelsDb::loadLocalAudioPlayQueue() const
{
    QStringList out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT file_path FROM local_audio_play_queue ORDER BY sort_order ASC")) {
        while (q.next()) {
            out.append(q.value(0).toString());
        }
    }
    return out;
}

void FollowedChannelsDb::saveLocalAudioPlayQueue(const QStringList &filePaths)
{
    if (!m_db.isOpen()) return;
    if (!m_db.transaction()) return;
    QSqlQuery del(m_db);
    del.exec("DELETE FROM local_audio_play_queue");
    QSqlQuery ins(m_db);
    ins.prepare("INSERT INTO local_audio_play_queue (sort_order, file_path) VALUES (?, ?)");
    for (int i = 0; i < filePaths.size(); ++i) {
        ins.bindValue(0, i);
        ins.bindValue(1, filePaths.at(i));
        ins.exec();
    }
    m_db.commit();
}

QVariantList FollowedChannelsDb::loadLocalAudioFavorites() const
{
    QVariantList out;
    if (!m_db.isOpen()) return out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT item_type, item_key, artist, album, title, added_at FROM local_audio_favorites ORDER BY added_at DESC")) {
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

void FollowedChannelsDb::setLocalAudioFavorite(const QString &itemType, const QString &itemKey,
                                               const QString &artist, const QString &album,
                                               const QString &title, bool favorite)
{
    if (!m_db.isOpen() || itemType.trimmed().isEmpty() || itemKey.trimmed().isEmpty()) return;
    QSqlQuery q(m_db);
    if (favorite) {
        q.prepare("INSERT OR REPLACE INTO local_audio_favorites (item_type, item_key, artist, album, title, added_at) VALUES (?, ?, ?, ?, ?, ?)");
        q.addBindValue(itemType.trimmed());
        q.addBindValue(itemKey.trimmed());
        q.addBindValue(artist);
        q.addBindValue(album);
        q.addBindValue(title);
        q.addBindValue(QDateTime::currentSecsSinceEpoch());
    } else {
        q.prepare("DELETE FROM local_audio_favorites WHERE item_type = ? AND item_key = ?");
        q.addBindValue(itemType.trimmed());
        q.addBindValue(itemKey.trimmed());
    }
    q.exec();
}

QVariantList FollowedChannelsDb::loadGlobalHistory(int maxAgeDays) const
{
    QVariantList out;
    if (!m_db.isOpen()) return out;
    const qint64 cutoff = QDateTime::currentSecsSinceEpoch() - (qint64(qMax(1, maxAgeDays)) * 86400);
    {
        QSqlQuery prune(m_db);
        prune.prepare("DELETE FROM global_play_history WHERE played_at < ?");
        prune.addBindValue(cutoff);
        prune.exec();
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT service_id, item_key, title, subtitle, thumbnail_url, meta_json, played_at "
              "FROM global_play_history WHERE played_at >= ? ORDER BY played_at DESC");
    q.addBindValue(cutoff);
    if (!q.exec()) return out;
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

void FollowedChannelsDb::recordGlobalHistory(const QString &serviceId, const QString &itemKey,
                                             const QString &title, const QString &subtitle,
                                             const QString &thumbnailUrl, const QString &metaJson)
{
    const QString sid = serviceId.trimmed();
    const QString key = itemKey.trimmed();
    if (!m_db.isOpen() || sid.isEmpty() || key.isEmpty()) return;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 cutoff = now - (qint64(30) * 86400);
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO global_play_history "
              "(service_id, item_key, title, subtitle, thumbnail_url, meta_json, played_at) "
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

void FollowedChannelsDb::removeGlobalHistoryItem(const QString &serviceId, const QString &itemKey)
{
    if (!m_db.isOpen()) return;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM global_play_history WHERE service_id = ? AND item_key = ?");
    q.addBindValue(serviceId.trimmed());
    q.addBindValue(itemKey.trimmed());
    q.exec();
}

void FollowedChannelsDb::clearGlobalHistory()
{
    if (!m_db.isOpen()) return;
    QSqlQuery q(m_db);
    q.exec("DELETE FROM global_play_history");
}
