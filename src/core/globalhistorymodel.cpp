#include "globalhistorymodel.h"

HistoryRecord HistoryRecord::fromVariantMap(const QVariantMap& m) {
    HistoryRecord r;
    r.serviceId = m.value(QStringLiteral("serviceId")).toString();
    r.itemKey = m.value(QStringLiteral("itemKey")).toString();
    r.title = m.value(QStringLiteral("title")).toString();
    r.subtitle = m.value(QStringLiteral("subtitle")).toString();
    r.thumbnailUrl = m.value(QStringLiteral("thumbnailUrl")).toString();
    r.metaJson = m.value(QStringLiteral("metaJson")).toString();
    r.playedAt = m.value(QStringLiteral("playedAt")).toLongLong();
    return r;
}

QVariantMap HistoryRecord::toVariantMap() const {
    return {
        {QStringLiteral("serviceId"), serviceId},
        {QStringLiteral("itemKey"), itemKey},
        {QStringLiteral("title"), title},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("thumbnailUrl"), thumbnailUrl},
        {QStringLiteral("metaJson"), metaJson},
        {QStringLiteral("playedAt"), playedAt},
    };
}

GlobalHistoryModel::GlobalHistoryModel(QObject* parent)
    : QAbstractListModel(parent) {
}

int GlobalHistoryModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant GlobalHistoryModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const HistoryRecord& r = m_items.at(index.row());
    switch (role) {
    case ServiceIdRole: return r.serviceId;
    case ItemKeyRole: return r.itemKey;
    case TitleRole: return r.title;
    case SubtitleRole: return r.subtitle;
    case ThumbnailUrlRole: return r.thumbnailUrl;
    case MetaJsonRole: return r.metaJson;
    case PlayedAtRole: return r.playedAt;
    default: return {};
    }
}

QHash<int, QByteArray> GlobalHistoryModel::roleNames() const {
    return {
        {ServiceIdRole, "serviceId"},
        {ItemKeyRole, "itemKey"},
        {TitleRole, "title"},
        {SubtitleRole, "subtitle"},
        {ThumbnailUrlRole, "thumbnailUrl"},
        {MetaJsonRole, "metaJson"},
        {PlayedAtRole, "playedAt"},
    };
}

void GlobalHistoryModel::setItems(const QVector<HistoryRecord>& items) {
    beginResetModel();
    m_items = items;
    endResetModel();
    emit countChanged();
}

void GlobalHistoryModel::setItemsFromVariantList(const QVariantList& list) {
    QVector<HistoryRecord> out;
    out.reserve(list.size());
    for (const QVariant& v : list) {
        out.append(HistoryRecord::fromVariantMap(v.toMap()));
    }
    setItems(out);
}

void GlobalHistoryModel::upsertTop(const HistoryRecord& record) {
    const int existing = findRow(record.serviceId, record.itemKey);
    if (existing == 0) {
        m_items[0] = record;
        const QModelIndex idx = index(0);
        emit dataChanged(idx, idx);
        return;
    }
    if (existing > 0) {
        beginMoveRows(QModelIndex(), existing, existing, QModelIndex(), 0);
        m_items.move(existing, 0);
        endMoveRows();
        m_items[0] = record;
        const QModelIndex idx = index(0);
        emit dataChanged(idx, idx);
        return;
    }
    beginInsertRows(QModelIndex(), 0, 0);
    m_items.prepend(record);
    endInsertRows();
    emit countChanged();
}

bool GlobalHistoryModel::removeByKey(const QString& serviceId,
                                     const QString& itemKey) {
    const int row = findRow(serviceId, itemKey);
    if (row < 0)
        return false;
    beginRemoveRows(QModelIndex(), row, row);
    m_items.removeAt(row);
    endRemoveRows();
    emit countChanged();
    return true;
}

void GlobalHistoryModel::clear() {
    if (m_items.isEmpty())
        return;
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

QVariantMap GlobalHistoryModel::get(int row) const {
    if (row < 0 || row >= m_items.size())
        return {};
    return m_items.at(row).toVariantMap();
}

int GlobalHistoryModel::findRow(const QString& serviceId,
                                const QString& itemKey) const {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].serviceId == serviceId
            && m_items[i].itemKey == itemKey) {
            return i;
        }
    }
    return -1;
}

GlobalHistoryFilterModel::GlobalHistoryFilterModel(QObject* parent)
    : QSortFilterProxyModel(parent) {
    connect(this,
            &QAbstractItemModel::rowsInserted,
            this,
            &GlobalHistoryFilterModel::countChanged);
    connect(this,
            &QAbstractItemModel::rowsRemoved,
            this,
            &GlobalHistoryFilterModel::countChanged);
    connect(this,
            &QAbstractItemModel::modelReset,
            this,
            &GlobalHistoryFilterModel::countChanged);
}

void GlobalHistoryFilterModel::setServiceFilter(const QString& filter) {
    const QString clean = filter.trimmed().isEmpty()
        ? QStringLiteral("all")
        : filter.trimmed().toLower();
    if (m_serviceFilter == clean)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_serviceFilter = clean;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_serviceFilter = clean;
    invalidateFilter();
#endif
    emit filterChanged();
    emit countChanged();
}

void GlobalHistoryFilterModel::setSearchQuery(const QString& query) {
    const QString clean = query.trimmed();
    if (m_searchQuery == clean)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_searchQuery = clean;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_searchQuery = clean;
    invalidateFilter();
#endif
    emit filterChanged();
    emit countChanged();
}

QVariantMap GlobalHistoryFilterModel::get(int proxyRow) const {
    if (proxyRow < 0 || proxyRow >= rowCount())
        return {};
    const QModelIndex srcIdx = mapToSource(index(proxyRow, 0));
    if (auto* src = qobject_cast<GlobalHistoryModel*>(sourceModel())) {
        return src->get(srcIdx.row());
    }
    return {};
}

bool GlobalHistoryFilterModel::filterAcceptsRow(
    int sourceRow,
    const QModelIndex& sourceParent) const {
    if (sourceModel() == nullptr)
        return false;
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_serviceFilter != QLatin1String("all")) {
        const QString sid = idx.data(GlobalHistoryModel::ServiceIdRole)
                                .toString();
        if (sid != m_serviceFilter)
            return false;
    }
    if (!m_searchQuery.isEmpty()) {
        const QString title = idx.data(GlobalHistoryModel::TitleRole)
                                  .toString();
        const QString sub = idx.data(GlobalHistoryModel::SubtitleRole)
                                .toString();
        if (!title.contains(m_searchQuery, Qt::CaseInsensitive)
            && !sub.contains(m_searchQuery, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}
