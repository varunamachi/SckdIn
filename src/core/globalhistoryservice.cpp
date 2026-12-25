#include "globalhistoryservice.h"
#include "../services/youtube/followedchannelsdb.h"

#include <QDateTime>

GlobalHistoryService::GlobalHistoryService(QObject *parent)
    : QObject(parent)
{
}

void GlobalHistoryService::setDatabase(FollowedChannelsDb *db)
{
    m_db = db;
    refresh();
    // Seed session back-stack from persisted history (oldest -> newest)
    m_backStack.clear();
    for (int i = m_items.size() - 1; i >= 0; --i) {
        m_backStack.append(m_items.at(i));
    }
    emit historyChanged();
}

void GlobalHistoryService::refresh()
{
    if (!m_db) {
        m_items.clear();
    } else {
        m_items = m_db->loadGlobalHistory(30);
    }
    emit historyChanged();
}

void GlobalHistoryService::record(const QString &serviceId, const QString &itemKey,
                                  const QString &title, const QString &subtitle,
                                  const QString &thumbnailUrl, const QString &metaJson)
{
    const QString sid = serviceId.trimmed();
    const QString key = itemKey.trimmed();
    if (!m_db || sid.isEmpty() || key.isEmpty()) {
        return;
    }
    m_db->recordGlobalHistory(sid, key, title, subtitle, thumbnailUrl, metaJson);

    const QString fullKey = sid + QLatin1Char(':') + key;
    if (m_navigatingBack && fullKey == m_suppressKey) {
        // Keep metadata fresh at the top of the back-stack without pushing a duplicate
        if (!m_backStack.isEmpty()) {
            m_backStack.last() = QVariantMap{
                {"serviceId", sid},
                {"itemKey", key},
                {"title", title.trimmed()},
                {"subtitle", subtitle.trimmed()},
                {"thumbnailUrl", thumbnailUrl.trimmed()},
                {"metaJson", metaJson.isEmpty() ? QStringLiteral("{}") : metaJson},
                {"playedAt", QDateTime::currentSecsSinceEpoch()},
            };
        }
        m_navigatingBack = false;
        m_suppressKey.clear();
        refresh();
        return;
    }

    // Update session back-stack: remove prior copy if present, append as newest
    for (int i = m_backStack.size() - 1; i >= 0; --i) {
        const QVariantMap m = m_backStack.at(i).toMap();
        if (m.value(QStringLiteral("serviceId")).toString() == sid
            && m.value(QStringLiteral("itemKey")).toString() == key) {
            m_backStack.removeAt(i);
            break;
        }
    }
    m_backStack.append(QVariantMap{
        {"serviceId", sid},
        {"itemKey", key},
        {"title", title.trimmed()},
        {"subtitle", subtitle.trimmed()},
        {"thumbnailUrl", thumbnailUrl.trimmed()},
        {"metaJson", metaJson.isEmpty() ? QStringLiteral("{}") : metaJson},
        {"playedAt", QDateTime::currentSecsSinceEpoch()},
    });
    refresh();
}

QVariantMap GlobalHistoryService::itemProgress(const QString &serviceId, const QString &itemKey) const
{
    if (!m_db) return {};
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

QVariantMap GlobalHistoryService::goBack()
{
    if (m_backStack.size() < 2) {
        return {};
    }
    m_backStack.removeLast();
    const QVariantMap target = m_backStack.last().toMap();
    m_navigatingBack = true;
    m_suppressKey = target.value(QStringLiteral("serviceId")).toString()
                    + QLatin1Char(':')
                    + target.value(QStringLiteral("itemKey")).toString();
    emit historyChanged();
    return target;
}

void GlobalHistoryService::removeItem(const QString &serviceId, const QString &itemKey)
{
    if (!m_db) return;
    const QString sid = serviceId.trimmed();
    const QString key = itemKey.trimmed();
    m_db->removeGlobalHistoryItem(sid, key);
    for (int i = m_backStack.size() - 1; i >= 0; --i) {
        const QVariantMap m = m_backStack.at(i).toMap();
        if (m.value(QStringLiteral("serviceId")).toString() == sid
            && m.value(QStringLiteral("itemKey")).toString() == key) {
            m_backStack.removeAt(i);
        }
    }
    refresh();
}

void GlobalHistoryService::clearAll()
{
    if (!m_db) return;
    m_db->clearGlobalHistory();
    m_backStack.clear();
    m_navigatingBack = false;
    m_suppressKey.clear();
    refresh();
}
