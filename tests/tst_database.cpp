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
};

QTEST_MAIN(TestDatabase)
#include "tst_database.moc"
