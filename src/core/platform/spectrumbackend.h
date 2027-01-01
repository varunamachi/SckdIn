#pragma once

#include <QString>
#include <functional>
#include <memory>

class SpectrumBackend {
public:
    using SampleCallback = std::function<void(const float* samples, int count)>;

    virtual ~SpectrumBackend() = default;
    virtual bool isSupported() const = 0;
    virtual QString name() const = 0;
    virtual bool start(SampleCallback onSamples) = 0;
    virtual void stop() = 0;
};

std::unique_ptr<SpectrumBackend> createSpectrumBackend();
