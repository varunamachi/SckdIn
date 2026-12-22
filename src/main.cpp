#include "core/mprisservice.h"
#include "core/serviceregistry.h"
#include "core/thumbnailcache.h"
#include "services/audioaddict/audioaddictservice.h"
#include "services/youtube/dialserver.h"
#include "services/youtube/loungeservice.h"
#include "services/youtube/playercontroller.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QWebEngineUrlRequestInterceptor>
#include <QWindow>
#include <QtWebEngineQuick>

#include <csignal>
#include <iostream>

class YouTubeHeaderInterceptor : public QWebEngineUrlRequestInterceptor
{
public:
    explicit YouTubeHeaderInterceptor(int port = 8080, QObject *parent = nullptr)
        : QWebEngineUrlRequestInterceptor(parent)
        , m_port(port)
    {
    }

    void setPort(int port) { m_port = port; }

    void interceptRequest(QWebEngineUrlRequestInfo &info) override
    {
        const QString urlStr = info.requestUrl().toString();
        if (urlStr.contains("/embed")
            && (urlStr.contains("youtube.com") || urlStr.contains("youtube-nocookie.com"))) {
            const QByteArray referer = QString("http://127.0.0.1:%1/").arg(m_port).toUtf8();
            info.setHttpHeader("Referer", referer);
        }
    }

private:
    int m_port;
};

namespace {
QString deviceConfigPath()
{
    const QString cfgBase = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString dir = QDir(cfgBase).filePath("SckdIn");
    QDir().mkpath(dir);
    return QDir(dir).filePath("device.json");
}

void savePersistentDeviceInfo(const QString &deviceUuid, const QString &screenId)
{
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

    QFile wf(path);
    if (wf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        wf.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

QPair<QString, QString> getPersistentDeviceInfo()
{
    QString deviceUuid;
    QString screenId;

    QFile f(deviceConfigPath());
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            deviceUuid = obj.value("device_uuid").toString();
            screenId = obj.value("screen_id").toString();
        }
    }

    if (deviceUuid.isEmpty()) {
        deviceUuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    if (screenId.isEmpty()) {
        QNetworkAccessManager nam;
        QNetworkRequest req(QUrl("https://www.youtube.com/api/lounge/pairing/generate_screen_id"));
        req.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 (SmartTV; QtPlayer/1.0)");
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
        req.setTransferTimeout(3000);

        QEventLoop loop;
        QNetworkReply *reply = nam.post(req, QByteArray());
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        if (reply->error() == QNetworkReply::NoError) {
            const QString sid = QString::fromUtf8(reply->readAll()).trimmed();
            if (!sid.isEmpty()) {
                screenId = sid;
            }
        }
        reply->deleteLater();
    }

    if (screenId.isEmpty()) {
        screenId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    savePersistentDeviceInfo(deviceUuid, screenId);
    return {deviceUuid, screenId};
}

QString resolveMainQmlPath()
{
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath()).filePath("qml/Main.qml"),
        QDir::current().filePath("qml/Main.qml"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR)).filePath("qml/Main.qml"),
#endif
    };
    for (const QString &p : candidates) {
        if (QFile::exists(p)) {
            return p;
        }
    }
    return candidates.last();
}
QString resolveAppIconPath()
{
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath()).filePath("flatpak/in.amachi.SckdIn.svg"),
        QDir(QCoreApplication::applicationDirPath()).filePath("../share/icons/hicolor/scalable/apps/in.amachi.SckdIn.svg"),
        QDir::current().filePath("flatpak/in.amachi.SckdIn.svg"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR)).filePath("flatpak/in.amachi.SckdIn.svg"),
#endif
    };
    for (const QString &p : candidates) {
        if (QFile::exists(p)) {
            return QFileInfo(p).absoluteFilePath();
        }
    }
    return {};
}

QString resolveAudioAddictIconPath()
{
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath()).filePath("assets/audio-addict.svg"),
        QDir(QCoreApplication::applicationDirPath()).filePath("../share/SckdIn/assets/audio-addict.svg"),
        QDir::current().filePath("assets/audio-addict.svg"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR)).filePath("assets/audio-addict.svg"),
#endif
    };
    for (const QString &p : candidates) {
        if (QFile::exists(p)) {
            return QFileInfo(p).absoluteFilePath();
        }
    }
    return {};
}

QString resolveDifmIconPath()
{
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath()).filePath("assets/difm-logo.svg"),
        QDir(QCoreApplication::applicationDirPath()).filePath("../share/SckdIn/assets/difm-logo.svg"),
        QDir::current().filePath("assets/difm-logo.svg"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR)).filePath("assets/difm-logo.svg"),
#endif
    };
    for (const QString &p : candidates) {
        if (QFile::exists(p)) {
            return QFileInfo(p).absoluteFilePath();
        }
    }
    return {};
}
} // namespace

int main(int argc, char *argv[])
{
    if (!qEnvironmentVariableIsSet("QTWEBENGINE_CHROMIUM_FLAGS")) {
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS",
                "--no-sandbox --autoplay-policy=no-user-gesture-required --disable-features=ThirdPartyStoragePartitioning");
    }

    QtWebEngineQuick::initialize();

    QApplication app(argc, argv);
    app.setApplicationName("SckdIn");
    app.setOrganizationName("amachi.in");
    const QString appIconPath = resolveAppIconPath();
    if (!appIconPath.isEmpty()) {
        app.setWindowIcon(QIcon(appIconPath));
    }

    QCommandLineParser parser;
    parser.setApplicationDescription("Qt QML YouTube Cast Receiver");
    parser.addHelpOption();
    QCommandLineOption nameOpt({"n", "name"}, "Device name shown in YouTube app", "name", "SckdIn");
    QCommandLineOption portOpt({"p", "port"}, "DIAL HTTP server port (default: 8080)", "port", "8080");
    QCommandLineOption ipOpt("ip", "Local IP address override", "ip", "");
    QCommandLineOption dbOpt("db", "Path to SQLite followed channels database", "path", "");
    QCommandLineOption testOpt("test-mode", "Use a temporary empty database for testing");
    QCommandLineOption fsOpt("fullscreen", "Launch in fullscreen mode");
    parser.addOption(nameOpt);
    parser.addOption(portOpt);
    parser.addOption(ipOpt);
    parser.addOption(dbOpt);
    parser.addOption(testOpt);
    parser.addOption(fsOpt);
    parser.process(app);

    const QString friendlyName = parser.value(nameOpt);
    const quint16 port = static_cast<quint16>(parser.value(portOpt).toUInt());
    const QString localIp = parser.value(ipOpt).isEmpty() ? DialServer::getLocalIp() : parser.value(ipOpt);
    const QString dbOverride = parser.value(dbOpt);
    const bool testMode = parser.isSet(testOpt);
    const auto [deviceUuid, screenId] = getPersistentDeviceInfo();

    std::cout << "==================================================\n"
              << "  Qt QML YouTube Cast Player (C++/Qt6)\n"
              << "  Device Name:  " << friendlyName.toStdString() << "\n"
              << "  Local IP:     " << localIp.toStdString() << "\n"
              << "  DIAL Port:    " << port << "\n"
              << "  Device UUID:  " << deviceUuid.toStdString() << "\n"
              << "  Screen ID:    " << screenId.toStdString() << "\n"
              << "  SSDP Target:  239.255.255.250:1900\n"
              << (testMode ? "  Mode:         TEST MODE (temporary empty DB)\n" : "")
              << "==================================================\n";

    const QString audioAddictIconPath = resolveAudioAddictIconPath();
    const QString difmIconPath = resolveDifmIconPath();
    const QString effectiveAaIcon = audioAddictIconPath.isEmpty() ? difmIconPath : audioAddictIconPath;

    PlayerController controller(friendlyName, localIp, port, dbOverride, testMode);
    controller.setAppIconPath(appIconPath);
    controller.setDifmIconPath(effectiveAaIcon);

    auto configGetter = [&controller](const QString &key, const QString &def) {
        return controller.getConfigValue(key, def);
    };
    auto configSetter = [&controller](const QString &key, const QString &val) {
        controller.setConfigValue(key, val);
    };

    AudioAddictService audioAddictService;
    audioAddictService.setDatabase(controller.followedDb());
    audioAddictService.setAssetsBaseDir(QFileInfo(effectiveAaIcon).absolutePath());
    audioAddictService.setIconPath(effectiveAaIcon);
    audioAddictService.setConfigStore(configGetter, configSetter);

    ServiceRegistry serviceRegistry;
    serviceRegistry.setConfigStore(configGetter, configSetter);
    serviceRegistry.registerService(&controller, true);
    serviceRegistry.registerService(&audioAddictService, false);

    // ServiceGroup: YouTube (single exported service)
    serviceRegistry.registerServiceGroup(
        ServiceGroupInfo{
            QStringLiteral("youtube"),
            QStringLiteral("YouTube"),
            QStringLiteral("DIAL cast receiver, local followed channels, favourites, and optional account sync"),
            QStringLiteral("▶"),
            QStringLiteral("#ef4444"),
            {}
        },
        {
            ExportedServiceInfo{
                QStringLiteral("youtube"),
                QStringLiteral("youtube"),
                QStringLiteral("youtube"),
                QStringLiteral("YouTube"),
                QStringLiteral("YouTube videos, followed channels, and DIAL cast receiver"),
                controller.appIconUrl(),
                true,
                true
            }
        });

    // ServiceGroup: AudioAddict (exports each station as a high-level service)
    QList<ExportedServiceInfo> aaServices;
    const QVariantList aaNets = audioAddictService.networks();
    for (const QVariant &v : aaNets) {
        const QVariantMap nm = v.toMap();
        const QString key = nm.value("key").toString();
        const QString name = nm.value("name").toString();
        aaServices.append(ExportedServiceInfo{
            QStringLiteral("aa:") + key,
            QStringLiteral("audioaddict"),
            key,
            name,
            name + QStringLiteral(" live radio streams"),
            nm.value("logoUrl").toString(),
            false,
            false
        });
    }
    serviceRegistry.registerServiceGroup(
        ServiceGroupInfo{
            QStringLiteral("audioaddict"),
            QStringLiteral("AudioAddict"),
            QStringLiteral("Group configuration for DI.fm, Classical Radio, RadioTunes, ROCKRADIO.COM, JazzRadio, and Zen Radio"),
            QStringLiteral("♪"),
            QStringLiteral("#38bdf8"),
            {}
        },
        aaServices);

    serviceRegistry.loadEnabledStates();

    // Keep legacy controller.difmEnabled/youtubeEnabled in sync with ServiceRegistry without overwriting enabled_services
    auto syncControllerServiceStates = [&]() {
        controller.applyServiceStatesFromRegistry(
            serviceRegistry.isExportedServiceEnabled(QStringLiteral("youtube")),
            serviceRegistry.isGroupEnabled(QStringLiteral("audioaddict")));
    };
    QObject::connect(&serviceRegistry, &ServiceRegistry::serviceGroupsChanged, &controller, syncControllerServiceStates);
    syncControllerServiceStates();

    MprisService mprisService(&controller, &audioAddictService);
    mprisService.registerOnSessionBus();
    DialServer dialServer(friendlyName, port, localIp, deviceUuid, screenId);
    LoungeService loungeService(dialServer.screenId(), friendlyName);

    controller.setDialServer(&dialServer);
    controller.setLoungeService(&loungeService);

    QObject::connect(&dialServer, &DialServer::castRequested,
                     &controller, &PlayerController::onDialCastRequest);
    QObject::connect(&dialServer, &DialServer::stopRequested,
                     &controller, &PlayerController::stopCast);
    QObject::connect(&dialServer, &DialServer::logMessage,
                     &controller, &PlayerController::addLog);

    QObject::connect(&loungeService, &LoungeService::videoReceived,
                     &controller, &PlayerController::onLoungeVideo);
    QObject::connect(&loungeService, &LoungeService::remoteConnected,
                     &controller, &PlayerController::onRemoteConnected);
    QObject::connect(&loungeService, &LoungeService::remoteDisconnected,
                     &controller, &PlayerController::onRemoteDisconnected);
    QObject::connect(&loungeService, &LoungeService::playRequested,
                     &controller, &PlayerController::play);
    QObject::connect(&loungeService, &LoungeService::pauseRequested,
                     &controller, &PlayerController::pause);
    QObject::connect(&loungeService, &LoungeService::seekRequested,
                     &controller, &PlayerController::seek);
    QObject::connect(&loungeService, &LoungeService::stopRequested,
                     &controller, &PlayerController::stopCast);
    QObject::connect(&loungeService, &LoungeService::pairingCodeUpdated,
                     &controller, &PlayerController::onPairingCodeUpdated);
    QObject::connect(&loungeService, &LoungeService::logMessage,
                     &controller, &PlayerController::addLog);
    QObject::connect(&loungeService, &LoungeService::screenIdUpdated,
                     &controller, [&dialServer](const QString &newScreenId) {
                         dialServer.setScreenId(newScreenId);
                         savePersistentDeviceInfo(dialServer.deviceUuid(), newScreenId);
                     });

    dialServer.start();
    controller.setDialPort(dialServer.port());

    auto *headerInterceptor = new YouTubeHeaderInterceptor(dialServer.port(), &controller);
    controller.setHeaderInterceptor(headerInterceptor);

    loungeService.initialize();

    ThumbnailCache thumbnailCache;
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("thumbcache"), new ThumbnailCacheProvider(&thumbnailCache));
    engine.rootContext()->setContextProperty("thumbnailCache", &thumbnailCache);
    engine.rootContext()->setContextProperty("serviceRegistry", &serviceRegistry);
    engine.rootContext()->setContextProperty("playerController", &controller);
    engine.rootContext()->setContextProperty("audioAddictService", &audioAddictService);
    engine.load(QUrl::fromLocalFile(resolveMainQmlPath()));

    if (engine.rootObjects().isEmpty()) {
        std::cerr << "Error: Could not load QML interface.\n";
        dialServer.stop();
        loungeService.stop();
        return 1;
    }

    if (parser.isSet(fsOpt)) {
        if (auto *win = qobject_cast<QWindow *>(engine.rootObjects().first())) {
            win->showFullScreen();
        }
    }

    std::signal(SIGINT, [](int) { QCoreApplication::quit(); });
    std::signal(SIGTERM, [](int) { QCoreApplication::quit(); });

    const int ret = app.exec();
    dialServer.stop();
    loungeService.stop();
    return ret;
}
