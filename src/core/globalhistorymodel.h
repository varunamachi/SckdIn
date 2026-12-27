#pragma once

#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QString>
#include <QVariantMap>
#include <QVector>

struct HistoryRecord {
    QString serviceId;
    QString itemKey;
    QString title;
    QString subtitle;
    QString thumbnailUrl;
    QString metaJson;
    qint64 playedAt = 0;

    static HistoryRecord fromVariantMap(const QVariantMap& m);
    QVariantMap toVariantMap() const;
};

class GlobalHistoryModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        ServiceIdRole = Qt::UserRole + 1,
        ItemKeyRole,
        TitleRole,
        SubtitleRole,
        ThumbnailUrlRole,
        MetaJsonRole,
        PlayedAtRole
    };
    Q_ENUM(Roles)

    explicit GlobalHistoryModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index,
                  int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setItems(const QVector<HistoryRecord>& items);
    void setItemsFromVariantList(const QVariantList& list);
    void upsertTop(const HistoryRecord& record);
    bool removeByKey(const QString& serviceId, const QString& itemKey);
    void clear();

    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();

private:
    int findRow(const QString& serviceId, const QString& itemKey) const;

    QVector<HistoryRecord> m_items;
};

class GlobalHistoryFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(QString serviceFilter READ serviceFilter WRITE setServiceFilter
                   NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY
                   filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    explicit GlobalHistoryFilterModel(QObject* parent = nullptr);

    QString serviceFilter() const {
        return m_serviceFilter;
    }
    void setServiceFilter(const QString& filter);

    QString searchQuery() const {
        return m_searchQuery;
    }
    void setSearchQuery(const QString& query);

    Q_INVOKABLE QVariantMap get(int proxyRow) const;

signals:
    void filterChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow,
                          const QModelIndex& sourceParent) const override;

private:
    QString m_serviceFilter = QStringLiteral("all");
    QString m_searchQuery;
};
