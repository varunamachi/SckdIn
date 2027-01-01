#include "globalhistoryservice.h"
#include "../services/youtube/followedchannelsdb.h"

#include <QDateTime>

GlobalHistoryService::GlobalHistoryService(QObject* parent)
    : QObject(parent)
    , m_model(new GlobalHistoryModel(this))
    , m_filteredModel(new GlobalHistoryFilterModel(this)) {
    m_filteredModel->setSourceModel(m_model);
}

void GlobalHistoryService::setDatabase(FollowedChannelsDb* db) {
    m_db = db;
    refresh();
    m_backStack.clear();
    for (int i = m_items.size() - 1; i >= 0; --i) {
        m_backStack.append(m_items.at(i));
    }
    emit historyChanged();
}

void GlobalHistoryService::refresh() {
    if (m_db == nullptr) {
        m_items.clear();
    } else {
        m_items = m_db->loadGlobalHistory(30);
    }
    m_model->setItemsFromVariantList(m_items);
    emit historyChanged();
}

void GlobalHistoryService::record(const QString& serviceId,
                                  const QString& itemKey,
                                  const QString& title,
                                  const QString& subtitle,
                                  const QString& thumbnailUrl,
                                  const QString& metaJson) {
    const QString sid = serviceId.trimmed();
    const QString key = itemKey.trimmed();
    if ((m_db == nullptr) || sid.isEmpty() || key.isEmpty()) {
        return;
    }
    m_db->recordGlobalHistory(
        sid, key, title, subtitle, thumbnailUrl, metaJson);

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    HistoryRecord rec{sid,
                      key,
                      title.trimmed(),
                      subtitle.trimmed(),
                      thumbnailUrl.trimmed(),
                      metaJson.isEmpty() ? QStringLiteral("{}") : metaJson,
                      now};
    const QVariantMap recMap = rec.toVariantMap();

    const QString fullKey = sid + QLatin1Char(':') + key;
    if (m_navigatingBack && fullKey == m_suppressKey) {
        if (!m_backStack.isEmpty()) {
            m_backStack.last() = recMap;
        }
        m_navigatingBack = false;
        m_suppressKey.clear();
    } else {
        for (int i = m_backStack.size() - 1; i >= 0; --i) {
            const QVariantMap m = m_backStack.at(i).toMap();
            if (m.value(QStringLiteral("serviceId")).toString() == sid
                && m.value(QStringLiteral("itemKey")).toString() == key) {
                m_backStack.removeAt(i);
                break;
            }
        }
        m_backStack.append(recMap);
    }

    // Incremental model update (moves existing row to top or prepends)
    m_model->upsertTop(rec);
    for (int i = m_items.size() - 1; i >= 0; --i) {
        const QVariantMap m = m_items.at(i).toMap();
        if (m.value(QStringLiteral("serviceId")).toString() == sid
            && m.value(QStringLiteral("itemKey")).toString() == key) {
            m_items.removeAt(i);
            break;
        }
    }
    m_items.prepend(recMap);
    emit historyChanged();
}

QVariantMap GlobalHistoryService::itemProgress(const QString& serviceId,
                                               const QString& itemKey) const {
    if (m_db == nullptr)
        return {};
    const QString sid = serviceId.trimmed();
    const QString key = itemKey.trimmed();
    if (sid == QLatin1String("localaudio")) {
        return m_db->loadLocalAudioTrackProgress(key);
    }
    if (sid == QLatin1String("youtube")) {
        return m_db->loadVideoProgressEntry(key);
    }
    return {};
}

QVariantMap GlobalHistoryService::goBack() {
    if (m_backStack.size() < 2) {
        return {};
    }
    m_backStack.removeLast();
    const QVariantMap target = m_backStack.last().toMap();
    m_navigatingBack = true;
    m_suppressKey = target.value(QStringLiteral("serviceId")).toString()
        + QLatin1Char(':') + target.value(QStringLiteral("itemKey")).toString();
    emit historyChanged();
    return target;
}

void GlobalHistoryService::removeItem(const QString& serviceId,
                                      const QString& itemKey) {
    if (m_db == nullptr)
        return;
    const QString sid = serviceId.trimmed();
    const QString key = itemKey.trimmed();
    m_db->removeGlobalHistoryItem(sid, key);
    m_model->removeByKey(sid, key);
    for (int i = m_items.size() - 1; i >= 0; --i) {
        const QVariantMap m = m_items.at(i).toMap();
        if (m.value(QStringLiteral("serviceId")).toString() == sid
            && m.value(QStringLiteral("itemKey")).toString() == key) {
            m_items.removeAt(i);
        }
    }
    for (int i = m_backStack.size() - 1; i >= 0; --i) {
        const QVariantMap m = m_backStack.at(i).toMap();
        if (m.value(QStringLiteral("serviceId")).toString() == sid
            && m.value(QStringLiteral("itemKey")).toString() == key) {
            m_backStack.removeAt(i);
        }
    }
    emit historyChanged();
}

void GlobalHistoryService::clearAll() {
    if (m_db == nullptr)
        return;
    m_db->clearGlobalHistory();
    m_model->clear();
    m_items.clear();
    m_backStack.clear();
    m_navigatingBack = false;
    m_suppressKey.clear();
    emit historyChanged();
}
