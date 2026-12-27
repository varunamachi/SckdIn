#pragma once

#include "../src/core/serviceinterface.h"

class MockMediaService : public ServiceInterface {
    Q_OBJECT

public:
    explicit MockMediaService(const QString& id,
                              const QString& name,
                              QObject* parent = nullptr)
        : ServiceInterface(parent)
        , m_id(id)
        , m_name(name) {
    }

    QString serviceId() const override {
        return m_id;
    }
    QString displayName() const override {
        return m_name;
    }
    QString description() const override {
        return QStringLiteral("Mock service");
    }
    QString iconUrl() const override {
        return {};
    }

    bool isPlaybackActive() const override {
        return m_playing;
    }
    double playbackPosition() const override {
        return m_pos;
    }
    double playbackDuration() const override {
        return m_dur;
    }
    int playbackVolume() const override {
        return m_vol;
    }
    QString mediaTitle() const override {
        return m_title;
    }
    QString mediaSubtitle() const override {
        return m_subtitle;
    }
    QString mediaItemId() const override {
        return m_itemId;
    }

    void simulatePlay(const QString& itemId,
                      const QString& title,
                      double dur = 180.0) {
        m_itemId = itemId;
        m_title = title;
        m_dur = dur;
        m_playing = true;
        emit mediaMetadataChanged();
        emit playbackStateChanged();
        emit playbackStarted();
    }

    void togglePlayback() override {
        ++toggleCount;
        m_playing = !m_playing;
        emit playbackStateChanged();
    }

    void pausePlayback() override {
        ++pauseCount;
        m_playing = false;
        emit playbackStateChanged();
    }

    void stopPlayback() override {
        ++stopCount;
        m_playing = false;
        m_pos = 0.0;
        emit playbackStateChanged();
    }

    void seekTo(double seconds) override {
        m_pos = seconds;
        lastSeek = seconds;
        emit playbackPositionChanged();
    }

    void setPlaybackVolume(int vol) override {
        m_vol = vol;
        lastVolume = vol;
        emit playbackStateChanged();
    }

    void setAudioFilter(const QString& af) override {
        lastAudioFilter = af;
        ++audioFilterUpdates;
    }

    int toggleCount = 0;
    int pauseCount = 0;
    int stopCount = 0;
    int audioFilterUpdates = 0;
    double lastSeek = -1.0;
    int lastVolume = -1;
    QString lastAudioFilter;

private:
    QString m_id;
    QString m_name;
    bool m_playing = false;
    double m_pos = 0.0;
    double m_dur = 0.0;
    int m_vol = 80;
    QString m_title;
    QString m_subtitle;
    QString m_itemId;
};
