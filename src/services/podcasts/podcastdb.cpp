#include "podcastdb.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

PodcastDb::~PodcastDb() {
    if (m_db.isOpen()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    if (!m_connectionName.isEmpty()) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool PodcastDb::open(const QString& dbPath) {
    if (dbPath.isEmpty()) {
        return false;
    }
    if (m_db.isOpen()) {
        m_db.close();
    }
    if (!m_connectionName.isEmpty()) {
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }
    m_connectionName = QStringLiteral("sckdin_podcasts_%1")
                           .arg(QUuid::createUuid().toString(QUuid::Id128));
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                     m_connectionName);
    m_db.setDatabaseName(dbPath);
    if (!m_db.open()) {
        return false;
    }
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    q.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
    q.exec(QStringLiteral("PRAGMA busy_timeout=5000"));
    return ensureSchema();
}

bool PodcastDb::ensureSchema() {
    QSqlQuery q(m_db);
    const bool ok1 = q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS "
                                           "podcast_feeds ("
                                           "  feed_url TEXT PRIMARY KEY,"
                                           "  title TEXT NOT NULL DEFAULT '',"
                                           "  author TEXT NOT NULL DEFAULT '',"
                                           "  description TEXT NOT NULL "
                                           "DEFAULT '',"
                                           "  artwork_url TEXT NOT NULL "
                                           "DEFAULT '',"
                                           "  source TEXT NOT NULL DEFAULT "
                                           "'rss',"
                                           "  added_at INTEGER NOT NULL "
                                           "DEFAULT 0"
                                           ")"));
    const bool ok2 = q.exec(
        QStringLiteral("CREATE TABLE IF NOT EXISTS podcast_episodes ("
                       "  feed_url TEXT NOT NULL,"
                       "  guid TEXT NOT NULL,"
                       "  title TEXT NOT NULL DEFAULT '',"
                       "  summary TEXT NOT NULL DEFAULT '',"
                       "  audio_url TEXT NOT NULL DEFAULT '',"
                       "  artwork_url TEXT NOT NULL DEFAULT '',"
                       "  duration_secs REAL NOT NULL DEFAULT 0,"
                       "  published_secs INTEGER NOT NULL DEFAULT 0,"
                       "  published_label TEXT NOT NULL DEFAULT '',"
                       "  position_secs REAL NOT NULL DEFAULT 0,"
                       "  played INTEGER NOT NULL DEFAULT 0,"
                       "  PRIMARY KEY (feed_url, guid)"
                       ")"));
    return ok1 && ok2;
}

QVariantList PodcastDb::loadFeeds() const {
    QVariantList out;
    if (!m_db.isOpen()) {
        return out;
    }
    QSqlQuery q(m_db);
    if (!q.exec(QStringLiteral("SELECT feed_url, title, author, description, "
                               "artwork_url, source, "
                               "added_at FROM podcast_feeds ORDER BY title "
                               "COLLATE NOCASE ASC"))) {
        return out;
    }
    while (q.next()) {
        out.append(QVariantMap{
            {QStringLiteral("feedUrl"), q.value(0).toString()},
            {QStringLiteral("title"), q.value(1).toString()},
            {QStringLiteral("author"), q.value(2).toString()},
            {QStringLiteral("description"), q.value(3).toString()},
            {QStringLiteral("artworkUrl"), q.value(4).toString()},
            {QStringLiteral("source"), q.value(5).toString()},
            {QStringLiteral("addedAt"), q.value(6).toLongLong()},
        });
    }
    return out;
}

void PodcastDb::upsertFeed(const QVariantMap& feed) {
    if (!m_db.isOpen()) {
        return;
    }
    const QString
        url = feed.value(QStringLiteral("feedUrl")).toString().trimmed();
    if (url.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO podcast_feeds "
                             "(feed_url, title, author, description, "
                             "artwork_url, source, added_at) "
                             "VALUES (?, ?, ?, ?, ?, ?, ?) "
                             "ON CONFLICT(feed_url) DO UPDATE SET "
                             "title=excluded.title, author=excluded.author, "
                             "description=excluded.description, "
                             "artwork_url=excluded.artwork_url, "
                             "source=excluded.source"));
    q.addBindValue(url);
    q.addBindValue(feed.value(QStringLiteral("title")).toString());
    q.addBindValue(feed.value(QStringLiteral("author")).toString());
    q.addBindValue(feed.value(QStringLiteral("description")).toString());
    q.addBindValue(feed.value(QStringLiteral("artworkUrl")).toString());
    const QString src = feed.value(QStringLiteral("source")).toString();
    q.addBindValue(src.isEmpty() ? QStringLiteral("rss") : src);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
}

void PodcastDb::removeFeed(const QString& feedUrl) {
    if (!m_db.isOpen() || feedUrl.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM podcast_episodes WHERE feed_url = "
                             "?"));
    q.addBindValue(feedUrl);
    q.exec();
    q.prepare(QStringLiteral("DELETE FROM podcast_feeds WHERE feed_url = ?"));
    q.addBindValue(feedUrl);
    q.exec();
}

QVariantList PodcastDb::loadEpisodes(const QString& feedUrl) const {
    QVariantList out;
    if (!m_db.isOpen() || feedUrl.isEmpty()) {
        return out;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT guid, title, summary, audio_url, "
                             "artwork_url, duration_secs, "
                             "published_secs, published_label, position_secs, "
                             "played "
                             "FROM podcast_episodes WHERE feed_url = ? "
                             "ORDER BY published_secs DESC"));
    q.addBindValue(feedUrl);
    if (!q.exec()) {
        return out;
    }
    while (q.next()) {
        out.append(QVariantMap{
            {QStringLiteral("feedUrl"), feedUrl},
            {QStringLiteral("guid"), q.value(0).toString()},
            {QStringLiteral("title"), q.value(1).toString()},
            {QStringLiteral("summary"), q.value(2).toString()},
            {QStringLiteral("audioUrl"), q.value(3).toString()},
            {QStringLiteral("artworkUrl"), q.value(4).toString()},
            {QStringLiteral("durationSecs"), q.value(5).toDouble()},
            {QStringLiteral("publishedSecs"), q.value(6).toLongLong()},
            {QStringLiteral("publishedLabel"), q.value(7).toString()},
            {QStringLiteral("positionSecs"), q.value(8).toDouble()},
            {QStringLiteral("played"), q.value(9).toInt() != 0},
        });
    }
    return out;
}

void PodcastDb::upsertEpisodes(const QString& feedUrl,
                               const QVariantList& episodes) {
    if (!m_db.isOpen() || feedUrl.isEmpty() || episodes.isEmpty()) {
        return;
    }
    m_db.transaction();
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO podcast_episodes "
                             "(feed_url, guid, title, summary, audio_url, "
                             "artwork_url, "
                             "duration_secs, published_secs, published_label) "
                             "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?) "
                             "ON CONFLICT(feed_url, guid) DO UPDATE SET "
                             "title=excluded.title, summary=excluded.summary, "
                             "audio_url=excluded.audio_url, "
                             "artwork_url=excluded.artwork_url, "
                             "duration_secs=CASE WHEN excluded.duration_secs > "
                             "0 "
                             "THEN excluded.duration_secs ELSE duration_secs "
                             "END, "
                             "published_secs=excluded.published_secs, "
                             "published_label=excluded.published_label"));
    for (const QVariant& v : episodes) {
        const QVariantMap ep = v.toMap();
        const QString
            guid = ep.value(QStringLiteral("guid")).toString().trimmed();
        if (guid.isEmpty()) {
            continue;
        }
        q.addBindValue(feedUrl);
        q.addBindValue(guid);
        q.addBindValue(ep.value(QStringLiteral("title")).toString());
        q.addBindValue(ep.value(QStringLiteral("summary")).toString());
        q.addBindValue(ep.value(QStringLiteral("audioUrl")).toString());
        q.addBindValue(ep.value(QStringLiteral("artworkUrl")).toString());
        q.addBindValue(ep.value(QStringLiteral("durationSecs")).toDouble());
        q.addBindValue(ep.value(QStringLiteral("publishedSecs")).toLongLong());
        q.addBindValue(ep.value(QStringLiteral("publishedLabel")).toString());
        q.exec();
    }
    m_db.commit();
}

void PodcastDb::updateEpisodeProgress(const QString& feedUrl,
                                      const QString& guid,
                                      double positionSecs,
                                      bool played) {
    if (!m_db.isOpen() || feedUrl.isEmpty() || guid.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE podcast_episodes SET position_secs = ?, "
                             "played = ? "
                             "WHERE feed_url = ? AND guid = ?"));
    q.addBindValue(qMax(0.0, positionSecs));
    q.addBindValue(played ? 1 : 0);
    q.addBindValue(feedUrl);
    q.addBindValue(guid);
    q.exec();
}
