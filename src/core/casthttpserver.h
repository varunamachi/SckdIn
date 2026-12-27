#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QTcpServer;
class QTcpSocket;

class CastHttpServer : public QObject {
    Q_OBJECT

public:
    explicit CastHttpServer(QNetworkAccessManager* nam,
                            QObject* parent = nullptr);
    ~CastHttpServer() override;

    bool ensureRunning();
    void stop();
    quint16 serverPort() const;

    void setLocalMedia(const QString& token,
                       const QString& audioPath,
                       const QString& artPath);
    void setProxyUpstream(const QString& token,
                          const QString& upstreamUrl,
                          const QString& contentType);
    void setEqualizerFilter(const QString& filterString);

    QString proxyUpstreamUrl() const {
        return m_proxyUpstreamUrl;
    }
    bool isFfmpegEqActive() const;

    static QString stripLavfiWrapper(const QString& af);
    static QString mimeTypeForFile(const QString& filePath);

signals:
    void statusError(const QString& message);

private slots:
    void onNewConnection();

private:
    void serveFileAsync(QTcpSocket* sock,
                        const QString& path,
                        const QByteArray& rangeHeader,
                        const QString& contentType);
    void serveProxy(QTcpSocket* sock, const QByteArray& rangeHeader);
    void serveFfmpegEq(QTcpSocket* sock,
                       const QString& inputSource,
                       bool isRemoteUrl,
                       double startOffsetSecs = 0.0);

    QNetworkAccessManager* m_nam = nullptr;
    QTcpServer* m_server = nullptr;

    QString m_servedToken;
    QString m_servedAudioPath;
    QString m_servedArtPath;
    QString m_proxyUpstreamUrl;
    QString m_proxyContentType;
    QString m_equalizerFilter;
};
