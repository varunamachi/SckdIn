#pragma once

#include "serviceinterface.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <functional>

struct ExportedServiceInfo {
    QString id; // e.g. "youtube", "aa:di"
    QString groupId; // e.g. "youtube", "audioaddict"
    QString key; // e.g. "youtube", "di"
    QString displayName;
    QString description;
    QString iconUrl;
    bool defaultEnabled = false;
    bool enabled = false;
};

struct ServiceGroupInfo {
    QString id; // e.g. "youtube", "audioaddict"
    QString displayName; // e.g. "YouTube", "AudioAddict"
    QString description;
    QString iconText; // e.g. "▶", "♪"
    QString accentColor; // e.g. "#ef4444", "#38bdf8"
    QStringList serviceIds;
};

class ServiceRegistry : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList services READ services NOTIFY servicesChanged)
    Q_PROPERTY(QVariantList serviceGroups READ serviceGroups NOTIFY
                   serviceGroupsChanged)
    Q_PROPERTY(QStringList serviceGroupOrder READ serviceGroupOrder NOTIFY
                   serviceGroupOrderChanged)
    Q_PROPERTY(QVariantList audioAddictServices READ audioAddictServices NOTIFY
                   serviceGroupsChanged)
    Q_PROPERTY(QVariantList enabledExportedServices READ enabledExportedServices
                   NOTIFY serviceGroupsChanged)
    Q_PROPERTY(QVariantList allExportedServices READ allExportedServices NOTIFY
                   serviceGroupsChanged)
    Q_PROPERTY(ServiceInterface* activeService READ activeService NOTIFY
                   activeServiceChanged)
    Q_PROPERTY(QStringList allLogs READ allLogs NOTIFY logsChanged)
    Q_PROPERTY(QString fullLogsText READ fullLogsText NOTIFY logsChanged)
    Q_PROPERTY(QVariantList diagnosticSections READ diagnosticSections NOTIFY
                   diagnosticsChanged)
    Q_PROPERTY(QVariantList selfTestResults READ selfTestResults NOTIFY
                   selfTestResultsChanged)

public:
    using ConfigGetter = std::function<QString(const QString& key,
                                               const QString& defaultValue)>;
    using ConfigSetter = std::function<void(const QString& key,
                                            const QString& value)>;

    explicit ServiceRegistry(QObject* parent = nullptr);

    void setConfigStore(ConfigGetter getter, ConfigSetter setter);

    void registerService(ServiceInterface* service,
                         bool defaultEnabled = false);
    void registerServiceGroup(
        const ServiceGroupInfo& group,
        const QList<ExportedServiceInfo>& exportedServices);

    ServiceInterface* serviceById(const QString& serviceId) const;
    ServiceInterface* activeService() const {
        return m_activeService;
    }
    QList<ServiceInterface*> serviceList() const {
        return m_services;
    }
    QVariantList services() const;
    QVariantList serviceGroups() const;
    QVariantList audioAddictServices() const {
        return servicesInGroup(QStringLiteral("audioaddict"));
    }
    QVariantList enabledExportedServices() const;
    QVariantList allExportedServices() const;
    Q_INVOKABLE void moveExportedService(int fromIndex, int toIndex);

    Q_INVOKABLE bool isExportedServiceEnabled(const QString& serviceId) const;
    Q_INVOKABLE bool isGroupEnabled(const QString& groupId) const;
    Q_INVOKABLE QVariantList servicesInGroup(const QString& groupId) const;
    QStringList serviceGroupOrder() const;
    Q_INVOKABLE void moveServiceGroup(int fromIndex, int toIndex);

    QStringList allLogs() const {
        return m_logs;
    }
    QString fullLogsText() const {
        return m_logs.join('\n');
    }

    using DiagnosticProvider = std::function<QVariantList()>;
    void registerDiagnosticSection(const QString& id,
                                   const QString& title,
                                   const QString& category,
                                   DiagnosticProvider provider,
                                   const QString& accentColor = QString());
    Q_INVOKABLE void registerDiagnosticEntry(
        const QString& id,
        const QString& title,
        const QString& category,
        const QVariantList& entries,
        const QString& accentColor = QString());
    Q_INVOKABLE QVariantList diagnosticSections() const;
    Q_INVOKABLE void refreshDiagnostics();
    Q_INVOKABLE QString formatDiagnosticsReport() const;
    QVariantList selfTestResults() const {
        return m_selfTestResults;
    }
    Q_INVOKABLE QVariantList runSelfTest();

    void loadEnabledStates();
    void saveEnabledStates() const;

public slots:
    void setServiceEnabled(const QString& serviceId, bool enabled);
    void setExportedServiceEnabled(const QString& serviceId, bool enabled);
    void setGroupEnabled(const QString& groupId, bool enabled);
    void applyAudioFilter(const QString& af);
    void appendLog(const QString& serviceTag, const QString& message);

signals:
    void servicesChanged();
    void serviceGroupsChanged();
    void serviceGroupOrderChanged();
    void activeServiceChanged(ServiceInterface* service);
    void exportedServiceEnabledChanged(const QString& serviceId, bool enabled);
    void logsChanged();
    void diagnosticsChanged();
    void selfTestResultsChanged();

private:
    static QString configPath();
    void syncLegacyServiceEnabled(const QString& groupId);

    QList<ServiceInterface*> m_services;
    ServiceInterface* m_activeService = nullptr;
    QHash<QString, bool> m_defaults;
    QList<ServiceGroupInfo> m_groups;
    QStringList m_groupOrder;
    QHash<QString, ExportedServiceInfo> m_exportedServices;
    QStringList m_exportedOrder;
    QStringList m_logs;
    struct DiagnosticSection {
        QString id;
        QString title;
        QString category;
        QString accentColor;
        DiagnosticProvider provider;
        QVariantList staticEntries;
    };
    QList<DiagnosticSection> m_diagnosticSections;
    QVariantList m_selfTestResults;
    ConfigGetter m_getConfig;
    ConfigSetter m_setConfig;
};
