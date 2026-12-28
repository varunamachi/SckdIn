#include "resourcesamplerbackend.h"

#include "../resourcemonitor.h"

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <windows.h>

#include <QString>
#include <vector>

namespace {

class WindowsResourceSamplerBackend final : public ResourceSamplerBackend {
public:
    ~WindowsResourceSamplerBackend() override {
        if (m_pdhQuery) {
            PdhCloseQuery(m_pdhQuery);
            m_pdhQuery = nullptr;
        }
    }

    void resetBaseline() override {
        m_hasBaseline = false;
        quint64 now = 0;
        if (readProcessTime100ns(now)) {
            m_lastProcTime100ns = now;
            m_hasBaseline = true;
        }
        ensureGpuQuery();
        if (m_pdhQuery) {
            PdhCollectQueryData(m_pdhQuery);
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
        if (!ensureGpuQuery() || !m_gpuCounter) {
            return -1;
        }
        if (PdhCollectQueryData(m_pdhQuery) != ERROR_SUCCESS) {
            return -1;
        }
        DWORD bufSize = 0;
        DWORD itemCount = 0;
        PDH_STATUS status = PdhGetFormattedCounterArrayW(
            m_gpuCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr);
        if (status != PDH_MORE_DATA || bufSize == 0) {
            return -1;
        }
        std::vector<BYTE> buffer(bufSize);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(
            buffer.data());
        status = PdhGetFormattedCounterArrayW(
            m_gpuCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, items);
        if (status != ERROR_SUCCESS) {
            return -1;
        }
        double total = 0.0;
        for (DWORD i = 0; i < itemCount; ++i) {
            if (items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA
                || items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) {
                total += items[i].FmtValue.doubleValue;
            }
        }
        return qBound(0, qRound(total), 100);
    }

    QString name() const override {
        return QStringLiteral("Windows Win32 + PDH GPU");
    }

private:
    bool ensureGpuQuery() const {
        if (m_pdhAttempted) {
            return m_pdhQuery != nullptr && m_gpuCounter != nullptr;
        }
        m_pdhAttempted = true;
        if (PdhOpenQueryW(nullptr, 0, &m_pdhQuery) != ERROR_SUCCESS) {
            m_pdhQuery = nullptr;
            return false;
        }
        const DWORD pid = GetCurrentProcessId();
        const QString path = QStringLiteral("\\GPU Engine(pid_%1_*_engtype_3D)"
                                            "\\Utilization Percentage")
                                 .arg(pid);
        if (PdhAddEnglishCounterW(m_pdhQuery,
                                  reinterpret_cast<LPCWSTR>(path.utf16()),
                                  0,
                                  &m_gpuCounter)
            != ERROR_SUCCESS) {
            PdhCloseQuery(m_pdhQuery);
            m_pdhQuery = nullptr;
            m_gpuCounter = nullptr;
            return false;
        }
        PdhCollectQueryData(m_pdhQuery);
        return true;
    }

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
    mutable bool m_pdhAttempted = false;
    mutable PDH_HQUERY m_pdhQuery = nullptr;
    mutable PDH_HCOUNTER m_gpuCounter = nullptr;
};

} // namespace

std::unique_ptr<ResourceSamplerBackend> createResourceSamplerBackend() {
    return std::make_unique<WindowsResourceSamplerBackend>();
}
