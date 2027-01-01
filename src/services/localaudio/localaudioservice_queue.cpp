#include "localaudioservice.h"
#include "../youtube/followedchannelsdb.h"

#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <algorithm>

namespace {
constexpr const char* kAllPseudo = "All";
} // namespace

QVariantMap LocalAudioService::trackByPath(const QString& filePath) const {
    const auto it = m_trackIndexByPath.constFind(filePath);
    if (it != m_trackIndexByPath.constEnd() && it.value() >= 0
        && it.value() < m_allTracks.size()) {
        return m_allTracks.at(it.value()).toMap();
    }
    return {};
}

bool LocalAudioService::isArtistFavorite(const QString& artist) const {
    return m_favArtistKeys.contains(artist.trimmed());
}

bool LocalAudioService::isAlbumFavorite(const QString& artist,
                                        const QString& album) const {
    return m_favAlbumKeys.contains(albumFavKey(artist, album));
}

bool LocalAudioService::isTrackFavorite(const QString& filePath) const {
    return m_favTrackPaths.contains(filePath.trimmed());
}

void LocalAudioService::setViewMode(const QString& mode) {
    const QString clean = mode.trimmed().toLower();
    if (clean.isEmpty())
        return;
    if (clean != QLatin1String("playlist")) {
        m_selectedPlaylistId = -1;
    }
    if (m_viewMode != clean) {
        m_viewMode = clean;
        saveSelectionState();
        emit viewModeChanged();
        emit selectionChanged();
    }
    rebuildTracks();
}

void LocalAudioService::reloadPlaylists() {
    m_playlists.clear();
    if (m_db != nullptr) {
        // Ensure special "Favourites" playlist exists
        m_db->createLocalAudioPlaylist(QStringLiteral("Favourites"));
        m_playlists = m_db->loadLocalAudioPlaylists();
        if (m_selectedPlaylistId > 0) {
            m_activePlaylistPaths = m_db->loadLocalAudioPlaylistPaths(
                m_selectedPlaylistId);
        } else {
            m_activePlaylistPaths.clear();
        }
    }
    emit playlistsChanged();
}

void LocalAudioService::selectPlaylist(int playlistId) {
    m_selectedPlaylistId = playlistId;
    if (playlistId > 0) {
        m_viewMode = QStringLiteral("playlist");
        if (m_db != nullptr) {
            m_activePlaylistPaths = m_db->loadLocalAudioPlaylistPaths(
                playlistId);
        }
    } else {
        m_viewMode = QStringLiteral("library");
        m_activePlaylistPaths.clear();
    }
    saveSelectionState();
    emit viewModeChanged();
    emit selectionChanged();
    rebuildTracks();
}

int LocalAudioService::createPlaylist(const QString& name) {
    if (m_db == nullptr)
        return -1;
    const int id = m_db->createLocalAudioPlaylist(name);
    reloadPlaylists();
    return id;
}

void LocalAudioService::renamePlaylist(int playlistId, const QString& newName) {
    if (m_db == nullptr)
        return;
    if (m_db->renameLocalAudioPlaylist(playlistId, newName)) {
        reloadPlaylists();
    }
}

void LocalAudioService::deletePlaylist(int playlistId) {
    if (m_db == nullptr)
        return;
    if (m_db->deleteLocalAudioPlaylist(playlistId)) {
        if (m_selectedPlaylistId == playlistId) {
            m_selectedPlaylistId = -1;
            m_activePlaylistPaths.clear();
            m_viewMode = QStringLiteral("library");
            emit viewModeChanged();
            emit selectionChanged();
        }
        reloadPlaylists();
        rebuildTracks();
    }
}

void LocalAudioService::addTrackToPlaylist(int playlistId,
                                           const QString& filePath) {
    if ((m_db == nullptr) || playlistId <= 0 || filePath.trimmed().isEmpty())
        return;
    m_db->addLocalAudioPlaylistItem(playlistId, filePath);
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
}

void LocalAudioService::addAlbumToPlaylist(int playlistId,
                                           const QString& artist,
                                           const QString& album) {
    if ((m_db == nullptr) || playlistId <= 0)
        return;
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    for (const QVariant& v : matches) {
        const QString
            fp = v.toMap().value(QStringLiteral("filePath")).toString();
        if (!fp.isEmpty()) {
            m_db->addLocalAudioPlaylistItem(playlistId, fp);
        }
    }
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
    updateStatusMessage(QString("Added %1 track(s) from %2 to playlist.")
                            .arg(matches.size())
                            .arg(album));
}

void LocalAudioService::addArtistToPlaylist(int playlistId,
                                            const QString& artist) {
    if ((m_db == nullptr) || playlistId <= 0)
        return;
    const QVariantList matches = tracksMatchingArtist(artist);
    for (const QVariant& v : matches) {
        const QString
            fp = v.toMap().value(QStringLiteral("filePath")).toString();
        if (!fp.isEmpty()) {
            m_db->addLocalAudioPlaylistItem(playlistId, fp);
        }
    }
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
    updateStatusMessage(QString("Added %1 track(s) by %2 to playlist.")
                            .arg(matches.size())
                            .arg(artist));
}

void LocalAudioService::removeTrackFromPlaylist(int playlistId,
                                                const QString& filePath) {
    if ((m_db == nullptr) || playlistId <= 0)
        return;
    m_db->removeLocalAudioPlaylistItem(playlistId, filePath);
    reloadPlaylists();
    if (m_selectedPlaylistId == playlistId) {
        rebuildTracks();
    }
}

void LocalAudioService::reloadPlayQueue() {
    m_playQueuePaths.clear();
    m_playQueue.clear();
    if (m_db != nullptr) {
        const QStringList raw = m_db->loadLocalAudioPlayQueue();
        for (const QString& fp : raw) {
            if (!QFile::exists(fp))
                continue;
            m_playQueuePaths.append(fp);
            QVariantMap m = trackByPath(fp);
            if (m.isEmpty()) {
                m.insert(QStringLiteral("filePath"), fp);
                m.insert(QStringLiteral("title"),
                         QFileInfo(fp).completeBaseName());
                m.insert(QStringLiteral("artist"),
                         QStringLiteral("Unknown Artist"));
                m.insert(QStringLiteral("album"), QString());
                m.insert(QStringLiteral("format"), formatFromPath(fp));
            }
            m_playQueue.append(m);
        }
    }
    if (m_getConfig) {
        bool ok = false;
        const int savedIdx = m_getConfig(QStringLiteral("local_audio_queue_"
                                                        "index"),
                                         QStringLiteral("-1"))
                                 .toInt(&ok);
        if (ok && savedIdx >= 0 && savedIdx < m_playQueuePaths.size()) {
            m_playQueueIndex = savedIdx;
        } else {
            m_playQueueIndex = m_playQueuePaths.isEmpty() ? -1 : 0;
        }
        if (m_getConfig) {
            m_shuffleEnabled = (m_getConfig(QStringLiteral("local_audio_"
                                                           "shuffle"),
                                            QStringLiteral("0"))
                                == QLatin1String("1"));
            const QString rep = m_getConfig(QStringLiteral("local_audio_"
                                                           "repeat"),
                                            QStringLiteral("off"))
                                    .trimmed()
                                    .toLower();
            if (rep == QLatin1String("all") || rep == QLatin1String("one")
                || rep == QLatin1String("off")) {
                m_repeatMode = rep;
            }
            emit queueModeChanged();
        }
        // Restore currently selected track metadata (paused) so user sees last
        // played track on launch
        if (m_currentTrackPath.isEmpty() && m_playQueueIndex >= 0
            && m_playQueueIndex < m_playQueue.size()) {
            const QVariantMap cur = m_playQueue.at(m_playQueueIndex).toMap();
            m_currentTrackPath = cur.value(QStringLiteral("filePath"))
                                     .toString();
            m_currentTrackTitle = cur.value(QStringLiteral("title")).toString();
            m_currentTrackArtist = cur.value(QStringLiteral("artist"))
                                       .toString();
            m_currentTrackAlbum = cur.value(QStringLiteral("album")).toString();
            m_currentTrackArtUrl = cur.value(QStringLiteral("artUrl"))
                                       .toString();
            m_currentTrackFormat = cur.value(QStringLiteral("format"))
                                       .toString();
            if (m_currentTrackFormat.isEmpty())
                m_currentTrackFormat = formatFromPath(m_currentTrackPath);
            m_currentTrackBitrate = cur.value(QStringLiteral("bitrate"))
                                        .toInt();
            m_duration = cur.value(QStringLiteral("duration")).toDouble();
            const double savedPos = cur.value(QStringLiteral("lastPosition"))
                                        .toDouble();
            m_currentTime = (savedPos >= 1.0
                             && (m_duration <= 0.0
                                 || savedPos < m_duration - 3.0))
                ? savedPos
                : 0.0;
            m_mpvFileLoaded = false;
            emit currentTrackChanged();
            emit playbackProgressChanged();
        }
    }
    if (m_queueModel != nullptr) {
        m_queueModel->setTracksFromVariantList(m_playQueue, m_favTrackPaths);
    }
    emit playQueueChanged();
}

void LocalAudioService::persistPlayQueue() const {
    if (m_queueModel != nullptr) {
        m_queueModel->setTracksFromVariantList(m_playQueue, m_favTrackPaths);
    }
    if (m_db != nullptr) {
        m_db->saveLocalAudioPlayQueue(m_playQueuePaths);
    }
    if (m_setConfig) {
        m_setConfig(QStringLiteral("local_audio_queue_index"),
                    QString::number(m_playQueueIndex));
        m_setConfig(QStringLiteral("local_audio_queue_current"),
                    m_currentTrackPath);
        m_setConfig(QStringLiteral("local_audio_shuffle"),
                    m_shuffleEnabled ? QStringLiteral("1")
                                     : QStringLiteral("0"));
        m_setConfig(QStringLiteral("local_audio_repeat"), m_repeatMode);
    }
}

void LocalAudioService::resetShufflePool(int excludeIndex) {
    m_shuffleRemaining.clear();
    for (int i = 0; i < m_playQueuePaths.size(); ++i) {
        if (i != excludeIndex) {
            m_shuffleRemaining.append(i);
        }
    }
    auto* rng = QRandomGenerator::global();
    for (int i = m_shuffleRemaining.size() - 1; i > 0; --i) {
        const int j = rng->bounded(i + 1);
        m_shuffleRemaining.swapItemsAt(i, j);
    }
}

QVariantList LocalAudioService::tracksMatchingArtist(
    const QString& artist) const {
    const QString targetKey = normalizeGroupKey(artist);
    QVariantList out;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist"))
                           .toString()
                           .trimmed();
        if (prim.isEmpty())
            prim = computePrimaryArtist(
                m.value(QStringLiteral("artist")).toString());
        if (normalizeGroupKey(prim) == targetKey) {
            out.append(m);
        }
    }
    return out;
}

QVariantList LocalAudioService::tracksMatchingAlbum(
    const QString& artist,
    const QString& album) const {
    const QString aKey = normalizeGroupKey(artist);
    const QString albKey = normalizeGroupKey(album);
    const bool anyArtist = (artist.trimmed().isEmpty()
                            || artist == QLatin1String(kAllPseudo));
    QVariantList out;
    for (const QVariant& v : m_allTracks) {
        const QVariantMap m = v.toMap();
        QString prim = m.value(QStringLiteral("primaryArtist"))
                           .toString()
                           .trimmed();
        if (prim.isEmpty())
            prim = computePrimaryArtist(
                m.value(QStringLiteral("artist")).toString());
        if (!anyArtist && normalizeGroupKey(prim) != aKey)
            continue;
        if (normalizeGroupKey(m.value(QStringLiteral("album")).toString())
            == albKey) {
            out.append(m);
        }
    }
    return out;
}

void LocalAudioService::playAlbumNow(const QString& artist,
                                     const QString& album) {
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    if (matches.isEmpty())
        return;
    int firstAdded = -1;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        if (firstAdded < 0)
            firstAdded = m_playQueuePaths.size();
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (firstAdded >= 0) {
        m_shuffleRemaining.clear();
        playTrackInQueue(firstAdded);
    }
}

void LocalAudioService::playArtistNow(const QString& artist) {
    const QVariantList matches = tracksMatchingArtist(artist);
    if (matches.isEmpty())
        return;
    int firstAdded = -1;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        if (firstAdded < 0)
            firstAdded = m_playQueuePaths.size();
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (firstAdded >= 0) {
        m_shuffleRemaining.clear();
        playTrackInQueue(firstAdded);
    }
}

void LocalAudioService::replaceQueueWithAlbum(const QString& artist,
                                              const QString& album) {
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    if (matches.isEmpty())
        return;
    m_playQueuePaths.clear();
    m_playQueue.clear();
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (m_playQueuePaths.isEmpty())
        return;
    int startIdx = 0;
    if (m_shuffleEnabled) {
        startIdx = QRandomGenerator::global()->bounded(m_playQueuePaths.size());
        resetShufflePool(startIdx);
    } else {
        m_shuffleRemaining.clear();
    }
    playTrackInQueue(startIdx);
}

void LocalAudioService::replaceQueueWithArtist(const QString& artist) {
    const QVariantList matches = tracksMatchingArtist(artist);
    if (matches.isEmpty())
        return;
    m_playQueuePaths.clear();
    m_playQueue.clear();
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!QFile::exists(fp))
            continue;
        m_playQueuePaths.append(fp);
        m_playQueue.append(m);
    }
    if (m_playQueuePaths.isEmpty())
        return;
    int startIdx = 0;
    if (m_shuffleEnabled) {
        startIdx = QRandomGenerator::global()->bounded(m_playQueuePaths.size());
        resetShufflePool(startIdx);
    } else {
        m_shuffleRemaining.clear();
    }
    playTrackInQueue(startIdx);
}

void LocalAudioService::setShuffleEnabled(bool enabled) {
    if (m_shuffleEnabled == enabled)
        return;
    m_shuffleEnabled = enabled;
    if (m_shuffleEnabled) {
        resetShufflePool(m_playQueueIndex);
    } else {
        m_shuffleRemaining.clear();
    }
    persistPlayQueue();
    emit queueModeChanged();
}

void LocalAudioService::toggleShuffle() {
    setShuffleEnabled(!m_shuffleEnabled);
}

void LocalAudioService::setRepeatMode(const QString& mode) {
    const QString clean = mode.trimmed().toLower();
    if (clean != QLatin1String("off") && clean != QLatin1String("all")
        && clean != QLatin1String("one")) {
        return;
    }
    if (m_repeatMode == clean)
        return;
    m_repeatMode = clean;
    persistPlayQueue();
    emit queueModeChanged();
}

void LocalAudioService::cycleRepeatMode() {
    if (m_repeatMode == QLatin1String("off")) {
        setRepeatMode(QStringLiteral("all"));
    } else if (m_repeatMode == QLatin1String("all")) {
        setRepeatMode(QStringLiteral("one"));
    } else {
        setRepeatMode(QStringLiteral("off"));
    }
}

void LocalAudioService::enqueueTrack(const QString& filePath) {
    const QString fp = filePath.trimmed();
    if (fp.isEmpty() || !QFile::exists(fp))
        return;
    m_playQueuePaths.append(fp);
    QVariantMap m = trackByPath(fp);
    if (m.isEmpty()) {
        m.insert(QStringLiteral("filePath"), fp);
        m.insert(QStringLiteral("title"), QFileInfo(fp).completeBaseName());
        m.insert(QStringLiteral("format"), formatFromPath(fp));
    }
    m_playQueue.append(m);
    if (m_playQueueIndex < 0)
        m_playQueueIndex = 0;
    persistPlayQueue();
    emit playQueueChanged();
    updateStatusMessage(QString("Added to queue: %1")
                            .arg(m.value(QStringLiteral("title")).toString()));
}

void LocalAudioService::enqueueTrackNext(const QString& filePath) {
    const QString fp = filePath.trimmed();
    if (fp.isEmpty() || !QFile::exists(fp))
        return;
    const int insertAt = (m_playQueueIndex >= 0
                          && m_playQueueIndex < m_playQueuePaths.size())
        ? (m_playQueueIndex + 1)
        : 0;
    m_playQueuePaths.insert(insertAt, fp);
    QVariantMap m = trackByPath(fp);
    if (m.isEmpty()) {
        m.insert(QStringLiteral("filePath"), fp);
        m.insert(QStringLiteral("title"), QFileInfo(fp).completeBaseName());
        m.insert(QStringLiteral("format"), formatFromPath(fp));
    }
    m_playQueue.insert(insertAt, m);
    if (m_playQueueIndex < 0)
        m_playQueueIndex = 0;
    persistPlayQueue();
    emit playQueueChanged();
    updateStatusMessage(QString("Queued next: %1")
                            .arg(m.value(QStringLiteral("title")).toString()));
}

void LocalAudioService::enqueueAlbum(const QString& artist,
                                     const QString& album) {
    const QVariantList matches = tracksMatchingAlbum(artist, album);
    int added = 0;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (QFile::exists(fp)) {
            m_playQueuePaths.append(fp);
            m_playQueue.append(m);
            ++added;
        }
    }
    if (added > 0) {
        if (m_playQueueIndex < 0)
            m_playQueueIndex = 0;
        if (m_shuffleEnabled)
            resetShufflePool(m_playQueueIndex);
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(
            QString("Queued %1 track(s) from %2.").arg(added).arg(album));
    }
}

void LocalAudioService::enqueueArtist(const QString& artist) {
    const QVariantList matches = tracksMatchingArtist(artist);
    int added = 0;
    for (const QVariant& v : matches) {
        const QVariantMap m = v.toMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (QFile::exists(fp)) {
            m_playQueuePaths.append(fp);
            m_playQueue.append(m);
            ++added;
        }
    }
    if (added > 0) {
        if (m_playQueueIndex < 0)
            m_playQueueIndex = 0;
        if (m_shuffleEnabled)
            resetShufflePool(m_playQueueIndex);
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(
            QString("Queued %1 track(s) by %2.").arg(added).arg(artist));
    }
}

void LocalAudioService::enqueuePlaylist(int playlistId) {
    if ((m_db == nullptr) || playlistId <= 0)
        return;
    int added = 0;
    for (const QString& fp : m_db->loadLocalAudioPlaylistPaths(playlistId)) {
        if (!QFile::exists(fp))
            continue;
        m_playQueuePaths.append(fp);
        QVariantMap m = trackByPath(fp);
        if (m.isEmpty()) {
            m.insert(QStringLiteral("filePath"), fp);
            m.insert(QStringLiteral("title"), QFileInfo(fp).completeBaseName());
            m.insert(QStringLiteral("format"), formatFromPath(fp));
        }
        m_playQueue.append(m);
        ++added;
    }
    if (added > 0) {
        if (m_playQueueIndex < 0)
            m_playQueueIndex = 0;
        persistPlayQueue();
        emit playQueueChanged();
        updateStatusMessage(
            QString("Queued %1 track(s) from playlist.").arg(added));
    }
}

void LocalAudioService::playTrackInQueue(int index) {
    playTrackInQueueInternal(index, true);
}

void LocalAudioService::playTrackInQueueInternal(int index,
                                                 bool useSavedProgress) {
    if (index < 0 || index >= m_playQueuePaths.size())
        return;
    m_playQueueIndex = index;
    if (m_shuffleEnabled) {
        m_shuffleRemaining.removeAll(index);
    }
    const QString fp = m_playQueuePaths.at(index);
    persistPlayQueue();
    emit playQueueChanged();
    playTrackInternal(fp, useSavedProgress);
}

void LocalAudioService::removeFromQueue(int index) {
    if (index < 0 || index >= m_playQueuePaths.size())
        return;
    m_playQueuePaths.removeAt(index);
    m_playQueue.removeAt(index);
    if (m_playQueuePaths.isEmpty()) {
        m_playQueueIndex = -1;
    } else if (index < m_playQueueIndex) {
        m_playQueueIndex -= 1;
    } else if (m_playQueueIndex >= m_playQueuePaths.size()) {
        m_playQueueIndex = m_playQueuePaths.size() - 1;
    }
    if (m_shuffleEnabled) {
        resetShufflePool(m_playQueueIndex);
    }
    persistPlayQueue();
    emit playQueueChanged();
}

void LocalAudioService::clearQueue() {
    m_playQueuePaths.clear();
    m_playQueue.clear();
    m_shuffleRemaining.clear();
    m_playQueueIndex = -1;
    persistPlayQueue();
    emit playQueueChanged();
}

void LocalAudioService::reloadFavorites() {
    m_favArtistKeys.clear();
    m_favAlbumKeys.clear();
    m_favTrackPaths.clear();
    m_favoriteArtists.clear();
    m_favoriteAlbums.clear();
    m_favoriteTracks.clear();
    if (m_db != nullptr) {
        for (const QVariant& v : m_db->loadLocalAudioFavorites()) {
            const QVariantMap fm = v.toMap();
            const QString type = fm.value(QStringLiteral("itemType"))
                                     .toString();
            const QString key = fm.value(QStringLiteral("itemKey")).toString();
            if (type == QLatin1String("artist")) {
                m_favArtistKeys.insert(key);
                m_favoriteArtists.append(fm);
            } else if (type == QLatin1String("album")) {
                m_favAlbumKeys.insert(key);
                m_favoriteAlbums.append(fm);
            } else if (type == QLatin1String("track")) {
                m_favTrackPaths.insert(key);
                QVariantMap t = trackByPath(key);
                if (!t.isEmpty()) {
                    m_favoriteTracks.append(t);
                } else if (QFile::exists(key)) {
                    m_favoriteTracks.append(QVariantMap{
                        {"filePath", key},
                        {"title", fm.value(QStringLiteral("title")).toString()},
                        {"artist",
                         fm.value(QStringLiteral("artist")).toString()},
                        {"album", fm.value(QStringLiteral("album")).toString()},
                        {"format", formatFromPath(key)},
                    });
                }
            }
        }
    }
    emit favoritesChanged();
}

void LocalAudioService::toggleFavoriteArtist(const QString& artist) {
    const QString clean = artist.trimmed();
    if ((m_db == nullptr) || clean.isEmpty()
        || clean == QLatin1String(kAllPseudo))
        return;
    const bool next = !m_favArtistKeys.contains(clean);
    m_db->setLocalAudioFavorite(
        QStringLiteral("artist"), clean, clean, QString(), QString(), next);
    reloadFavorites();
}

void LocalAudioService::toggleFavoriteAlbum(const QString& artist,
                                            const QString& album) {
    const QString a = artist.trimmed();
    const QString alb = album.trimmed();
    if ((m_db == nullptr) || alb.isEmpty() || alb == QLatin1String(kAllPseudo))
        return;
    const QString key = albumFavKey(a, alb);
    const bool next = !m_favAlbumKeys.contains(key);
    m_db->setLocalAudioFavorite(
        QStringLiteral("album"), key, a, alb, QString(), next);
    reloadFavorites();
}

void LocalAudioService::toggleFavoriteTrack(const QString& filePath) {
    const QString fp = filePath.trimmed();
    if ((m_db == nullptr) || fp.isEmpty())
        return;
    const bool next = !m_favTrackPaths.contains(fp);
    const QVariantMap t = trackByPath(fp);
    m_db->setLocalAudioFavorite(QStringLiteral("track"),
                                fp,
                                t.value(QStringLiteral("artist")).toString(),
                                t.value(QStringLiteral("album")).toString(),
                                t.value(QStringLiteral("title")).toString(),
                                next);
    // Keep special non-deletable "Favourites" playlist in sync with starred
    // tracks
    const int favPlId = m_db->createLocalAudioPlaylist(QStringLiteral("Favourit"
                                                                      "es"));
    if (favPlId > 0) {
        if (next) {
            m_db->addLocalAudioPlaylistItem(favPlId, fp);
        } else {
            m_db->removeLocalAudioPlaylistItem(favPlId, fp);
        }
        reloadPlaylists();
        if (m_selectedPlaylistId == favPlId) {
            rebuildTracks();
        }
    }
    if (m_trackModel != nullptr)
        m_trackModel->updateFavorite(fp, next);
    if (m_queueModel != nullptr)
        m_queueModel->updateFavorite(fp, next);
    reloadFavorites();
}
