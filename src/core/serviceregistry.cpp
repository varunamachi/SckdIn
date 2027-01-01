#include "serviceregistry.h"
#include "apppaths.h"
#include "buildinfo.h"
#include "debuglog.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QSysInfo>

ServiceRegistry::ServiceRegistry(QObject* parent)
    : QObject(parent) {
}

QString ServiceRegistry::configPath() {
    return SckdPaths::deviceConfigPath();
}

void ServiceRegistry::registerService(ServiceInterface* service,
                                      bool defaultEnabled) {
    if ((service == nullptr) || m_services.contains(service)) {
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
    connect(service, &ServiceInterface::diagnosticsChanged, this, [this]() {
        emit servicesChanged();
        emit diagnosticsChanged();
    });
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
    if (!m_groupOrder.contains(g.id)) {
        m_groupOrder.append(g.id);
    }
    emit serviceGroupsChanged();
    emit serviceGroupOrderChanged();
}

QStringList ServiceRegistry::serviceGroupOrder() const {
    QStringList order;
    for (const QString& id : m_groupOrder) {
        for (const auto& g : m_groups) {
            if (g.id == id) {
                order.append(id);
                break;
            }
        }
    }
    for (const auto& g : m_groups) {
        if (!order.contains(g.id)) {
            order.append(g.id);
        }
    }
    return order;
}

void ServiceRegistry::moveServiceGroup(int fromIndex, int toIndex) {
    QStringList order = serviceGroupOrder();
    if (fromIndex < 0 || fromIndex >= order.size() || toIndex < 0
        || toIndex >= order.size() || fromIndex == toIndex) {
        return;
    }
    order.move(fromIndex, toIndex);
    m_groupOrder = order;
    if (m_setConfig) {
        m_setConfig(QStringLiteral("service_group_order"),
                    m_groupOrder.join(','));
    }
    emit serviceGroupOrderChanged();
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
    const QStringList order = serviceGroupOrder();
    for (const QString& gid : order) {
        const ServiceGroupInfo* gPtr = nullptr;
        for (const auto& cand : m_groups) {
            if (cand.id == gid) {
                gPtr = &cand;
                break;
            }
        }
        if (gPtr == nullptr) {
            continue;
        }
        const auto& g = *gPtr;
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

QVariantList ServiceRegistry::allExportedServices() const {
    QVariantList out;
    for (const QString& sid : m_exportedOrder) {
        const auto it = m_exportedServices.constFind(sid);
        if (it == m_exportedServices.constEnd()) {
            continue;
        }
        QString accent = QStringLiteral("#38bdf8");
        for (const auto& g : m_groups) {
            if (g.id == it->groupId && !g.accentColor.isEmpty()) {
                accent = g.accentColor;
                break;
            }
        }
        out.append(QVariantMap{
            {"id", it->id},
            {"groupId", it->groupId},
            {"key", it->key},
            {"name", it->displayName},
            {"description", it->description},
            {"iconUrl", it->iconUrl},
            {"enabled", it->enabled},
            {"accentColor", accent},
        });
    }
    return out;
}

void ServiceRegistry::moveExportedService(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= m_exportedOrder.size() || toIndex < 0
        || toIndex >= m_exportedOrder.size() || fromIndex == toIndex) {
        return;
    }
    m_exportedOrder.move(fromIndex, toIndex);
    if (m_setConfig) {
        m_setConfig(QStringLiteral("exported_service_order"),
                    m_exportedOrder.join(','));
    }
    emit serviceGroupsChanged();
    emit servicesChanged();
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
        const QString orderRaw = m_getConfig(QStringLiteral("service_group_"
                                                            "order"),
                                             QString());
        if (!orderRaw.isEmpty()) {
            m_groupOrder = orderRaw.split(',', Qt::SkipEmptyParts);
        }
        const QString expOrderRaw = m_getConfig(QStringLiteral("exported_"
                                                               "service_order"),
                                                QString());
        if (!expOrderRaw.isEmpty()) {
            const QStringList saved = expOrderRaw.split(',',
                                                        Qt::SkipEmptyParts);
            QStringList merged;
            for (const QString& sid : saved) {
                if (m_exportedServices.contains(sid) && !merged.contains(sid)) {
                    merged.append(sid);
                }
            }
            for (const QString& sid : m_exportedOrder) {
                if (!merged.contains(sid)) {
                    merged.append(sid);
                }
            }
            m_exportedOrder = merged;
        }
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
    if ((s == nullptr) || s->isEnabled() == enabled) {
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
        if (s != nullptr) {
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

namespace {
QVariantMap makeDiagEntry(const QString& label,
                          const QString& value,
                          const QString& tone = QStringLiteral("default"),
                          bool mono = false) {
    return QVariantMap{
        {QStringLiteral("label"), label},
        {QStringLiteral("value"), value},
        {QStringLiteral("tone"), tone},
        {QStringLiteral("mono"), mono},
    };
}

QString formatDiagValue(const QVariant& val) {
    if (val.typeId() == QMetaType::Bool) {
        return val.toBool() ? QStringLiteral("Yes") : QStringLiteral("No");
    }
    return val.toString();
}
} // namespace

void ServiceRegistry::registerDiagnosticSection(const QString& id,
                                                const QString& title,
                                                const QString& category,
                                                DiagnosticProvider provider,
                                                const QString& accentColor) {
    const QString cleanId = id.trimmed();
    if (cleanId.isEmpty()) {
        return;
    }
    for (DiagnosticSection& sec : m_diagnosticSections) {
        if (sec.id == cleanId) {
            sec.title = title;
            sec.category = category;
            sec.accentColor = accentColor;
            sec.provider = std::move(provider);
            sec.staticEntries.clear();
            emit diagnosticsChanged();
            return;
        }
    }
    m_diagnosticSections.append(DiagnosticSection{
        cleanId,
        title,
        category.isEmpty() ? QStringLiteral("subsystem") : category,
        accentColor.isEmpty() ? QStringLiteral("#38bdf8") : accentColor,
        std::move(provider),
        {},
    });
    emit diagnosticsChanged();
}

void ServiceRegistry::registerDiagnosticEntry(const QString& id,
                                              const QString& title,
                                              const QString& category,
                                              const QVariantList& entries,
                                              const QString& accentColor) {
    const QString cleanId = id.trimmed();
    if (cleanId.isEmpty()) {
        return;
    }
    for (DiagnosticSection& sec : m_diagnosticSections) {
        if (sec.id == cleanId) {
            sec.title = title;
            sec.category = category;
            sec.accentColor = accentColor;
            sec.provider = nullptr;
            sec.staticEntries = entries;
            emit diagnosticsChanged();
            return;
        }
    }
    m_diagnosticSections.append(DiagnosticSection{
        cleanId,
        title,
        category.isEmpty() ? QStringLiteral("plugin") : category,
        accentColor.isEmpty() ? QStringLiteral("#a78bfa") : accentColor,
        nullptr,
        entries,
    });
    emit diagnosticsChanged();
}

QVariantList ServiceRegistry::diagnosticSections() const {
    QVariantList out;

    // 1. Platform & Runtime section
    const QString buildType = QString::fromLatin1(
        SckdBuildInfo::buildTypeName());
    QVariantList platformEntries;
    platformEntries.append(
        makeDiagEntry(QStringLiteral("App"),
                      QStringLiteral("%1 %2").arg(
                          QCoreApplication::applicationName().isEmpty()
                              ? QStringLiteral("SckdIn")
                              : QCoreApplication::applicationName(),
                          QCoreApplication::applicationVersion().isEmpty()
                              ? QStringLiteral("dev")
                              : QCoreApplication::applicationVersion())));
    platformEntries.append(makeDiagEntry(QStringLiteral("Build Type"),
                                         buildType,
                                         SckdBuildInfo::isDebugBuild()
                                             ? QStringLiteral("warn")
                                             : QStringLiteral("ok"),
                                         true));
    platformEntries.append(makeDiagEntry(QStringLiteral("OS / Kernel"),
                                         QStringLiteral("%1 (%2 %3)")
                                             .arg(QSysInfo::prettyProductName(),
                                                  QSysInfo::kernelType(),
                                                  QSysInfo::kernelVersion())));
    platformEntries.append(makeDiagEntry(QStringLiteral("Architecture"),
                                         QSysInfo::currentCpuArchitecture(),
                                         QStringLiteral("default"),
                                         true));
    platformEntries.append(makeDiagEntry(QStringLiteral("Qt Runtime"),
                                         QString::fromLatin1(qVersion()),
                                         QStringLiteral("accent"),
                                         true));
    platformEntries.append(
        makeDiagEntry(QStringLiteral("Log Level"),
                      SckdDebug::logLevelToString(SckdDebug::logLevel()),
                      QStringLiteral("accent"),
                      true));
#ifdef HAVE_LIBMPV
    platformEntries.append(makeDiagEntry(QStringLiteral("libmpv"),
                                         QStringLiteral("Compiled in"),
                                         QStringLiteral("ok")));
#else
    platformEntries.append(makeDiagEntry(QStringLiteral("libmpv"),
                                         QStringLiteral("Unavailable"),
                                         QStringLiteral("error")));
#endif
    platformEntries.append(makeDiagEntry(
        QStringLiteral("Data Dir"),
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),
        QStringLiteral("default"),
        true));
    platformEntries.append(makeDiagEntry(
        QStringLiteral("Cache Dir"),
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation),
        QStringLiteral("default"),
        true));

    out.append(QVariantMap{
        {QStringLiteral("id"), QStringLiteral("platform")},
        {QStringLiteral("title"), QStringLiteral("Platform & Runtime")},
        {QStringLiteral("category"), QStringLiteral("platform")},
        {QStringLiteral("status"), QStringLiteral("ok")},
        {QStringLiteral("accentColor"), QStringLiteral("#38bdf8")},
        {QStringLiteral("entries"), platformEntries},
    });

    // 2. Registered service plugins (automatic from ServiceInterface)
    for (ServiceInterface* s : m_services) {
        if (s == nullptr) {
            continue;
        }
        QVariantList entries;
        const bool enabled = s->isEnabled();
        entries.append(makeDiagEntry(
            QStringLiteral("State"),
            enabled ? QStringLiteral("Enabled") : QStringLiteral("Disabled"),
            enabled ? QStringLiteral("ok") : QStringLiteral("default")));
        if (!s->statusMessage().isEmpty()) {
            entries.append(
                makeDiagEntry(QStringLiteral("Status"), s->statusMessage()));
        }
        if (s->isPlaybackActive() && !s->mediaTitle().isEmpty()) {
            entries.append(makeDiagEntry(QStringLiteral("Active Playback"),
                                         s->mediaTitle(),
                                         QStringLiteral("accent")));
        }
        const QVariantMap diag = s->diagnostics();
        for (auto it = diag.constBegin(); it != diag.constEnd(); ++it) {
            const QString key = it.key();
            if (key == QLatin1String("enabled")
                || key == QLatin1String("status")
                || key == QLatin1String("lastError")) {
                continue;
            }
            const QString valStr = formatDiagValue(it.value());
            if (valStr.isEmpty()) {
                continue;
            }
            const bool isMono = key.contains(QLatin1String("Path"),
                                             Qt::CaseInsensitive)
                || key.contains(QLatin1String("Dir"), Qt::CaseInsensitive)
                || key.contains(QLatin1String("endpoint"), Qt::CaseInsensitive)
                || key.contains(QLatin1String("url"), Qt::CaseInsensitive)
                || key.contains(QLatin1String("quality"), Qt::CaseInsensitive);
            entries.append(
                makeDiagEntry(key, valStr, QStringLiteral("default"), isMono));
        }
        const QString err = s->errorMessage();
        if (!err.isEmpty()) {
            entries.append(makeDiagEntry(
                QStringLiteral("Last Error"), err, QStringLiteral("error")));
        }

        const QString status = !err.isEmpty()
            ? QStringLiteral("error")
            : (enabled ? QStringLiteral("ok") : QStringLiteral("disabled"));
        out.append(QVariantMap{
            {QStringLiteral("id"),
             QStringLiteral("service:%1").arg(s->serviceId())},
            {QStringLiteral("title"), s->displayName()},
            {QStringLiteral("category"), QStringLiteral("service")},
            {QStringLiteral("status"), status},
            {QStringLiteral("accentColor"), QStringLiteral("#34d399")},
            {QStringLiteral("entries"), entries},
        });
    }

    // 3. Custom subsystem / plugin sections
    for (const DiagnosticSection& sec : m_diagnosticSections) {
        const QVariantList entries = sec.provider ? sec.provider()
                                                  : sec.staticEntries;
        out.append(QVariantMap{
            {QStringLiteral("id"), sec.id},
            {QStringLiteral("title"), sec.title},
            {QStringLiteral("category"), sec.category},
            {QStringLiteral("status"), QStringLiteral("ok")},
            {QStringLiteral("accentColor"), sec.accentColor},
            {QStringLiteral("entries"), entries},
        });
    }

    return out;
}

void ServiceRegistry::refreshDiagnostics() {
    emit diagnosticsChanged();
}

QString ServiceRegistry::formatDiagnosticsReport() const {
    QStringList lines;
    lines.append(QStringLiteral("=== SckdIn Diagnostics Report ==="));
    lines.append(QStringLiteral("Generated: %1")
                     .arg(QDateTime::currentDateTime().toString(Qt::ISODate)));
    lines.append(QString());

    const QVariantList sections = diagnosticSections();
    for (const QVariant& item : sections) {
        const QVariantMap sec = item.toMap();
        lines.append(
            QStringLiteral("[%1] (%2)")
                .arg(sec.value(QStringLiteral("title")).toString(),
                     sec.value(QStringLiteral("category")).toString()));
        const QVariantList entries = sec.value(QStringLiteral("entries"))
                                         .toList();
        for (const QVariant& ev : entries) {
            const QVariantMap e = ev.toMap();
            lines.append(QStringLiteral("  %1: %2")
                             .arg(e.value(QStringLiteral("label")).toString(),
                                  e.value(QStringLiteral("value")).toString()));
        }
        lines.append(QString());
    }

    if (!m_logs.isEmpty()) {
        lines.append(QStringLiteral("=== Recent Activity Log ==="));
        for (const QString& line : m_logs) {
            lines.append(line);
        }
    }
    return lines.join('\n');
}

QVariantList ServiceRegistry::runSelfTest() {
    QVariantList results;
    auto addResult = [&results](const QString& name,
                                const QString& status,
                                const QString& detail) {
        results.append(QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("status"), status}, // "ok" | "warn" | "error"
            {QStringLiteral("detail"), detail},
        });
    };

    // 1. App data directory exists & is writable
    const QString dataDir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir dir(dataDir);
    if (dir.exists() || dir.mkpath(QStringLiteral("."))) {
        addResult(QStringLiteral("App Data Directory"),
                  QStringLiteral("ok"),
                  dataDir);
    } else {
        addResult(QStringLiteral("App Data Directory"),
                  QStringLiteral("error"),
                  QStringLiteral("Cannot create/write %1").arg(dataDir));
    }

    // 2. Registered service plugins
    if (!m_services.isEmpty()) {
        addResult(QStringLiteral("Service Plugins"),
                  QStringLiteral("ok"),
                  QStringLiteral("%1 registered").arg(m_services.size()));
    } else {
        addResult(QStringLiteral("Service Plugins"),
                  QStringLiteral("error"),
                  QStringLiteral("No services registered"));
    }

    // 3. Modular diagnostic sections
    const QVariantList sections = diagnosticSections();
    addResult(QStringLiteral("Diagnostics Registry"),
              sections.isEmpty() ? QStringLiteral("error")
                                 : QStringLiteral("ok"),
              QStringLiteral("%1 section(s) active").arg(sections.size()));

    // 4. Logging & build mode
    addResult(QStringLiteral("Logging & Build"),
              QStringLiteral("ok"),
              QStringLiteral("%1 (logLevel=%2)")
                  .arg(QString::fromLatin1(SckdBuildInfo::buildTypeName()),
                       SckdDebug::logLevelToString(SckdDebug::logLevel())));

    // 5. libmpv compile-time status
#ifdef HAVE_LIBMPV
    addResult(QStringLiteral("libmpv Engine"),
              QStringLiteral("ok"),
              QStringLiteral("Compiled in"));
#else
    addResult(QStringLiteral("libmpv Engine"),
              QStringLiteral("warn"),
              QStringLiteral("Not compiled in (stub mode)"));
#endif

    // 6. Optional helper binaries
    for (const QString& tool : {QStringLiteral("yt-dlp"),
                                QStringLiteral("ffmpeg"),
                                QStringLiteral("parec")}) {
        const QString found = QStandardPaths::findExecutable(tool);
        addResult(
            QStringLiteral("Tool: %1").arg(tool),
            found.isEmpty() ? QStringLiteral("warn") : QStringLiteral("ok"),
            found.isEmpty() ? QStringLiteral("Not found in PATH") : found);
    }

    m_selfTestResults = results;
    SCKD_LOG_INFO() << "[SelfTest] Completed" << results.size() << "check(s)";
    emit selfTestResultsChanged();
    return results;
}
