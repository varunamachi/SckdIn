#include <QFile>
#include <QHash>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "../src/services/localaudio/localaudioservice.h"
#include "../src/services/youtube/followedchannelsdb.h"

class TestLocalAudioLogic : public QObject {
    Q_OBJECT

private slots:
    void primaryArtistHeuristics() {
        QCOMPARE(LocalAudioService::computePrimaryArtist(QStringLiteral("Daft "
                                                                        "Punk "
                                                                        "feat. "
                                                                        "Pharre"
                                                                        "ll "
                                                                        "Willia"
                                                                        "ms")),
                 QStringLiteral("Daft Punk"));
        QCOMPARE(LocalAudioService::computePrimaryArtist(QStringLiteral("Linkin"
                                                                        " Park "
                                                                        "ft. "
                                                                        "Jay-"
                                                                        "Z")),
                 QStringLiteral("Linkin Park"));
        QCOMPARE(LocalAudioService::computePrimaryArtist(QStringLiteral("Simon "
                                                                        "& "
                                                                        "Garfun"
                                                                        "kel")),
                 QStringLiteral("Simon & Garfunkel"));
        QCOMPARE(LocalAudioService::computePrimaryArtist(QStringLiteral("AC/"
                                                                        "DC")),
                 QStringLiteral("AC/DC"));
        QCOMPARE(LocalAudioService::computePrimaryArtist(QStringLiteral("Metall"
                                                                        "ica, "
                                                                        "San "
                                                                        "Franci"
                                                                        "sco "
                                                                        "Sympho"
                                                                        "ny")),
                 QStringLiteral("Metallica"));
        QCOMPARE(LocalAudioService::computePrimaryArtist(QStringLiteral("Artist"
                                                                        "_One; "
                                                                        "Artist"
                                                                        " Tw"
                                                                        "o")),
                 QStringLiteral("Artist One"));
    }

    void badTagCleanupDetection() {
        const QVariantMap digits = LocalAudioService::detectCleanupIssue(
            QVariantMap{
                {"filePath", "/music/MyBand/MyAlbum/01.mp3"},
                {"title", "Track 1"},
                {"artist", "12"},
                {"album", "MyAlbum"},
            });
        QVERIFY(!digits.isEmpty());

        const QVariantMap spam = LocalAudioService::detectCleanupIssue(
            QVariantMap{
                {"filePath", "/music/GoodBand/GoodAlbum/01.mp3"},
                {"title", "Song"},
                {"artist", "www.mp3spam.com"},
                {"album", "GoodAlbum"},
            });
        QVERIFY(!spam.isEmpty());

        const QVariantMap clean = LocalAudioService::detectCleanupIssue(
            QVariantMap{
                {"filePath", "/music/Foo Fighters/Echoes/01.flac"},
                {"title", "The Pretender"},
                {"artist", "Foo Fighters"},
                {"album", "Echoes"},
            });
        QVERIFY(clean.isEmpty());
    }

    void playlistsQueueFavouritesAndSelectionPersistence() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("la_logic.db"))));

        // Create real dummy files on disk so QFile::exists() passes
        const QString f1 = dir.filePath(QStringLiteral("01.mp3"));
        const QString f2 = dir.filePath(QStringLiteral("02.mp3"));
        const QString f3 = dir.filePath(QStringLiteral("03.mp3"));
        for (const QString& fp : {f1, f2, f3}) {
            QFile f(fp);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("dummy");
            f.close();
        }

        QVERIFY(db.replaceLocalAudioTracksForDir(
            dir.path(),
            {
                QVariantMap{{"filePath", f1},
                            {"title", "Song 1"},
                            {"artist", "Band A"},
                            {"primaryArtist", "Band A"},
                            {"album", "Alb 1"},
                            {"duration", 200.0},
                            {"trackNumber", 1}},
                QVariantMap{{"filePath", f2},
                            {"title", "Song 2"},
                            {"artist", "Band A"},
                            {"primaryArtist", "Band A"},
                            {"album", "Alb 1"},
                            {"duration", 210.0},
                            {"trackNumber", 2}},
                QVariantMap{{"filePath", f3},
                            {"title", "Song 3"},
                            {"artist", "Band B"},
                            {"primaryArtist", "Band B"},
                            {"album", "Alb 2"},
                            {"duration", 180.0},
                            {"trackNumber", 1}},
            }));

        QHash<QString, QString> cfg;
        LocalAudioService svc;
        svc.setConfigStore(
            [&cfg](const QString& k, const QString& def) {
                return cfg.value(k, def);
            },
            [&cfg](const QString& k, const QString& v) {
                cfg.insert(k, v);
            });
        svc.setDatabase(&db);

        QCOMPARE(svc.totalTrackCount(), 3);
        QCOMPARE(svc.trackModel()->rowCount(), 3);

        // Filtering by artist updates TrackListModel
        svc.selectArtist(QStringLiteral("Band A"));
        QCOMPARE(svc.trackModel()->rowCount(), 2);
        QCOMPARE(cfg.value(QStringLiteral("local_audio_selected_artist")),
                 QStringLiteral("Band A"));

        // Favouriting a track syncs both TrackListModel and non-deletable
        // Favourites playlist
        svc.toggleFavoriteTrack(f1);
        QVERIFY(svc.isTrackFavorite(f1));
        QCOMPARE(svc.trackModel()
                     ->data(svc.trackModel()->index(0),
                            TrackListModel::IsFavoriteRole)
                     .toBool(),
                 true);

        // Custom playlist CRUD
        const int pid = svc.createPlaylist(QStringLiteral("Roadtrip"));
        QVERIFY(pid > 0);
        svc.addArtistToPlaylist(pid, QStringLiteral("Band A"));
        svc.selectPlaylist(pid);
        QCOMPARE(svc.viewMode(), QStringLiteral("playlist"));
        QCOMPARE(svc.trackModel()->rowCount(), 2);
        svc.deletePlaylist(pid);

        // Play queue & shuffle/repeat mode persistence
        svc.clearQueue();
        svc.enqueueTrack(f1);
        svc.enqueueTrack(f2);
        svc.enqueueTrackNext(f3);
        QCOMPARE(svc.queueModel()->rowCount(), 3);
        svc.setShuffleEnabled(true);
        QVERIFY(svc.shuffleEnabled());
        svc.cycleRepeatMode();
        QCOMPARE(svc.repeatMode(), QStringLiteral("all"));
        svc.cycleRepeatMode();
        QCOMPARE(svc.repeatMode(), QStringLiteral("one"));
        svc.cycleRepeatMode();
        QCOMPARE(svc.repeatMode(), QStringLiteral("off"));
    }

    void queueProgressionIgnoresProgressAndResetAll() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("la_prog.db"))));

        const QString f1 = dir.filePath(QStringLiteral("01.mp3"));
        const QString f2 = dir.filePath(QStringLiteral("02.mp3"));
        for (const QString& fp : {f1, f2}) {
            QFile f(fp);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("dummy");
            f.close();
        }

        QVERIFY(db.replaceLocalAudioTracksForDir(
            dir.path(),
            {
                QVariantMap{{"filePath", f1},
                            {"title", "Track 1"},
                            {"artist", "Band"},
                            {"album", "LP"},
                            {"duration", 200.0},
                            {"trackNumber", 1}},
                QVariantMap{{"filePath", f2},
                            {"title", "Track 2"},
                            {"artist", "Band"},
                            {"album", "LP"},
                            {"duration", 210.0},
                            {"trackNumber", 2}},
            }));
        db.updateLocalAudioTrackProgress(f1, 45.0);
        db.updateLocalAudioTrackProgress(f2, 80.0);

        QHash<QString, QString> cfg;
        LocalAudioService svc;
        svc.setConfigStore(
            [&cfg](const QString& k, const QString& def) {
                return cfg.value(k, def);
            },
            [&cfg](const QString& k, const QString& v) {
                cfg.insert(k, v);
            });
        svc.setDatabase(&db);

        svc.clearQueue();
        svc.enqueueTrack(f1);
        svc.enqueueTrack(f2);

        // Explicit playTrack() resumes saved progress
        svc.playTrack(f1);
        QCOMPARE(svc.currentTime(), 45.0);

        // Queue progression via nextTrack() ignores saved progress and starts
        // from 0
        svc.nextTrack(true);
        QCOMPARE(svc.currentTrackPath(), f2);
        QCOMPARE(svc.currentTime(), 0.0);

        // Queue progression via previousTrack() ignores saved progress and
        // starts from 0
        svc.previousTrack();
        QCOMPARE(svc.currentTrackPath(), f1);
        QCOMPARE(svc.currentTime(), 0.0);

        // Playing a completed track again resets its saved progress to 0
        db.updateLocalAudioTrackProgress(f1, 198.0);
        svc.reloadAfterImport();
        svc.playTrack(f1);
        QCOMPARE(svc.currentTime(), 0.0);
        QCOMPARE(db.loadLocalAudioTrackProgress(f1)
                     .value(QStringLiteral("currentTime"))
                     .toDouble(),
                 0.0);

        // Reset all track progress clears DB and in-memory state
        db.updateLocalAudioTrackProgress(f1, 45.0);
        db.updateLocalAudioTrackProgress(f2, 80.0);
        svc.resetAllTrackProgress();
        QCOMPARE(db.loadLocalAudioTrackProgress(f1)
                     .value(QStringLiteral("currentTime"))
                     .toDouble(),
                 0.0);
        QCOMPARE(db.loadLocalAudioTrackProgress(f2)
                     .value(QStringLiteral("currentTime"))
                     .toDouble(),
                 0.0);
    }
};

QTEST_MAIN(TestLocalAudioLogic)
#include "tst_local_audio_logic.moc"
