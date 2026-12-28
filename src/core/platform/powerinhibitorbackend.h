#pragma once

#include <QString>
#include <memory>

/**
 * Strategy interface for platform-specific sleep and screen-lock inhibition.
 * Concrete subclasses are selected at build time via CMake.
 */
class PowerInhibitorBackend {
public:
    static constexpr unsigned int kInhibitSuspend = 4u;
    static constexpr unsigned int kInhibitIdle = 8u;

    virtual ~PowerInhibitorBackend() = default;

    virtual void apply(unsigned int flags) = 0;
    virtual void release() = 0;
    virtual QString name() const = 0;
};

std::unique_ptr<PowerInhibitorBackend> createPowerInhibitorBackend();
