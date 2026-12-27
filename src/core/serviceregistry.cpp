#include "serviceregistry.h"
#include "apppaths.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

ServiceRegistry::ServiceRegistry(QObject* parent)
    : QObject(parent) {
}

QString ServiceRegistry::configPath() {
    return SckdPaths::deviceConfigPath();
}

void ServiceRegistry::registerService(ServiceInterface* service,
                                      bool defaultEnabled) {
    if (!service || m_services.contains(service)) {
        return;
    }
    m_services.append(service);
    m_defaults.insert(service->serviceId(), defaultEnabled);
    service->setEnabled(defaultEnabled);

    connect(service,
            &ServiceInterface::logMessage,
            this,
            [this, service](const QString& msg) {
                appendLog(service->displayName(), msg);
            });
    connect(
        service, &ServiceInterface::playbackStarted, this, [this, service]() {
            if (m_activeService != service) {
                m_activeService = service;
                emit activeServiceChanged(service);
            }
            for (ServiceInterface* other : m_services) {
                if (other != service) {
                    other->pausePlayback();
                }
            }
        });
    connect(service,
            &ServiceInterface::enabledChanged,
            this,
            &ServiceRegistry::servicesChanged);
    connect(service,
            &ServiceInterface::diagnosticsChanged,
            this,
            &ServiceRegistry::servicesChanged);
    emit servicesChanged();
}

void ServiceRegistry::registerServiceGroup(
    const ServiceGroupInfo& group,
    const QList<ExportedServiceInfo>& exportedServices) {
    ServiceGroupInfo g = group;
    g.serviceIds.clear();
    for (ExportedServiceInfo info : exportedServices) {
        info.groupId = g.id;
        info.enabled = info.defaultEnabled;
        if (!m_exportedServices.contains(info.id)) {
            m_exportedOrder.append(info.id);
        }
        m_exportedServices.insert(info.id, info);
        g.serviceIds.append(info.id);
    }

    bool replaced = false;
    for (int i = 0; i < m_groups.size(); ++i) {
        if (m_groups[i].id == g.id) {
            m_groups[i] = g;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_groups.append(g);
    }
    emit serviceGroupsChanged();
}

ServiceInterface* ServiceRegistry::serviceById(const QString& serviceId) const {
    const QString sid = serviceId.trimmed().toLower();
    for (ServiceInterface* s : m_services) {
        if (s->serviceId().compare(sid, Qt::CaseInsensitive) == 0) {
            return s;
        }
    }
    return nullptr;
}

QVariantList ServiceRegistry::services() const {
    QVariantList out;
    for (ServiceInterface* s : m_services) {
        out.append(QVariantMap{
            {"id", s->serviceId()},
            {"name", s->displayName()},
            {"description", s->description()},
            {"iconUrl", s->iconUrl()},
            {"enabled", s->isEnabled()},
            {"status", s->statusMessage()},
            {"error", s->errorMessage()},
            {"diagnostics", s->diagnostics()},
        });
    }
    return out;
}

QVariantList ServiceRegistry::servicesInGroup(const QString& groupId) const {
    QVariantList out;
    for (const auto& g : m_groups) {
        if (g.id != groupId)
            continue;
        for (const QString& sid : g.serviceIds) {
            const auto it = m_exportedServices.constFind(sid);
            if (it == m_exportedServices.constEnd())
                continue;
            out.append(QVariantMap{
                {"id", it->id},
                {"groupId", it->groupId},
                {"key", it->key},
                {"name", it->displayName},
                {"description", it->description},
                {"iconUrl", it->iconUrl},
                {"enabled", it->enabled},
            });
        }
        break;
    }
    return out;
}

QVariantList ServiceRegistry::serviceGroups() const {
    QVariantList out;
    for (const auto& g : m_groups) {
        const QVariantList children = servicesInGroup(g.id);
        bool anyEnabled = false;
        int enabledCount = 0;
        for (const QVariant& cv : children) {
            if (cv.toMap().value("enabled").toBool()) {
                anyEnabled = true;
                ++enabledCount;
            }
        }
        out.append(QVariantMap{
            {"id", g.id},
            {"name", g.displayName},
            {"description", g.description},
            {"iconText", g.iconText},
            {"accentColor", g.accentColor},
            {"enabled", anyEnabled},
            {"enabledCount", enabledCount},
            {"totalCount", children.size()},
            {"services", children},
        });
    }
    return out;
}

QVariantList ServiceRegistry::enabledExportedServices() const {
    QVariantList out;
    for (const QString& sid : m_exportedOrder) {
        const auto it = m_exportedServices.constFind(sid);
        if (it != m_exportedServices.constEnd() && it->enabled) {
            out.append(QVariantMap{
                {"id", it->id},
                {"groupId", it->groupId},
                {"key", it->key},
                {"name", it->displayName},
                {"description", it->description},
                {"iconUrl", it->iconUrl},
                {"enabled", it->enabled},
            });
        }
    }
    return out;
}

bool ServiceRegistry::isExportedServiceEnabled(const QString& serviceId) const {
    const auto it = m_exportedServices.constFind(serviceId);
    if (it != m_exportedServices.constEnd()) {
        return it->enabled;
    }
    if (ServiceInterface* s = serviceById(serviceId)) {
        return s->isEnabled();
    }
    return false;
}

bool ServiceRegistry::isGroupEnabled(const QString& groupId) const {
    for (const auto& g : m_groups) {
        if (g.id != groupId)
            continue;
        for (const QString& sid : g.serviceIds) {
            if (m_exportedServices.value(sid).enabled) {
                return true;
            }
        }
        return false;
    }
    return false;
}

void ServiceRegistry::setConfigStore(ConfigGetter getter, ConfigSetter setter) {
    m_getConfig = std::move(getter);
    m_setConfig = std::move(setter);
}

void ServiceRegistry::syncLegacyServiceEnabled(const QString& groupId) {
    if (ServiceInterface* s = serviceById(groupId)) {
        s->setEnabled(isGroupEnabled(groupId));
    }
}

void ServiceRegistry::loadEnabledStates() {
    QJsonObject enabledMap;
    if (m_getConfig) {
        const QString raw = m_getConfig(QStringLiteral("enabled_services"),
                                        QString());
        if (!raw.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8());
            if (doc.isObject()) {
                enabledMap = doc.object();
            }
        }
    }

    // Legacy group-level fallback for AudioAddict ("difm" or "audioaddict")
    const bool hasLegacyAa = enabledMap.contains(QStringLiteral("audioaddict"))
        || enabledMap.contains(QStringLiteral("difm"));
    const bool legacyAaVal = enabledMap.contains(QStringLiteral("audioaddict"))
        ? enabledMap.value(QStringLiteral("audioaddict")).toBool(false)
        : enabledMap.value(QStringLiteral("difm")).toBool(false);

    for (auto it = m_exportedServices.begin(); it != m_exportedServices.end();
         ++it) {
        bool enabled = it->defaultEnabled;
        if (enabledMap.contains(it->id)) {
            enabled = enabledMap.value(it->id).toBool(it->defaultEnabled);
        } else if (it->groupId == QLatin1String("audioaddict") && hasLegacyAa) {
            enabled = legacyAaVal;
        }
        it->enabled = enabled;
    }

    for (ServiceInterface* s : m_services) {
        const QString id = s->serviceId();
        if (isGroupEnabled(id)) {
            s->setEnabled(true);
        } else {
            bool hasGroup = false;
            for (const auto& g : m_groups) {
                if (g.id == id) {
                    hasGroup = true;
                    break;
                }
            }
            if (hasGroup) {
                s->setEnabled(false);
            } else {
                const bool fallback = m_defaults.value(id, false);
                s->setEnabled(enabledMap.contains(id)
                                  ? enabledMap.value(id).toBool(fallback)
                                  : fallback);
            }
        }
    }
    emit servicesChanged();
    emit serviceGroupsChanged();
}

void ServiceRegistry::saveEnabledStates() const {
    QJsonObject enabledMap;
    for (ServiceInterface* s : m_services) {
        enabledMap[s->serviceId()] = s->isEnabled();
    }
    for (auto it = m_exportedServices.constBegin();
         it != m_exportedServices.constEnd();
         ++it) {
        enabledMap[it.key()] = it.value().enabled;
    }
    if (m_setConfig) {
        m_setConfig(
            QStringLiteral("enabled_services"),
            QString::fromUtf8(
                QJsonDocument(enabledMap).toJson(QJsonDocument::Compact)));
    }
}

void ServiceRegistry::setServiceEnabled(const QString& serviceId,
                                        bool enabled) {
    if (m_exportedServices.contains(serviceId)) {
        setExportedServiceEnabled(serviceId, enabled);
        return;
    }
    for (const auto& g : m_groups) {
        if (g.id == serviceId) {
            setGroupEnabled(serviceId, enabled);
            return;
        }
    }
    ServiceInterface* s = serviceById(serviceId);
    if (!s || s->isEnabled() == enabled) {
        return;
    }
    s->setEnabled(enabled);
    saveEnabledStates();
    appendLog(s->displayName(),
              enabled ? QStringLiteral("Service enabled.")
                      : QStringLiteral("Service disabled."));
    emit servicesChanged();
}

void ServiceRegistry::setExportedServiceEnabled(const QString& serviceId,
                                                bool enabled) {
    auto it = m_exportedServices.find(serviceId);
    if (it == m_exportedServices.end() || it->enabled == enabled) {
        return;
    }
    it->enabled = enabled;
    const QString groupId = it->groupId;
    const QString name = it->displayName;
    syncLegacyServiceEnabled(groupId);
    saveEnabledStates();
    appendLog(name,
              enabled ? QStringLiteral("Service enabled.")
                      : QStringLiteral("Service disabled."));
    emit exportedServiceEnabledChanged(serviceId, enabled);
    emit serviceGroupsChanged();
    emit servicesChanged();
}

void ServiceRegistry::setGroupEnabled(const QString& groupId, bool enabled) {
    bool changed = false;
    for (const auto& g : m_groups) {
        if (g.id != groupId)
            continue;
        for (const QString& sid : g.serviceIds) {
            auto it = m_exportedServices.find(sid);
            if (it != m_exportedServices.end() && it->enabled != enabled) {
                it->enabled = enabled;
                changed = true;
                emit exportedServiceEnabledChanged(sid, enabled);
            }
        }
        break;
    }
    syncLegacyServiceEnabled(groupId);
    if (changed) {
        saveEnabledStates();
        appendLog(groupId,
                  enabled ? QStringLiteral("Service group enabled.")
                          : QStringLiteral("Service group disabled."));
        emit serviceGroupsChanged();
        emit servicesChanged();
    }
}

void ServiceRegistry::applyAudioFilter(const QString& af) {
    for (ServiceInterface* s : m_services) {
        if (s) {
            s->setAudioFilter(af);
        }
    }
}

void ServiceRegistry::appendLog(const QString& serviceTag,
                                const QString& message) {
    const QString line = serviceTag.isEmpty()
        ? message
        : QString("[%1] %2").arg(serviceTag, message);
    m_logs.append(line);
    if (m_logs.size() > 200) {
        m_logs.removeFirst();
    }
    emit logsChanged();
}
