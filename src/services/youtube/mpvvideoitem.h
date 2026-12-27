#pragma once

#include <QQuickFramebufferObject>
#include <QString>
#include <QVariantList>

#ifdef HAVE_LIBMPV
    #include <mpv/client.h>
    #include <mpv/render_gl.h>
#endif

class QProcess;

class MpvVideoItem : public QQuickFramebufferObject {
    Q_OBJECT
    Q_PROPERTY(bool mpvAvailable READ mpvAvailable CONSTANT)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(double currentTime READ currentTime NOTIFY currentTimeChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(
        double playbackSpeed READ playbackSpeed NOTIFY playbackSpeedChanged)
    Q_PROPERTY(QString ytdlpPath READ ytdlpPath NOTIFY ytdlpPathChanged)
    Q_PROPERTY(QString audioFilter READ audioFilter WRITE setAudioFilter NOTIFY
                   audioFilterChanged)

public:
    explicit MpvVideoItem(QQuickItem* parent = nullptr);
    ~MpvVideoItem() override;

    Renderer* createRenderer() const override;

    bool mpvAvailable() const;
    bool isPlaying() const {
        return m_isPlaying;
    }
    double currentTime() const {
        return m_currentTime;
    }
    double duration() const {
        return m_duration;
    }
    int volume() const {
        return m_volume;
    }
    double playbackSpeed() const {
        return m_playbackSpeed;
    }
    QString ytdlpPath() const {
        return m_ytdlpPath;
    }
    QString audioFilter() const {
        return m_audioFilter;
    }

    static QString resolveYtdlpPath();
    static QString ytdlFormatForQuality(const QString& quality);

    Q_INVOKABLE void loadVideo(const QString& videoId,
                               double startSeconds = 0.0,
                               const QString& quality = QStringLiteral("auto"),
                               const QString& captionLang = QStringLiteral("of"
                                                                           "f"),
                               const QString& cookiesFile = QString());
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seekTo(double seconds);
    Q_INVOKABLE void setVolume(int vol);
    Q_INVOKABLE void setPlaybackSpeed(double rate);
    Q_INVOKABLE void setQuality(const QString& quality);
    Q_INVOKABLE void setCaption(const QString& captionId);
    Q_INVOKABLE void setAudioFilter(const QString& af);

#ifdef HAVE_LIBMPV
    mpv_handle* mpvHandle() const {
        return m_mpv;
    }
    mpv_render_context* renderContext() const {
        return m_mpvGl;
    }
    void setRenderContext(mpv_render_context* ctx) {
        m_mpvGl = ctx;
    }
    void scheduleRender();
#endif

signals:
    void isPlayingChanged(bool isPlaying);
    void currentTimeChanged(double currentTime);
    void durationChanged(double duration);
    void volumeChanged(int volume);
    void playbackSpeedChanged(double rate);
    void ytdlpPathChanged(const QString& path);
    void audioFilterChanged(const QString& af);
    void playbackStateChanged(bool isPlaying,
                              double currentTime,
                              double duration);
    void qualityInfoChanged(const QString& current,
                            const QVariantList& available);
    void captionInfoChanged(const QString& current,
                            const QVariantList& available);
    void videoEnded();
    void errorOccurred(const QString& message);

private slots:
    void onMpvEvents();

private:
#ifdef HAVE_LIBMPV
    void handleMpvEvent(mpv_event* event);
    void applyTrackList(const QVariant& trackList);
    void setMpvProperty(const char* name, const QVariant& value);
    mpv_handle* m_mpv = nullptr;
    mpv_render_context* m_mpvGl = nullptr;
#endif

    bool m_isPlaying = false;
    double m_currentTime = 0.0;
    double m_duration = 0.0;
    double m_lastEmittedTime = -1.0;
    int m_volume = 100;
    double m_playbackSpeed = 1.0;
    QString m_videoId;
    QString m_quality = QStringLiteral("auto");
    QString m_captionLang = QStringLiteral("off");
    QString m_cookiesFile;
    QString m_ytdlpPath;
    QString m_audioFilter;
    QVariantList m_availableQualities;
    QVariantList m_availableCaptions;
    QProcess* m_formatsProc = nullptr;
    int m_formatsRequestId = 0;
};
