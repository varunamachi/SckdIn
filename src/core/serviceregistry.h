#pragma once

#include "serviceinterface.h"

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <functional>

class ServiceRegistry : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList services READ services NOTIFY servicesChanged)
    Q_PROPERTY(QStringList allLogs READ allLogs NOTIFY logsChanged)
    Q_PROPERTY(QString fullLogsText READ fullLogsText NOTIFY logsChanged)

public:
    using ConfigGetter = std::function<QString(const QString &key, const QString &defaultValue)>;
    using ConfigSetter = std::function<void(const QString &key, const QString &value)>;

    explicit ServiceRegistry(QObject *parent = nullptr);

    void setConfigStore(ConfigGetter getter, ConfigSetter setter);

    void registerService(ServiceInterface *service, bool defaultEnabled = false);
    ServiceInterface *serviceById(const QString &serviceId) const;
    QList<ServiceInterface *> serviceList() const { return m_services; }
    QVariantList services() const;

    QStringList allLogs() const { return m_logs; }
    QString fullLogsText() const { return m_logs.join('\n'); }

    void loadEnabledStates();
    void saveEnabledStates() const;

public slots:
    void setServiceEnabled(const QString &serviceId, bool enabled);
    void appendLog(const QString &serviceTag, const QString &message);

signals:
    void servicesChanged();
    void logsChanged();

private:
    static QString configPath();

    QList<ServiceInterface *> m_services;
    QHash<QString, bool> m_defaults;
    QStringList m_logs;
    ConfigGetter m_getConfig;
    ConfigSetter m_setConfig;
};
