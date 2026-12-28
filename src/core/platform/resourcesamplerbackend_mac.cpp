#include "resourcesamplerbackend.h"

#include "../resourcemonitor.h"

#include <mach/mach.h>
#include <sys/resource.h>

namespace {

class MacResourceSamplerBackend final : public ResourceSamplerBackend {
public:
    void resetBaseline() override {
        m_hasBaseline = false;
        qint64 now = 0;
        if (readProcessUsecs(now)) {
            m_lastProcUsecs = now;
            m_hasBaseline = true;
        }
    }

    double sampleCpuPercent(double elapsedSecs, int cpuCount) override {
        double pct = 0.0;
        qint64 now = 0;
        if (readProcessUsecs(now)) {
            if (m_hasBaseline && elapsedSecs > 0.05) {
                pct = ResourceMonitor::computeCpuPercent(
                    now - m_lastProcUsecs, 1000000LL, elapsedSecs, cpuCount);
            }
            m_lastProcUsecs = now;
            m_hasBaseline = true;
        }
        return pct;
    }

    double sampleMemoryMB() const override {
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
    }

    int sampleGpuPercent() const override {
        // TODO(macos): Wire GPU utilization via IOKit IOAccelerator
        // PerformanceStatistics once target macOS hardware support is decided.
        return -1;
    }

    QString name() const override {
        return QStringLiteral("macOS Mach/POSIX APIs");
    }

private:
    static bool readProcessUsecs(qint64& out) {
        struct rusage ru{};
        if (getrusage(RUSAGE_SELF, &ru) != 0) {
            return false;
        }
        out = (static_cast<qint64>(ru.ru_utime.tv_sec) * 1000000LL
               + ru.ru_utime.tv_usec)
            + (static_cast<qint64>(ru.ru_stime.tv_sec) * 1000000LL
               + ru.ru_stime.tv_usec);
        return true;
    }

    qint64 m_lastProcUsecs = 0;
    bool m_hasBaseline = false;
};

} // namespace

std::unique_ptr<ResourceSamplerBackend> createResourceSamplerBackend() {
    return std::make_unique<MacResourceSamplerBackend>();
}
