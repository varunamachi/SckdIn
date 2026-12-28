#include "resourcesamplerbackend.h"

#include "../resourcemonitor.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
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
        io_iterator_t iterator = 0;
        const kern_return_t kr = IOServiceGetMatchingServices(
            kIOMasterPortDefault,
            IOServiceMatching("IOAccelerator"),
            &iterator);
        if (kr != KERN_SUCCESS || iterator == 0) {
            return -1;
        }
        int result = -1;
        io_registry_entry_t entry = 0;
        while ((entry = IOIteratorNext(iterator)) != 0) {
            CFMutableDictionaryRef props = nullptr;
            if (IORegistryEntryCreateCFProperties(
                    entry, &props, kCFAllocatorDefault, 0)
                    == KERN_SUCCESS
                && props != nullptr) {
                const auto stats = static_cast<CFDictionaryRef>(
                    CFDictionaryGetValue(props,
                                         CFSTR("PerformanceStatistics")));
                if (stats && CFGetTypeID(stats) == CFDictionaryGetTypeID()) {
                    int64_t util = -1;
                    if (!readInt64Value(
                            stats, CFSTR("Device Utilization %"), util)) {
                        readInt64Value(stats, CFSTR("GPU Activity(%)"), util);
                    }
                    if (util >= 0) {
                        result = qBound(0, static_cast<int>(util), 100);
                    }
                }
                CFRelease(props);
            }
            IOObjectRelease(entry);
            if (result >= 0) {
                break;
            }
        }
        IOObjectRelease(iterator);
        return result;
    }

    QString name() const override {
        return QStringLiteral("macOS Mach/POSIX + IOKit GPU");
    }

private:
    static bool readInt64Value(CFDictionaryRef dict,
                               CFStringRef key,
                               int64_t& out) {
        const auto val = CFDictionaryGetValue(dict, key);
        if (!val || CFGetTypeID(val) != CFNumberGetTypeID()) {
            return false;
        }
        return CFNumberGetValue(
            static_cast<CFNumberRef>(val), kCFNumberSInt64Type, &out);
    }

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
