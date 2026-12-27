#pragma once

#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <QVariantMap>

class DialServer : public QObject {
    Q_OBJECT
public:
    explicit DialServer(const QString& friendlyName = "SckdIn",
                        quint16 port = 8080,
                        const QString& customIp = QString(),
                        const QString& deviceUuid = QString(),
                        const QString& screenId = QString(),
                        QObject* parent = nullptr);
    ~DialServer() override;

    static QString getLocalIp(const QString& targetRemote = "8.8.8.8");

    bool start();
    void stop();

    QString friendlyName() const {
        return m_friendlyName;
    }
    quint16 port() const {
        return m_port;
    }
    QString localIp() const {
        return m_localIp;
    }
    QString deviceUuid() const {
        return m_deviceUuid;
    }
    QString screenId() const {
        return m_screenId;
    }
    void setScreenId(const QString& id) {
        m_screenId = id;
    }

signals:
    void castRequested(const QVariantMap& params);
    void stopRequested();
    void logMessage(const QString& msg);

private slots:
    void onSsdpReadyRead();
    void onNewTcpConnection();
    void onTcpReadyRead();
    void onTcpDisconnected();
    void sendSsdpAlive();

private:
    void initSsdp();
    void initHttp();
    void respondToMsearch(const QHostAddress& sender, quint16 senderPort);
    void sendSsdpByeBye();
    void handleHttpRequest(QTcpSocket* socket,
                           const QString& method,
                           const QString& target,
                           const QByteArray& body);
    void sendHttpResponse(
        QTcpSocket* socket,
        int statusCode,
        const QString& statusText,
        const QByteArray& body,
        const QString& contentType = "application/xml; charset=utf-8",
        const QList<QPair<QString, QString>>& extraHeaders = {});
    QVariantMap parseRequestParams(const QString& query,
                                   const QByteArray& body) const;
    QString resolvePlayerHtmlPath() const;

    QString m_friendlyName;
    quint16 m_port;
    QString m_localIp;
    QString m_deviceUuid;
    QString m_screenId;

    QUdpSocket* m_ssdpSocket = nullptr;
    QTcpServer* m_httpServer = nullptr;
    QTimer* m_announceTimer = nullptr;
    QHash<QTcpSocket*, QByteArray> m_rxBuffers;
    bool m_running = false;
};
