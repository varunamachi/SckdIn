#include "mprisservice.h"
#include "debuglog.h"

#include "../services/audioaddict/audioaddictservice.h"
#include "../services/localaudio/localaudioservice.h"
#include "../services/youtube/playercontroller.h"

#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QWindow>

#ifdef HAVE_QT_DBUS
    #include <QDBusAbstractAdaptor>
    #include <QDBusConnection>
    #include <QDBusError>
    #include <QDBusMessage>
    #include <QDBusObjectPath>

namespace {
constexpr const char* kMprisPath = "/org/mpris/MediaPlayer2";
constexpr const char* kMprisServiceName = "org.mpris.MediaPlayer2.SckdIn";
constexpr const char* kMprisRootIface = "org.mpris.MediaPlayer2";
constexpr const char* kMprisPlayerIface = "org.mpris.MediaPlayer2.Player";
constexpr const char* kPropsIface = "org.freedesktop.DBus.Properties";
} // namespace

class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)

public:
    explicit MprisRootAdaptor(MprisService* svc)
        : QDBusAbstractAdaptor(svc)
        , m_svc(svc) {
    }

    bool canQuit() const {
        return m_svc->canQuit();
    }
    bool canRaise() const {
        return m_svc->canRaise();
    }
    bool hasTrackList() const {
        return m_svc->hasTrackList();
    }
    QString identity() const {
        return m_svc->identity();
    }
    QString desktopEntry() const {
        return m_svc->desktopEntry();
    }
    QStringList supportedUriSchemes() const {
        return {};
    }
    QStringList supportedMimeTypes() const {
        return {};
    }

public slots:
    void Raise() {
        m_svc->raiseWindow();
    }
    void Quit() {
        m_svc->quitApp();
    }

private:
    MprisService* m_svc = nullptr;
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double Rate READ rate)
    Q_PROPERTY(double MinimumRate READ rate)
    Q_PROPERTY(double MaximumRate READ rate)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl)

public:
    explicit MprisPlayerAdaptor(MprisService* svc)
        : QDBusAbstractAdaptor(svc)
        , m_svc(svc) {
    }

    QString playbackStatus() const {
        return m_svc->playbackStatus();
    }
    QVariantMap metadata() const {
        return m_svc->metadata();
    }
    double volume() const {
        return m_svc->volume();
    }
    void setVolume(double v) {
        m_svc->setVolume(v);
    }
    qlonglong position() const {
        return m_svc->positionMicros();
    }
    double rate() const {
        return 1.0;
    }
    bool canGoNext() const {
        return m_svc->canGoNext();
    }
    bool canGoPrevious() const {
        return m_svc->canGoPrevious();
    }
    bool canPlay() const {
        return m_svc->canPlay();
    }
    bool canPause() const {
        return m_svc->canPause();
    }
    bool canSeek() const {
        return m_svc->canSeek();
    }
    bool canControl() const {
        return m_svc->canControl();
    }

public slots:
    void Play() {
        m_svc->play();
    }
    void Pause() {
        m_svc->pause();
    }
    void PlayPause() {
        m_svc->playPause();
    }
    void Stop() {
        m_svc->stop();
    }
    void Next() {
        m_svc->next();
    }
    void Previous() {
        m_svc->previous();
    }
    void Seek(qlonglong offsetMicros) {
        m_svc->seek(offsetMicros);
    }
    void SetPosition(const QDBusObjectPath&, qlonglong positionMicros) {
        m_svc->seek(positionMicros - m_svc->positionMicros());
    }

private:
    MprisService* m_svc = nullptr;
};
#endif

MprisService::MprisService(PlayerController* youtube,
                           AudioAddictService* audioAddict,
                           LocalAudioService* localAudio,
                           QObject* parent)
    : QObject(parent)
    , m_youtube(youtube)
    , m_audioAddict(audioAddict)
    , m_localAudio(localAudio) {
    auto emitState = [this]() {
        emitPropertiesChanged({
            {"PlaybackStatus", playbackStatus()},
            {"Metadata", metadata()},
            {"CanPlay", canPlay()},
            {"CanPause", canPause()},
            {"CanGoNext", canGoNext()},
            {"CanGoPrevious", canGoPrevious()},
            {"CanSeek", canSeek()},
        });
    };

    if (m_youtube != nullptr) {
        connect(m_youtube,
                &PlayerController::isPlayingChanged,
                this,
                [this, emitState](bool playing) {
                    if (playing)
                        m_lastTarget = ActiveTarget::YouTube;
                    emitState();
                });
        connect(
            m_youtube, &PlayerController::videoTitleChanged, this, [this]() {
                emitPropertiesChanged({{"Metadata", metadata()}});
            });
        connect(m_youtube,
                &PlayerController::videoIdChanged,
                this,
                [this, emitState](const QString& vid) {
                    if (!vid.isEmpty())
                        m_lastTarget = ActiveTarget::YouTube;
                    emitState();
                });
        connect(m_youtube, &PlayerController::volumeChanged, this, [this]() {
            emitPropertiesChanged({{"Volume", volume()}});
        });
    }

    if (m_audioAddict != nullptr) {
        connect(m_audioAddict,
                &AudioAddictService::isPlayingChanged,
                this,
                [this, emitState](bool playing) {
                    if (playing)
                        m_lastTarget = ActiveTarget::AudioAddict;
                    emitState();
                });
        connect(m_audioAddict,
                &AudioAddictService::currentTrackChanged,
                this,
                [this]() {
                    emitPropertiesChanged({{"Metadata", metadata()}});
                });
        connect(m_audioAddict,
                &AudioAddictService::currentChannelChanged,
                this,
                [this, emitState]() {
                    if (!m_audioAddict->currentChannelKey().isEmpty()) {
                        m_lastTarget = ActiveTarget::AudioAddict;
                    }
                    emitState();
                });
        connect(
            m_audioAddict, &AudioAddictService::volumeChanged, this, [this]() {
                emitPropertiesChanged({{"Volume", volume()}});
            });
    }

    if (m_localAudio != nullptr) {
        connect(m_localAudio,
                &LocalAudioService::isPlayingChanged,
                this,
                [this, emitState](bool playing) {
                    if (playing)
                        m_lastTarget = ActiveTarget::LocalAudio;
                    emitState();
                });
        connect(m_localAudio,
                &LocalAudioService::currentTrackChanged,
                this,
                [this, emitState]() {
                    if (!m_localAudio->currentTrackPath().isEmpty()) {
                        m_lastTarget = ActiveTarget::LocalAudio;
                    }
                    emitState();
                });
        connect(
            m_localAudio, &LocalAudioService::volumeChanged, this, [this]() {
                emitPropertiesChanged({{"Volume", volume()}});
            });
    }
}

MprisService::~MprisService() {
#ifdef HAVE_QT_DBUS
    if (m_registered) {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(QString::fromLatin1(kMprisPath));
        bus.unregisterService(QString::fromLatin1(kMprisServiceName));
    }
#endif
}

void MprisService::registerOnSessionBus() {
#ifdef HAVE_QT_DBUS
    if (m_registered)
        return;
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "MprisService: session D-Bus is not connected:"
                   << bus.lastError().message();
        return;
    }
    if (!bus.registerService(QString::fromLatin1(kMprisServiceName))) {
        qWarning() << "MprisService: failed to register service"
                   << kMprisServiceName << ":" << bus.lastError().message();
        return;
    }
    if (!bus.registerObject(QString::fromLatin1(kMprisPath), this)) {
        qWarning() << "MprisService: failed to register object" << kMprisPath
                   << ":" << bus.lastError().message();
        bus.unregisterService(QString::fromLatin1(kMprisServiceName));
        return;
    }
    m_registered = true;
#endif
}

MprisService::ActiveTarget MprisService::currentTarget() const {
    const bool ytActive = (m_youtube != nullptr) && m_youtube->isCasting()
        && !m_youtube->videoId().isEmpty();
    const bool aaActive = (m_audioAddict != nullptr)
        && !m_audioAddict->currentChannelKey().isEmpty();
    const bool laActive = (m_localAudio != nullptr)
        && !m_localAudio->currentTrackPath().isEmpty();
    const bool ytPlaying = ytActive && m_youtube->isPlaying();
    const bool aaPlaying = aaActive && m_audioAddict->isPlaying();
    const bool laPlaying = laActive && m_localAudio->isPlaying();

    if (laPlaying && !ytPlaying && !aaPlaying)
        return ActiveTarget::LocalAudio;
    if (aaPlaying && !ytPlaying && !laPlaying)
        return ActiveTarget::AudioAddict;
    if (ytPlaying && !aaPlaying && !laPlaying)
        return ActiveTarget::YouTube;
    if (m_lastTarget == ActiveTarget::LocalAudio && laActive)
        return ActiveTarget::LocalAudio;
    if (m_lastTarget == ActiveTarget::AudioAddict && aaActive)
        return ActiveTarget::AudioAddict;
    if (m_lastTarget == ActiveTarget::YouTube && ytActive)
        return ActiveTarget::YouTube;
    if (laActive)
        return ActiveTarget::LocalAudio;
    if (aaActive)
        return ActiveTarget::AudioAddict;
    if (ytActive)
        return ActiveTarget::YouTube;
    return ActiveTarget::None;
}

void MprisService::raiseWindow() {
    const auto windows = QGuiApplication::topLevelWindows();
    for (QWindow* w : windows) {
        if ((w != nullptr) && w->isVisible()) {
            w->raise();
            w->requestActivate();
            break;
        }
    }
}

void MprisService::quitApp() {
    QCoreApplication::quit();
}

QString MprisService::playbackStatus() const {
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::YouTube) {
        return m_youtube->isPlaying() ? QStringLiteral("Playing")
                                      : QStringLiteral("Paused");
    }
    if (t == ActiveTarget::AudioAddict) {
        return m_audioAddict->isPlaying() ? QStringLiteral("Playing")
                                          : QStringLiteral("Paused");
    }
    if (t == ActiveTarget::LocalAudio) {
        return m_localAudio->isPlaying() ? QStringLiteral("Playing")
                                         : QStringLiteral("Paused");
    }
    return QStringLiteral("Stopped");
}

QVariantMap MprisService::metadata() const {
    QVariantMap meta;
    const ActiveTarget t = currentTarget();
#ifdef HAVE_QT_DBUS
    if (t == ActiveTarget::YouTube) {
        QString safeId = m_youtube->videoId();
        for (QChar& ch : safeId) {
            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
                  || (ch >= '0' && ch <= '9') || ch == '_')) {
                ch = '_';
            }
        }
        if (safeId.isEmpty())
            safeId = QStringLiteral("unknown");
        meta.insert(QStringLiteral("mpris:trackid"),
                    QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/"
                                                                       "mpris/"
                                                                       "MediaPl"
                                                                       "ayer2/"
                                                                       "Track/"
                                                                       "yt_")
                                                        + safeId)));
        meta.insert(QStringLiteral("xesam:title"), m_youtube->videoTitle());
        meta.insert(QStringLiteral("xesam:artist"),
                    QStringList{QStringLiteral("YouTube")});
        meta.insert(QStringLiteral("mpris:length"),
                    static_cast<qlonglong>(m_youtube->duration() * 1000000.0));
        meta.insert(QStringLiteral("mpris:artUrl"),
                    QStringLiteral("https://i.ytimg.com/vi/%1/hqdefault.jpg")
                        .arg(m_youtube->videoId()));
    } else if (t == ActiveTarget::AudioAddict) {
        const QString title = m_audioAddict->currentTrackTitle().isEmpty()
            ? m_audioAddict->currentChannelName()
            : m_audioAddict->currentTrackTitle();
        const QString artist = m_audioAddict->currentTrackArtist().isEmpty()
            ? m_audioAddict->currentChannelNetworkName()
            : m_audioAddict->currentTrackArtist();
        meta.insert(QStringLiteral("mpris:trackid"),
                    QVariant::fromValue(QDBusObjectPath(
                        QStringLiteral("/org/mpris/MediaPlayer2/Track/aa_")
                        + QString::number(m_audioAddict->currentChannelId()))));
        meta.insert(QStringLiteral("xesam:title"), title);
        meta.insert(QStringLiteral("xesam:artist"), QStringList{artist});
        meta.insert(QStringLiteral("xesam:album"),
                    m_audioAddict->currentChannelName());
        if (m_audioAddict->currentTrackDuration() > 0.0) {
            meta.insert(QStringLiteral("mpris:length"),
                        static_cast<qlonglong>(
                            m_audioAddict->currentTrackDuration() * 1000000.0));
        }
        if (!m_audioAddict->currentChannelArt().isEmpty()) {
            meta.insert(QStringLiteral("mpris:artUrl"),
                        m_audioAddict->currentChannelArt());
        }
    } else if (t == ActiveTarget::LocalAudio) {
        meta.insert(
            QStringLiteral("mpris:trackid"),
            QVariant::fromValue(QDBusObjectPath(
                QStringLiteral("/org/mpris/MediaPlayer2/Track/la_")
                + QString::number(qHash(m_localAudio->currentTrackPath())))));
        meta.insert(QStringLiteral("xesam:title"),
                    m_localAudio->currentTrackTitle());
        if (!m_localAudio->currentTrackArtist().isEmpty()) {
            meta.insert(QStringLiteral("xesam:artist"),
                        QStringList{m_localAudio->currentTrackArtist()});
        }
        if (!m_localAudio->currentTrackAlbum().isEmpty()) {
            meta.insert(QStringLiteral("xesam:album"),
                        m_localAudio->currentTrackAlbum());
        }
        if (m_localAudio->duration() > 0.0) {
            meta.insert(
                QStringLiteral("mpris:length"),
                static_cast<qlonglong>(m_localAudio->duration() * 1000000.0));
        }
        if (!m_localAudio->currentTrackArtUrl().isEmpty()) {
            meta.insert(QStringLiteral("mpris:artUrl"),
                        m_localAudio->currentTrackArtUrl());
        }
    }
#else
    Q_UNUSED(t);
#endif
    return meta;
}

double MprisService::volume() const {
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::YouTube)
        return m_youtube->volume() / 100.0;
    if (t == ActiveTarget::AudioAddict)
        return m_audioAddict->volume() / 100.0;
    if (t == ActiveTarget::LocalAudio)
        return m_localAudio->volume() / 100.0;
    return 1.0;
}

void MprisService::setVolume(double vol) {
    const int pct = qBound(0, qRound(vol * 100.0), 100);
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::YouTube)
        m_youtube->setVolume(pct);
    else if (t == ActiveTarget::AudioAddict)
        m_audioAddict->setVolume(pct);
    else if (t == ActiveTarget::LocalAudio)
        m_localAudio->setVolume(pct);
}

qlonglong MprisService::positionMicros() const {
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::YouTube)
        return static_cast<qlonglong>(m_youtube->currentTime() * 1000000.0);
    if (t == ActiveTarget::AudioAddict)
        return static_cast<qlonglong>(m_audioAddict->currentTrackElapsed()
                                      * 1000000.0);
    if (t == ActiveTarget::LocalAudio)
        return static_cast<qlonglong>(m_localAudio->currentTime() * 1000000.0);
    return 0;
}

bool MprisService::canGoNext() const {
    const ActiveTarget t = currentTarget();
    return (t == ActiveTarget::AudioAddict && m_audioAddict->isPlaying())
        || (t == ActiveTarget::LocalAudio);
}

bool MprisService::canGoPrevious() const {
    return currentTarget() == ActiveTarget::LocalAudio;
}

bool MprisService::canPlay() const {
    return currentTarget() != ActiveTarget::None;
}

bool MprisService::canPause() const {
    return currentTarget() != ActiveTarget::None;
}

bool MprisService::canSeek() const {
    const ActiveTarget t = currentTarget();
    return t == ActiveTarget::YouTube || t == ActiveTarget::LocalAudio;
}

void MprisService::play() {
    const ActiveTarget t = currentTarget();
    SCKD_LOG_INFO() << "[MPRIS] Play target=" << static_cast<int>(t);
    if (t == ActiveTarget::YouTube) {
        m_youtube->play();
    } else if (t == ActiveTarget::AudioAddict && !m_audioAddict->isPlaying()) {
        m_audioAddict->togglePlayPause();
    } else if (t == ActiveTarget::LocalAudio && !m_localAudio->isPlaying()) {
        m_localAudio->togglePlayPause();
    }
}

void MprisService::pause() {
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::YouTube && m_youtube->isPlaying()) {
        m_youtube->pause();
    } else if (t == ActiveTarget::AudioAddict && m_audioAddict->isPlaying()) {
        m_audioAddict->togglePlayPause();
    } else if (t == ActiveTarget::LocalAudio && m_localAudio->isPlaying()) {
        m_localAudio->pausePlayback();
    }
}

void MprisService::playPause() {
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::YouTube) {
        m_youtube->togglePlay();
    } else if (t == ActiveTarget::AudioAddict) {
        m_audioAddict->togglePlayPause();
    } else if (t == ActiveTarget::LocalAudio) {
        m_localAudio->togglePlayPause();
    }
}

void MprisService::stop() {
    const ActiveTarget t = currentTarget();
    SCKD_LOG_INFO() << "[MPRIS] Stop target=" << static_cast<int>(t);
    if (t == ActiveTarget::YouTube) {
        m_youtube->stopCast();
    } else if (t == ActiveTarget::AudioAddict) {
        m_audioAddict->stop();
    } else if (t == ActiveTarget::LocalAudio) {
        m_localAudio->stop();
    }
}

void MprisService::next() {
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::AudioAddict && m_audioAddict->isPlaying()) {
        m_audioAddict->nextTrack();
    } else if (t == ActiveTarget::LocalAudio) {
        m_localAudio->nextTrack();
    }
}

void MprisService::previous() {
    if (currentTarget() == ActiveTarget::LocalAudio) {
        m_localAudio->previousTrack();
    }
}

void MprisService::seek(qlonglong offsetMicros) {
    const ActiveTarget t = currentTarget();
    if (t == ActiveTarget::YouTube) {
        const double target = qBound(0.0,
                                     m_youtube->currentTime()
                                         + (offsetMicros / 1000000.0),
                                     m_youtube->duration());
        m_youtube->seek(target);
    } else if (t == ActiveTarget::LocalAudio) {
        const double target = qBound(0.0,
                                     m_localAudio->currentTime()
                                         + (offsetMicros / 1000000.0),
                                     m_localAudio->duration());
        m_localAudio->seek(target);
    }
}

void MprisService::emitPropertiesChanged(const QVariantMap& changed) {
#ifdef HAVE_QT_DBUS
    if (!m_registered || changed.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createSignal(
        QString::fromLatin1(kMprisPath),
        QString::fromLatin1(kPropsIface),
        QStringLiteral("PropertiesChanged"));
    msg << QString::fromLatin1(kMprisPlayerIface) << changed << QStringList();
    QDBusConnection::sessionBus().send(msg);
#else
    Q_UNUSED(changed);
#endif
}

#ifdef HAVE_QT_DBUS
    #include "mprisservice.moc"
#endif
