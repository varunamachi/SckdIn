#include <QSignalSpy>
#include <QtTest>
#include <memory>

#include "../src/core/debuglog.h"
#include "../src/core/globalhistorymodel.h"
#include "../src/core/platform/platformenvironmentbackend.h"
#include "../src/core/platform/powerinhibitorbackend.h"
#include "../src/core/platform/resourcesamplerbackend.h"
#include "../src/core/powerinhibitor.h"
#include "../src/core/resourcemonitor.h"
#include "../src/core/spectrummonitor.h"
#include "../src/core/tracklistmodel.h"

namespace {

class FakePowerInhibitorBackend : public PowerInhibitorBackend {
public:
    unsigned int lastFlags = 0u;
    int applyCount = 0;
    int releaseCount = 0;

    void apply(unsigned int flags) override {
        lastFlags = flags;
        ++applyCount;
    }
    void release() override {
        lastFlags = 0u;
        ++releaseCount;
    }
    QString name() const override {
        return QStringLiteral("FakePower");
    }
};

class FakeResourceSamplerBackend : public ResourceSamplerBackend {
public:
    int resetCount = 0;
    double cpuVal = 12.5;
    double memVal = 256.0;
    int gpuVal = 42;

    void resetBaseline() override {
        ++resetCount;
    }
    double sampleCpuPercent(double, int) override {
        return cpuVal;
    }
    double sampleMemoryMB() const override {
        return memVal;
    }
    int sampleGpuPercent() const override {
        return gpuVal;
    }
    QString name() const override {
        return QStringLiteral("FakeSampler");
    }
};

} // namespace

class TestCoreModels : public QObject {
    Q_OBJECT

private slots:
    void trackModelSurgicalUpdates() {
        TrackListModel model;
        QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
        QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);

        QVariantList raw = {
            QVariantMap{{"filePath", "/music/a.flac"},
                        {"title", "Song A"},
                        {"artist", "Artist 1"},
                        {"duration", 200.0},
                        {"playCount", 1}},
            QVariantMap{{"filePath", "/music/b.mp3"},
                        {"title", "Song B"},
                        {"artist", "Artist 2"},
                        {"duration", 150.0},
                        {"playCount", 0}},
        };
        model.setTracksFromVariantList(raw, {QStringLiteral("/music/a.flac")});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(resetSpy.count(), 1);
        QCOMPARE(
            model.data(model.index(0), TrackListModel::IsFavoriteRole).toBool(),
            true);
        QCOMPARE(
            model.data(model.index(1), TrackListModel::IsFavoriteRole).toBool(),
            false);

        // Surgical updates must emit dataChanged without resetting the model
        QVERIFY(model.updateProgress(QStringLiteral("/music/b.mp3"), 42.5));
        QCOMPARE(resetSpy.count(), 1);
        QCOMPARE(dataSpy.count(), 1);
        QCOMPARE(model.data(model.index(1), TrackListModel::LastPositionRole)
                     .toDouble(),
                 42.5);

        QVERIFY(model.updatePlayStats(
            QStringLiteral("/music/b.mp3"), 3, 1700000000));
        QCOMPARE(
            model.data(model.index(1), TrackListModel::PlayCountRole).toInt(),
            3);

        QVERIFY(model.updateFavorite(QStringLiteral("/music/b.mp3"), true));
        QCOMPARE(
            model.data(model.index(1), TrackListModel::IsFavoriteRole).toBool(),
            true);
        QVERIFY(!model.updateFavorite(QStringLiteral("/music/b.mp3"),
                                      true)); // no-op
        QCOMPARE(resetSpy.count(), 1);
    }

    void historyModelDeduplicatesAndFilters() {
        GlobalHistoryModel model;
        GlobalHistoryFilterModel filter;
        filter.setSourceModel(&model);

        QSignalSpy moveSpy(&model, &QAbstractItemModel::rowsMoved);
        QSignalSpy insertSpy(&model, &QAbstractItemModel::rowsInserted);

        model.upsertTop(HistoryRecord{
            "youtube", "vid1", "Space Doc", "YouTube", "", "{}", 100});
        model.upsertTop(HistoryRecord{"localaudio",
                                      "/m/song.flac",
                                      "Pretender",
                                      "Foo Fighters",
                                      "",
                                      "{}",
                                      200});
        model.upsertTop(HistoryRecord{
            "difm", "psychill", "PsyChill", "DI.FM", "", "{}", 300});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(insertSpy.count(), 3);
        QCOMPARE(model.get(0).value("itemKey").toString(),
                 QStringLiteral("psychill"));

        // Replaying vid1 moves it to top without duplicating
        model.upsertTop(HistoryRecord{
            "youtube", "vid1", "Space Doc HD", "YouTube", "", "{}", 400});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(moveSpy.count(), 1);
        QCOMPARE(model.get(0).value("itemKey").toString(),
                 QStringLiteral("vid1"));
        QCOMPARE(model.get(0).value("title").toString(),
                 QStringLiteral("Space Doc HD"));

        // Filter by service
        filter.setServiceFilter(QStringLiteral("localaudio"));
        QCOMPARE(filter.rowCount(), 1);
        QCOMPARE(filter.get(0).value("title").toString(),
                 QStringLiteral("Pretender"));

        // Filter by search query across all services
        filter.setServiceFilter(QStringLiteral("all"));
        filter.setSearchQuery(QStringLiteral("psy"));
        QCOMPARE(filter.rowCount(), 1);
        QCOMPARE(filter.get(0).value("itemKey").toString(),
                 QStringLiteral("psychill"));

        // Remove item
        filter.setSearchQuery(QString());
        QVERIFY(model.removeByKey(QStringLiteral("difm"),
                                  QStringLiteral("psychill")));
        QCOMPARE(model.rowCount(), 2);
    }

    void resourceMonitorParsingAndToggle() {
        // Process comm containing spaces and parentheses
        const QByteArray statLine = "12345 (SckdIn (Test)) S 1 12345 12345 0 "
                                    "-1 4194304 100 0 0 0 150 50 0 0 20 0 4 0 "
                                    "1000 102400 1000";
        QCOMPARE(ResourceMonitor::parseProcStatCpuTicks(statLine), qint64(200));
        QCOMPARE(ResourceMonitor::parseProcStatCpuTicks(QByteArray("invalid")),
                 qint64(-1));

        const QByteArray statusText = "Name:\tSckdIn\nState:\tS "
                                      "(sleeping)\nVmRSS:\t  153600 "
                                      "kB\nThreads:\t8\n";
        QCOMPARE(ResourceMonitor::parseProcStatusVmRssMB(statusText), 150.0);

        // 100 ticks over 1.0s at 100 Hz on 4 cores = 25.0%
        QCOMPARE(ResourceMonitor::computeCpuPercent(100, 100, 1.0, 4), 25.0);
        // Clamped to 0..100
        QCOMPARE(ResourceMonitor::computeCpuPercent(9999, 100, 1.0, 2), 100.0);
        QCOMPARE(ResourceMonitor::computeCpuPercent(-5, 100, 1.0, 4), 0.0);

        ResourceMonitor mon;
        QCOMPARE(mon.enabled(), false);
        QSignalSpy spy(&mon, &ResourceMonitor::enabledChanged);
        mon.setEnabled(true);
        QCOMPARE(mon.enabled(), true);
        QCOMPARE(spy.count(), 1);
        mon.setEnabled(false);
        QCOMPARE(mon.enabled(), false);
        QCOMPARE(spy.count(), 2);
    }

    void powerInhibitorFlagsCalculation() {
        QCOMPARE(PowerInhibitor::computeInhibitFlags(false, false), 0u);
        QCOMPARE(PowerInhibitor::computeInhibitFlags(false, true),
                 PowerInhibitor::kInhibitSuspend);
        QCOMPARE(PowerInhibitor::computeInhibitFlags(true, false),
                 PowerInhibitor::kInhibitSuspend
                     | PowerInhibitor::kInhibitIdle);
        QCOMPARE(PowerInhibitor::computeInhibitFlags(true, true),
                 PowerInhibitor::kInhibitSuspend
                     | PowerInhibitor::kInhibitIdle);

        PowerInhibitor inh;
        QCOMPARE(inh.activeFlags(), 0u);
        QCOMPARE(inh.suspendInhibited(), false);
        QCOMPARE(inh.idleInhibited(), false);
    }

    void strategyInjectionForPowerAndResources() {
        auto fakePower = std::make_unique<FakePowerInhibitorBackend>();
        FakePowerInhibitorBackend* powerRaw = fakePower.get();
        PowerInhibitor inh(std::move(fakePower));

        QCOMPARE(inh.backendName(), QStringLiteral("FakePower"));
        inh.updatePlaybackState(false, true);
        QCOMPARE(powerRaw->applyCount, 1);
        QCOMPARE(powerRaw->lastFlags, PowerInhibitor::kInhibitSuspend);
        QVERIFY(inh.suspendInhibited());
        QVERIFY(!inh.idleInhibited());

        inh.updatePlaybackState(true, true);
        QCOMPARE(powerRaw->applyCount, 2);
        QCOMPARE(powerRaw->lastFlags,
                 PowerInhibitor::kInhibitSuspend
                     | PowerInhibitor::kInhibitIdle);
        QVERIFY(inh.idleInhibited());

        inh.release();
        QVERIFY(powerRaw->releaseCount >= 1);
        QCOMPARE(inh.activeFlags(), 0u);

        auto fakeSampler = std::make_unique<FakeResourceSamplerBackend>();
        FakeResourceSamplerBackend* samplerRaw = fakeSampler.get();
        ResourceMonitor mon(std::move(fakeSampler));
        QCOMPARE(mon.backendName(), QStringLiteral("FakeSampler"));
        mon.setEnabled(true);
        QVERIFY(samplerRaw->resetCount >= 1);
        QCOMPARE(mon.cpuPercent(), 12.5);
        QCOMPARE(mon.memoryMB(), 256.0);
        QCOMPARE(mon.gpuPercent(), 42);
        QVERIFY(mon.gpuAvailable());
        mon.setEnabled(false);
    }

    void platformEnvironmentBackendContract() {
        auto env = createPlatformEnvironmentBackend();
        QVERIFY(env != nullptr);
        QVERIFY(!env->name().isEmpty());
        QVERIFY(!env->ytdlpFileName().isEmpty());
        QVERIFY(!env->ytdlpDownloadAssetName().isEmpty());
        QVERIFY(!env->firefoxProfileRoots().isEmpty());
        QVERIFY(!env->chromiumProfileRoots().isEmpty());

        // Verify resolveExecutable handles missing tools cleanly
        const QString missing = env->resolveExecutable(
            QStringLiteral("sckdin_nonexistent_tool_xyz"),
            QStringLiteral("/tmp/sckdin_no_such_dir"),
            QStringLiteral("/tmp/sckdin_no_such_dir"));
        QVERIFY(missing.isEmpty());
    }

    void logLevelsAndTraceGating() {
        using SckdDebug::LogLevel;
        QCOMPARE(SckdDebug::logLevelToString(LogLevel::Off),
                 QStringLiteral("off"));
        QCOMPARE(SckdDebug::logLevelToString(LogLevel::Error),
                 QStringLiteral("error"));
        QCOMPARE(SckdDebug::logLevelToString(LogLevel::Warn),
                 QStringLiteral("warn"));
        QCOMPARE(SckdDebug::logLevelToString(LogLevel::Info),
                 QStringLiteral("info"));
        QCOMPARE(SckdDebug::logLevelToString(LogLevel::Debug),
                 QStringLiteral("debug"));
        QCOMPARE(SckdDebug::logLevelToString(LogLevel::Trace),
                 QStringLiteral("trace"));

        QCOMPARE(SckdDebug::logLevelFromString(QStringLiteral("INFO"),
                                               LogLevel::Error),
                 LogLevel::Info);
        QCOMPARE(SckdDebug::logLevelFromString(QStringLiteral("invalid"),
                                               LogLevel::Info),
                 LogLevel::Info);

        const LogLevel orig = SckdDebug::logLevel();
        SckdDebug::setLogLevel(LogLevel::Info);
        QVERIFY(SckdDebug::isLevelEnabled(LogLevel::Error));
        QVERIFY(SckdDebug::isLevelEnabled(LogLevel::Warn));
        QVERIFY(SckdDebug::isLevelEnabled(LogLevel::Info));
        QVERIFY(!SckdDebug::isLevelEnabled(LogLevel::Debug));
        QVERIFY(!SckdDebug::isLevelEnabled(LogLevel::Trace));

        SckdDebug::setLogLevel(LogLevel::Trace);
        QCOMPARE(SckdDebug::isLevelEnabled(LogLevel::Trace),
                 SckdBuildInfo::isDebugBuild());

        SckdDebug::setLogLevel(orig);
    }

    void spectrumMonitorFftAndBackendControl() {
        class FakeSpectrumBackend : public SpectrumBackend {
        public:
            bool supportedFlag = true;
            bool running = false;
            std::function<void(const float*, int)> callback;
            bool isSupported() const override {
                return supportedFlag;
            }
            QString name() const override {
                return QStringLiteral("FakeSpectrum");
            }
            bool start(std::function<void(const float*, int)> cb) override {
                if (!supportedFlag)
                    return false;
                running = true;
                callback = std::move(cb);
                return true;
            }
            void stop() override {
                running = false;
                callback = nullptr;
            }
        };

        auto fake = std::make_unique<FakeSpectrumBackend>();
        FakeSpectrumBackend* raw = fake.get();
        SpectrumMonitor mon(std::move(fake));
        QVERIFY(mon.supported());
        QVERIFY(mon.enabled());
        QCOMPARE(mon.bars().size(), 16);

        mon.setPlaybackActive(true);
        QVERIFY(raw->running);

        // Feed a 1 kHz sine wave at 22050 Hz
        std::vector<float> pcm(512);
        for (int i = 0; i < 512; ++i) {
            pcm[i] = static_cast<float>(
                std::sin(2.0 * 3.14159265358979323846 * 1000.0 * i / 22050.0));
        }
        raw->callback(pcm.data(), 512);

        double maxBar = 0.0;
        for (const QVariant& v : mon.bars()) {
            maxBar = qMax(maxBar, v.toDouble());
        }
        QVERIFY(maxBar > 0.2);

        mon.setEnabled(false);
        QVERIFY(!raw->running);
    }
};

QTEST_MAIN(TestCoreModels)
#include "tst_core_models.moc"
