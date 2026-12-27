#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

/**
 * Abstract base interface for all media services integrated into SckdIn
 * (YouTube, AudioAddict, Local Audio, and future dynamically loadable
 * services).
 *
 * Provides both service lifecycle metadata and a unified playback contract
 * so core subsystems (ServiceRegistry, EqualizerController, 2, Chromecast,
 * GlobalPlayerBar) can interact with any service polymorphically.
 */
class ServiceInterface : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString serviceId READ serviceId CONSTANT)
    Q_PROPERTY(QString displayName READ displayName CONSTANT)
    Q_PROPERTY(QString description READ description CONSTANT)
    Q_PROPERTY(QString iconUrl READ iconUrl CONSTANT)
    Q_PROPERTY(
        bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(
        QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(
        QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(
        QVariantMap diagnostics READ diagnostics NOTIFY diagnosticsChanged)

    // Unified playback contract
    Q_PROPERTY(
        bool playbackActive READ isPlaybackActive NOTIFY playbackStateChanged)
    Q_PROPERTY(double playbackPosition READ playbackPosition NOTIFY
                   playbackPositionChanged)
    Q_PROPERTY(double playbackDuration READ playbackDuration NOTIFY
                   playbackPositionChanged)
    Q_PROPERTY(
        int playbackVolume READ playbackVolume NOTIFY playbackStateChanged)
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaMetadataChanged)
    Q_PROPERTY(
        QString mediaSubtitle READ mediaSubtitle NOTIFY mediaMetadataChanged)
    Q_PROPERTY(QString mediaArtUrl READ mediaArtUrl NOTIFY mediaMetadataChanged)
    Q_PROPERTY(QString mediaItemId READ mediaItemId NOTIFY mediaMetadataChanged)
    Q_PROPERTY(bool liveStream READ isLiveStream NOTIFY mediaMetadataChanged)
    Q_PROPERTY(bool canSeek READ canSeek NOTIFY mediaMetadataChanged)

public:
    explicit ServiceInterface(QObject* parent = nullptr)
        : QObject(parent) {
    }
    ~ServiceInterface() override = default;

    // Service identity & lifecycle
    virtual QString serviceId() const = 0;
    virtual QString displayName() const = 0;
    virtual QString description() const = 0;
    virtual QString iconUrl() const = 0;

    virtual bool isEnabled() const {
        return m_enabled;
    }
    virtual void setEnabled(bool enabled) {
        if (m_enabled != enabled) {
            m_enabled = enabled;
            emit enabledChanged(enabled);
            emit diagnosticsChanged();
        }
    }

    virtual QString statusMessage() const {
        return m_statusMessage;
    }
    virtual QString errorMessage() const {
        return m_errorMessage;
    }
    virtual QVariantMap diagnostics() const {
        return {};
    }

    // Unified playback state (overridden by concrete media services)
    virtual bool isPlaybackActive() const {
        return false;
    }
    virtual double playbackPosition() const {
        return 0.0;
    }
    virtual double playbackDuration() const {
        return 0.0;
    }
    virtual int playbackVolume() const {
        return 85;
    }
    virtual QString mediaTitle() const {
        return {};
    }
    virtual QString mediaSubtitle() const {
        return {};
    }
    virtual QString mediaArtUrl() const {
        return {};
    }
    virtual QString mediaItemId() const {
        return {};
    }
    virtual bool isLiveStream() const {
        return false;
    }
    virtual bool canSeek() const {
        return !isLiveStream();
    }

public slots:
    // Unified playback commands
    virtual void togglePlayback() {
    }
    virtual void pausePlayback() {
    }
    virtual void stopPlayback() {
        pausePlayback();
    }
    virtual void seekTo(double /*seconds*/) {
    }
    virtual void nextItem() {
    }
    virtual void previousItem() {
    }
    virtual void setPlaybackVolume(int /*volume0to100*/) {
    }
    virtual void setAudioFilter(const QString& /*af*/) {
    }

signals:
    void enabledChanged(bool enabled);
    void statusMessageChanged(const QString& message);
    void errorMessageChanged(const QString& message);
    void diagnosticsChanged();
    void logMessage(const QString& message);
    void playbackStarted();
    void playbackStateChanged();
    void playbackPositionChanged();
    void mediaMetadataChanged();

protected:
    void updateStatusMessage(const QString& msg) {
        if (m_statusMessage != msg) {
            m_statusMessage = msg;
            emit statusMessageChanged(msg);
            emit diagnosticsChanged();
        }
    }

    void updateErrorMessage(const QString& msg) {
        if (m_errorMessage != msg) {
            m_errorMessage = msg;
            emit errorMessageChanged(msg);
            emit diagnosticsChanged();
        }
    }

    bool m_enabled = false;
    QString m_statusMessage;
    QString m_errorMessage;
};
