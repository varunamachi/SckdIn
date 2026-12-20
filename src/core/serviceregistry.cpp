#include "serviceregistry.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

ServiceRegistry::ServiceRegistry(QObject *parent)
    : QObject(parent)
{
}

QString ServiceRegistry::configPath()
{
    const QString cfgBase = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString dir = QDir(cfgBase).filePath("SckdIn");
    QDir().mkpath(dir);
    return QDir(dir).filePath("device.json");
}

void ServiceRegistry::registerService(ServiceInterface *service, bool defaultEnabled)
{
    if (!service || m_services.contains(service)) {
        return;
    }
    m_services.append(service);
    m_defaults.insert(service->serviceId(), defaultEnabled);
    service->setEnabled(defaultEnabled);

    connect(service, &ServiceInterface::logMessage, this, [this, service](const QString &msg) {
        appendLog(service->displayName(), msg);
    });
    connect(service, &ServiceInterface::playbackStarted, this, [this, service]() {
        for (ServiceInterface *other : m_services) {
            if (other != service) {
                other->pausePlayback();
            }
        }
    });
    connect(service, &ServiceInterface::enabledChanged, this, &ServiceRegistry::servicesChanged);
    connect(service, &ServiceInterface::diagnosticsChanged, this, &ServiceRegistry::servicesChanged);
    emit servicesChanged();
}

ServiceInterface *ServiceRegistry::serviceById(const QString &serviceId) const
{
    const QString sid = serviceId.trimmed().toLower();
    for (ServiceInterface *s : m_services) {
        if (s->serviceId().compare(sid, Qt::CaseInsensitive) == 0) {
            return s;
        }
    }
    return nullptr;
}

QVariantList ServiceRegistry::services() const
{
    QVariantList out;
    for (ServiceInterface *s : m_services) {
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

void ServiceRegistry::setConfigStore(ConfigGetter getter, ConfigSetter setter)
{
    m_getConfig = std::move(getter);
    m_setConfig = std::move(setter);
}

void ServiceRegistry::loadEnabledStates()
{
    QJsonObject enabledMap;
    if (m_getConfig) {
        const QString raw = m_getConfig(QStringLiteral("enabled_services"), QString());
        if (!raw.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8());
            if (doc.isObject()) {
                enabledMap = doc.object();
            }
        }
    }

    for (ServiceInterface *s : m_services) {
        const QString id = s->serviceId();
        const bool fallback = m_defaults.value(id, false);
        bool enabled = fallback;
        if (enabledMap.contains(id)) {
            enabled = enabledMap.value(id).toBool(fallback);
        } else if (id == QLatin1String("audioaddict") && enabledMap.contains(QStringLiteral("difm"))) {
            enabled = enabledMap.value(QStringLiteral("difm")).toBool(fallback);
        }
        s->setEnabled(enabled);
    }
    emit servicesChanged();
}

void ServiceRegistry::saveEnabledStates() const
{
    QJsonObject enabledMap;
    for (ServiceInterface *s : m_services) {
        enabledMap[s->serviceId()] = s->isEnabled();
    }
    if (m_setConfig) {
        m_setConfig(QStringLiteral("enabled_services"),
                    QString::fromUtf8(QJsonDocument(enabledMap).toJson(QJsonDocument::Compact)));
    }
}

void ServiceRegistry::setServiceEnabled(const QString &serviceId, bool enabled)
{
    ServiceInterface *s = serviceById(serviceId);
    if (!s || s->isEnabled() == enabled) {
        return;
    }
    s->setEnabled(enabled);
    saveEnabledStates();
    appendLog(s->displayName(), enabled ? QStringLiteral("Service enabled.") : QStringLiteral("Service disabled."));
    emit servicesChanged();
}

void ServiceRegistry::appendLog(const QString &serviceTag, const QString &message)
{
    const QString line = serviceTag.isEmpty() ? message : QString("[%1] %2").arg(serviceTag, message);
    m_logs.append(line);
    if (m_logs.size() > 200) {
        m_logs.removeFirst();
    }
    emit logsChanged();
}
