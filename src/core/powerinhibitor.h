#pragma once

#include "platform/powerinhibitorbackend.h"

#include <QObject>
#include <QString>
#include <memory>

class PowerInhibitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(
        bool suspendInhibited READ suspendInhibited NOTIFY activeFlagsChanged)
    Q_PROPERTY(bool idleInhibited READ idleInhibited NOTIFY activeFlagsChanged)

public:
    static constexpr unsigned int
        kInhibitSuspend = PowerInhibitorBackend::kInhibitSuspend;
    static constexpr unsigned int
        kInhibitIdle = PowerInhibitorBackend::kInhibitIdle;

    explicit PowerInhibitor(QObject* parent = nullptr);
    explicit PowerInhibitor(std::unique_ptr<PowerInhibitorBackend> backend,
                            QObject* parent = nullptr);
    ~PowerInhibitor() override;

    static unsigned int computeInhibitFlags(bool youtubeVideoPlaying,
                                            bool anyMediaPlaying);

    void updatePlaybackState(bool youtubeVideoPlaying, bool anyMediaPlaying);
    void release();

    unsigned int activeFlags() const {
        return m_activeFlags;
    }
    bool suspendInhibited() const {
        return (m_activeFlags & kInhibitSuspend) != 0;
    }
    bool idleInhibited() const {
        return (m_activeFlags & kInhibitIdle) != 0;
    }
    QString backendName() const;

signals:
    void activeFlagsChanged(unsigned int flags);

private:
    std::unique_ptr<PowerInhibitorBackend> m_backend;
    unsigned int m_activeFlags = 0u;
};
