#pragma once

#include "platform/resourcesamplerbackend.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

class ResourceMonitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(double cpuPercent READ cpuPercent NOTIFY metricsChanged)
    Q_PROPERTY(double memoryMB READ memoryMB NOTIFY metricsChanged)
    Q_PROPERTY(int gpuPercent READ gpuPercent NOTIFY metricsChanged)
    Q_PROPERTY(bool gpuAvailable READ gpuAvailable NOTIFY metricsChanged)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY metricsChanged)

public:
    using ConfigGetter = std::function<QString(const QString& key,
                                               const QString& defaultVal)>;
    using ConfigSetter = std::function<void(const QString& key,
                                            const QString& val)>;

    explicit ResourceMonitor(QObject* parent = nullptr);
    explicit ResourceMonitor(std::unique_ptr<ResourceSamplerBackend> backend,
                             QObject* parent = nullptr);
    ~ResourceMonitor() override;

    void setConfigStore(ConfigGetter getter, ConfigSetter setter);

    bool enabled() const {
        return m_enabled;
    }
    Q_INVOKABLE void setEnabled(bool enabled);

    double cpuPercent() const {
        return m_cpuPercent;
    }
    double memoryMB() const {
        return m_memoryMB;
    }
    int gpuPercent() const {
        return m_gpuPercent;
    }
    bool gpuAvailable() const {
        return m_gpuPercent >= 0;
    }
    QString summaryText() const;
    QString backendName() const;

    // Pure testable helpers for Linux /proc parsing and CPU percentage math
    static qint64 parseProcStatCpuTicks(const QByteArray& statLine);
    static double parseProcStatusVmRssMB(const QByteArray& statusText);
    static double computeCpuPercent(qint64 deltaProcTicks,
                                    qint64 clockTicksPerSec,
                                    double elapsedSecs,
                                    int cpuCount);

signals:
    void enabledChanged(bool enabled);
    void metricsChanged();

private slots:
    void sampleNow();

private:
    std::unique_ptr<ResourceSamplerBackend> m_backend;
    ConfigGetter m_getConfig;
    ConfigSetter m_setConfig;
    bool m_enabled = false;
    double m_cpuPercent = 0.0;
    double m_memoryMB = 0.0;
    int m_gpuPercent = -1;

    QTimer m_timer;
    QElapsedTimer m_elapsed;
};
