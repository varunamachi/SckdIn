#include "powerinhibitorbackend.h"

#include <QDebug>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/pwr_mgt/IOPMLib.h>

namespace {

class MacPowerInhibitorBackend final : public PowerInhibitorBackend {
public:
    ~MacPowerInhibitorBackend() override {
        release();
    }

    void apply(unsigned int flags) override {
        release();
        if (flags == 0u) {
            return;
        }
        const CFStringRef assertionType = (flags & kInhibitIdle)
            ? kIOPMAssertionTypePreventUserIdleDisplaySleep
            : kIOPMAssertionTypePreventUserIdleSystemSleep;
        const CFStringRef reason = (flags & kInhibitIdle)
            ? CFSTR("SckdIn: Playing YouTube video")
            : CFSTR("SckdIn: Playing audio");
        IOPMAssertionID assertionId = 0;
        const IOReturn ret = IOPMAssertionCreateWithName(
            assertionType, kIOPMAssertionLevelOn, reason, &assertionId);
        if (ret == kIOReturnSuccess) {
            m_assertionId = assertionId;
            m_hasAssertion = true;
        } else {
            qWarning() << "PowerInhibitor: IOPMAssertionCreateWithName failed:"
                       << ret;
        }
    }

    void release() override {
        if (!m_hasAssertion) {
            return;
        }
        IOPMAssertionRelease(m_assertionId);
        m_assertionId = 0;
        m_hasAssertion = false;
    }

    QString name() const override {
        return QStringLiteral("macOS IOKit IOPMAssertion");
    }

private:
    IOPMAssertionID m_assertionId = 0;
    bool m_hasAssertion = false;
};

} // namespace

std::unique_ptr<PowerInhibitorBackend> createPowerInhibitorBackend() {
    return std::make_unique<MacPowerInhibitorBackend>();
}
