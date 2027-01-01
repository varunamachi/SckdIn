#include "resourcemonitor.h"
#include "debuglog.h"

#include <QThread>
#include <QtGlobal>

namespace {
constexpr const char* kConfigKey = "show_resource_usage";
constexpr int kSampleIntervalMs = 2000;
} // namespace

ResourceMonitor::ResourceMonitor(QObject* parent)
    : ResourceMonitor(createResourceSamplerBackend(), parent) {
}

ResourceMonitor::ResourceMonitor(
    std::unique_ptr<ResourceSamplerBackend> backend,
    QObject* parent)
    : QObject(parent)
    , m_backend(std::move(backend)) {
    m_timer.setInterval(kSampleIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &ResourceMonitor::sampleNow);
}

ResourceMonitor::~ResourceMonitor() = default;

void ResourceMonitor::setConfigStore(ConfigGetter getter, ConfigSetter setter) {
    m_getConfig = std::move(getter);
    m_setConfig = std::move(setter);
    if (m_getConfig) {
        const QString saved = m_getConfig(QString::fromLatin1(kConfigKey),
                                          QStringLiteral("0"));
        const bool on = (saved == QLatin1String("1")
                         || saved.compare(QLatin1String("true"),
                                          Qt::CaseInsensitive)
                             == 0);
        if (on != m_enabled) {
            m_enabled = on;
            emit enabledChanged(m_enabled);
            SCKD_LOG_INFO()
                << "[ResourceMonitor]" << (m_enabled ? "Enabled" : "Disabled")
                << "(backend=" << backendName() << ")";
        }
        if (m_enabled) {
            m_elapsed.restart();
            if (m_backend) {
                m_backend->resetBaseline();
            }
            sampleNow();
            m_timer.start();
        }
    }
}

void ResourceMonitor::setEnabled(bool enabled) {
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    if (m_setConfig) {
        m_setConfig(QString::fromLatin1(kConfigKey),
                    enabled ? QStringLiteral("1") : QStringLiteral("0"));
    }
    emit enabledChanged(m_enabled);
    SCKD_LOG_INFO() << "[ResourceMonitor]"
                    << (m_enabled ? "Enabled" : "Disabled")
                    << "(backend=" << backendName() << ")";

    if (m_enabled) {
        m_elapsed.restart();
        if (m_backend) {
            m_backend->resetBaseline();
        }
        sampleNow();
        m_timer.start();
    } else {
        m_timer.stop();
    }
}

QString ResourceMonitor::summaryText() const {
    const QString gpuStr = (m_gpuPercent >= 0)
        ? QStringLiteral("%1%").arg(m_gpuPercent)
        : QStringLiteral("N/A");
    return QStringLiteral("CPU %1%  •  RAM %2 MB  •  GPU %3")
        .arg(QString::number(m_cpuPercent, 'f', 1))
        .arg(qRound(m_memoryMB))
        .arg(gpuStr);
}

QString ResourceMonitor::backendName() const {
    return m_backend ? m_backend->name() : QStringLiteral("None");
}

qint64 ResourceMonitor::parseProcStatCpuTicks(const QByteArray& statLine) {
    const int rparen = statLine.lastIndexOf(')');
    if (rparen < 0) {
        return -1;
    }
    const QByteArray rest = statLine.mid(rparen + 1).trimmed();
    const QList<QByteArray> fields = rest.split(' ');
    // After ')': field 0 is state (proc field 3), utime is proc field 14
    // (index 11), stime is proc field 15 (index 12).
    if (fields.size() <= 12) {
        return -1;
    }
    bool okU = false;
    bool okS = false;
    const qint64 utime = fields[11].toLongLong(&okU);
    const qint64 stime = fields[12].toLongLong(&okS);
    if (!okU || !okS) {
        return -1;
    }
    return utime + stime;
}

double ResourceMonitor::parseProcStatusVmRssMB(const QByteArray& statusText) {
    const QList<QByteArray> lines = statusText.split('\n');
    for (const QByteArray& line : lines) {
        if (line.startsWith("VmRSS:")) {
            const QByteArray val = line.mid(6).trimmed();
            const QList<QByteArray> parts = val.split(' ');
            if (!parts.isEmpty()) {
                bool ok = false;
                const double kb = parts.first().toDouble(&ok);
                if (ok && kb >= 0.0) {
                    return kb / 1024.0;
                }
            }
            break;
        }
    }
    return 0.0;
}

double ResourceMonitor::computeCpuPercent(qint64 deltaProcTicks,
                                          qint64 clockTicksPerSec,
                                          double elapsedSecs,
                                          int cpuCount) {
    if (deltaProcTicks <= 0 || clockTicksPerSec <= 0 || elapsedSecs <= 0.0
        || cpuCount <= 0) {
        return 0.0;
    }
    const double procSecs = static_cast<double>(deltaProcTicks)
        / static_cast<double>(clockTicksPerSec);
    const double pct = (procSecs / (elapsedSecs * cpuCount)) * 100.0;
    return qBound(0.0, pct, 100.0);
}

void ResourceMonitor::sampleNow() {
    const int cpuCount = qMax(1, QThread::idealThreadCount());
    const double elapsedSecs = m_elapsed.isValid()
        ? (static_cast<double>(m_elapsed.elapsed()) / 1000.0)
        : 0.0;
    m_elapsed.restart();

    if (m_backend) {
        m_cpuPercent = m_backend->sampleCpuPercent(elapsedSecs, cpuCount);
        m_memoryMB = m_backend->sampleMemoryMB();
        m_gpuPercent = m_backend->sampleGpuPercent();
    } else {
        m_cpuPercent = 0.0;
        m_memoryMB = 0.0;
        m_gpuPercent = -1;
    }
    emit metricsChanged();
}
