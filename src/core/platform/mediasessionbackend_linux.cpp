#include "mediasessionbackend.h"

namespace {

class LinuxMprisMediaSessionPlaceholder final : public MediaSessionBackend {
public:
    void registerSession() override {
        // Linux MPRIS2 D-Bus registration is currently owned by MprisService.
    }
    void updateMetadata(const QVariantMap&) override {
    }
    void updatePlaybackStatus(const QString&) override {
    }
    void updateVolume(double) override {
    }
    QString name() const override {
        return QStringLiteral("Linux MPRIS2 (via MprisService)");
    }
};

} // namespace

std::unique_ptr<MediaSessionBackend> createMediaSessionBackend() {
    return std::make_unique<LinuxMprisMediaSessionPlaceholder>();
}
