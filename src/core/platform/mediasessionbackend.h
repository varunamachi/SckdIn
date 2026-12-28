#pragma once

#include <QString>
#include <QVariantMap>
#include <memory>

/**
 * Strategy interface for OS-level media transport controls & metadata
 * integration:
 *  - Linux: MPRIS2 over D-Bus (handled by MprisService)
 *  - Windows: SMTC (SystemMediaTransportControls) placeholder
 *  - macOS: MPNowPlayingInfoCenter / MPRemoteCommandCenter placeholder
 */
class MediaSessionBackend {
public:
    virtual ~MediaSessionBackend() = default;

    virtual void registerSession() = 0;
    virtual void updateMetadata(const QVariantMap& metadata) = 0;
    virtual void updatePlaybackStatus(const QString& status) = 0;
    virtual void updateVolume(double volume) = 0;
    virtual QString name() const = 0;
};

std::unique_ptr<MediaSessionBackend> createMediaSessionBackend();
