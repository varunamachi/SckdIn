#include "core/apppaths.h"
#include "core/automationserver.h"
#include "core/buildinfo.h"
#include "core/chromecastservice.h"
#include "core/debuglog.h"
#include "core/equalizercontroller.h"
#include "core/globalhistoryservice.h"
#include "core/mprisservice.h"
#include "core/platform/platformenvironmentbackend.h"
#include "core/powerinhibitor.h"
#include "core/resourcemonitor.h"
#include "core/serviceregistry.h"
#include "core/spectrummonitor.h"
#include "core/thumbnailcache.h"
#include "services/audioaddict/audioaddictservice.h"
#include "services/localaudio/localaudioservice.h"
#include "services/podcasts/podcastservice.h"
#include "services/radio/internetradioservice.h"
#include "services/youtube/dialserver.h"
#include "services/youtube/loungeservice.h"
#include "services/youtube/mpvvideoitem.h"
#include "services/youtube/playercontroller.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFont>
#include <QHostInfo>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QWindow>

#include <csignal>
#include <iostream>

namespace {
QString deviceConfigPath() {
    return SckdPaths::deviceConfigPath();
}

void savePersistentDeviceInfo(const QString& deviceUuid,
                              const QString& screenId,
                              const QString& screenIdSecret = QString()) {
    const QString path = deviceConfigPath();
    QJsonObject obj;
    QFile rf(path);
    if (rf.exists() && rf.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(rf.readAll());
        if (doc.isObject()) {
            obj = doc.object();
        }
        rf.close();
    }
    obj["device_uuid"] = deviceUuid;
    obj["screen_id"] = screenId;
    if (!screenIdSecret.isEmpty()) {
        obj["screen_id_secret"] = screenIdSecret;
    }

    QFile wf(path);
    if (wf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        wf.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

struct PersistentDeviceInfo {
    QString deviceUuid;
    QString screenId;
    QString screenIdSecret;
};

PersistentDeviceInfo getPersistentDeviceInfo() {
    QString deviceUuid;
    QString screenId;
    QString screenIdSecret;

    QFile f(deviceConfigPath());
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            deviceUuid = obj.value("device_uuid").toString();
            screenId = obj.value("screen_id").toString();
            screenIdSecret = obj.value("screen_id_secret").toString();
        }
    }

    if (deviceUuid.isEmpty()) {
        deviceUuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    if (screenId.isEmpty() || screenIdSecret.isEmpty()) {
        QNetworkAccessManager nam;
        QNetworkRequest req(QUrl("https://www.youtube.com/api/lounge/pairing/"
                                 "generate_screen_id?enable_screen_id_secret_"
                                 "generation=true"));
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (SmartTV; QtPlayer/1.0)");
        req.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/x-www-form-urlencoded");
        req.setTransferTimeout(3000);

        QEventLoop loop;
        QNetworkReply* reply = nam.post(req, QByteArray());
        QObject::connect(
            reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray raw = reply->readAll().trimmed();
            const QJsonDocument doc = QJsonDocument::fromJson(raw);
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                const QString sid = obj.value("screenId").toString().trimmed();
                const QString
                    sec = obj.value("screenIdSecret").toString().trimmed();
                if (!sid.isEmpty()) {
                    screenId = sid;
                    screenIdSecret = sec;
                }
            } else {
                const QString sid = QString::fromUtf8(raw).trimmed();
                if (!sid.isEmpty()) {
                    screenId = sid;
                }
            }
        }
        reply->deleteLater();
    }

    if (screenId.isEmpty()) {
        screenId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    savePersistentDeviceInfo(deviceUuid, screenId, screenIdSecret);
    return {deviceUuid, screenId, screenIdSecret};
}

QString resolveMainQmlPath() {
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath()).filePath("qml/Main.qml"),
        QDir(QCoreApplication::applicationDirPath())
            .filePath("../share/SckdIn/qml/Main.qml"),
        QDir::current().filePath("qml/Main.qml"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR)).filePath("qml/Main.qml"),
#endif
    };
    for (const QString& p : candidates) {
        if (QFile::exists(p)) {
            return p;
        }
    }
    return candidates.last();
}
QString resolveAppIconPath() {
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath())
            .filePath("packaging/flatpak/in.amachi.SckdIn.svg"),
        QDir(QCoreApplication::applicationDirPath())
            .filePath("../share/icons/hicolor/scalable/apps/"
                      "in.amachi.SckdIn.svg"),
        QDir::current().filePath("packaging/flatpak/in.amachi.SckdIn.svg"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR))
            .filePath("packaging/flatpak/in.amachi.SckdIn.svg"),
#endif
    };
    for (const QString& p : candidates) {
        if (QFile::exists(p)) {
            return QFileInfo(p).absoluteFilePath();
        }
    }
    return {};
}

QString resolveAudioAddictIconPath() {
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath())
            .filePath("assets/audio-addict.svg"),
        QDir(QCoreApplication::applicationDirPath())
            .filePath("../share/SckdIn/assets/audio-addict.svg"),
        QDir::current().filePath("assets/audio-addict.svg"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR))
            .filePath("assets/audio-addict.svg"),
#endif
    };
    for (const QString& p : candidates) {
        if (QFile::exists(p)) {
            return QFileInfo(p).absoluteFilePath();
        }
    }
    return {};
}

QString resolveDifmIconPath() {
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath())
            .filePath("assets/difm-logo.svg"),
        QDir(QCoreApplication::applicationDirPath())
            .filePath("../share/SckdIn/assets/difm-logo.svg"),
        QDir::current().filePath("assets/difm-logo.svg"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR))
            .filePath("assets/difm-logo.svg"),
#endif
    };
    for (const QString& p : candidates) {
        if (QFile::exists(p)) {
            return QFileInfo(p).absoluteFilePath();
        }
    }
    return {};
}
} // namespace

int main(int argc, char* argv[]) {
    if (const auto env = createPlatformEnvironmentBackend();
        env && env->requiresOpenGlSceneGraph()) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    }
    QApplication app(argc, argv);
    app.setApplicationName("SckdIn");
    app.setOrganizationName("amachi.in");
    if (SckdPaths::isRunningInFlatpak()) {
        QFont sysFont(QString::fromLatin1(SckdPaths::kFlatpakSystemFontFamily));
        sysFont.setStyleHint(QFont::SansSerif);
        app.setFont(sysFont);
    }
    const QString appIconPath = resolveAppIconPath();
    if (!appIconPath.isEmpty()) {
        app.setWindowIcon(QIcon(appIconPath));
    }

    const QString hostName = QHostInfo::localHostName().trimmed();
    const QString defaultFriendlyName = hostName.isEmpty()
        ? QStringLiteral("SckdIn")
        : QStringLiteral("SckdIn-%1").arg(hostName);

    QCommandLineParser parser;
    parser.setApplicationDescription("Qt QML YouTube Cast Receiver");
    parser.addHelpOption();
    QCommandLineOption nameOpt({"n", "name"},
                               "Device name shown in YouTube app",
                               "name",
                               defaultFriendlyName);
    QCommandLineOption portOpt(
        {"p", "port"}, "DIAL HTTP server port (default: 8080)", "port", "8080");
    QCommandLineOption ipOpt("ip", "Local IP address override", "ip", "");
    QCommandLineOption dbOpt(
        "db", "Path to SQLite followed channels database", "path", "");
    QCommandLineOption testOpt("test-mode",
                               "Use a temporary empty database for testing");
    QCommandLineOption fsOpt("fullscreen", "Launch in fullscreen mode");
    QCommandLineOption debugOpt("debug",
                                "Enable verbose diagnostic logging (also "
                                "enabled in Debug builds)");
    QCommandLineOption automationOpt("enable-automation",
                                     "Start local JSON-lines automation RPC "
                                     "server on 127.0.0.1 for "
                                     "automated UI testing");
    QCommandLineOption automationPortOpt("automation-port",
                                         "Port for the local automation RPC "
                                         "server (default: 9876)",
                                         "port",
                                         "9876");
    parser.addOption(nameOpt);
    parser.addOption(portOpt);
    parser.addOption(ipOpt);
    parser.addOption(dbOpt);
    parser.addOption(testOpt);
    parser.addOption(fsOpt);
    parser.addOption(debugOpt);
    parser.addOption(automationOpt);
    parser.addOption(automationPortOpt);
    parser.process(app);

    if (parser.isSet(debugOpt)) {
        SckdDebug::setVerboseEnabled(true);
    }
    SCKD_LOG_INFO() << "[App] Starting SckdIn (buildType="
                    << SckdBuildInfo::buildTypeName() << ", logLevel="
                    << SckdDebug::logLevelToString(SckdDebug::logLevel())
                    << ", cliDebugFlag=" << parser.isSet(debugOpt) << ")";

    const QString friendlyName = parser.value(nameOpt);
    const quint16 port = static_cast<quint16>(parser.value(portOpt).toUInt());
    const QString localIp = parser.value(ipOpt).isEmpty()
        ? DialServer::getLocalIp()
        : parser.value(ipOpt);
    const QString dbOverride = parser.value(dbOpt);
    const bool testMode = parser.isSet(testOpt);
    const auto deviceInfo = getPersistentDeviceInfo();
    const QString deviceUuid = deviceInfo.deviceUuid;
    const QString screenId = deviceInfo.screenId;
    const QString screenIdSecret = deviceInfo.screenIdSecret;

    std::cout << "==================================================\n"
              << "  Qt QML YouTube Cast Player (C++/Qt6)\n"
              << "  Device Name:  " << friendlyName.toStdString() << "\n"
              << "  Local IP:     " << localIp.toStdString() << "\n"
              << "  DIAL Port:    " << port << "\n"
              << "  Device UUID:  " << deviceUuid.toStdString() << "\n"
              << "  Screen ID:    " << screenId.toStdString() << "\n"
              << "  SSDP Target:  239.255.255.250:1900\n"
              << (testMode ? "  Mode:         TEST MODE (temporary empty DB)\n"
                           : "")
              << "==================================================\n";

    const QString audioAddictIconPath = resolveAudioAddictIconPath();
    const QString difmIconPath = resolveDifmIconPath();
    const QString effectiveAaIcon = audioAddictIconPath.isEmpty()
        ? difmIconPath
        : audioAddictIconPath;

    PlayerController controller(
        friendlyName, localIp, port, dbOverride, testMode);
    if (parser.isSet(debugOpt)) {
        // Ensure --debug CLI flag overrides a lower persisted log level.
        SckdDebug::setVerboseEnabled(true);
    }
    controller.setAppIconPath(appIconPath);
    controller.setDifmIconPath(effectiveAaIcon);

    auto configGetter = [&controller](const QString& key, const QString& def) {
        return controller.getConfigValue(key, def);
    };
    auto configSetter = [&controller](const QString& key, const QString& val) {
        controller.setConfigValue(key, val);
    };

    AudioAddictService audioAddictService;
    audioAddictService.setDatabase(controller.followedDb());
    audioAddictService.setAssetsBaseDir(
        QFileInfo(effectiveAaIcon).absolutePath());
    audioAddictService.setIconPath(effectiveAaIcon);
    audioAddictService.setConfigStore(configGetter, configSetter);

    EqualizerController equalizerController;
    equalizerController.setConfigStore(configGetter, configSetter);
    equalizerController.setDatabase(controller.followedDb());

    LocalAudioService localAudioService;
    localAudioService.setConfigStore(configGetter, configSetter);
    localAudioService.setDatabase(controller.followedDb());

    PodcastService podcastService;
    podcastService.openDatabase(controller.databasePath());

    InternetRadioService radioService;
    radioService.openDatabase(controller.databasePath());

    ServiceRegistry serviceRegistry;
    serviceRegistry.setConfigStore(configGetter, configSetter);
    serviceRegistry.registerService(&controller, true);
    serviceRegistry.registerService(&audioAddictService, false);
    serviceRegistry.registerService(&localAudioService, true);
    serviceRegistry.registerService(&podcastService, false);
    serviceRegistry.registerService(&radioService, false);
    serviceRegistry.applyAudioFilter(equalizerController.filterString());
    QObject::connect(&equalizerController,
                     &EqualizerController::filterStringChanged,
                     &serviceRegistry,
                     &ServiceRegistry::applyAudioFilter);

    // Default service bar order: Local Audio, YouTube, AudioAddict, SomaFM,
    // Podcasts
    serviceRegistry.registerServiceGroup(
        ServiceGroupInfo{QStringLiteral("localaudio"),
                         QStringLiteral("Local Audio"),
                         QStringLiteral("Browse and play local audio files "
                                        "with TagLib metadata and album art"),
                         QStringLiteral("♫"),
                         QStringLiteral("#a78bfa"),
                         {}},
        {ExportedServiceInfo{QStringLiteral("localaudio"),
                             QStringLiteral("localaudio"),
                             QStringLiteral("localaudio"),
                             QStringLiteral("Local Audio"),
                             QStringLiteral("Browse and play local audio files "
                                            "with embedded TagLib tags and "
                                            "album art"),
                             QString(),
                             true,
                             true}});

    serviceRegistry.registerServiceGroup(
        ServiceGroupInfo{QStringLiteral("youtube"),
                         QStringLiteral("YouTube"),
                         QStringLiteral("DIAL cast receiver, local followed "
                                        "channels, favourites, and optional "
                                        "account sync"),
                         QStringLiteral("▶"),
                         QStringLiteral("#ef4444"),
                         {}},
        {ExportedServiceInfo{QStringLiteral("youtube"),
                             QStringLiteral("youtube"),
                             QStringLiteral("youtube"),
                             QStringLiteral("YouTube"),
                             QStringLiteral("YouTube videos, followed "
                                            "channels, and DIAL cast receiver"),
                             controller.appIconUrl(),
                             true,
                             true}});

    // ServiceGroup: AudioAddict (exports each station as a high-level service)
    QList<ExportedServiceInfo> aaServices;
    const QVariantList aaNets = audioAddictService.networks();
    for (const QVariant& v : aaNets) {
        const QVariantMap nm = v.toMap();
        const QString key = nm.value("key").toString();
        const QString name = nm.value("name").toString();
        aaServices.append(
            ExportedServiceInfo{QStringLiteral("aa:") + key,
                                QStringLiteral("audioaddict"),
                                key,
                                name,
                                name + QStringLiteral(" live radio streams"),
                                nm.value("logoUrl").toString(),
                                false,
                                false});
    }
    serviceRegistry.registerServiceGroup(
        ServiceGroupInfo{QStringLiteral("audioaddict"),
                         QStringLiteral("AudioAddict"),
                         QStringLiteral("Group configuration for DI.fm, "
                                        "Classical Radio, RadioTunes, "
                                        "ROCKRADIO.COM, JazzRadio, and Zen "
                                        "Radio"),
                         QStringLiteral("♪"),
                         QStringLiteral("#38bdf8"),
                         {}},
        aaServices);

    // ServiceGroup: SomaFM
    serviceRegistry.registerServiceGroup(
        ServiceGroupInfo{QStringLiteral("radio"),
                         QStringLiteral("SomaFM"),
                         QStringLiteral("Commercial-free internet radio from "
                                        "SomaFM"),
                         QStringLiteral("◎"),
                         QStringLiteral("#f59e0b"),
                         {}},
        {ExportedServiceInfo{QStringLiteral("radio:somafm"),
                             QStringLiteral("radio"),
                             QStringLiteral("somafm"),
                             QStringLiteral("SomaFM"),
                             QStringLiteral("Commercial-free SomaFM channels"),
                             QString(),
                             true,
                             false}});

    // ServiceGroup: Podcasts (single exported service combining RSS & Apple
    // Podcasts discovery)
    serviceRegistry.registerServiceGroup(
        ServiceGroupInfo{QStringLiteral("podcasts"),
                         QStringLiteral("Podcasts"),
                         QStringLiteral("RSS feed subscriptions and Apple "
                                        "Podcasts discovery"),
                         QStringLiteral("🎙"),
                         QStringLiteral("#10b981"),
                         {}},
        {ExportedServiceInfo{QStringLiteral("podcasts"),
                             QStringLiteral("podcasts"),
                             QStringLiteral("podcasts"),
                             QStringLiteral("Podcasts"),
                             QStringLiteral("RSS feed subscriptions and Apple "
                                            "Podcasts discovery"),
                             QString(),
                             true,
                             false}});

    serviceRegistry.loadEnabledStates();

    // Keep legacy controller.difmEnabled/youtubeEnabled in sync with
    // ServiceRegistry without overwriting enabled_services
    auto syncControllerServiceStates = [&]() {
        controller.applyServiceStatesFromRegistry(
            serviceRegistry.isExportedServiceEnabled(QStringLiteral("youtube")),
            serviceRegistry.isGroupEnabled(QStringLiteral("audioaddict")));
    };
    QObject::connect(&serviceRegistry,
                     &ServiceRegistry::serviceGroupsChanged,
                     &controller,
                     syncControllerServiceStates);
    syncControllerServiceStates();

    MprisService mprisService(
        &controller, &audioAddictService, &localAudioService);
    GlobalHistoryService globalHistory;
    globalHistory.setDatabase(controller.followedDb());
    QObject::connect(
        &localAudioService,
        &LocalAudioService::playbackStarted,
        &globalHistory,
        [&globalHistory, &localAudioService]() {
            const QString fp = localAudioService.currentTrackPath();
            if (fp.isEmpty())
                return;
            QString sub = localAudioService.currentTrackArtist();
            if (!localAudioService.currentTrackAlbum().isEmpty()) {
                sub += QStringLiteral(" — ")
                    + localAudioService.currentTrackAlbum();
            }
            globalHistory.record(QStringLiteral("localaudio"),
                                 fp,
                                 localAudioService.currentTrackTitle(),
                                 sub,
                                 localAudioService.currentTrackArtUrl());
        });
    QObject::connect(
        &audioAddictService,
        &AudioAddictService::currentChannelChanged,
        &globalHistory,
        [&globalHistory, &audioAddictService]() {
            const QString key = audioAddictService.currentChannelKey();
            if (key.isEmpty())
                return;
            QJsonObject meta;
            meta[QStringLiteral("id")] = audioAddictService.currentChannelId();
            meta[QStringLiteral("key")] = key;
            meta[QStringLiteral("name")] = audioAddictService
                                               .currentChannelName();
            meta[QStringLiteral(
                "networkKey")] = audioAddictService.currentChannelNetworkKey();
            meta[QStringLiteral(
                "networkName")] = audioAddictService
                                      .currentChannelNetworkName();
            meta[QStringLiteral("art")] = audioAddictService
                                              .currentChannelArt();
            globalHistory.record(QStringLiteral("difm"),
                                 key,
                                 audioAddictService.currentChannelName(),
                                 audioAddictService.currentChannelNetworkName(),
                                 audioAddictService.currentChannelArt(),
                                 QString::fromUtf8(QJsonDocument(meta).toJson(
                                     QJsonDocument::Compact)));
        });
    auto recordYtHistory = [&globalHistory, &controller]() {
        if (!controller.isCasting() || controller.videoId().isEmpty())
            return;
        const QString vid = controller.videoId();
        globalHistory.record(
            QStringLiteral("youtube"),
            vid,
            controller.videoTitle().isEmpty() ? vid : controller.videoTitle(),
            QStringLiteral("YouTube"),
            QStringLiteral("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(vid));
    };
    QObject::connect(&controller,
                     &PlayerController::videoIdChanged,
                     &globalHistory,
                     recordYtHistory);
    QObject::connect(&controller,
                     &PlayerController::videoTitleChanged,
                     &globalHistory,
                     recordYtHistory);
    ChromecastService chromecastService;
    chromecastService.setLocalIp(localIp);
    chromecastService.setServices(
        &audioAddictService, &localAudioService, &controller);
    chromecastService.setExtraServices(&podcastService, &radioService);
    chromecastService.setEqualizerFilter(equalizerController.filterString());
    QObject::connect(&equalizerController,
                     &EqualizerController::filterStringChanged,
                     &chromecastService,
                     [&chromecastService, &equalizerController]() {
                         chromecastService.setEqualizerFilter(
                             equalizerController.filterString());
                     });
    QObject::connect(&controller,
                     &PlayerController::configImported,
                     &localAudioService,
                     &LocalAudioService::reloadAfterImport);
    mprisService.registerOnSessionBus();

    PowerInhibitor powerInhibitor;
    auto updatePowerInhibit = [&powerInhibitor,
                               &controller,
                               &audioAddictService,
                               &localAudioService,
                               &chromecastService]() {
        const bool ytVideoPlaying = controller.isPlaying()
            && controller.isCasting() && !chromecastService.castingYouTube();
        const bool anyPlaying = ytVideoPlaying || audioAddictService.isPlaying()
            || localAudioService.isPlaying() || chromecastService.isPlaying();
        powerInhibitor.updatePlaybackState(ytVideoPlaying, anyPlaying);
    };
    QObject::connect(&controller,
                     &PlayerController::isPlayingChanged,
                     &powerInhibitor,
                     updatePowerInhibit);
    QObject::connect(&controller,
                     &PlayerController::isCastingChanged,
                     &powerInhibitor,
                     updatePowerInhibit);
    QObject::connect(&audioAddictService,
                     &AudioAddictService::isPlayingChanged,
                     &powerInhibitor,
                     updatePowerInhibit);
    QObject::connect(&localAudioService,
                     &LocalAudioService::isPlayingChanged,
                     &powerInhibitor,
                     updatePowerInhibit);
    QObject::connect(&chromecastService,
                     &ChromecastService::playbackStateChanged,
                     &powerInhibitor,
                     updatePowerInhibit);
    QObject::connect(&chromecastService,
                     &ChromecastService::connectionChanged,
                     &powerInhibitor,
                     updatePowerInhibit);
    DialServer dialServer(friendlyName, port, localIp, deviceUuid, screenId);
    LoungeService loungeService(
        dialServer.screenId(), friendlyName, nullptr, screenIdSecret);

    controller.setDialServer(&dialServer);
    controller.setLoungeService(&loungeService);

    QObject::connect(&dialServer,
                     &DialServer::castRequested,
                     &controller,
                     &PlayerController::onDialCastRequest);
    QObject::connect(&dialServer,
                     &DialServer::stopRequested,
                     &controller,
                     &PlayerController::stopCast);
    QObject::connect(&dialServer,
                     &DialServer::logMessage,
                     &controller,
                     &PlayerController::addLog);

    QObject::connect(&loungeService,
                     &LoungeService::videoReceived,
                     &controller,
                     &PlayerController::onLoungeVideo);
    QObject::connect(&loungeService,
                     &LoungeService::remoteConnected,
                     &controller,
                     &PlayerController::onRemoteConnected);
    QObject::connect(&loungeService,
                     &LoungeService::remoteDisconnected,
                     &controller,
                     &PlayerController::onRemoteDisconnected);
    QObject::connect(&loungeService,
                     &LoungeService::playRequested,
                     &controller,
                     &PlayerController::play);
    QObject::connect(&loungeService,
                     &LoungeService::pauseRequested,
                     &controller,
                     &PlayerController::pause);
    QObject::connect(&loungeService,
                     &LoungeService::seekRequested,
                     &controller,
                     &PlayerController::seek);
    QObject::connect(&loungeService,
                     &LoungeService::stopRequested,
                     &controller,
                     &PlayerController::stopCast);
    QObject::connect(&loungeService,
                     &LoungeService::pairingCodeUpdated,
                     &controller,
                     &PlayerController::onPairingCodeUpdated);
    QObject::connect(&loungeService,
                     &LoungeService::logMessage,
                     &controller,
                     &PlayerController::addLog);
    QObject::connect(&loungeService,
                     &LoungeService::screenIdUpdated,
                     &controller,
                     [&dialServer, &loungeService](const QString& newScreenId) {
                         dialServer.setScreenId(newScreenId);
                         savePersistentDeviceInfo(
                             dialServer.deviceUuid(),
                             newScreenId,
                             loungeService.screenIdSecret());
                     });

    dialServer.start();
    controller.setDialPort(dialServer.port());

    loungeService.initialize();

    qmlRegisterType<MpvVideoItem>("SckdIn.Media", 1, 0, "MpvVideoItem");

    ResourceMonitor resourceMonitor;
    resourceMonitor.setConfigStore(configGetter, configSetter);

    SpectrumMonitor spectrumMonitor;
    spectrumMonitor.setConfigStore(configGetter, configSetter);

    ThumbnailCache thumbnailCache;
    serviceRegistry.registerDiagnosticSection(
        QStringLiteral("subsystem:thumbcache"),
        QStringLiteral("Thumbnail Cache"),
        QStringLiteral("subsystem"),
        [&thumbnailCache]() {
            return QVariantList{
                QVariantMap{
                    {QStringLiteral("label"), QStringLiteral("Cached Images")},
                    {QStringLiteral("value"),
                     QString::number(thumbnailCache.cachedCount())},
                },
                QVariantMap{
                    {QStringLiteral("label"), QStringLiteral("Hits / Misses")},
                    {QStringLiteral("value"),
                     QStringLiteral("%1 hits / %2 misses")
                         .arg(thumbnailCache.hits())
                         .arg(thumbnailCache.misses())},
                },
            };
        },
        QStringLiteral("#a78bfa"));
    serviceRegistry.registerDiagnosticSection(
        QStringLiteral("subsystem:platform_backends"),
        QStringLiteral("Platform Backends"),
        QStringLiteral("subsystem"),
        [&resourceMonitor, &powerInhibitor, &spectrumMonitor]() {
            return QVariantList{
                QVariantMap{
                    {QStringLiteral("label"),
                     QStringLiteral("Resource Sampler")},
                    {QStringLiteral("value"),
                     QStringLiteral("%1 (%2)").arg(
                         resourceMonitor.backendName(),
                         resourceMonitor.enabled() ? QStringLiteral("active")
                                                   : QStringLiteral("idle"))},
                },
                QVariantMap{
                    {QStringLiteral("label"),
                     QStringLiteral("Power Inhibitor")},
                    {QStringLiteral("value"),
                     QStringLiteral("%1 (flags=%2)")
                         .arg(powerInhibitor.backendName())
                         .arg(powerInhibitor.activeFlags())},
                },
                QVariantMap{
                    {QStringLiteral("label"),
                     QStringLiteral("Spectrum Visualizer")},
                    {QStringLiteral("value"),
                     QStringLiteral("%1 (%2)").arg(
                         spectrumMonitor.backendName(),
                         (spectrumMonitor.supported()
                          && spectrumMonitor.enabled())
                             ? QStringLiteral("enabled")
                             : QStringLiteral("disabled"))},
                },
            };
        },
        QStringLiteral("#f59e0b"));
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("thumbcache"),
                            new ThumbnailCacheProvider(&thumbnailCache));
    engine.rootContext()->setContextProperty("resourceMonitor",
                                             &resourceMonitor);
    engine.rootContext()->setContextProperty("spectrumMonitor",
                                             &spectrumMonitor);
    engine.rootContext()->setContextProperty("isDebugBuild",
                                             SckdBuildInfo::isDebugBuild());
    engine.rootContext()->setContextProperty(
        "buildType", QString::fromLatin1(SckdBuildInfo::buildTypeName()));
    engine.rootContext()->setContextProperty("thumbnailCache", &thumbnailCache);
    engine.rootContext()->setContextProperty("serviceRegistry",
                                             &serviceRegistry);
    engine.rootContext()->setContextProperty("playerController", &controller);
    engine.rootContext()->setContextProperty("audioAddictService",
                                             &audioAddictService);
    engine.rootContext()->setContextProperty("localAudioService",
                                             &localAudioService);
    engine.rootContext()->setContextProperty("podcastService", &podcastService);
    engine.rootContext()->setContextProperty("radioService", &radioService);
    engine.rootContext()->setContextProperty("equalizerController",
                                             &equalizerController);
    engine.rootContext()->setContextProperty("globalHistory", &globalHistory);
    engine.rootContext()->setContextProperty("chromecastService",
                                             &chromecastService);
    engine.load(QUrl::fromLocalFile(resolveMainQmlPath()));

    if (engine.rootObjects().isEmpty()) {
        std::cerr << "Error: Could not load QML interface.\n";
        dialServer.stop();
        loungeService.stop();
        return 1;
    }

    if (parser.isSet(fsOpt)) {
        if (auto* win = qobject_cast<QWindow*>(engine.rootObjects().first())) {
            win->showFullScreen();
        }
    }

    AutomationServer automationServer;
    if (parser.isSet(automationOpt)) {
        bool okPort = false;
        const uint rawPort = parser.value(automationPortOpt).toUInt(&okPort);
        const quint16 autoPort = (okPort && rawPort <= 65535)
            ? static_cast<quint16>(rawPort)
            : 9876;
        automationServer.setRootObject(engine.rootObjects().first());
        automationServer.start(autoPort);
    }

    std::signal(SIGINT, [](int) {
        QCoreApplication::quit();
    });
    std::signal(SIGTERM, [](int) {
        QCoreApplication::quit();
    });

    const int ret = app.exec();
    automationServer.stop();
    dialServer.stop();
    loungeService.stop();
    return ret;
}
