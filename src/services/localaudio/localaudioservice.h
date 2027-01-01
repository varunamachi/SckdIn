#pragma once

#include "../../core/serviceinterface.h"
#include "../../core/tracklistmodel.h"

#include <QHash>
#include <QNetworkAccessManager>
#include <QSet>
#include <QStringList>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <functional>

#ifdef HAVE_LIBMPV
    #include <mpv/client.h>
#endif

class FollowedChannelsDb;
class TestLocalAudioLogic;

class LocalAudioService : public ServiceInterface {
    Q_OBJECT
    friend class TestLocalAudioLogic;
    Q_PROPERTY(QString rootDirectory READ rootDirectory NOTIFY libraryChanged)
    Q_PROPERTY(QStringList savedDirectories READ savedDirectories NOTIFY
                   libraryChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(int scanQueueCount READ scanQueueCount NOTIFY scanningChanged)
    Q_PROPERTY(
        QString scanCurrentDir READ scanCurrentDir NOTIFY scanProgressChanged)
    Q_PROPERTY(
        QString scanCurrentFile READ scanCurrentFile NOTIFY scanProgressChanged)
    Q_PROPERTY(int scanProgressCurrent READ scanProgressCurrent NOTIFY
                   scanProgressChanged)
    Q_PROPERTY(
        int scanProgressTotal READ scanProgressTotal NOTIFY scanProgressChanged)
    Q_PROPERTY(int totalTrackCount READ totalTrackCount NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList artists READ artists NOTIFY artistsChanged)
    Q_PROPERTY(QVariantList albums READ albums NOTIFY albumsChanged)
    Q_PROPERTY(QString artistSortField READ artistSortField NOTIFY sortChanged)
    Q_PROPERTY(bool artistSortAsc READ artistSortAsc NOTIFY sortChanged)
    Q_PROPERTY(QString albumSortField READ albumSortField NOTIFY sortChanged)
    Q_PROPERTY(bool albumSortAsc READ albumSortAsc NOTIFY sortChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(TrackListModel* trackModel READ trackModel CONSTANT)
    Q_PROPERTY(TrackListModel* queueModel READ queueModel CONSTANT)
    Q_PROPERTY(
        QString selectedArtist READ selectedArtist NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedAlbum READ selectedAlbum NOTIFY selectionChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(
        double currentTime READ currentTime NOTIFY playbackProgressChanged)
    Q_PROPERTY(double duration READ duration NOTIFY playbackProgressChanged)
    Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(QString currentTrackPath READ currentTrackPath NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(QString currentTrackTitle READ currentTrackTitle NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(QString currentTrackArtist READ currentTrackArtist NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(QString currentTrackAlbum READ currentTrackAlbum NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(QString currentTrackArtUrl READ currentTrackArtUrl NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(QString currentTrackFormat READ currentTrackFormat NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(int currentTrackBitrate READ currentTrackBitrate NOTIFY
                   currentTrackChanged)
    Q_PROPERTY(QString viewMode READ viewMode NOTIFY viewModeChanged)
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY playlistsChanged)
    Q_PROPERTY(
        int selectedPlaylistId READ selectedPlaylistId NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList playQueue READ playQueue NOTIFY playQueueChanged)
    Q_PROPERTY(int playQueueIndex READ playQueueIndex NOTIFY playQueueChanged)
    Q_PROPERTY(bool shuffleEnabled READ shuffleEnabled NOTIFY queueModeChanged)
    Q_PROPERTY(QString repeatMode READ repeatMode NOTIFY queueModeChanged)
    Q_PROPERTY(QVariantList favoriteArtists READ favoriteArtists NOTIFY
                   favoritesChanged)
    Q_PROPERTY(
        QVariantList favoriteAlbums READ favoriteAlbums NOTIFY favoritesChanged)
    Q_PROPERTY(
        QVariantList favoriteTracks READ favoriteTracks NOTIFY favoritesChanged)
    Q_PROPERTY(int favoritesCount READ favoritesCount NOTIFY favoritesChanged)
    Q_PROPERTY(int mostPlayedCount READ mostPlayedCount NOTIFY playStatsChanged)
    Q_PROPERTY(QVariantList broadGenres READ broadGenres NOTIFY genresChanged)
    Q_PROPERTY(QVariantList narrowGenres READ narrowGenres NOTIFY genresChanged)
    Q_PROPERTY(
        QVariantList genreMappings READ genreMappings NOTIFY genresChanged)
    Q_PROPERTY(QStringList allBroadGenreNames READ allBroadGenreNames NOTIFY
                   genresChanged)
    Q_PROPERTY(QStringList allNarrowGenreNames READ allNarrowGenreNames NOTIFY
                   genresChanged)
    Q_PROPERTY(
        QStringList allArtistNames READ allArtistNames NOTIFY artistsChanged)
    Q_PROPERTY(
        QStringList allAlbumNames READ allAlbumNames NOTIFY albumsChanged)
    Q_PROPERTY(
        QString selectedBroadGenre READ selectedBroadGenre NOTIFY genresChanged)
    Q_PROPERTY(QString selectedNarrowGenre READ selectedNarrowGenre NOTIFY
                   genresChanged)
    Q_PROPERTY(int broadGenresCount READ broadGenresCount NOTIFY genresChanged)
    Q_PROPERTY(bool genreRenaming READ genreRenaming NOTIFY genresChanged)
    Q_PROPERTY(
        QString genreRenameStatus READ genreRenameStatus NOTIFY genresChanged)
    Q_PROPERTY(bool optimizing READ optimizing NOTIFY optimizeChanged)
    Q_PROPERTY(
        QString optimizeSummary READ optimizeSummary NOTIFY optimizeChanged)
    Q_PROPERTY(QVariantList duplicateGroups READ duplicateGroups NOTIFY
                   optimizeChanged)
    Q_PROPERTY(
        QVariantList cleanupIssues READ cleanupIssues NOTIFY optimizeChanged)
    Q_PROPERTY(bool fetchingArt READ fetchingArt NOTIFY artFetchChanged)
    Q_PROPERTY(int artFetchCurrent READ artFetchCurrent NOTIFY artFetchChanged)
    Q_PROPERTY(int artFetchTotal READ artFetchTotal NOTIFY artFetchChanged)
    Q_PROPERTY(
        QString artFetchStatus READ artFetchStatus NOTIFY artFetchChanged)

public:
    using ConfigGetter = std::function<QString(const QString&, const QString&)>;
    using ConfigSetter = std::function<void(const QString&, const QString&)>;

    explicit LocalAudioService(QObject* parent = nullptr);
    ~LocalAudioService() override;

    // ServiceInterface overrides
    QString serviceId() const override {
        return QStringLiteral("localaudio");
    }
    QString displayName() const override {
        return QStringLiteral("Local Audio");
    }
    QString description() const override {
        return QStringLiteral("Browse and play local audio files with embedded "
                              "TagLib metadata and album art");
    }
    QString iconUrl() const override {
        return {};
    }
    QVariantMap diagnostics() const override;

    // Unified playback contract overrides
    bool isPlaybackActive() const override {
        return m_isPlaying;
    }
    double playbackPosition() const override {
        return m_currentTime;
    }
    double playbackDuration() const override {
        return m_duration;
    }
    int playbackVolume() const override {
        return m_volume;
    }
    QString mediaTitle() const override {
        return m_currentTrackTitle;
    }
    QString mediaSubtitle() const override {
        return m_currentTrackArtist;
    }
    QString mediaArtUrl() const override {
        return m_currentTrackArtUrl;
    }
    QString mediaItemId() const override {
        return m_currentTrackPath;
    }
    bool isLiveStream() const override {
        return false;
    }

    void setDatabase(FollowedChannelsDb* db);
    void setConfigStore(ConfigGetter getter, ConfigSetter setter);

    QString rootDirectory() const {
        return m_rootDirectory;
    }
    QStringList savedDirectories() const {
        return m_savedDirectories;
    }
    bool scanning() const {
        return m_scanning;
    }
    int scanQueueCount() const {
        return m_scanQueue.size();
    }
    QString scanCurrentDir() const {
        return m_scanCurrentDir;
    }
    QString scanCurrentFile() const {
        return m_scanCurrentFile;
    }
    int scanProgressCurrent() const {
        return m_scanProgressCurrent;
    }
    int scanProgressTotal() const {
        return m_scanProgressTotal;
    }
    int totalTrackCount() const {
        return m_allTracks.size();
    }
    QVariantList artists() const {
        return m_artists;
    }
    QVariantList albums() const {
        return m_albums;
    }
    QString artistSortField() const {
        return m_artistSortField;
    }
    bool artistSortAsc() const {
        return m_artistSortAsc;
    }
    QString albumSortField() const {
        return m_albumSortField;
    }
    bool albumSortAsc() const {
        return m_albumSortAsc;
    }
    QVariantList tracks() const {
        return m_filteredTracks;
    }
    TrackListModel* trackModel() const {
        return m_trackModel;
    }
    TrackListModel* queueModel() const {
        return m_queueModel;
    }
    QString selectedArtist() const {
        return m_selectedArtist;
    }
    QString selectedAlbum() const {
        return m_selectedAlbum;
    }
    QString searchQuery() const {
        return m_searchQuery;
    }
    bool isPlaying() const {
        return m_isPlaying;
    }
    double currentTime() const {
        return m_currentTime;
    }
    double duration() const {
        return m_duration;
    }
    int volume() const {
        return m_volume;
    }
    QString currentTrackPath() const {
        return m_currentTrackPath;
    }
    QString currentTrackTitle() const {
        return m_currentTrackTitle;
    }
    QString currentTrackArtist() const {
        return m_currentTrackArtist;
    }
    QString currentTrackAlbum() const {
        return m_currentTrackAlbum;
    }
    QString currentTrackArtUrl() const {
        return m_currentTrackArtUrl;
    }
    QString currentTrackFormat() const {
        return m_currentTrackFormat;
    }
    int currentTrackBitrate() const {
        return m_currentTrackBitrate;
    }
    QString viewMode() const {
        return m_viewMode;
    }
    QVariantList playlists() const {
        return m_playlists;
    }
    int selectedPlaylistId() const {
        return m_selectedPlaylistId;
    }
    QVariantList playQueue() const {
        return m_playQueue;
    }
    int playQueueIndex() const {
        return m_playQueueIndex;
    }
    bool shuffleEnabled() const {
        return m_shuffleEnabled;
    }
    QString repeatMode() const {
        return m_repeatMode;
    }
    QVariantList favoriteArtists() const {
        return m_favoriteArtists;
    }
    QVariantList favoriteAlbums() const {
        return m_favoriteAlbums;
    }
    QVariantList favoriteTracks() const {
        return m_favoriteTracks;
    }
    int favoritesCount() const {
        return m_favoriteArtists.size() + m_favoriteAlbums.size()
            + m_favoriteTracks.size();
    }
    int mostPlayedCount() const {
        return m_mostPlayedCount;
    }
    QVariantList broadGenres() const {
        return m_broadGenres;
    }
    QVariantList narrowGenres() const {
        return m_narrowGenres;
    }
    QVariantList genreMappings() const {
        return m_genreMappings;
    }
    QStringList allBroadGenreNames() const {
        return m_allBroadGenreNames;
    }
    QStringList allNarrowGenreNames() const {
        return m_allNarrowGenreNames;
    }
    QStringList allArtistNames() const;
    QStringList allAlbumNames() const;
    QString selectedBroadGenre() const {
        return m_selectedBroadGenre;
    }
    QString selectedNarrowGenre() const {
        return m_selectedNarrowGenre;
    }
    int broadGenresCount() const {
        return m_allBroadGenreNames.size();
    }
    bool genreRenaming() const {
        return m_genreRenaming;
    }
    QString genreRenameStatus() const {
        return m_genreRenameStatus;
    }
    bool optimizing() const {
        return m_optimizing;
    }
    QString optimizeSummary() const {
        return m_optimizeSummary;
    }
    QVariantList duplicateGroups() const {
        return m_duplicateGroups;
    }
    QVariantList cleanupIssues() const {
        return m_cleanupIssues;
    }
    bool fetchingArt() const {
        return m_fetchingArt;
    }
    int artFetchCurrent() const {
        return m_artFetchCurrent;
    }
    int artFetchTotal() const {
        return m_artFetchTotal;
    }
    QString artFetchStatus() const {
        return m_artFetchStatus;
    }

    Q_INVOKABLE bool isArtistFavorite(const QString& artist) const;
    Q_INVOKABLE bool isAlbumFavorite(const QString& artist,
                                     const QString& album) const;
    Q_INVOKABLE bool isTrackFavorite(const QString& filePath) const;

public slots:
    void scanDirectory(const QString& dirPathOrUrl);
    void addDirectory(const QString& dirPathOrUrl);
    void removeDirectory(const QString& dirPath);
    void rescanDirectory(const QString& dirPath);
    void rescanAllDirectories();
    void rescanCurrentDirectory();
    void clearAllTracks();
    void selectArtist(const QString& artist);
    void selectAlbum(const QString& album);
    void setArtistSort(const QString& field, bool ascending);
    void setAlbumSort(const QString& field, bool ascending);
    void setSearchFilter(const QString& query);
    void setViewMode(const QString& mode);
    void selectPlaylist(int playlistId);
    int createPlaylist(const QString& name);
    void renamePlaylist(int playlistId, const QString& newName);
    void deletePlaylist(int playlistId);
    void addTrackToPlaylist(int playlistId, const QString& filePath);
    void addAlbumToPlaylist(int playlistId,
                            const QString& artist,
                            const QString& album);
    void addArtistToPlaylist(int playlistId, const QString& artist);
    void removeTrackFromPlaylist(int playlistId, const QString& filePath);
    void enqueueTrack(const QString& filePath);
    void enqueueTrackNext(const QString& filePath);
    void enqueueAlbum(const QString& artist, const QString& album);
    void enqueueArtist(const QString& artist);
    void enqueuePlaylist(int playlistId);
    void playAlbumNow(const QString& artist, const QString& album);
    void playArtistNow(const QString& artist);
    void replaceQueueWithAlbum(const QString& artist, const QString& album);
    void replaceQueueWithArtist(const QString& artist);
    void setShuffleEnabled(bool enabled);
    void toggleShuffle();
    void setRepeatMode(const QString& mode);
    void cycleRepeatMode();
    void playTrackInQueue(int index);
    void removeFromQueue(int index);
    void clearQueue();
    void toggleFavoriteArtist(const QString& artist);
    void toggleFavoriteAlbum(const QString& artist, const QString& album);
    void toggleFavoriteTrack(const QString& filePath);
    void resetTrackProgress(const QString& filePath);
    void resetAllTrackProgress();
    void syncExternalPlaybackProgress(const QString& filePath,
                                      double positionSecs,
                                      double durationSecs = 0.0,
                                      bool forceSave = false);
    void optimizeDatabase();
    void applyCleanupFix(const QString& filePath,
                         const QString& artist,
                         const QString& album);
    void applyAllCleanupFixes();
    void selectBroadGenre(const QString& broadGenre);
    void selectNarrowGenre(const QString& narrowGenre);
    void addBroadGenre(const QString& name);
    void setGenreMapping(const QString& narrowGenre, const QString& broadGenre);
    void renameNarrowGenre(const QString& oldGenre, const QString& newGenre);
    int renameBroadGenre(const QString& oldBroad, const QString& newBroad);
    bool updateTrackMetadata(const QString& filePath,
                             const QString& title,
                             const QString& artist,
                             const QString& album,
                             const QString& genre,
                             int year,
                             int trackNumber);
    bool assignGenreToTrack(const QString& filePath, const QString& genre);
    int assignGenreToAlbum(const QString& artist,
                           const QString& album,
                           const QString& genre);
    int assignGenreToArtist(const QString& artist, const QString& genre);
    int renameArtist(const QString& oldArtist, const QString& newArtist);
    int renameAlbum(const QString& artist,
                    const QString& oldAlbum,
                    const QString& newAlbum);
    int changeAlbumArtist(const QString& artist,
                          const QString& album,
                          const QString& newArtist);
    int removeAlbumArt(const QString& artist, const QString& album);
    void playBroadGenreNow(const QString& broadGenre);
    void replaceQueueWithBroadGenre(const QString& broadGenre);
    void enqueueBroadGenre(const QString& broadGenre);
    void playNarrowGenreNow(const QString& narrowGenre);
    void replaceQueueWithNarrowGenre(const QString& narrowGenre);
    void enqueueNarrowGenre(const QString& narrowGenre);
    void removeDuplicateFromDb(const QString& filePath);
    void removeAllDuplicatesFromDb();
    void deleteDuplicateFile(const QString& filePath);
    void startFetchAllMissingArt();
    void stopFetchAllMissingArt();
    void reloadAfterImport();
    void playTrack(const QString& filePath);
    void togglePlayPause();
    void togglePlayback() override {
        togglePlayPause();
    }
    void pausePlayback() override;
    void stop();
    void stopPlayback() override {
        stop();
    }
    void seek(double seconds);
    void seekTo(double seconds) override {
        seek(seconds);
    }
    void nextTrack(bool autoAdvance = false);
    void nextItem() override {
        nextTrack(false);
    }
    void previousTrack();
    void previousItem() override {
        previousTrack();
    }
    void setVolume(int vol);
    void setPlaybackVolume(int vol) override {
        setVolume(vol);
    }
    void setAudioFilter(const QString& af) override;

signals:
    void libraryChanged();
    void scanningChanged(bool scanning);
    void scanProgressChanged();
    void artistsChanged();
    void albumsChanged();
    void sortChanged();
    void tracksChanged();
    void selectionChanged();
    void searchQueryChanged(const QString& query);
    void isPlayingChanged(bool playing);
    void playbackProgressChanged();
    void volumeChanged(int vol);
    void currentTrackChanged();
    void viewModeChanged();
    void playlistsChanged();
    void playQueueChanged();
    void queueModeChanged();
    void favoritesChanged();
    void playStatsChanged();
    void genresChanged();
    void optimizeChanged();
    void artFetchChanged();

private slots:
    void onMpvEvents();

private:
    void startNextScan();
    void onScanProgress(const QString& dir,
                        const QString& currentFile,
                        int current,
                        int total);
    void onScanFinished(const QString& canonicalRoot,
                        const QVariantList& scanned,
                        const QHash<QString, QStringList>& albumsNeedingArt,
                        bool cancelled);
    void loadFromDb();
    void saveSelectionState() const;
    void restoreSelectionState();
    void saveDirectories() const;
    void rebuildArtists();
    void rebuildAlbums();
    void rebuildGenres();
    void rebuildTracks();
    void reloadPlaylists();
    void reloadPlayQueue();
    void persistPlayQueue() const;
    void resetShufflePool(int excludeIndex = -1);
    QVariantList tracksMatchingArtist(const QString& artist) const;
    QVariantList tracksMatchingAlbum(const QString& artist,
                                     const QString& album) const;
    QVariantList tracksMatchingBroadGenre(const QString& broadGenre) const;
    QVariantList tracksMatchingNarrowGenre(const QString& narrowGenre) const;
    void saveCurrentTrackProgress(bool force = false);
    void recomputeMostPlayedCount();
    void reloadFavorites();
    QVariantMap trackByPath(const QString& filePath) const;
    static QString albumFavKey(const QString& artist, const QString& album);
    static QString formatFromPath(const QString& filePath);
    static QString computePrimaryArtist(const QString& artist);
    static QString normalizeGroupKey(const QString& name);
    static QString suggestBroadGenre(const QString& narrowGenre);
    static bool writeTagsToFile(const QString& filePath,
                                const QString& title,
                                const QString& artist,
                                const QString& album,
                                const QString& genre,
                                int year,
                                int trackNumber);
    static bool writeGenreTagToFile(const QString& filePath,
                                    const QString& genre);
    static bool writeArtistTagToFile(const QString& filePath,
                                     const QString& artist);
    static bool writeAlbumTagToFile(const QString& filePath,
                                    const QString& album);
    static QVariantMap detectCleanupIssue(const QVariantMap& track);
    static QString computeFileSha256(const QString& filePath);
    QString saveArtBytesToDisk(const QString& cacheKey,
                               const QByteArray& bytes) const;
    QString artDiskPath(const QString& cacheKey) const;
    QString extractEmbeddedArt(const QString& filePath) const;
    QString findFolderArt(const QString& fileDir) const;
    void fetchOnlineArtForAlbum(const QString& artist,
                                const QString& album,
                                const QStringList& filePaths);
    void fetchMusicBrainzArtFallback(const QString& artist,
                                     const QString& album,
                                     const QString& key,
                                     const QStringList& filePaths);
    void applyDownloadedAlbumArt(const QString& key,
                                 const QByteArray& bytes,
                                 const QStringList& filePaths);
    void processNextArtFetch();
    QVariantMap parseTrackFile(const QString& filePath,
                               const QString& rootDir) const;
    void guessMetadataFromPath(const QString& filePath,
                               const QString& rootDir,
                               QString& title,
                               QString& artist,
                               QString& album,
                               int& trackNo) const;
    void playTrackInternal(const QString& filePath, bool useSavedProgress);
    void playTrackInQueueInternal(int index, bool useSavedProgress);
    static bool isSupportedAudioExtension(const QString& ext);

#ifdef HAVE_LIBMPV
    void handleMpvEvent(mpv_event* event);
    mpv_handle* m_mpv = nullptr;
#endif

    FollowedChannelsDb* m_db = nullptr;
    ConfigGetter m_getConfig;
    ConfigSetter m_setConfig;
    QNetworkAccessManager* m_nam = nullptr;

    QString m_rootDirectory;
    QStringList m_savedDirectories;
    QString m_artCacheDir;
    QString m_audioFilter;
    bool m_scanning = false;
    QStringList m_scanQueue;
    QString m_scanCurrentDir;
    QString m_scanCurrentFile;
    int m_scanProgressCurrent = 0;
    int m_scanProgressTotal = 0;
    QThread* m_scanThread = nullptr;
    std::atomic<bool> m_cancelScan{false};

    QVariantList m_allTracks;
    QVariantList m_artists;
    QVariantList m_albums;
    QVariantList m_filteredTracks;
    TrackListModel* m_trackModel = nullptr;
    TrackListModel* m_queueModel = nullptr;
    QString m_selectedArtist = QStringLiteral("All");
    QString m_selectedAlbum = QStringLiteral("All");
    QVariantList m_broadGenres;
    QVariantList m_narrowGenres;
    QVariantList m_genreMappings;
    QStringList m_customBroadGenres;
    QStringList m_allBroadGenreNames;
    QStringList m_allNarrowGenreNames;
    QHash<QString, QString> m_genreMap;
    QString m_selectedBroadGenre = QStringLiteral("All");
    QString m_selectedNarrowGenre = QStringLiteral("All");
    bool m_genreRenaming = false;
    QString m_genreRenameStatus;
    QString m_artistSortField = QStringLiteral("count"); // "name" | "count"
    bool m_artistSortAsc = false;
    QString m_albumSortField = QStringLiteral("count"); // "name" | "count"
    bool m_albumSortAsc = false;
    QString m_searchQuery;

    QSet<QString> m_pendingArtLookups;
    QHash<QString, QString> m_failedArtLookups;

    bool m_isPlaying = false;
    bool m_mpvFileLoaded = false;
    bool m_selectionRestored = false;
    double m_currentTime = 0.0;
    double m_duration = 0.0;
    double m_lastEmittedTime = -1.0;
    double m_lastSavedPosition = -1.0;
    double m_pendingResumePos = 0.0;
    int m_mostPlayedCount = 0;
    int m_volume = 85;
    QString m_currentTrackPath;
    QString m_currentTrackTitle;
    QString m_currentTrackArtist;
    QString m_currentTrackAlbum;
    QString m_currentTrackArtUrl;
    QString m_currentTrackFormat;
    int m_currentTrackBitrate = 0;

    QString m_viewMode = QStringLiteral("library");
    QVariantList m_playlists;
    int m_selectedPlaylistId = -1;
    QStringList m_activePlaylistPaths;
    QStringList m_playQueuePaths;
    QVariantList m_playQueue;
    int m_playQueueIndex = -1;
    bool m_shuffleEnabled = false;
    QString m_repeatMode = QStringLiteral("off"); // "off" | "all" | "one"
    QList<int> m_shuffleRemaining;
    QSet<QString> m_favArtistKeys;
    QSet<QString> m_favAlbumKeys;
    QSet<QString> m_favTrackPaths;
    QVariantList m_favoriteArtists;
    QVariantList m_favoriteAlbums;
    QVariantList m_favoriteTracks;
    QHash<QString, int> m_trackIndexByPath;
    bool m_optimizing = false;
    QString m_optimizeSummary;
    QVariantList m_duplicateGroups;
    QVariantList m_cleanupIssues;
    QThread* m_optimizeThread = nullptr;
    bool m_fetchingArt = false;
    int m_artFetchCurrent = 0;
    int m_artFetchTotal = 0;
    QString m_artFetchStatus;
    QList<QPair<QString, QPair<QString, QStringList>>> m_artFetchQueue;
    class QTimer* m_artFetchTimer = nullptr;
};
