#include "tracklistmodel.h"

#include <QSet>

TrackRecord TrackRecord::fromVariantMap(const QVariantMap& m, bool fav) {
    TrackRecord r;
    r.filePath = m.value(QStringLiteral("filePath")).toString();
    r.title = m.value(QStringLiteral("title")).toString();
    r.artist = m.value(QStringLiteral("artist")).toString();
    r.primaryArtist = m.value(QStringLiteral("primaryArtist")).toString();
    r.album = m.value(QStringLiteral("album")).toString();
    r.genre = m.value(QStringLiteral("genre")).toString();
    r.trackNumber = m.value(QStringLiteral("trackNumber")).toInt();
    r.year = m.value(QStringLiteral("year")).toInt();
    r.duration = m.value(QStringLiteral("duration")).toDouble();
    r.bitrate = m.value(QStringLiteral("bitrate")).toInt();
    r.format = m.value(QStringLiteral("format")).toString();
    r.artUrl = m.value(QStringLiteral("artUrl")).toString();
    r.playCount = m.value(QStringLiteral("playCount")).toInt();
    r.lastPlayedAt = m.value(QStringLiteral("lastPlayedAt")).toLongLong();
    r.lastPosition = m.value(QStringLiteral("lastPosition")).toDouble();
    r.isFavorite = fav || m.value(QStringLiteral("isFavorite")).toBool();
    return r;
}

QVariantMap TrackRecord::toVariantMap() const {
    return {
        {QStringLiteral("filePath"), filePath},
        {QStringLiteral("title"), title},
        {QStringLiteral("artist"), artist},
        {QStringLiteral("primaryArtist"), primaryArtist},
        {QStringLiteral("album"), album},
        {QStringLiteral("genre"), genre},
        {QStringLiteral("trackNumber"), trackNumber},
        {QStringLiteral("year"), year},
        {QStringLiteral("duration"), duration},
        {QStringLiteral("bitrate"), bitrate},
        {QStringLiteral("format"), format},
        {QStringLiteral("artUrl"), artUrl},
        {QStringLiteral("playCount"), playCount},
        {QStringLiteral("lastPlayedAt"), lastPlayedAt},
        {QStringLiteral("lastPosition"), lastPosition},
        {QStringLiteral("isFavorite"), isFavorite},
    };
}

TrackListModel::TrackListModel(QObject* parent)
    : QAbstractListModel(parent) {
}

int TrackListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_tracks.size();
}

QVariant TrackListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_tracks.size()) {
        return {};
    }
    const TrackRecord& r = m_tracks.at(index.row());
    switch (role) {
    case FilePathRole: return r.filePath;
    case TitleRole: return r.title;
    case ArtistRole: return r.artist;
    case PrimaryArtistRole: return r.primaryArtist;
    case AlbumRole: return r.album;
    case GenreRole: return r.genre;
    case TrackNumberRole: return r.trackNumber;
    case YearRole: return r.year;
    case DurationRole: return r.duration;
    case BitrateRole: return r.bitrate;
    case FormatRole: return r.format;
    case ArtUrlRole: return r.artUrl;
    case PlayCountRole: return r.playCount;
    case LastPlayedAtRole: return r.lastPlayedAt;
    case LastPositionRole: return r.lastPosition;
    case IsFavoriteRole: return r.isFavorite;
    default: return {};
    }
}

QHash<int, QByteArray> TrackListModel::roleNames() const {
    return {
        {FilePathRole, "filePath"},
        {TitleRole, "title"},
        {ArtistRole, "artist"},
        {PrimaryArtistRole, "primaryArtist"},
        {AlbumRole, "album"},
        {GenreRole, "genre"},
        {TrackNumberRole, "trackNumber"},
        {YearRole, "year"},
        {DurationRole, "duration"},
        {BitrateRole, "bitrate"},
        {FormatRole, "format"},
        {ArtUrlRole, "artUrl"},
        {PlayCountRole, "playCount"},
        {LastPlayedAtRole, "lastPlayedAt"},
        {LastPositionRole, "lastPosition"},
        {IsFavoriteRole, "isFavorite"},
    };
}

void TrackListModel::setTracks(const QVector<TrackRecord>& tracks) {
    beginResetModel();
    m_tracks = tracks;
    rebuildIndex();
    endResetModel();
    emit countChanged();
}

void TrackListModel::setTracksFromVariantList(
    const QVariantList& list,
    const QSet<QString>& favoritePaths) {
    QVector<TrackRecord> records;
    records.reserve(list.size());
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        records.append(
            TrackRecord::fromVariantMap(m, favoritePaths.contains(fp)));
    }
    setTracks(records);
}

void TrackListModel::clear() {
    if (m_tracks.isEmpty())
        return;
    beginResetModel();
    m_tracks.clear();
    m_rowByPath.clear();
    endResetModel();
    emit countChanged();
}

bool TrackListModel::updateProgress(const QString& filePath,
                                    double positionSecs) {
    const int row = m_rowByPath.value(filePath, -1);
    if (row < 0 || row >= m_tracks.size())
        return false;
    const double clamped = qMax(0.0, positionSecs);
    if (qFuzzyCompare(m_tracks[row].lastPosition + 1.0, clamped + 1.0))
        return false;
    m_tracks[row].lastPosition = clamped;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {LastPositionRole});
    return true;
}

bool TrackListModel::updatePlayStats(const QString& filePath,
                                     int playCount,
                                     qint64 lastPlayedAt) {
    const int row = m_rowByPath.value(filePath, -1);
    if (row < 0 || row >= m_tracks.size())
        return false;
    m_tracks[row].playCount = playCount;
    m_tracks[row].lastPlayedAt = lastPlayedAt;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {PlayCountRole, LastPlayedAtRole});
    return true;
}

bool TrackListModel::updateFavorite(const QString& filePath, bool favorite) {
    const int row = m_rowByPath.value(filePath, -1);
    if (row < 0 || row >= m_tracks.size())
        return false;
    if (m_tracks[row].isFavorite == favorite)
        return false;
    m_tracks[row].isFavorite = favorite;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {IsFavoriteRole});
    return true;
}

bool TrackListModel::updateArtUrl(const QString& filePath,
                                  const QString& artUrl) {
    const int row = m_rowByPath.value(filePath, -1);
    if (row < 0 || row >= m_tracks.size())
        return false;
    if (m_tracks[row].artUrl == artUrl)
        return false;
    m_tracks[row].artUrl = artUrl;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {ArtUrlRole});
    return true;
}

QVariantMap TrackListModel::get(int row) const {
    if (row < 0 || row >= m_tracks.size())
        return {};
    return m_tracks.at(row).toVariantMap();
}

int TrackListModel::indexOfPath(const QString& filePath) const {
    return m_rowByPath.value(filePath, -1);
}

void TrackListModel::rebuildIndex() {
    m_rowByPath.clear();
    m_rowByPath.reserve(m_tracks.size());
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (!m_tracks[i].filePath.isEmpty()) {
            m_rowByPath.insert(m_tracks[i].filePath, i);
        }
    }
}
