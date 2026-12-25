#pragma once

#include <QHostAddress>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTimer>
#include <QUdpSocket>
#include <QVariantList>
#include <QVariantMap>

class QSslSocket;
class QTcpSocket;
class QNetworkAccessManager;
class QProcess;
class AudioAddictService;
class LocalAudioService;
class PlayerController;

/**
 * Native zero-dependency Chromecast / Chromecast Audio casting client.
 * - Discovers devices via mDNS (_googlecast._tcp.local) or manual IP.
 * - Speaks Cast v2 (4-byte length-prefixed protobuf over TLS port 8009).
 * - Serves local audio files & artwork over a LAN HTTP Range server.
 */
class ChromecastService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(bool discovering READ discovering NOTIFY discoveringChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectionChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY connectionChanged)
    Q_PROPERTY(QString connectedDeviceName READ connectedDeviceName NOTIFY connectionChanged)
    Q_PROPERTY(QString connectedDeviceHost READ connectedDeviceHost NOTIFY connectionChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackStateChanged)
    Q_PROPERTY(double volume READ volume NOTIFY playbackStateChanged)
    Q_PROPERTY(bool castingYouTube READ castingYouTube NOTIFY connectionChanged)
    Q_PROPERTY(double currentTime READ currentTime NOTIFY playbackStateChanged)
    Q_PROPERTY(double duration READ duration NOTIFY playbackStateChanged)

public:
    explicit ChromecastService(QObject *parent = nullptr);
    ~ChromecastService() override;

    void setLocalIp(const QString &ip) { m_localIp = ip; }
    void setServices(AudioAddictService *aa, LocalAudioService *la, PlayerController *yt = nullptr);
    void setEqualizerFilter(const QString &filterString);

    QVariantList devices() const { return m_devices; }
    bool discovering() const { return m_discovering; }
    bool connected() const { return m_connected; }
    bool connecting() const { return m_connecting; }
    QString connectedDeviceName() const { return m_connectedDeviceName; }
    QString connectedDeviceHost() const { return m_connectedDeviceHost; }
    QString statusText() const { return m_statusText; }
    bool isPlaying() const { return m_isPlaying; }
    double volume() const { return m_volume; }
    bool castingYouTube() const { return m_castingYouTube; }
    double currentTime() const { return m_currentTime; }
    double duration() const { return m_duration; }

public slots:
    void discoverDevices();
    void addManualDevice(const QString &host, const QString &name = QString(), int port = 8009);
    void connectAndCastCurrent(const QString &host, int port = 8009, const QString &name = QString());
    void disconnectFromDevice();

    bool castCurrentMedia();
    void castLocalFile(const QString &filePath, const QString &title,
                       const QString &artist, const QString &album,
                       const QString &artFilePath = QString(),
                       double startTime = 0.0);
    void castStreamUrl(const QString &url, const QString &contentType,
                       const QString &title, const QString &artist,
                       const QString &album, const QString &artUrl, bool isLive,
                       double startTime = 0.0);
    void castYouTubeAudio(const QString &videoId, const QString &title, const QString &thumbnailUrl);

    void play();
    void pause();
    void togglePlayPause();
    void stop();
    void seek(double seconds);
    void setVolume(double level01);

signals:
    void devicesChanged();
    void discoveringChanged(bool discovering);
    void connectionChanged();
    void statusChanged(const QString &status);
    void playbackStateChanged();

private slots:
    void onMdnsReadyRead();
    void onSslConnected();
    void onSslDisconnected();
    void onSslReadyRead();
    void onHeartbeatTick();
    void onHttpNewConnection();

private:
    struct PendingMedia {
        bool valid = false;
        QString url;
        QString contentType;
        QString title;
        QString artist;
        QString album;
        QString artUrl;
        bool isLive = false;
        double startTime = 0.0;
    };

    void setStatus(const QString &msg);
    void upsertDevice(const QString &host, int port, const QString &name, const QString &model);
    QString bestLocalIpForTarget(const QString &targetHost) const;
    bool ensureHttpServer();

    void sendCastMessage(const QString &destinationId, const QString &ns, const QString &jsonPayload);
    void handleCastPacket(const QByteArray &packet);
    void sendLoadPendingMedia();
    void serveHttpFile(QTcpSocket *sock, const QString &path, const QByteArray &rangeHeader, const QString &contentType);
    void serveHttpProxy(QTcpSocket *sock, const QByteArray &rangeHeader);
    void serveHttpFfmpegEq(QTcpSocket *sock, const QString &inputSource, bool isRemoteUrl, double startOffsetSecs = 0.0);
    static QString stripLavfiWrapper(const QString &af);

    static QByteArray encodeCastMessage(const QString &sourceId, const QString &destinationId,
                                        const QString &ns, const QString &payloadUtf8);
    static bool decodeCastMessage(const QByteArray &data, QString &outSource, QString &outDest,
                                  QString &outNs, QString &outPayload);
    static QByteArray buildMdnsPtrQuery(const QString &serviceName);
    static QString readDnsName(const QByteArray &pkt, int &offset, int depth = 0);
    static QString mimeTypeForFile(const QString &filePath);

    AudioAddictService *m_audioAddict = nullptr;
    LocalAudioService *m_localAudio = nullptr;
    PlayerController *m_youtube = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
    QProcess *m_ytdlpProc = nullptr;
    QString m_localIp;

    QUdpSocket *m_mdnsSocket = nullptr;
    QTimer *m_mdnsTimer = nullptr;
    bool m_discovering = false;
    QVariantList m_devices;

    QSslSocket *m_ssl = nullptr;
    QTimer *m_heartbeatTimer = nullptr;
    QTimer *m_statusPollTimer = nullptr;
    QTimer *m_eqReloadTimer = nullptr;
    int m_eqReloadSeq = 0;
    double m_ffmpegStartOffset = 0.0;
    QByteArray m_recvBuf;
    bool m_connected = false;
    bool m_connecting = false;
    QString m_connectedDeviceHost;
    int m_connectedDevicePort = 8009;
    QString m_connectedDeviceName;
    QString m_transportId;
    qint64 m_mediaSessionId = 0;
    int m_requestId = 1;
    bool m_isPlaying = false;
    double m_volume = 0.8;
    bool m_castingYouTube = false;
    double m_currentTime = 0.0;
    double m_duration = 0.0;
    QString m_statusText;

    PendingMedia m_pendingMedia;

    QTcpServer *m_httpServer = nullptr;
    QString m_servedAudioPath;
    QString m_servedArtPath;
    QString m_servedToken;
    QString m_proxyUpstreamUrl;
    QString m_proxyContentType;
    QString m_equalizerFilter;
    QString m_lastCastKey;
};
