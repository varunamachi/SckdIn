#include "spectrumbackend.h"
#include "../debuglog.h"

#include <QProcess>
#include <QStandardPaths>
#include <vector>

namespace {

class LinuxSpectrumBackend : public SpectrumBackend {
public:
    LinuxSpectrumBackend() {
        m_parecPath = QStandardPaths::findExecutable(QStringLiteral("parec"));
        m_pwCatPath = QStandardPaths::findExecutable(QStringLiteral("pw-cat"));
    }

    ~LinuxSpectrumBackend() override {
        stop();
    }

    bool isSupported() const override {
        return !m_parecPath.isEmpty() || !m_pwCatPath.isEmpty();
    }

    QString name() const override {
        if (!m_parecPath.isEmpty()) {
            return QStringLiteral("PulseAudio (parec)");
        }
        if (!m_pwCatPath.isEmpty()) {
            return QStringLiteral("PipeWire (pw-cat)");
        }
        return QStringLiteral("Unavailable");
    }

    bool start(SampleCallback onSamples) override {
        stop();
        if (!isSupported() || !onSamples) {
            return false;
        }
        m_callback = std::move(onSamples);
        m_proc = new QProcess();

        QObject::connect(
            m_proc, &QProcess::readyReadStandardError, m_proc, [this]() {
                if (!m_proc) {
                    return;
                }
                const QString err = QString::fromUtf8(
                                        m_proc->readAllStandardError())
                                        .trimmed();
                if (!err.isEmpty()) {
                    SCKD_LOG_WARN() << "[Spectrum]" << err;
                }
            });

        QObject::connect(
            m_proc, &QProcess::readyReadStandardOutput, m_proc, [this]() {
                if (!m_proc || !m_callback) {
                    return;
                }
                m_pcmBuf.append(m_proc->readAllStandardOutput());
                constexpr int kBytesPerSample = 2; // s16le
                const int totalSamples = m_pcmBuf.size() / kBytesPerSample;
                if (totalSamples <= 0) {
                    return;
                }
                const int bytesToConsume = totalSamples * kBytesPerSample;
                const auto* raw = reinterpret_cast<const int16_t*>(
                    m_pcmBuf.constData());
                std::vector<float> floats(totalSamples);
                for (int i = 0; i < totalSamples; ++i) {
                    floats[i] = static_cast<float>(raw[i]) / 32768.0f;
                }
                m_pcmBuf.remove(0, bytesToConsume);
                m_callback(floats.data(), totalSamples);
            });

        if (!m_parecPath.isEmpty()) {
            // @DEFAULT_MONITOR@ works natively on both PulseAudio & PipeWire
            m_proc->start(m_parecPath,
                          {QStringLiteral("--device=@DEFAULT_MONITOR@"),
                           QStringLiteral("--format=s16le"),
                           QStringLiteral("--rate=22050"),
                           QStringLiteral("--channels=1"),
                           QStringLiteral("--latency-msec=40"),
                           QStringLiteral("--raw")});
        } else {
            m_proc->start(m_pwCatPath,
                          {QStringLiteral("--record"),
                           QStringLiteral("--target=@DEFAULT_AUDIO_SINK@."
                                          "monitor"),
                           QStringLiteral("--format=s16"),
                           QStringLiteral("--rate=22050"),
                           QStringLiteral("--channels=1"),
                           QStringLiteral("-")});
        }

        if (!m_proc->waitForStarted(1000)) {
            SCKD_LOG_WARN() << "[Spectrum] Failed to start" << name();
            delete m_proc;
            m_proc = nullptr;
            m_callback = nullptr;
            return false;
        }
        SCKD_LOG_INFO() << "[Spectrum] Started capture via" << name();
        return true;
    }

    void stop() override {
        m_callback = nullptr;
        m_pcmBuf.clear();
        if (m_proc != nullptr) {
            m_proc->disconnect();
            m_proc->kill();
            m_proc->waitForFinished(500);
            delete m_proc;
            m_proc = nullptr;
        }
    }

private:
    QString m_parecPath;
    QString m_pwCatPath;
    QProcess* m_proc = nullptr;
    QByteArray m_pcmBuf;
    SampleCallback m_callback;
};

} // namespace

std::unique_ptr<SpectrumBackend> createSpectrumBackend() {
    return std::make_unique<LinuxSpectrumBackend>();
}
