#include <QHash>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "mockmediaservice.h"
#include "../src/core/equalizercontroller.h"
#include "../src/core/serviceregistry.h"
#include "../src/services/youtube/followedchannelsdb.h"

class TestServiceFramework : public QObject {
    Q_OBJECT

private slots:
    void registryMutualExclusionAndFilterBroadcast() {
        QHash<QString, QString> cfg;
        ServiceRegistry reg;
        reg.setConfigStore(
            [&cfg](const QString& k, const QString& def) {
                return cfg.value(k, def);
            },
            [&cfg](const QString& k, const QString& v) {
                cfg.insert(k, v);
            });

        MockMediaService svcA(QStringLiteral("mockA"),
                              QStringLiteral("Mock A"));
        MockMediaService svcB(QStringLiteral("mockB"),
                              QStringLiteral("Mock B"));
        reg.registerService(&svcA, true);
        reg.registerService(&svcB, true);

        QSignalSpy activeSpy(&reg, &ServiceRegistry::activeServiceChanged);
        svcA.simulatePlay(QStringLiteral("track1"), QStringLiteral("Track 1"));
        QCOMPARE(reg.activeService(), &svcA);
        QCOMPARE(svcB.pauseCount, 1);
        QCOMPARE(svcA.pauseCount, 0);

        svcB.simulatePlay(QStringLiteral("stream1"),
                          QStringLiteral("Stream 1"));
        QCOMPARE(reg.activeService(), &svcB);
        QCOMPARE(svcA.pauseCount, 1);
        QCOMPARE(activeSpy.count(), 2);

        // Broadcast EQ audio filter to all registered services
        const QString af = QStringLiteral("lavfi=[equalizer=f=60:t=q:w=1.41:g="
                                          "4.0]");
        reg.applyAudioFilter(af);
        QCOMPARE(svcA.lastAudioFilter, af);
        QCOMPARE(svcB.lastAudioFilter, af);
        QCOMPARE(svcA.audioFilterUpdates, 1);
        QCOMPARE(svcB.audioFilterUpdates, 1);
    }

    void serviceGroupEnablePersistence() {
        QHash<QString, QString> cfg;
        ServiceRegistry reg;
        reg.setConfigStore(
            [&cfg](const QString& k, const QString& def) {
                return cfg.value(k, def);
            },
            [&cfg](const QString& k, const QString& v) {
                cfg.insert(k, v);
            });

        ServiceGroupInfo grp{QStringLiteral("radio"),
                             QStringLiteral("Radio"),
                             QStringLiteral("Desc"),
                             QStringLiteral("♪"),
                             QStringLiteral("#38bdf8"),
                             {}};
        ExportedServiceInfo s1{QStringLiteral("radio:one"),
                               QStringLiteral("radio"),
                               QStringLiteral("one"),
                               QStringLiteral("One"),
                               {},
                               {},
                               true,
                               true};
        ExportedServiceInfo s2{QStringLiteral("radio:two"),
                               QStringLiteral("radio"),
                               QStringLiteral("two"),
                               QStringLiteral("Two"),
                               {},
                               {},
                               false,
                               false};
        reg.registerServiceGroup(grp, {s1, s2});

        QVERIFY(reg.isExportedServiceEnabled(QStringLiteral("radio:one")));
        QVERIFY(!reg.isExportedServiceEnabled(QStringLiteral("radio:two")));

        reg.setExportedServiceEnabled(QStringLiteral("radio:two"), true);
        QVERIFY(reg.isExportedServiceEnabled(QStringLiteral("radio:two")));
        QVERIFY(cfg.contains(QStringLiteral("enabled_services")));
    }

    void equalizerFilterAndPresetPersistence() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FollowedChannelsDb db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("eq_test.db"))));

        QHash<QString, QString> cfg;
        EqualizerController eq;
        eq.setConfigStore(
            [&cfg](const QString& k, const QString& def) {
                return cfg.value(k, def);
            },
            [&cfg](const QString& k, const QString& v) {
                cfg.insert(k, v);
            });
        eq.setDatabase(&db);

        // Flat / disabled produces empty filter string
        eq.setEnabled(false);
        QCOMPARE(eq.filterString(), QString());

        // Enabling with non-zero band produces lavfi filter string
        eq.setEnabled(true);
        eq.setBandGain(0, 6.0);
        eq.setBandGain(9, -3.5);
        const QString af = eq.filterString();
        QVERIFY(af.startsWith(QStringLiteral("lavfi=[")));
        QVERIFY(af.contains(QStringLiteral("equalizer=")));

        // Save custom preset in DB, reset, and reload
        QVERIFY(eq.saveCustomPreset(QStringLiteral("MyRock")));
        eq.reset();
        QCOMPARE(eq.gainAt(0), 0.0);
        eq.applyPreset(QStringLiteral("MyRock"));
        QCOMPARE(eq.gainAt(0), 6.0);
        QCOMPARE(eq.gainAt(9), -3.5);
        QVERIFY(eq.deleteCustomPreset(QStringLiteral("MyRock")));
    }

    void diagnosticSectionsIncludePlatformAndServicePlugins() {
        ServiceRegistry reg;
        MockMediaService plugin(QStringLiteral("custom_plugin"),
                                QStringLiteral("Custom Plugin"));
        reg.registerService(&plugin, true);

        reg.registerDiagnosticEntry(
            QStringLiteral("custom:cache"),
            QStringLiteral("Custom Cache"),
            QStringLiteral("subsystem"),
            QVariantList{QVariantMap{
                {QStringLiteral("label"), QStringLiteral("Entries")},
                {QStringLiteral("value"), QStringLiteral("42")},
                {QStringLiteral("tone"), QStringLiteral("ok")}}});

        const QVariantList sections = reg.diagnosticSections();
        bool hasPlatform = false;
        bool hasPlugin = false;
        bool hasCustom = false;
        for (const QVariant& item : sections) {
            const QVariantMap m = item.toMap();
            const QString id = m.value(QStringLiteral("id")).toString();
            if (id == QLatin1String("platform")) {
                hasPlatform = true;
            } else if (id == QLatin1String("service:custom_plugin")) {
                hasPlugin = true;
            } else if (id == QLatin1String("custom:cache")) {
                hasCustom = true;
            }
        }
        QVERIFY(hasPlatform);
        QVERIFY(hasPlugin);
        QVERIFY(hasCustom);

        const QString report = reg.formatDiagnosticsReport();
        QVERIFY(report.contains(QStringLiteral("Platform & Runtime")));
        QVERIFY(report.contains(QStringLiteral("Custom Plugin")));
        QVERIFY(report.contains(QStringLiteral("Custom Cache")));
    }
};

QTEST_MAIN(TestServiceFramework)
#include "tst_service_framework.moc"
