#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QString>
#include <QVariantMap>
#include <QVector>

struct TrackRecord {
    QString filePath;
    QString title;
    QString artist;
    QString primaryArtist;
    QString album;
    QString genre;
    int trackNumber = 0;
    int year = 0;
    double duration = 0.0;
    int bitrate = 0;
    QString format;
    QString artUrl;
    int playCount = 0;
    qint64 lastPlayedAt = 0;
    double lastPosition = 0.0;
    bool isFavorite = false;

    static TrackRecord fromVariantMap(const QVariantMap& m, bool fav = false);
    QVariantMap toVariantMap() const;
};

class TrackListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        FilePathRole = Qt::UserRole + 1,
        TitleRole,
        ArtistRole,
        PrimaryArtistRole,
        AlbumRole,
        GenreRole,
        TrackNumberRole,
        YearRole,
        DurationRole,
        BitrateRole,
        FormatRole,
        ArtUrlRole,
        PlayCountRole,
        LastPlayedAtRole,
        LastPositionRole,
        IsFavoriteRole
    };
    Q_ENUM(Roles)

    explicit TrackListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index,
                  int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setTracks(const QVector<TrackRecord>& tracks);
    void setTracksFromVariantList(const QVariantList& list,
                                  const QSet<QString>& favoritePaths = {});
    void clear();

    bool updateProgress(const QString& filePath, double positionSecs);
    bool updatePlayStats(const QString& filePath,
                         int playCount,
                         qint64 lastPlayedAt);
    bool updateFavorite(const QString& filePath, bool favorite);
    bool updateArtUrl(const QString& filePath, const QString& artUrl);

    Q_INVOKABLE QVariantMap get(int row) const;
    int indexOfPath(const QString& filePath) const;

signals:
    void countChanged();

private:
    void rebuildIndex();

    QVector<TrackRecord> m_tracks;
    QHash<QString, int> m_rowByPath;
};
