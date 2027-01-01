#pragma once

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QTimer>

class QUrlQuery;

class LoungeService : public QObject {
    Q_OBJECT
public:
    explicit LoungeService(const QString& screenId = QString(),
                           const QString& deviceName = "SckdIn",
                           QObject* parent = nullptr,
                           const QString& screenIdSecret = QString());
    ~LoungeService() override;

    QString screenId() const {
        return m_screenId;
    }
    QString screenIdSecret() const {
        return m_screenIdSecret;
    }
    QString pairingCode() const {
        return m_pairingCode;
    }

    void initialize();
    void stop();
    void refreshPairingCode();
    void registerPairingCode(const QString& codeFromPhone);
    void startChannelListener();
    void reportState(const QString& videoId,
                     double currentTime,
                     double duration,
                     bool isPlaying);

signals:
    void videoReceived(const QString& videoId,
                       double startTime,
                       const QString& listId);
    void playRequested();
    void pauseRequested();
    void seekRequested(double seconds);
    void stopRequested();
    void pairingCodeUpdated(const QString& code);
    void screenIdUpdated(const QString& screenId);
    void remoteConnected(const QString& name, const QString& user);
    void remoteDisconnected(const QString& name);
    void logMessage(const QString& msg);

private slots:
    void onListenReadyRead();
    void onListenFinished();
    void pollNext();

private:
    void log(const QString& msg);
    void ensureScreenId(std::function<void()> onDone, bool forceNew = false);
    void regenerateScreenAndReconnect();
    void fetchPairingCode(std::function<void()> onDone = nullptr);
    void fetchLoungeToken(std::function<void(bool)> onDone = nullptr);
    void doInitialBind();
    void listenForEvents();
    void appendSecretParams(QUrlQuery& params) const;
    void parseBindChunks(const QByteArray& text);
    void processEventItem(const QJsonArray& item);
    void extractVideoInfo(const QJsonObject& payload,
                          QString& outVideoId,
                          double& outStartTime,
                          QString& outListId) const;
    void scheduleReconnect(int delayMs);

    QNetworkAccessManager* m_nam = nullptr;
    QNetworkReply* m_listenReply = nullptr;
    QTimer* m_reconnectTimer = nullptr;

    QString m_deviceName;
    QString m_screenId;
    QString m_screenIdSecret;
    QString m_loungeToken;
    QString m_pairingCode;
    bool m_running = false;

    QString m_sid;
    QString m_gsessionid;
    int m_rid = 0;
    int m_aid = 0;
    int m_ofs = 0;
    int m_secretErrorCount = 0;
    bool m_regeneratingScreen = false;
    QByteArray m_streamBuffer;
};
