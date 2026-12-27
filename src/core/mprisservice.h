#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

class AudioAddictService;
class LocalAudioService;
class PlayerController;

#ifdef HAVE_QT_DBUS
    #include <QDBusAbstractAdaptor>
    #include <QDBusObjectPath>

class MprisRootAdaptor;
class MprisPlayerAdaptor;
#endif

/**
 * Exposes SckdIn over MPRIS2 (org.mpris.MediaPlayer2.SckdIn) on the Linux
 * session D-Bus so desktop global media keys (Play/Pause/Next/Stop/Seek)
 * and system media widgets control whichever service is active.
 */
class MprisService : public QObject {
    Q_OBJECT

public:
    explicit MprisService(PlayerController* youtube,
                          AudioAddictService* audioAddict,
                          LocalAudioService* localAudio = nullptr,
                          QObject* parent = nullptr);
    ~MprisService() override;

    void registerOnSessionBus();

    // MPRIS2 Root helpers
    bool canQuit() const {
        return true;
    }
    bool canRaise() const {
        return true;
    }
    bool hasTrackList() const {
        return false;
    }
    QString identity() const {
        return QStringLiteral("SckdIn");
    }
    QString desktopEntry() const {
        return QStringLiteral("in.amachi.SckdIn");
    }
    void raiseWindow();
    void quitApp();

    // MPRIS2 Player helpers
    QString playbackStatus() const;
    QVariantMap metadata() const;
    double volume() const;
    void setVolume(double vol);
    qlonglong positionMicros() const;
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;
    bool canControl() const {
        return true;
    }

    void play();
    void pause();
    void playPause();
    void stop();
    void next();
    void previous();
    void seek(qlonglong offsetMicros);

private:
    enum class ActiveTarget { None, YouTube, AudioAddict, LocalAudio };
    ActiveTarget currentTarget() const;
    void emitPropertiesChanged(const QVariantMap& changed);

    PlayerController* m_youtube = nullptr;
    AudioAddictService* m_audioAddict = nullptr;
    LocalAudioService* m_localAudio = nullptr;
    ActiveTarget m_lastTarget = ActiveTarget::None;
    bool m_registered = false;
};
