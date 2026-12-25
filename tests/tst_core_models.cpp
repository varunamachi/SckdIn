#include <QSignalSpy>
#include <QtTest>

#include "../src/core/globalhistorymodel.h"
#include "../src/core/tracklistmodel.h"

class TestCoreModels : public QObject
{
    Q_OBJECT

private slots:
    void trackModelSurgicalUpdates()
    {
        TrackListModel model;
        QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
        QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);

        QVariantList raw = {
            QVariantMap{{"filePath", "/music/a.flac"}, {"title", "Song A"}, {"artist", "Artist 1"}, {"duration", 200.0}, {"playCount", 1}},
            QVariantMap{{"filePath", "/music/b.mp3"}, {"title", "Song B"}, {"artist", "Artist 2"}, {"duration", 150.0}, {"playCount", 0}},
        };
        model.setTracksFromVariantList(raw, {QStringLiteral("/music/a.flac")});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(resetSpy.count(), 1);
        QCOMPARE(model.data(model.index(0), TrackListModel::IsFavoriteRole).toBool(), true);
        QCOMPARE(model.data(model.index(1), TrackListModel::IsFavoriteRole).toBool(), false);

        // Surgical updates must emit dataChanged without resetting the model
        QVERIFY(model.updateProgress(QStringLiteral("/music/b.mp3"), 42.5));
        QCOMPARE(resetSpy.count(), 1);
        QCOMPARE(dataSpy.count(), 1);
        QCOMPARE(model.data(model.index(1), TrackListModel::LastPositionRole).toDouble(), 42.5);

        QVERIFY(model.updatePlayStats(QStringLiteral("/music/b.mp3"), 3, 1700000000));
        QCOMPARE(model.data(model.index(1), TrackListModel::PlayCountRole).toInt(), 3);

        QVERIFY(model.updateFavorite(QStringLiteral("/music/b.mp3"), true));
        QCOMPARE(model.data(model.index(1), TrackListModel::IsFavoriteRole).toBool(), true);
        QVERIFY(!model.updateFavorite(QStringLiteral("/music/b.mp3"), true)); // no-op
        QCOMPARE(resetSpy.count(), 1);
    }

    void historyModelDeduplicatesAndFilters()
    {
        GlobalHistoryModel model;
        GlobalHistoryFilterModel filter;
        filter.setSourceModel(&model);

        QSignalSpy moveSpy(&model, &QAbstractItemModel::rowsMoved);
        QSignalSpy insertSpy(&model, &QAbstractItemModel::rowsInserted);

        model.upsertTop(HistoryRecord{"youtube", "vid1", "Space Doc", "YouTube", "", "{}", 100});
        model.upsertTop(HistoryRecord{"localaudio", "/m/song.flac", "Pretender", "Foo Fighters", "", "{}", 200});
        model.upsertTop(HistoryRecord{"difm", "psychill", "PsyChill", "DI.FM", "", "{}", 300});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(insertSpy.count(), 3);
        QCOMPARE(model.get(0).value("itemKey").toString(), QStringLiteral("psychill"));

        // Replaying vid1 moves it to top without duplicating
        model.upsertTop(HistoryRecord{"youtube", "vid1", "Space Doc HD", "YouTube", "", "{}", 400});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(moveSpy.count(), 1);
        QCOMPARE(model.get(0).value("itemKey").toString(), QStringLiteral("vid1"));
        QCOMPARE(model.get(0).value("title").toString(), QStringLiteral("Space Doc HD"));

        // Filter by service
        filter.setServiceFilter(QStringLiteral("localaudio"));
        QCOMPARE(filter.rowCount(), 1);
        QCOMPARE(filter.get(0).value("title").toString(), QStringLiteral("Pretender"));

        // Filter by search query across all services
        filter.setServiceFilter(QStringLiteral("all"));
        filter.setSearchQuery(QStringLiteral("psy"));
        QCOMPARE(filter.rowCount(), 1);
        QCOMPARE(filter.get(0).value("itemKey").toString(), QStringLiteral("psychill"));

        // Remove item
        filter.setSearchQuery(QString());
        QVERIFY(model.removeByKey(QStringLiteral("difm"), QStringLiteral("psychill")));
        QCOMPARE(model.rowCount(), 2);
    }
};

QTEST_MAIN(TestCoreModels)
#include "tst_core_models.moc"
