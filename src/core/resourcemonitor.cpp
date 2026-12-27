#include "resourcemonitor.h"

#include <QDir>
#include <QFile>
#include <QThread>
#include <QtGlobal>

#if defined(Q_OS_LINUX)
    #include <unistd.h>
#elif defined(Q_OS_WIN)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <psapi.h>
    #include <windows.h>
#elif defined(Q_OS_MACOS)
    #include <mach/mach.h>
    #include <sys/resource.h>
#endif

namespace {
constexpr const char* kConfigKey = "show_resource_usage";
constexpr int kSampleIntervalMs = 2000;
} // namespace

ResourceMonitor::ResourceMonitor(QObject* parent)
    : QObject(parent) {
    m_timer.setInterval(kSampleIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &ResourceMonitor::sampleNow);
}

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
        }
        if (m_enabled) {
            resetCpuBaseline();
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

    if (m_enabled) {
        resetCpuBaseline();
        sampleNow();
        m_timer.start();
    } else {
        m_timer.stop();
        m_hasBaseline = false;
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

void ResourceMonitor::resetCpuBaseline() {
    m_elapsed.restart();
    m_hasBaseline = false;

#if defined(Q_OS_LINUX)
    QFile f(QStringLiteral("/proc/self/stat"));
    if (f.open(QIODevice::ReadOnly)) {
        const qint64 ticks = parseProcStatCpuTicks(f.readAll());
        if (ticks >= 0) {
            m_lastProcTicks = ticks;
            m_hasBaseline = true;
        }
    }
#elif defined(Q_OS_WIN)
    FILETIME creation, exit, kernel, user;
    if (GetProcessTimes(
            GetCurrentProcess(), &creation, &exit, &kernel, &user)) {
        ULARGE_INTEGER k, u;
        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;
        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;
        m_lastProcTime100ns = k.QuadPart + u.QuadPart;
        m_hasBaseline = true;
    }
#elif defined(Q_OS_MACOS)
    struct rusage ru{};
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        m_lastProcUsecs = (static_cast<qint64>(ru.ru_utime.tv_sec) * 1000000LL
                           + ru.ru_utime.tv_usec)
            + (static_cast<qint64>(ru.ru_stime.tv_sec) * 1000000LL
               + ru.ru_stime.tv_usec);
        m_hasBaseline = true;
    }
#endif
}

double ResourceMonitor::sampleMemoryMB() const {
#if defined(Q_OS_LINUX)
    QFile f(QStringLiteral("/proc/self/status"));
    if (f.open(QIODevice::ReadOnly)) {
        return parseProcStatusVmRssMB(f.readAll());
    }
    return 0.0;
#elif defined(Q_OS_WIN)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
    return 0.0;
#elif defined(Q_OS_MACOS)
    mach_task_basic_info info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(),
                  MACH_TASK_BASIC_INFO,
                  reinterpret_cast<task_info_t>(&info),
                  &count)
        == KERN_SUCCESS) {
        return static_cast<double>(info.resident_size) / (1024.0 * 1024.0);
    }
    return 0.0;
#else
    return 0.0;
#endif
}

int ResourceMonitor::sampleGpuPercent() const {
#if defined(Q_OS_LINUX)
    // Fast, zero-dependency sysfs read (supported by amdgpu and several DRM
    // drivers). Returns -1 if unavailable.
    QDir drmDir(QStringLiteral("/sys/class/drm"));
    const QStringList cards = drmDir.entryList(QStringList{QStringLiteral("card"
                                                                          "*")},
                                               QDir::Dirs
                                                   | QDir::NoDotAndDotDot);
    for (const QString& card : cards) {
        if (card.contains(QLatin1Char('-'))) {
            continue;
        }
        QFile busyFile(
            drmDir.filePath(card + QStringLiteral("/device/gpu_busy_percent")));
        if (busyFile.open(QIODevice::ReadOnly)) {
            bool ok = false;
            const int pct = busyFile.readAll().trimmed().toInt(&ok);
            if (ok) {
                return qBound(0, pct, 100);
            }
        }
    }
    return -1;
#elif defined(Q_OS_WIN)
    // Initial Windows stub: GPU engine utilization can be wired via PDH
    // (\GPU Engine(pid_*_engtype_3D)\Utilization Percentage).
    return -1;
#elif defined(Q_OS_MACOS)
    // Initial macOS stub: GPU utilization can be wired via IOKit
    // IOAccelerator PerformanceStatistics.
    return -1;
#else
    return -1;
#endif
}

void ResourceMonitor::sampleNow() {
    const int cpuCount = qMax(1, QThread::idealThreadCount());
    const double elapsedSecs = m_elapsed.isValid()
        ? (static_cast<double>(m_elapsed.elapsed()) / 1000.0)
        : 0.0;
    m_elapsed.restart();

#if defined(Q_OS_LINUX)
    QFile f(QStringLiteral("/proc/self/stat"));
    if (f.open(QIODevice::ReadOnly)) {
        const qint64 ticks = parseProcStatCpuTicks(f.readAll());
        if (ticks >= 0) {
            if (m_hasBaseline && elapsedSecs > 0.05) {
                const long hz = sysconf(_SC_CLK_TCK);
                m_cpuPercent = computeCpuPercent(ticks - m_lastProcTicks,
                                                 hz > 0 ? hz : 100,
                                                 elapsedSecs,
                                                 cpuCount);
            }
            m_lastProcTicks = ticks;
            m_hasBaseline = true;
        }
    }
#elif defined(Q_OS_WIN)
    FILETIME creation, exit, kernel, user;
    if (GetProcessTimes(
            GetCurrentProcess(), &creation, &exit, &kernel, &user)) {
        ULARGE_INTEGER k, u;
        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;
        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;
        const quint64 now100ns = k.QuadPart + u.QuadPart;
        if (m_hasBaseline && elapsedSecs > 0.05) {
            const qint64 delta = static_cast<qint64>(now100ns
                                                     - m_lastProcTime100ns);
            // 1 second = 10,000,000 * 100ns intervals
            m_cpuPercent = computeCpuPercent(
                delta, 10000000LL, elapsedSecs, cpuCount);
        }
        m_lastProcTime100ns = now100ns;
        m_hasBaseline = true;
    }
#elif defined(Q_OS_MACOS)
    struct rusage ru{};
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        const qint64 nowUsecs = (static_cast<qint64>(ru.ru_utime.tv_sec)
                                     * 1000000LL
                                 + ru.ru_utime.tv_usec)
            + (static_cast<qint64>(ru.ru_stime.tv_sec) * 1000000LL
               + ru.ru_stime.tv_usec);
        if (m_hasBaseline && elapsedSecs > 0.05) {
            m_cpuPercent = computeCpuPercent(
                nowUsecs - m_lastProcUsecs, 1000000LL, elapsedSecs, cpuCount);
        }
        m_lastProcUsecs = nowUsecs;
        m_hasBaseline = true;
    }
#endif

    m_memoryMB = sampleMemoryMB();
    m_gpuPercent = sampleGpuPercent();
    emit metricsChanged();
}
