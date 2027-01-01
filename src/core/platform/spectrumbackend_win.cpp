#include "spectrumbackend.h"

namespace {

class WindowsSpectrumBackend : public SpectrumBackend {
public:
    bool isSupported() const override {
        return false;
    }
    QString name() const override {
        return QStringLiteral("Unsupported");
    }
    bool start(SampleCallback) override {
        return false;
    }
    void stop() override {
    }
};

} // namespace

std::unique_ptr<SpectrumBackend> createSpectrumBackend() {
    return std::make_unique<WindowsSpectrumBackend>();
}
