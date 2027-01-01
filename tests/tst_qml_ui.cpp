#include <QFile>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QtQuickTest/quicktest.h>

#include "../src/core/chromecastservice.h"
#include "../src/core/equalizercontroller.h"
#include "../src/core/globalhistoryservice.h"
#include "../src/core/resourcemonitor.h"
#include "../src/core/serviceregistry.h"
#include "../src/core/spectrummonitor.h"
#include "../src/core/thumbnailcache.h"
#include "../src/services/audioaddict/audioaddictservice.h"
#include "../src/services/localaudio/localaudioservice.h"
#include "../src/services/podcasts/podcastservice.h"
#include "../src/services/radio/internetradioservice.h"
#include "../src/services/youtube/followedchannelsdb.h"
#include "../src/services/youtube/playercontroller.h"

class QmlUiTestSetup : public QObject {
    Q_OBJECT

public slots:
    void applicationAvailable() {
        const QString dbPath = m_tmpDir.filePath(QStringLiteral("ui_test.db"));
        m_db.open(dbPath);

        m_playerController.reset(new PlayerController(QStringLiteral("SckdIn-"
                                                                     "Test"),
                                                      QStringLiteral("127.0.0."
                                                                     "1"),
                                                      0,
                                                      dbPath,
                                                      true));
        m_audioAddict.setDatabase(&m_db);
        m_equalizer.setDatabase(&m_db);
        m_registry.registerService(m_playerController.get(), true);
        m_registry.registerService(&m_audioAddict, false);
        m_registry.registerService(&m_localAudio, true);
        m_podcastService.openDatabase(dbPath);
        m_radioService.openDatabase(dbPath);
        m_registry.registerService(&m_radioService, true);
        m_registry.registerService(&m_podcastService, true);
        m_registry.registerServiceGroup(
            ServiceGroupInfo{QStringLiteral("localaudio"),
                             QStringLiteral("Local Audio"),
                             QStringLiteral("Local files"),
                             QStringLiteral("♫"),
                             QStringLiteral("#a78bfa"),
                             {}},
            {ExportedServiceInfo{QStringLiteral("localaudio"),
                                 QStringLiteral("localaudio"),
                                 QStringLiteral("localaudio"),
                                 QStringLiteral("Local Audio"),
                                 QStringLiteral("Local files"),
                                 QString(),
                                 true,
                                 true}});
        m_registry.registerServiceGroup(
            ServiceGroupInfo{QStringLiteral("youtube"),
                             QStringLiteral("YouTube"),
                             QStringLiteral("YouTube videos"),
                             QStringLiteral("▶"),
                             QStringLiteral("#ef4444"),
                             {}},
            {ExportedServiceInfo{QStringLiteral("youtube"),
                                 QStringLiteral("youtube"),
                                 QStringLiteral("youtube"),
                                 QStringLiteral("YouTube"),
                                 QStringLiteral("YouTube videos"),
                                 QString(),
                                 true,
                                 true}});
        m_registry.registerServiceGroup(
            ServiceGroupInfo{QStringLiteral("radio"),
                             QStringLiteral("SomaFM"),
                             QStringLiteral("SomaFM radio"),
                             QStringLiteral("◎"),
                             QStringLiteral("#f59e0b"),
                             {}},
            {ExportedServiceInfo{QStringLiteral("radio:somafm"),
                                 QStringLiteral("radio"),
                                 QStringLiteral("somafm"),
                                 QStringLiteral("SomaFM"),
                                 QStringLiteral("SomaFM radio"),
                                 QString(),
                                 true,
                                 true}});
        m_registry.registerServiceGroup(
            ServiceGroupInfo{QStringLiteral("podcasts"),
                             QStringLiteral("Podcasts"),
                             QStringLiteral("Podcasts"),
                             QStringLiteral("🎙"),
                             QStringLiteral("#10b981"),
                             {}},
            {ExportedServiceInfo{QStringLiteral("podcasts"),
                                 QStringLiteral("podcasts"),
                                 QStringLiteral("podcasts"),
                                 QStringLiteral("Podcasts"),
                                 QStringLiteral("Podcasts"),
                                 QString(),
                                 true,
                                 true}});
        m_registry.appendLog(QStringLiteral("Test"),
                             QStringLiteral("UI test boot"));

        // Seed Global History (newest last -> "The Pretender" ends up at row 0)
        m_history.setDatabase(&m_db);
        m_history.record(QStringLiteral("youtube"),
                         QStringLiteral("vid1"),
                         QStringLiteral("Qt Quick Testing"),
                         QStringLiteral("YouTube"));
        m_history.record(QStringLiteral("difm"),
                         QStringLiteral("psychill"),
                         QStringLiteral("PsyChill"),
                         QStringLiteral("DI.FM"));
        m_history.record(QStringLiteral("localaudio"),
                         QStringLiteral("/music/pretender.flac"),
                         QStringLiteral("The Pretender"),
                         QStringLiteral("Foo Fighters"));

        // Seed Local Audio with real dummy files
        const QString f1 = m_tmpDir.filePath(QStringLiteral("pretender.mp3"));
        const QString f2 = m_tmpDir.filePath(QStringLiteral("everlong.mp3"));
        const QString f3 = m_tmpDir.filePath(QStringLiteral("aurora.mp3"));
        for (const QString& fp : {f1, f2, f3}) {
            QFile f(fp);
            if (f.open(QIODevice::WriteOnly)) {
                f.write("dummy");
                f.close();
            }
        }
        m_db.replaceLocalAudioTracksForDir(
            m_tmpDir.path(),
            {
                QVariantMap{{"filePath", f1},
                            {"title", "The Pretender"},
                            {"artist", "Foo Fighters"},
                            {"primaryArtist", "Foo Fighters"},
                            {"album", "Echoes"},
                            {"duration", 269.0}},
                QVariantMap{{"filePath", f2},
                            {"title", "Everlong"},
                            {"artist", "Foo Fighters"},
                            {"primaryArtist", "Foo Fighters"},
                            {"album", "TCATS"},
                            {"duration", 250.0}},
                QVariantMap{{"filePath", f3},
                            {"title", "Aurora"},
                            {"artist", "Foo Fighters"},
                            {"primaryArtist", "Foo Fighters"},
                            {"album", "TINLTL"},
                            {"duration", 350.0}},
            });
        m_db.incrementLocalAudioTrackPlayCount(f1);

        m_localAudio.setDatabase(&m_db);
        m_localAudio.enqueueTrack(f1);
        m_localAudio.enqueueTrack(f2);
    }

    void qmlEngineAvailable(QQmlEngine* engine) {
        engine->rootContext()->setContextProperty(QStringLiteral("globalHistor"
                                                                 "y"),
                                                  &m_history);
        engine->rootContext()->setContextProperty(QStringLiteral("localAudioSer"
                                                                 "vice"),
                                                  &m_localAudio);
        engine->rootContext()->setContextProperty(QStringLiteral("audioAddictSe"
                                                                 "rvice"),
                                                  &m_audioAddict);
        engine->rootContext()->setContextProperty(QStringLiteral("playerControl"
                                                                 "ler"),
                                                  m_playerController.get());
        engine->rootContext()->setContextProperty(QStringLiteral("equalizerCont"
                                                                 "roller"),
                                                  &m_equalizer);
        engine->rootContext()->setContextProperty(QStringLiteral("chromecastSer"
                                                                 "vice"),
                                                  &m_chromecast);
        engine->rootContext()->setContextProperty(QStringLiteral("serviceRegist"
                                                                 "ry"),
                                                  &m_registry);
        engine->rootContext()->setContextProperty(QStringLiteral("thumbnailCach"
                                                                 "e"),
                                                  &m_thumbCache);
        engine->rootContext()->setContextProperty(QStringLiteral("resourceMonit"
                                                                 "or"),
                                                  &m_resourceMonitor);
        engine->rootContext()->setContextProperty(QStringLiteral("spectrumMonit"
                                                                 "or"),
                                                  &m_spectrumMonitor);
        engine->rootContext()->setContextProperty(QStringLiteral("podcastServic"
                                                                 "e"),
                                                  &m_podcastService);
        engine->rootContext()->setContextProperty(QStringLiteral("radioServic"
                                                                 "e"),
                                                  &m_radioService);
        engine->rootContext()->setContextProperty(QStringLiteral("isDebugBuil"
                                                                 "d"),
                                                  false);
        engine->rootContext()->setContextProperty(QStringLiteral("buildType"),
                                                  QStringLiteral("Release"));
    }

private:
    QTemporaryDir m_tmpDir;
    FollowedChannelsDb m_db;
    QScopedPointer<PlayerController> m_playerController;
    AudioAddictService m_audioAddict;
    LocalAudioService m_localAudio;
    EqualizerController m_equalizer;
    ChromecastService m_chromecast;
    ServiceRegistry m_registry;
    ThumbnailCache m_thumbCache;
    GlobalHistoryService m_history;
    ResourceMonitor m_resourceMonitor;
    SpectrumMonitor m_spectrumMonitor;
    PodcastService m_podcastService;
    InternetRadioService m_radioService;
};

QUICK_TEST_MAIN_WITH_SETUP(SckdInQmlUiTests, QmlUiTestSetup)
#include "tst_qml_ui.moc"
