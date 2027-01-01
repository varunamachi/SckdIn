#include "spectrummonitor.h"
#include "debuglog.h"

#include <cmath>
#include <complex>

namespace {
constexpr const char* kConfigKey = "show_spectrum";
constexpr const char* kYtConfigKey = "show_spectrum_youtube";
constexpr int kFftSize = 512;
constexpr int kNumBars = 16;
constexpr double kPi = 3.14159265358979323846;

void fftRadix2(std::vector<std::complex<double>>& a) {
    const int n = static_cast<int>(a.size());
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * kPi / static_cast<double>(len);
        const std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (int j = 0; j < len / 2; ++j) {
                const auto u = a[i + j];
                const auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}
} // namespace

SpectrumMonitor::SpectrumMonitor(QObject* parent)
    : SpectrumMonitor(createSpectrumBackend(), parent) {
}

SpectrumMonitor::SpectrumMonitor(std::unique_ptr<SpectrumBackend> backend,
                                 QObject* parent)
    : QObject(parent)
    , m_backend(std::move(backend))
    , m_smoothed(kNumBars, 0.0) {
    m_bars.reserve(kNumBars);
    for (int i = 0; i < kNumBars; ++i) {
        m_bars.append(0.0);
    }
    m_ring.reserve(kFftSize * 2);
    m_decayTimer.setInterval(45);
    connect(&m_decayTimer, &QTimer::timeout, this, &SpectrumMonitor::decayBars);
}

SpectrumMonitor::~SpectrumMonitor() {
    if (m_backend) {
        m_backend->stop();
    }
}

void SpectrumMonitor::setConfigStore(ConfigGetter getter, ConfigSetter setter) {
    m_getConfig = std::move(getter);
    m_setConfig = std::move(setter);
    if (m_getConfig) {
        const QString saved = m_getConfig(QString::fromLatin1(kConfigKey),
                                          QStringLiteral("1"));
        const bool on = (saved == QLatin1String("1")
                         || saved.compare(QLatin1String("true"),
                                          Qt::CaseInsensitive)
                             == 0);
        if (on != m_enabled) {
            m_enabled = on;
            emit enabledChanged(m_enabled);
        }
        const QString savedYt = m_getConfig(QString::fromLatin1(kYtConfigKey),
                                            QStringLiteral("1"));
        const bool ytOn = (savedYt == QLatin1String("1")
                           || savedYt.compare(QLatin1String("true"),
                                              Qt::CaseInsensitive)
                               == 0);
        if (ytOn != m_youtubeEnabled) {
            m_youtubeEnabled = ytOn;
            emit youtubeEnabledChanged(m_youtubeEnabled);
        }
    }
    updateCaptureState();
}

bool SpectrumMonitor::supported() const {
    return m_backend && m_backend->isSupported();
}

QString SpectrumMonitor::backendName() const {
    return m_backend ? m_backend->name() : QStringLiteral("Unavailable");
}

void SpectrumMonitor::setEnabled(bool enabled) {
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    if (m_setConfig) {
        m_setConfig(QString::fromLatin1(kConfigKey),
                    enabled ? QStringLiteral("1") : QStringLiteral("0"));
    }
    SCKD_LOG_INFO() << "[Spectrum]" << (enabled ? "Enabled" : "Disabled");
    emit enabledChanged(m_enabled);
    updateCaptureState();
}

void SpectrumMonitor::setYoutubeEnabled(bool enabled) {
    if (m_youtubeEnabled == enabled) {
        return;
    }
    m_youtubeEnabled = enabled;
    if (m_setConfig) {
        m_setConfig(QString::fromLatin1(kYtConfigKey),
                    enabled ? QStringLiteral("1") : QStringLiteral("0"));
    }
    SCKD_LOG_INFO() << "[Spectrum] YouTube override"
                    << (enabled ? "enabled" : "disabled");
    emit youtubeEnabledChanged(m_youtubeEnabled);
}

void SpectrumMonitor::setPlaybackActive(bool active) {
    if (m_playbackActive == active) {
        return;
    }
    m_playbackActive = active;
    updateCaptureState();
}

void SpectrumMonitor::updateCaptureState() {
    const bool wantCapture = supported() && m_enabled && m_playbackActive;
    if (wantCapture == m_capturing) {
        return;
    }
    if (wantCapture) {
        m_capturing = m_backend->start([this](const float* samples, int count) {
            processSamples(samples, count);
        });
        m_decayTimer.stop();
    } else {
        if (m_backend) {
            m_backend->stop();
        }
        m_capturing = false;
        m_ring.clear();
        m_decayTimer.start();
    }
}

void SpectrumMonitor::processSamples(const float* samples, int count) {
    if ((samples == nullptr) || count <= 0) {
        return;
    }
    m_ring.insert(m_ring.end(), samples, samples + count);
    if (static_cast<int>(m_ring.size()) >= kFftSize) {
        computeFftAndUpdateBars();
        if (static_cast<int>(m_ring.size()) > kFftSize) {
            m_ring.erase(m_ring.begin(),
                         m_ring.begin()
                             + (static_cast<int>(m_ring.size()) - kFftSize));
        }
    }
}

void SpectrumMonitor::computeFftAndUpdateBars() {
    std::vector<std::complex<double>> buf(kFftSize);
    const int offset = static_cast<int>(m_ring.size()) - kFftSize;
    for (int i = 0; i < kFftSize; ++i) {
        const double window = 0.5
            * (1.0 - std::cos(2.0 * kPi * i / (kFftSize - 1)));
        buf[i] = std::complex<double>(m_ring[offset + i] * window, 0.0);
    }
    fftRadix2(buf);

    constexpr int kHalf = kFftSize / 2;
    const double minBin = 1.0;
    const double maxBin = static_cast<double>(kHalf - 1);

    for (int b = 0; b < kNumBars; ++b) {
        const double f0 = minBin
            * std::pow(maxBin / minBin, static_cast<double>(b) / kNumBars);
        const double f1 = minBin
            * std::pow(maxBin / minBin, static_cast<double>(b + 1) / kNumBars);
        int i0 = std::max(1, static_cast<int>(std::floor(f0)));
        int i1 = std::min(kHalf - 1, std::max(i0, static_cast<int>(f1)));
        double sum = 0.0;
        int n = 0;
        for (int k = i0; k <= i1; ++k) {
            sum += std::abs(buf[k]);
            ++n;
        }
        const double mag = (n > 0) ? (sum / n) / (kFftSize * 0.18) : 0.0;
        const double clamped = std::min(1.0, std::pow(mag, 0.65));
        if (clamped >= m_smoothed[b]) {
            m_smoothed[b] = clamped * 0.75 + m_smoothed[b] * 0.25;
        } else {
            m_smoothed[b] = m_smoothed[b] * 0.78;
        }
        m_bars[b] = m_smoothed[b];
    }
    emit barsChanged();
}

void SpectrumMonitor::decayBars() {
    bool anyVisible = false;
    for (int b = 0; b < kNumBars; ++b) {
        m_smoothed[b] *= 0.72;
        if (m_smoothed[b] < 0.01) {
            m_smoothed[b] = 0.0;
        } else {
            anyVisible = true;
        }
        m_bars[b] = m_smoothed[b];
    }
    emit barsChanged();
    if (!anyVisible) {
        m_decayTimer.stop();
    }
}
