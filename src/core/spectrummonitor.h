#pragma once

#include "platform/spectrumbackend.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include <memory>
#include <vector>

class SpectrumMonitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool youtubeEnabled READ youtubeEnabled WRITE setYoutubeEnabled
                   NOTIFY youtubeEnabledChanged)
    Q_PROPERTY(QVariantList bars READ bars NOTIFY barsChanged)
    Q_PROPERTY(QString backendName READ backendName CONSTANT)

public:
    using ConfigGetter = std::function<QString(const QString&, const QString&)>;
    using ConfigSetter = std::function<void(const QString&, const QString&)>;

    explicit SpectrumMonitor(QObject* parent = nullptr);
    explicit SpectrumMonitor(std::unique_ptr<SpectrumBackend> backend,
                             QObject* parent = nullptr);
    ~SpectrumMonitor() override;

    void setConfigStore(ConfigGetter getter, ConfigSetter setter);

    bool supported() const;
    bool enabled() const {
        return m_enabled;
    }
    bool youtubeEnabled() const {
        return m_youtubeEnabled;
    }
    QVariantList bars() const {
        return m_bars;
    }
    QString backendName() const;

    Q_INVOKABLE void setEnabled(bool enabled);
    Q_INVOKABLE void setYoutubeEnabled(bool enabled);
    Q_INVOKABLE void setPlaybackActive(bool active);

signals:
    void enabledChanged(bool enabled);
    void youtubeEnabledChanged(bool enabled);
    void barsChanged();

private:
    void processSamples(const float* samples, int count);
    void computeFftAndUpdateBars();
    void updateCaptureState();
    void decayBars();

    std::unique_ptr<SpectrumBackend> m_backend;
    ConfigGetter m_getConfig;
    ConfigSetter m_setConfig;
    QTimer m_decayTimer;

    bool m_enabled = true;
    bool m_youtubeEnabled = true;
    bool m_playbackActive = false;
    bool m_capturing = false;
    QVariantList m_bars;
    std::vector<float> m_ring;
    std::vector<double> m_smoothed;
};
