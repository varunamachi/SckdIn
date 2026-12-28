#include "mediasessionbackend.h"

namespace {

class MacNowPlayingBackend final : public MediaSessionBackend {
public:
    void registerSession() override {
        // TODO(macos): Move implementation to Objective-C++ (.mm) and wire
        // MPRemoteCommandCenter handlers once macOS packaging is decided.
    }
    void updateMetadata(const QVariantMap&) override {
        // TODO(macos): Populate MPNowPlayingInfoCenter.defaultCenter.
    }
    void updatePlaybackStatus(const QString&) override {
        // TODO(macos): Update MPNowPlayingInfoPropertyPlaybackRate.
    }
    void updateVolume(double) override {
    }
    QString name() const override {
        return QStringLiteral("macOS Now Playing (Placeholder)");
    }
};

} // namespace

std::unique_ptr<MediaSessionBackend> createMediaSessionBackend() {
    return std::make_unique<MacNowPlayingBackend>();
}
