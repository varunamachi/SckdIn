#pragma once

#include "../../core/serviceinterface.h"

#include <QNetworkAccessManager>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class RadioDb;
struct mpv_handle;

class InternetRadioService : public ServiceInterface {
    Q_OBJECT
    Q_PROPERTY(QVariantList stations READ stations NOTIFY stationsChanged)
    Q_PROPERTY(QVariantList favorites READ favorites NOTIFY favoritesChanged)
    Q_PROPERTY(bool showFavoritesOnly READ showFavoritesOnly WRITE
                   setShowFavoritesOnly NOTIFY showFavoritesOnlyChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString currentStationName READ currentStationName NOTIFY
                   currentStationChanged)
    Q_PROPERTY(QString currentTrackTitle READ currentTrackTitle NOTIFY
                   currentStationChanged)
    Q_PROPERTY(QString currentStationArt READ currentStationArt NOTIFY
                   currentStationChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackStateChanged)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)

public:
    explicit InternetRadioService(QObject* parent = nullptr);
    ~InternetRadioService() override;

    void openDatabase(const QString& dbPath);

    // ServiceInterface overrides
    QString serviceId() const override {
        return QStringLiteral("radio");
    }
    QString displayName() const override {
        return QStringLiteral("SomaFM");
    }
    QString description() const override {
        return QStringLiteral("Commercial-free internet radio from SomaFM");
    }
    QString iconUrl() const override {
        return {};
    }
    QVariantMap diagnostics() const override;

    bool isPlaybackActive() const override {
        return m_isPlaying;
    }
    int playbackVolume() const override {
        return m_volume;
    }
    QString mediaTitle() const override {
        return m_currentTrackTitle.isEmpty() ? m_currentStationName
                                             : m_currentTrackTitle;
    }
    QString mediaSubtitle() const override {
        return m_currentStationName;
    }
    QString mediaArtUrl() const override {
        return m_currentStationArt;
    }
    QString mediaItemId() const override {
        return m_currentStationId;
    }
    bool isLiveStream() const override {
        return true;
    }

    QVariantList stations() const {
        return m_showFavoritesOnly ? m_favorites : m_stations;
    }
    QVariantList favorites() const {
        return m_favorites;
    }
    bool showFavoritesOnly() const {
        return m_showFavoritesOnly;
    }
    bool loading() const {
        return m_loading;
    }
    QString currentStationName() const {
        return m_currentStationName;
    }
    QString currentTrackTitle() const {
        return m_currentTrackTitle;
    }
    QString currentStationArt() const {
        return m_currentStationArt;
    }
    QString currentStreamUrl() const {
        return m_currentStreamUrl;
    }
    bool isPlaying() const {
        return m_isPlaying;
    }
    int volume() const {
        return m_volume;
    }

    Q_INVOKABLE void setShowFavoritesOnly(bool favOnly);
    Q_INVOKABLE void loadSomaFmChannels();
    Q_INVOKABLE void toggleFavorite(const QVariantMap& station);
    Q_INVOKABLE void playStation(const QVariantMap& station);
    Q_INVOKABLE void setVolume(int vol);

public slots:
    void togglePlayback() override;
    void pausePlayback() override;
    void stopPlayback() override;
    void setAudioFilter(const QString& af) override;

signals:
    void stationsChanged();
    void favoritesChanged();
    void showFavoritesOnlyChanged();
    void loadingChanged();
    void currentStationChanged();
    void volumeChanged(int vol);
    void toastRequested(const QString& message, bool isError);

private:
    void initMpv();
    void pollMetadata();
    void reloadFavoritesFromDb();
    void annotateFavorites(QVariantList& list) const;
    void setLoading(bool loading);
    void setError(const QString& err);

    RadioDb* m_db = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    mpv_handle* m_mpv = nullptr;
    QTimer* m_metaTimer = nullptr;

    QVariantList m_stations;
    QVariantList m_favorites;
    bool m_showFavoritesOnly = false;
    bool m_loading = false;
    QString m_currentStationId;
    QString m_currentStationName;
    QString m_currentStationArt;
    QString m_currentTrackTitle;
    QString m_currentStreamUrl;
    QString m_audioFilter;
    bool m_isPlaying = false;
    int m_volume = 85;
};
