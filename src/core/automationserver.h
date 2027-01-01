#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTcpServer>

class QQuickItem;
class QQuickWindow;

// Lightweight loopback-only JSON-lines RPC server for Playwright/Spix-style
// automated testing of the running Qt Quick / QML application.
// Disabled by default unless launched with --enable-automation.
class AutomationServer : public QObject {
    Q_OBJECT

public:
    explicit AutomationServer(QObject* parent = nullptr);
    ~AutomationServer() override;

    void setRootObject(QObject* root);
    bool start(quint16 port = 9876);
    void stop();
    bool isListening() const;
    quint16 port() const;

private slots:
    void onNewConnection();

private:
    QJsonObject handleCommand(const QJsonObject& request);
    QJsonObject okResponse(const QJsonObject& result) const;
    QJsonObject errorResponse(const QString& message) const;

    QObject* findObjectByName(const QString& objectName) const;
    QQuickWindow* resolveWindow(QObject* obj) const;
    void collectNamedObjects(QObject* node,
                             const QString& prefix,
                             bool onlyVisible,
                             QJsonArray& out) const;

    QTcpServer m_server;
    QPointer<QObject> m_root;
};
