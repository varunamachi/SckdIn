#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "../src/services/youtube/followedchannelsdb.h"

class TestDatabase : public QObject {
    Q_OBJECT

private slots:
    void localAudioPreservesPlayStatsAcrossRescan() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("la_test.db"))));

        const QString root = QStringLiteral("/music");
        const QString fp = QStringLiteral("/music/song.flac");
        QVariantList initial = {QVariantMap{{"filePath", fp},
                                            {"title", "Song"},
                                            {"artist", "Band"},
                                            {"album", "LP"},
                                            {"duration", 240.0}}};
        QVERIFY(db.replaceLocalAudioTracksForDir(root, initial));

        db.incrementLocalAudioTrackPlayCount(fp);
        db.incrementLocalAudioTrackPlayCount(fp);
        db.updateLocalAudioTrackProgress(fp, 87.5);

        const QVariantMap prog = db.loadLocalAudioTrackProgress(fp);
        QCOMPARE(prog.value(QStringLiteral("currentTime")).toDouble(), 87.5);
        QCOMPARE(prog.value(QStringLiteral("duration")).toDouble(), 240.0);

        // Rescanning same directory must preserve play_count &
        // last_position_secs
        QVERIFY(db.replaceLocalAudioTracksForDir(root, initial));
        const QVariantList loaded = db.loadLocalAudioTracks(root);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(
            loaded.first().toMap().value(QStringLiteral("playCount")).toInt(),
            2);
        QCOMPARE(loaded.first()
                     .toMap()
                     .value(QStringLiteral("lastPosition"))
                     .toDouble(),
                 87.5);
    }

    void globalHistoryDeduplicatesAndSortsDescending() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("hist_test.db"))));

        db.recordGlobalHistory(QStringLiteral("youtube"),
                               QStringLiteral("abc"),
                               QStringLiteral("Video A"),
                               QStringLiteral("YouTube"),
                               QString());
        db.recordGlobalHistory(QStringLiteral("difm"),
                               QStringLiteral("psychill"),
                               QStringLiteral("PsyChill"),
                               QStringLiteral("DI.FM"),
                               QString());
        // Replay abc with updated title
        db.recordGlobalHistory(QStringLiteral("youtube"),
                               QStringLiteral("abc"),
                               QStringLiteral("Video A Updated"),
                               QStringLiteral("YouTube"),
                               QString());

        const QVariantList items = db.loadGlobalHistory(30);
        QCOMPARE(items.size(), 2);
        QCOMPARE(
            items.first().toMap().value(QStringLiteral("itemKey")).toString(),
            QStringLiteral("abc"));
        QCOMPARE(
            items.first().toMap().value(QStringLiteral("title")).toString(),
            QStringLiteral("Video A Updated"));

        db.removeGlobalHistoryItem(QStringLiteral("difm"),
                                   QStringLiteral("psychill"));
        QCOMPARE(db.loadGlobalHistory(30).size(), 1);
        db.clearGlobalHistory();
        QCOMPARE(db.loadGlobalHistory(30).size(), 0);
    }

    void selectiveJsonExportAndImport() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db1;
        QVERIFY(db1.open(dir.filePath(QStringLiteral("src.db"))));

        QVERIFY(db1.upsertChannel(
            QVariantMap{{"id", "UC123"}, {"title", "Tech Channel"}}));
        db1.setHighVolume(QStringLiteral("UC123"), true);
        db1.setChannelTags(QStringLiteral("UC123"),
                           {QStringLiteral("Tech"), QStringLiteral("Fav")});
        db1.upsertEqPreset(QStringLiteral("Warm"),
                           QStringLiteral("[2,1,0,0,0,0,0,0,-1,-2]"),
                           0.0);

        const QJsonObject exported = db1.exportToJson(
            {QStringLiteral("youtube_channels"), QStringLiteral("equalizer")});
        QVERIFY(exported.contains(QStringLiteral("followed_channels")));
        QVERIFY(exported.contains(QStringLiteral("eq_presets")));
        QVERIFY(!exported.contains(QStringLiteral("aa_liked_tracks")));

        FollowedChannelsDb db2;
        QVERIFY(db2.open(dir.filePath(QStringLiteral("dst.db"))));
        int chCount = 0;
        QVERIFY(db2.importFromJson(
            exported,
            &chCount,
            nullptr,
            {QStringLiteral("youtube_channels"), QStringLiteral("equalizer")}));
        QCOMPARE(chCount, 1);
        const QVariantList channels = db2.loadChannels();
        QCOMPARE(channels.size(), 1);
        QCOMPARE(channels.first()
                     .toMap()
                     .value(QStringLiteral("highVolume"))
                     .toBool(),
                 true);
        QCOMPARE(db2.loadEqPresets().size(), 1);
    }

    void youtubeHistoryShowsAndUpdatesChannelName() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("yt_hist.db"))));

        QVERIFY(db.upsertChannel(
            QVariantMap{{"id", "UC_FOLLOWED"}, {"title", "Followed Tech"}}));
        QVERIFY(db.addVideoHistoryEntry(QVariantMap{
            {"videoId", "vid_join"},
            {"title", "Cool Video"},
            {"channelId", "UC_FOLLOWED"},
            {"channelTitle", ""},
        }));
        QVERIFY(db.addVideoHistoryEntry(QVariantMap{
            {"videoId", "vid_meta"},
            {"title", "YouTube Video (vid_meta)"},
            {"channelId", ""},
            {"channelTitle", ""},
        }));

        QVERIFY(db.updateVideoHistoryMetadata(QStringLiteral("vid_meta"),
                                              QStringLiteral("Real Title"),
                                              QStringLiteral("UC_UNFOLLOWED"),
                                              QStringLiteral("External "
                                                             "Channel")));

        const QVariantList hist = db.loadVideoHistory();
        QCOMPARE(hist.size(), 2);

        QVariantMap joinEntry;
        QVariantMap metaEntry;
        for (const QVariant& v : hist) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("videoId")).toString()
                == QLatin1String("vid_join")) {
                joinEntry = m;
            } else if (m.value(QStringLiteral("videoId")).toString()
                       == QLatin1String("vid_meta")) {
                metaEntry = m;
            }
        }
        QCOMPARE(joinEntry.value(QStringLiteral("channelTitle")).toString(),
                 QStringLiteral("Followed Tech"));
        QCOMPARE(metaEntry.value(QStringLiteral("title")).toString(),
                 QStringLiteral("Real Title"));
        QCOMPARE(metaEntry.value(QStringLiteral("channelId")).toString(),
                 QStringLiteral("UC_UNFOLLOWED"));
        QCOMPARE(metaEntry.value(QStringLiteral("channelTitle")).toString(),
                 QStringLiteral("External Channel"));
    }

    void localAudioResetAllProgress() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("la_reset_all.db"))));

        const QString f1 = QStringLiteral("/music/a.mp3");
        const QString f2 = QStringLiteral("/music/b.mp3");
        QVERIFY(db.replaceLocalAudioTracksForDir(
            QStringLiteral("/music"),
            {
                QVariantMap{
                    {"filePath", f1}, {"title", "A"}, {"duration", 200.0}},
                QVariantMap{
                    {"filePath", f2}, {"title", "B"}, {"duration", 180.0}},
            }));
        db.updateLocalAudioTrackProgress(f1, 42.0);
        db.updateLocalAudioTrackProgress(f2, 99.0);
        QCOMPARE(db.loadLocalAudioTrackProgress(f1)
                     .value(QStringLiteral("currentTime"))
                     .toDouble(),
                 42.0);
        QCOMPARE(db.loadLocalAudioTrackProgress(f2)
                     .value(QStringLiteral("currentTime"))
                     .toDouble(),
                 99.0);

        db.resetAllLocalAudioTrackProgress();
        QCOMPARE(db.loadLocalAudioTrackProgress(f1)
                     .value(QStringLiteral("currentTime"))
                     .toDouble(),
                 0.0);
        QCOMPARE(db.loadLocalAudioTrackProgress(f2)
                     .value(QStringLiteral("currentTime"))
                     .toDouble(),
                 0.0);
    }

    void localAudioGenreMapAndMetadataUpdate() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("la_genre_meta.db"))));

        const QString f1 = QStringLiteral("/music/song.mp3");
        QVERIFY(db.replaceLocalAudioTracksForDir(
            QStringLiteral("/music"),
            {
                QVariantMap{{"filePath", f1},
                            {"title", "Old Title"},
                            {"artist", "Old Artist"},
                            {"album", "Old Album"},
                            {"genre", "Post-Rock"},
                            {"year", 2020},
                            {"trackNumber", 1},
                            {"duration", 200.0}},
            }));

        QVERIFY(db.setLocalAudioGenreMapping(QStringLiteral("Post-Rock"),
                                             QStringLiteral("Rock")));
        const QHash<QString, QString> map = db.loadLocalAudioGenreMap();
        QCOMPARE(map.value(QStringLiteral("post-rock")),
                 QStringLiteral("Rock"));

        QVERIFY(db.updateLocalAudioTrackGenre(f1, QStringLiteral("Shoegaze")));
        QCOMPARE(db.loadLocalAudioTracks(QStringLiteral("/music"))
                     .first()
                     .toMap()
                     .value(QStringLiteral("genre"))
                     .toString(),
                 QStringLiteral("Shoegaze"));

        QVERIFY(db.updateLocalAudioTrackMetadata(f1,
                                                 QStringLiteral("New Title"),
                                                 QStringLiteral("New Artist"),
                                                 QStringLiteral("New Artist"),
                                                 QStringLiteral("New Album"),
                                                 QStringLiteral("Ambient"),
                                                 2024,
                                                 5));
        const QVariantMap updated = db.loadLocalAudioTracks(QStringLiteral("/mu"
                                                                           "si"
                                                                           "c"))
                                        .first()
                                        .toMap();
        QCOMPARE(updated.value(QStringLiteral("title")).toString(),
                 QStringLiteral("New Title"));
        QCOMPARE(updated.value(QStringLiteral("artist")).toString(),
                 QStringLiteral("New Artist"));
        QCOMPARE(updated.value(QStringLiteral("album")).toString(),
                 QStringLiteral("New Album"));
        QCOMPARE(updated.value(QStringLiteral("genre")).toString(),
                 QStringLiteral("Ambient"));
        QCOMPARE(updated.value(QStringLiteral("year")).toInt(), 2024);
        QCOMPARE(updated.value(QStringLiteral("trackNumber")).toInt(), 5);
    }

    void localAudioRenameGenreUpdatesAllTracksAndMap() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("la_rename_genre.db"))));

        const QString f1 = QStringLiteral("/music/a.mp3");
        const QString f2 = QStringLiteral("/music/b.mp3");
        const QString f3 = QStringLiteral("/music/c.mp3");
        QVERIFY(db.replaceLocalAudioTracksForDir(
            QStringLiteral("/music"),
            {
                QVariantMap{{"filePath", f1},
                            {"title", "A"},
                            {"genre", "Post-Rock"},
                            {"duration", 100.0}},
                QVariantMap{{"filePath", f2},
                            {"title", "B"},
                            {"genre", "post-rock"},
                            {"duration", 100.0}},
                QVariantMap{{"filePath", f3},
                            {"title", "C"},
                            {"genre", "Jazz"},
                            {"duration", 100.0}},
            }));
        QVERIFY(db.setLocalAudioGenreMapping(QStringLiteral("Post-Rock"),
                                             QStringLiteral("Rock")));

        const int updatedCount = db.renameLocalAudioGenre(
            QStringLiteral("Post-Rock"), QStringLiteral("Post Rock"));
        QCOMPARE(updatedCount, 2);

        const QVariantList tracks = db.loadLocalAudioTracks(
            QStringLiteral("/music"));
        int postRockCount = 0;
        int jazzCount = 0;
        for (const QVariant& v : tracks) {
            const QString
                g = v.toMap().value(QStringLiteral("genre")).toString();
            if (g == QLatin1String("Post Rock"))
                ++postRockCount;
            else if (g == QLatin1String("Jazz"))
                ++jazzCount;
        }
        QCOMPARE(postRockCount, 2);
        QCOMPARE(jazzCount, 1);

        const QHash<QString, QString> map = db.loadLocalAudioGenreMap();
        QVERIFY(!map.contains(QStringLiteral("post-rock")));
        QCOMPARE(map.value(QStringLiteral("post rock")),
                 QStringLiteral("Rock"));

        QVERIFY(db.updateLocalAudioTrackArtist(
            f1, QStringLiteral("New Artist"), QStringLiteral("New Artist")));
        QVERIFY(db.updateLocalAudioTrackAlbum(f1, QStringLiteral("New Album")));
        const QVariantList renamed = db.loadLocalAudioTracks(
            QStringLiteral("/music"));
        bool verifiedRename = false;
        for (const QVariant& v : renamed) {
            const QVariantMap tm = v.toMap();
            if (tm.value(QStringLiteral("filePath")).toString() == f1) {
                QCOMPARE(tm.value(QStringLiteral("artist")).toString(),
                         QStringLiteral("New Artist"));
                QCOMPARE(tm.value(QStringLiteral("primaryArtist")).toString(),
                         QStringLiteral("New Artist"));
                QCOMPARE(tm.value(QStringLiteral("album")).toString(),
                         QStringLiteral("New Album"));
                verifiedRename = true;
            }
        }
        QVERIFY(verifiedRename);

        QVERIFY(db.setLocalAudioGenreMapping(QStringLiteral("Post Rock"),
                                             QStringLiteral("Rock")));
        QVERIFY(db.setLocalAudioGenreMapping(QStringLiteral("Indie Rock"),
                                             QStringLiteral("Rock")));
        const int moved = db.renameLocalAudioBroadGenre(QStringLiteral("Rock"),
                                                        QStringLiteral("Alterna"
                                                                       "tive"));
        QCOMPARE(moved, 2);
        const QHash<QString, QString> mergedMap = db.loadLocalAudioGenreMap();
        QCOMPARE(mergedMap.value(QStringLiteral("post rock")),
                 QStringLiteral("Alternative"));
        QCOMPARE(mergedMap.value(QStringLiteral("indie rock")),
                 QStringLiteral("Alternative"));
    }

    void defaultGenreMapSeedsOnlyWhenEmpty() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("la_default_genres.db"))));

        QVERIFY(db.loadLocalAudioGenreMap().isEmpty());
        QVERIFY(db.seedDefaultLocalAudioGenreMapIfEmpty());

        const QHash<QString, QString> seeded = db.loadLocalAudioGenreMap();
        QVERIFY(seeded.size() >= 100);
        QCOMPARE(seeded.value(QStringLiteral("psychill")),
                 QStringLiteral("Electronic"));
        QCOMPARE(seeded.value(QStringLiteral("bollywood")),
                 QStringLiteral("Hindi"));
        QCOMPARE(seeded.value(QStringLiteral("bhavageethe")),
                 QStringLiteral("Kannada"));
        QCOMPARE(seeded.value(QStringLiteral("carnatic classical")),
                 QStringLiteral("Classical"));
        QCOMPARE(seeded.value(QStringLiteral("progressive rock")),
                 QStringLiteral("Rock"));

        // Must not overwrite or re-seed when a mapping already exists
        QVERIFY(db.setLocalAudioGenreMapping(QStringLiteral("psychill"),
                                             QStringLiteral("Ambient")));
        QVERIFY(!db.seedDefaultLocalAudioGenreMapIfEmpty());
        QCOMPARE(db.loadLocalAudioGenreMap().value(QStringLiteral("psychill")),
                 QStringLiteral("Ambient"));
    }
};

QTEST_MAIN(TestDatabase)
#include "tst_database.moc"
