#pragma once

#include <QString>
#include <memory>

/**
 * Strategy interface for platform-specific per-process CPU/RAM/GPU sampling.
 * Concrete subclasses are selected at build time via CMake.
 */
class ResourceSamplerBackend {
public:
    virtual ~ResourceSamplerBackend() = default;

    virtual void resetBaseline() = 0;
    virtual double sampleCpuPercent(double elapsedSecs, int cpuCount) = 0;
    virtual double sampleMemoryMB() const = 0;
    virtual int sampleGpuPercent() const = 0;
    virtual QString name() const = 0;
};

std::unique_ptr<ResourceSamplerBackend> createResourceSamplerBackend();
