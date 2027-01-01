#include "radiodb.h"

#include <QDateTime>
#include <QSqlQuery>
#include <QUuid>

RadioDb::~RadioDb() {
    if (m_db.isOpen()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    if (!m_connectionName.isEmpty()) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool RadioDb::open(const QString& dbPath) {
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
    m_connectionName = QStringLiteral("sckdin_radio_%1")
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

bool RadioDb::ensureSchema() {
    QSqlQuery q(m_db);
    return q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS radio_favorites ("
                                 "  station_id TEXT PRIMARY KEY,"
                                 "  name TEXT NOT NULL DEFAULT '',"
                                 "  stream_url TEXT NOT NULL DEFAULT '',"
                                 "  artwork_url TEXT NOT NULL DEFAULT '',"
                                 "  tags TEXT NOT NULL DEFAULT '',"
                                 "  country TEXT NOT NULL DEFAULT '',"
                                 "  bitrate INTEGER NOT NULL DEFAULT 0,"
                                 "  source TEXT NOT NULL DEFAULT 'somafm',"
                                 "  added_at INTEGER NOT NULL DEFAULT 0"
                                 ")"));
}

QVariantList RadioDb::loadFavorites() const {
    QVariantList out;
    if (!m_db.isOpen()) {
        return out;
    }
    QSqlQuery q(m_db);
    if (!q.exec(QStringLiteral("SELECT station_id, name, stream_url, "
                               "artwork_url, tags, country, "
                               "bitrate, source FROM radio_favorites ORDER BY "
                               "name COLLATE NOCASE "
                               "ASC"))) {
        return out;
    }
    while (q.next()) {
        out.append(QVariantMap{
            {QStringLiteral("stationId"), q.value(0).toString()},
            {QStringLiteral("name"), q.value(1).toString()},
            {QStringLiteral("streamUrl"), q.value(2).toString()},
            {QStringLiteral("artworkUrl"), q.value(3).toString()},
            {QStringLiteral("tags"), q.value(4).toString()},
            {QStringLiteral("country"), q.value(5).toString()},
            {QStringLiteral("bitrate"), q.value(6).toInt()},
            {QStringLiteral("source"), q.value(7).toString()},
            {QStringLiteral("isFavorite"), true},
        });
    }
    return out;
}

void RadioDb::setFavorite(const QVariantMap& station, bool favorite) {
    if (!m_db.isOpen()) {
        return;
    }
    const QString
        sid = station.value(QStringLiteral("stationId")).toString().trimmed();
    if (sid.isEmpty()) {
        return;
    }
    QSqlQuery q(m_db);
    if (!favorite) {
        q.prepare(QStringLiteral("DELETE FROM radio_favorites WHERE "
                                 "station_id = ?"));
        q.addBindValue(sid);
        q.exec();
        return;
    }
    q.prepare(QStringLiteral("INSERT INTO radio_favorites "
                             "(station_id, name, stream_url, artwork_url, "
                             "tags, country, bitrate, "
                             "source, added_at) VALUES (?, ?, ?, ?, ?, ?, ?, "
                             "?, ?) "
                             "ON CONFLICT(station_id) DO UPDATE SET "
                             "name=excluded.name, "
                             "stream_url=excluded.stream_url, "
                             "artwork_url=excluded.artwork_url, "
                             "tags=excluded.tags, "
                             "country=excluded.country, "
                             "bitrate=excluded.bitrate, "
                             "source=excluded.source"));
    q.addBindValue(sid);
    q.addBindValue(station.value(QStringLiteral("name")).toString());
    q.addBindValue(station.value(QStringLiteral("streamUrl")).toString());
    q.addBindValue(station.value(QStringLiteral("artworkUrl")).toString());
    q.addBindValue(station.value(QStringLiteral("tags")).toString());
    q.addBindValue(station.value(QStringLiteral("country")).toString());
    q.addBindValue(station.value(QStringLiteral("bitrate")).toInt());
    q.addBindValue(station.value(QStringLiteral("source")).toString());
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
}
