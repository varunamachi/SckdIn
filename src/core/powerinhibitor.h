#pragma once

#include <QObject>
#include <QString>

class PowerInhibitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(
        bool suspendInhibited READ suspendInhibited NOTIFY activeFlagsChanged)
    Q_PROPERTY(bool idleInhibited READ idleInhibited NOTIFY activeFlagsChanged)

public:
    // XDG Desktop Portal org.freedesktop.portal.Inhibit flags
    static constexpr unsigned int kInhibitSuspend = 4u;
    static constexpr unsigned int kInhibitIdle = 8u;

    explicit PowerInhibitor(QObject* parent = nullptr);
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

signals:
    void activeFlagsChanged(unsigned int flags);

private:
    void applyFlags(unsigned int flags);
    void closeActiveRequest();

    unsigned int m_activeFlags = 0u;
    QString m_requestPath;
#if defined(Q_OS_MACOS)
    unsigned int m_macAssertionId = 0u;
#endif
};
