#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

/**
 * Abstract base interface for all media services integrated into SckdIn
 * (e.g. YouTube, DI.FM, and future services).
 */
class ServiceInterface : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString serviceId READ serviceId CONSTANT)
    Q_PROPERTY(QString displayName READ displayName CONSTANT)
    Q_PROPERTY(QString description READ description CONSTANT)
    Q_PROPERTY(QString iconUrl READ iconUrl CONSTANT)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QVariantMap diagnostics READ diagnostics NOTIFY diagnosticsChanged)

public:
    explicit ServiceInterface(QObject *parent = nullptr) : QObject(parent) {}
    ~ServiceInterface() override = default;

    virtual QString serviceId() const = 0;
    virtual QString displayName() const = 0;
    virtual QString description() const = 0;
    virtual QString iconUrl() const = 0;

    virtual bool isEnabled() const { return m_enabled; }
    virtual void setEnabled(bool enabled)
    {
        if (m_enabled != enabled) {
            m_enabled = enabled;
            emit enabledChanged(enabled);
            emit diagnosticsChanged();
        }
    }

    virtual QString statusMessage() const { return m_statusMessage; }
    virtual QString errorMessage() const { return m_errorMessage; }
    virtual QVariantMap diagnostics() const { return {}; }

public slots:
    // Called by ServiceRegistry when another service starts playing (only one service plays at a time).
    virtual void pausePlayback() {}

signals:
    void enabledChanged(bool enabled);
    void statusMessageChanged(const QString &message);
    void errorMessageChanged(const QString &message);
    void diagnosticsChanged();
    void logMessage(const QString &message);
    void playbackStarted();

protected:
    void updateStatusMessage(const QString &msg)
    {
        if (m_statusMessage != msg) {
            m_statusMessage = msg;
            emit statusMessageChanged(msg);
            emit diagnosticsChanged();
        }
    }

    void updateErrorMessage(const QString &msg)
    {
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
