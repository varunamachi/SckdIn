#include "resourcesamplerbackend.h"

#include "../resourcemonitor.h"

#include <QDir>
#include <QFile>
#include <unistd.h>

namespace {

class LinuxResourceSamplerBackend final : public ResourceSamplerBackend {
public:
    void resetBaseline() override {
        m_hasBaseline = false;
        QFile f(QStringLiteral("/proc/self/stat"));
        if (f.open(QIODevice::ReadOnly)) {
            const qint64 ticks = ResourceMonitor::parseProcStatCpuTicks(
                f.readAll());
            if (ticks >= 0) {
                m_lastProcTicks = ticks;
                m_hasBaseline = true;
            }
        }
    }

    double sampleCpuPercent(double elapsedSecs, int cpuCount) override {
        double pct = 0.0;
        QFile f(QStringLiteral("/proc/self/stat"));
        if (f.open(QIODevice::ReadOnly)) {
            const qint64 ticks = ResourceMonitor::parseProcStatCpuTicks(
                f.readAll());
            if (ticks >= 0) {
                if (m_hasBaseline && elapsedSecs > 0.05) {
                    const long hz = sysconf(_SC_CLK_TCK);
                    pct = ResourceMonitor::computeCpuPercent(
                        ticks - m_lastProcTicks,
                        hz > 0 ? hz : 100,
                        elapsedSecs,
                        cpuCount);
                }
                m_lastProcTicks = ticks;
                m_hasBaseline = true;
            }
        }
        return pct;
    }

    double sampleMemoryMB() const override {
        QFile f(QStringLiteral("/proc/self/status"));
        if (f.open(QIODevice::ReadOnly)) {
            return ResourceMonitor::parseProcStatusVmRssMB(f.readAll());
        }
        return 0.0;
    }

    int sampleGpuPercent() const override {
        // Fast, zero-dependency sysfs read (supported by amdgpu and several DRM
        // drivers). Returns -1 if unavailable.
        QDir drmDir(QStringLiteral("/sys/class/drm"));
        const QStringList cards = drmDir.entryList(
            QStringList{QStringLiteral("card*")},
            QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& card : cards) {
            if (card.contains(QLatin1Char('-'))) {
                continue;
            }
            QFile busyFile(drmDir.filePath(
                card + QStringLiteral("/device/gpu_busy_percent")));
            if (busyFile.open(QIODevice::ReadOnly)) {
                bool ok = false;
                const int pct = busyFile.readAll().trimmed().toInt(&ok);
                if (ok) {
                    return qBound(0, pct, 100);
                }
            }
        }
        return -1;
    }

    QString name() const override {
        return QStringLiteral("Linux /proc + DRM sysfs");
    }

private:
    qint64 m_lastProcTicks = 0;
    bool m_hasBaseline = false;
};

} // namespace

std::unique_ptr<ResourceSamplerBackend> createResourceSamplerBackend() {
    return std::make_unique<LinuxResourceSamplerBackend>();
}
