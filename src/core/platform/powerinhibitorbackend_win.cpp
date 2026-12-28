#include "powerinhibitorbackend.h"

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <windows.h>

namespace {

class WindowsPowerInhibitorBackend final : public PowerInhibitorBackend {
public:
    ~WindowsPowerInhibitorBackend() override {
        release();
    }

    void apply(unsigned int flags) override {
        if (flags == 0u) {
            release();
            return;
        }
        EXECUTION_STATE state = ES_CONTINUOUS;
        if (flags & kInhibitSuspend) {
            state |= ES_SYSTEM_REQUIRED;
        }
        if (flags & kInhibitIdle) {
            state |= ES_DISPLAY_REQUIRED;
        }
        SetThreadExecutionState(state);
    }

    void release() override {
        SetThreadExecutionState(ES_CONTINUOUS);
    }

    QString name() const override {
        return QStringLiteral("Windows SetThreadExecutionState");
    }
};

} // namespace

std::unique_ptr<PowerInhibitorBackend> createPowerInhibitorBackend() {
    return std::make_unique<WindowsPowerInhibitorBackend>();
}
