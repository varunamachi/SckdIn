#include "mediasessionbackend.h"

namespace {

class WindowsSmtcBackend final : public MediaSessionBackend {
public:
    void registerSession() override {
        // TODO(win): Integrate WinRT SystemMediaTransportControls once
        // Windows toolchain/SDK (C++/WinRT vs Win32 interop) is decided.
    }
    void updateMetadata(const QVariantMap&) override {
        // TODO(win): Push title/artist/album/thumbnail via SMTC DisplayUpdater.
    }
    void updatePlaybackStatus(const QString&) override {
        // TODO(win): Map Playing/Paused/Stopped to MediaPlaybackStatus.
    }
    void updateVolume(double) override {
    }
    QString name() const override {
        return QStringLiteral("Windows SMTC (Placeholder)");
    }
};

} // namespace

std::unique_ptr<MediaSessionBackend> createMediaSessionBackend() {
    return std::make_unique<WindowsSmtcBackend>();
}
