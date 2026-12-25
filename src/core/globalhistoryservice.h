#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class FollowedChannelsDb;

class GlobalHistoryService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY historyChanged)
    Q_PROPERTY(int count READ count NOTIFY historyChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY historyChanged)

public:
    explicit GlobalHistoryService(QObject *parent = nullptr);

    void setDatabase(FollowedChannelsDb *db);

    QVariantList items() const { return m_items; }
    int count() const { return m_items.size(); }
    bool canGoBack() const { return m_backStack.size() >= 2; }

    Q_INVOKABLE QVariantMap goBack();
    Q_INVOKABLE QVariantMap itemProgress(const QString &serviceId, const QString &itemKey) const;

public slots:
    void refresh();
    void record(const QString &serviceId, const QString &itemKey,
                const QString &title, const QString &subtitle = QString(),
                const QString &thumbnailUrl = QString(),
                const QString &metaJson = QStringLiteral("{}"));
    void removeItem(const QString &serviceId, const QString &itemKey);
    void clearAll();

signals:
    void historyChanged();

private:
    FollowedChannelsDb *m_db = nullptr;
    QVariantList m_items;
    QVariantList m_backStack;
    bool m_navigatingBack = false;
    QString m_suppressKey;
};
