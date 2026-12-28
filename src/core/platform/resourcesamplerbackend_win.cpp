#include "resourcesamplerbackend.h"

#include "../resourcemonitor.h"

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <psapi.h>
#include <windows.h>

namespace {

class WindowsResourceSamplerBackend final : public ResourceSamplerBackend {
public:
    void resetBaseline() override {
        m_hasBaseline = false;
        quint64 now = 0;
        if (readProcessTime100ns(now)) {
            m_lastProcTime100ns = now;
            m_hasBaseline = true;
        }
    }

    double sampleCpuPercent(double elapsedSecs, int cpuCount) override {
        double pct = 0.0;
        quint64 now = 0;
        if (readProcessTime100ns(now)) {
            if (m_hasBaseline && elapsedSecs > 0.05) {
                const qint64 delta = static_cast<qint64>(now
                                                         - m_lastProcTime100ns);
                // 1 second = 10,000,000 * 100ns intervals
                pct = ResourceMonitor::computeCpuPercent(
                    delta, 10000000LL, elapsedSecs, cpuCount);
            }
            m_lastProcTime100ns = now;
            m_hasBaseline = true;
        }
        return pct;
    }

    double sampleMemoryMB() const override {
        PROCESS_MEMORY_COUNTERS pmc{};
        if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
            return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
        }
        return 0.0;
    }

    int sampleGpuPercent() const override {
        // TODO(win): Wire GPU engine utilization once API choice is decided:
        // PDH (\GPU Engine(pid_*_engtype_3D)\Utilization Percentage) vs DXGI /
        // vendor SDK (NVML/ADL).
        return -1;
    }

    QString name() const override {
        return QStringLiteral("Windows Win32 Process APIs");
    }

private:
    static bool readProcessTime100ns(quint64& out) {
        FILETIME creation{}, exit{}, kernel{}, user{};
        if (!GetProcessTimes(
                GetCurrentProcess(), &creation, &exit, &kernel, &user)) {
            return false;
        }
        ULARGE_INTEGER k{}, u{};
        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;
        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;
        out = k.QuadPart + u.QuadPart;
        return true;
    }

    quint64 m_lastProcTime100ns = 0;
    bool m_hasBaseline = false;
};

} // namespace

std::unique_ptr<ResourceSamplerBackend> createResourceSamplerBackend() {
    return std::make_unique<WindowsResourceSamplerBackend>();
}
