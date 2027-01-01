#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class RadioDb {
public:
    RadioDb() = default;
    ~RadioDb();

    bool open(const QString& dbPath);
    bool isOpen() const {
        return m_db.isOpen();
    }

    QVariantList loadFavorites() const;
    void setFavorite(const QVariantMap& station, bool favorite);

private:
    bool ensureSchema();

    QSqlDatabase m_db;
    QString m_connectionName;
};
