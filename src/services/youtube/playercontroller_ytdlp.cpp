#include "playercontroller.h"
#include "../../core/platform/platformenvironmentbackend.h"
#include "playercontroller_helpers.h"
#include "followedchannelsdb.h"
#include "mpvvideoitem.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkCookie>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>
#include <QtMath>
#include <algorithm>
#include <limits>
#include <memory>

using namespace SckdYouTube;

QString PlayerController::cookiesFilePath() const {
    const QString base = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(base);
    return QDir(base).filePath(QStringLiteral("youtube_cookies.txt"));
}

QString PlayerController::ytdlpPath() const {
    return MpvVideoItem::resolveYtdlpPath();
}

void PlayerController::refreshYtdlpVersion() {
    const QString path = MpvVideoItem::resolveYtdlpPath();
    if (path.isEmpty()) {
        m_ytdlpVersion = QStringLiteral("not found");
        emit ytdlpInfoChanged();
        return;
    }
    auto* proc = new QProcess(this);
    connect(proc,
            &QProcess::errorOccurred,
            this,
            [proc](QProcess::ProcessError err) {
                if (err == QProcess::FailedToStart)
                    proc->deleteLater();
            });
    connect(proc,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this, proc](int exitCode, QProcess::ExitStatus) {
                const QString out = QString::fromUtf8(
                                        proc->readAllStandardOutput())
                                        .trimmed();
                proc->deleteLater();
                m_ytdlpVersion = (exitCode == 0 && !out.isEmpty())
                    ? out
                    : QStringLiteral("unknown");
                emit ytdlpInfoChanged();
            });
    proc->start(path, {QStringLiteral("--version")});
}

void PlayerController::checkAndUpdateYtdlp(bool force) {
    if (m_ytdlpUpdating) {
        return;
    }
    m_ytdlpUpdating = true;
    emit ytdlpInfoChanged();
    addLog(QStringLiteral("Checking GitHub for latest yt-dlp release..."));

    QNetworkRequest req(QUrl(QStringLiteral("https://api.github.com/repos/"
                                            "yt-dlp/yt-dlp/releases/latest")));
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("SckdIn/1.0"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(15000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, force]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_ytdlpUpdating = false;
            emit ytdlpInfoChanged();
            const QString msg = QStringLiteral("Failed to check yt-dlp "
                                               "release: %1")
                                    .arg(reply->errorString());
            addLog(msg);
            emit toastRequested(msg, true);
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QString latest = doc.object()
                                   .value(QStringLiteral("tag_name"))
                                   .toString()
                                   .trimmed();
        if (latest.isEmpty()) {
            m_ytdlpUpdating = false;
            emit ytdlpInfoChanged();
            emit toastRequested(QStringLiteral("Could not determine latest "
                                               "yt-dlp version."),
                                true);
            return;
        }
        if (!force && !m_ytdlpVersion.isEmpty()
            && m_ytdlpVersion != QStringLiteral("not found")
            && m_ytdlpVersion != QStringLiteral("unknown")
            && latest <= m_ytdlpVersion) {
            m_ytdlpUpdating = false;
            emit ytdlpInfoChanged();
            const QString msg = QStringLiteral("yt-dlp is already up to date "
                                               "(%1).")
                                    .arg(m_ytdlpVersion);
            addLog(msg);
            emit toastRequested(msg, false);
            return;
        }

        const auto env = createPlatformEnvironmentBackend();
        const QString ytdlpFile = env ? env->ytdlpFileName()
                                      : QStringLiteral("yt-dlp");
        const QString ytdlpAsset = env ? env->ytdlpDownloadAssetName()
                                       : QStringLiteral("yt-dlp");
        const QString dataDir = QStandardPaths::writableLocation(
            QStandardPaths::AppDataLocation);
        QDir().mkpath(dataDir);
        const QString destPath = QDir(dataDir).filePath(ytdlpFile);

        addLog(QString("Downloading yt-dlp %1 to %2...").arg(latest, destPath));
        emit toastRequested(QString("Downloading yt-dlp %1...").arg(latest),
                            false);

        QNetworkRequest dlReq(QUrl(QString("https://github.com/yt-dlp/yt-dlp/"
                                           "releases/download/%1/%2")
                                       .arg(latest, ytdlpAsset)));
        dlReq.setHeader(QNetworkRequest::UserAgentHeader,
                        QStringLiteral("SckdIn/1.0"));
        dlReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                           QNetworkRequest::NoLessSafeRedirectPolicy);
        dlReq.setTransferTimeout(60000);

        QNetworkReply* dlReply = m_nam->get(dlReq);
        connect(dlReply,
                &QNetworkReply::finished,
                this,
                [this, dlReply, destPath, latest]() {
                    dlReply->deleteLater();
                    m_ytdlpUpdating = false;
                    if (dlReply->error() != QNetworkReply::NoError) {
                        emit ytdlpInfoChanged();
                        const QString msg = QStringLiteral("Failed to download "
                                                           "yt-dlp: %1")
                                                .arg(dlReply->errorString());
                        addLog(msg);
                        emit toastRequested(msg, true);
                        return;
                    }
                    const QByteArray payload = dlReply->readAll();
                    if (payload.size() < 100000) {
                        emit ytdlpInfoChanged();
                        emit toastRequested(QStringLiteral("Downloaded yt-dlp "
                                                           "file looks "
                                                           "incomplete."),
                                            true);
                        return;
                    }
                    QSaveFile out(destPath);
                    if (!out.open(QIODevice::WriteOnly)
                        || out.write(payload) != payload.size()
                        || !out.commit()) {
                        emit ytdlpInfoChanged();
                        emit toastRequested(QStringLiteral("Failed to save "
                                                           "yt-dlp to "
                                                           "AppDataLocation."),
                                            true);
                        return;
                    }
                    QFile::setPermissions(
                        destPath,
                        QFileDevice::ReadOwner | QFileDevice::WriteOwner
                            | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                            | QFileDevice::ExeGroup | QFileDevice::ReadOther
                            | QFileDevice::ExeOther);
                    m_ytdlpVersion = latest;
                    emit ytdlpInfoChanged();
                    const QString msg = QStringLiteral("Updated yt-dlp to %1.")
                                            .arg(latest);
                    addLog(QString("%1 (%2)").arg(msg, destPath));
                    emit toastRequested(msg, false);
                });
    });
}

void PlayerController::setSignedIn(bool signedIn) {
    if (m_isSignedIn != signedIn) {
        m_isSignedIn = signedIn;
        emit isSignedInChanged(signedIn);
        addLog(signedIn ? "YouTube account signed in."
                        : "YouTube account signed out.");
        // Account subscriptions & progress sync are manual (on-demand) from
        // Settings -> YouTube
    }
}

void PlayerController::signOut() {
    stopBrowserCookiePolling();
    QFile::remove(cookiesFilePath());
    m_ytCookies.clear();
    // Keep local followed channels intact when signing out
    setSignedIn(false);
}

void PlayerController::openBrowserLogin() {
    const QUrl loginUrl(
        QStringLiteral("https://accounts.google.com/"
                       "ServiceLogin?service=youtube&passive=false&uilel=3&hl="
                       "en&continue=")
        + QString::fromUtf8(QUrl::toPercentEncoding(QStringLiteral("https://"
                                                                   "www."
                                                                   "youtube."
                                                                   "com/"))));
    const bool opened = QDesktopServices::openUrl(loginUrl);
    if (opened) {
        addLog(QStringLiteral("Opened YouTube sign-in in system default "
                              "browser; watching for login cookies..."));
        emit toastRequested(QStringLiteral("Sign in in your browser — SckdIn "
                                           "will detect login automatically."),
                            false);
        startBrowserCookiePolling();
    } else {
        addLog(QStringLiteral("Failed to open system default browser for "
                              "YouTube sign-in."));
        emit toastRequested(QStringLiteral("Could not open your default "
                                           "browser."),
                            true);
    }
}

void PlayerController::startBrowserCookiePolling() {
    if (m_isSignedIn) {
        return;
    }
    if (m_browserLoginPollTimer == nullptr) {
        m_browserLoginPollTimer = new QTimer(this);
        m_browserLoginPollTimer->setInterval(5000);
        connect(m_browserLoginPollTimer,
                &QTimer::timeout,
                this,
                &PlayerController::pollBrowserCookiesStep);
    }
    m_browserLoginPollAttempts = 0;
    m_browserCandidateIndex = 0;
    m_browserLoginPollTimer->start();
}

void PlayerController::stopBrowserCookiePolling() {
    if (m_browserLoginPollTimer != nullptr) {
        m_browserLoginPollTimer->stop();
    }
    if (m_cookieImportProc != nullptr) {
        m_cookieImportProc->kill();
        m_cookieImportProc->deleteLater();
        m_cookieImportProc = nullptr;
    }
}

void PlayerController::pollBrowserCookiesStep() {
    if (m_isSignedIn) {
        stopBrowserCookiePolling();
        return;
    }
    if (m_cookieImportProc != nullptr) {
        return; // previous attempt still running
    }
    if (++m_browserLoginPollAttempts > 24) { // ~2 minutes max
        stopBrowserCookiePolling();
        addLog(QStringLiteral("Stopped auto-detecting browser login (timed "
                              "out). You can still click Import from "
                              "Browser."));
        return;
    }
    const QString ytdlp = MpvVideoItem::resolveYtdlpPath();
    if (ytdlp.isEmpty()) {
        stopBrowserCookiePolling();
        return;
    }

    static const QStringList browsers = {QStringLiteral("firefox"),
                                         QStringLiteral("chrome"),
                                         QStringLiteral("chromium"),
                                         QStringLiteral("brave"),
                                         QStringLiteral("edge"),
                                         QStringLiteral("vivaldi")};
    const QString browser = browsers.at(m_browserCandidateIndex
                                        % browsers.size());
    ++m_browserCandidateIndex;

    const QString tmpOut = QDir::temp().filePath(
        QStringLiteral("sckdin_yt_poll_%1.txt")
            .arg(QCoreApplication::applicationPid()));
    QFile::remove(tmpOut);

    auto* proc = new QProcess(this);
    m_cookieImportProc = proc;
    connect(proc,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this, proc, tmpOut, browser](int exitCode, QProcess::ExitStatus) {
                if (m_cookieImportProc == proc) {
                    m_cookieImportProc = nullptr;
                }
                proc->deleteLater();
                if (exitCode == 0 && QFile::exists(tmpOut)
                    && loadCookiesFromNetscapeFile(tmpOut, true)) {
                    QFile::remove(tmpOut);
                    stopBrowserCookiePolling();
                    emit toastRequested(QStringLiteral("YouTube login detected "
                                                       "from %1!")
                                            .arg(browser),
                                        false);
                    return;
                }
                QFile::remove(tmpOut);
            });
    proc->start(ytdlp,
                {QStringLiteral("--cookies-from-browser"),
                 browser,
                 QStringLiteral("--cookies"),
                 tmpOut,
                 QStringLiteral("--skip-download"),
                 QStringLiteral("--no-warnings"),
                 QStringLiteral("https://www.youtube.com/")});
}

bool PlayerController::loadCookiesFromNetscapeFile(const QString& path,
                                                   bool persistCopy) {
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    static const QSet<QByteArray> authNames = {
        "LOGIN_INFO", "SID", "SAPISID", "__Secure-1PSID", "__Secure-3PSID"};
    QHash<QByteArray, QByteArray> parsed;
    bool hasAuth = false;
    const QByteArray raw = f.readAll();
    f.close();

    const QList<QByteArray> lines = raw.split('\n');
    for (QByteArray line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        const QList<QByteArray> parts = line.split('\t');
        if (parts.size() < 7) {
            continue;
        }
        const QString domain = QString::fromUtf8(parts[0]).toLower();
        const QByteArray name = parts[5].trimmed();
        const QByteArray val = parts[6].trimmed();
        if (name.isEmpty() || val.isEmpty()) {
            continue;
        }
        if (domain.contains(QStringLiteral("youtube.com"))) {
            parsed.insert(name, val);
            if (authNames.contains(name)) {
                hasAuth = true;
            }
        } else if (domain.contains(QStringLiteral("google.com"))
                   && authNames.contains(name) && !parsed.contains(name)) {
            parsed.insert(name, val);
        }
    }

    if (!hasAuth) {
        return false;
    }

    if (persistCopy) {
        const QString dest = cookiesFilePath();
        if (QFileInfo(path).absoluteFilePath()
            != QFileInfo(dest).absoluteFilePath()) {
            QFile::remove(dest);
            QFile::copy(path, dest);
        }
    }

    m_ytCookies = parsed;
    setSignedIn(true);
    addLog(QString("Loaded %1 YouTube cookies from %2")
               .arg(m_ytCookies.size())
               .arg(path));
    return true;
}

QString PlayerController::importCookiesFromFile(const QString& filePathOrUrl) {
    QString path = filePathOrUrl.trimmed();
    if (path.startsWith(QStringLiteral("file://"))) {
        path = QUrl(path).toLocalFile();
    }
    if (path.isEmpty() || !QFile::exists(path)) {
        return QStringLiteral("Invalid cookies file path.");
    }
    if (!loadCookiesFromNetscapeFile(path, true)) {
        return QStringLiteral("Could not find valid YouTube login cookies in "
                              "that file.");
    }
    emit toastRequested(QStringLiteral("YouTube cookies imported "
                                       "successfully."),
                        false);
    return QStringLiteral("Signed in using imported YouTube cookies.");
}

QString PlayerController::importCookiesFromBrowser(const QString& browserName) {
    const QString ytdlp = MpvVideoItem::resolveYtdlpPath();
    if (ytdlp.isEmpty()) {
        return QStringLiteral("Could not find yt-dlp. Install yt-dlp or import "
                              "a cookies.txt file instead.");
    }

    const QString dest = cookiesFilePath();
    const QStringList candidates = browserName.trimmed().isEmpty()
        ? QStringList{QStringLiteral("firefox"),
                      QStringLiteral("chrome"),
                      QStringLiteral("chromium"),
                      QStringLiteral("brave"),
                      QStringLiteral("edge"),
                      QStringLiteral("vivaldi")}
        : QStringList{browserName.trimmed().toLower()};

    for (const QString& browser : candidates) {
        const QString tmpOut = QDir::temp().filePath(
            QStringLiteral("sckdin_yt_cookies_%1.txt")
                .arg(QCoreApplication::applicationPid()));
        QFile::remove(tmpOut);
        QProcess proc;
        proc.start(ytdlp,
                   {QStringLiteral("--cookies-from-browser"),
                    browser,
                    QStringLiteral("--cookies"),
                    tmpOut,
                    QStringLiteral("--skip-download"),
                    QStringLiteral("--no-warnings"),
                    QStringLiteral("https://www.youtube.com/")});
        if (!proc.waitForFinished(15000)) {
            proc.kill();
            QFile::remove(tmpOut);
            continue;
        }
        if (QFile::exists(tmpOut)
            && loadCookiesFromNetscapeFile(tmpOut, true)) {
            QFile::remove(tmpOut);
            const QString msg = QStringLiteral("Signed in using YouTube "
                                               "cookies from %1.")
                                    .arg(browser);
            emit toastRequested(msg, false);
            return msg;
        }
        QFile::remove(tmpOut);
    }

    if (QFile::exists(dest) && loadCookiesFromNetscapeFile(dest, false)) {
        return QStringLiteral("Restored existing YouTube cookies.");
    }
    return QStringLiteral("Could not read YouTube login cookies from your "
                          "browser. Make sure you are signed in to YouTube, or "
                          "export cookies.txt.");
}

void PlayerController::recheckCookies() {
    const QString saved = cookiesFilePath();
    if (QFile::exists(saved)) {
        loadCookiesFromNetscapeFile(saved, false);
    }
}

void PlayerController::clearBrowserHistoryResults() {
    m_browserHistoryResults.clear();
    emit browserHistoryResultsChanged();
    m_browserHistoryStatus.clear();
    emit browserHistoryStatusChanged(m_browserHistoryStatus);
}

void PlayerController::scanBrowserHistory(const QString& browser, int days) {
    if (m_browserHistoryLoading) {
        return;
    }
    const int scanDays = qBound(1, days, 3650);
    const QString mode = browser.trimmed().toLower();
    const bool checkFirefox = (mode == "all" || mode == "firefox");
    const bool checkChrome = (mode == "all" || mode == "chrome");

    m_browserHistoryLoading = true;
    emit browserHistoryLoadingChanged(true);
    m_browserHistoryResults.clear();
    emit browserHistoryResultsChanged();
    m_browserHistoryStatus = QString("Scanning browser history (last %1 days) "
                                     "and bookmarks...")
                                 .arg(scanDays);
    emit browserHistoryStatusChanged(m_browserHistoryStatus);

    const QString home = QDir::homePath();
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    const qint64 cutoffUnix = nowSecs - static_cast<qint64>(scanDays) * 86400LL;
    const qint64 ffCutoff = cutoffUnix * 1000000LL;
    const qint64 chromeCutoff = (cutoffUnix + 11644473600LL) * 1000000LL;

    QSet<QString> candidateUrls;

    auto scanSqliteCopy = [&](const QString& srcPath,
                              const QString& querySql,
                              qint64 cutoff) {
        if (!QFile::exists(srcPath))
            return;
        const QString tmpPath = QDir::temp().filePath(
            QString("sckdin_hist_%1_%2.sqlite")
                .arg(QCoreApplication::applicationPid())
                .arg(qHash(srcPath)));
        QFile::remove(tmpPath);
        if (!QFile::copy(srcPath, tmpPath))
            return;

        const QString connName = QString("sckdin_hist_conn_%1")
                                     .arg(qHash(tmpPath));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(tmpPath);
            if (db.open()) {
                QSqlQuery q(db);
                q.prepare(querySql);
                q.addBindValue(cutoff);
                if (q.exec()) {
                    while (q.next()) {
                        const QString u = q.value(0).toString().trimmed();
                        if (!u.isEmpty()) {
                            candidateUrls.insert(u);
                        }
                    }
                }
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(connName);
        QFile::remove(tmpPath);
    };

    auto scanChromeBookmarksFile = [&](const QString& bmPath) {
        QFile f(bmPath);
        if (!f.exists() || !f.open(QIODevice::ReadOnly))
            return;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject())
            return;
        std::function<void(const QJsonObject&)> walk =
            [&](const QJsonObject& node) {
                if (node.value("type").toString() == QLatin1String("url")) {
                    const QString u = node.value("url").toString().trimmed();
                    if (u.contains(QStringLiteral("youtube.com"),
                                   Qt::CaseInsensitive)) {
                        candidateUrls.insert(u);
                    }
                }
                for (const QJsonValue& child :
                     node.value("children").toArray()) {
                    if (child.isObject())
                        walk(child.toObject());
                }
            };
        const QJsonObject roots = doc.object().value("roots").toObject();
        for (auto it = roots.constBegin(); it != roots.constEnd(); ++it) {
            if (it.value().isObject())
                walk(it.value().toObject());
        }
    };

    const auto env = createPlatformEnvironmentBackend();
    if (checkFirefox) {
        const QStringList ffRoots = env ? env->firefoxProfileRoots()
                                        : QStringList{};
        const QString ffSql = QStringLiteral("SELECT DISTINCT p.url FROM "
                                             "moz_places p "
                                             "JOIN moz_historyvisits v ON "
                                             "v.place_id = p.id "
                                             "WHERE v.visit_date >= ? AND "
                                             "p.url LIKE '%youtube.com%' "
                                             "ORDER BY v.visit_date DESC LIMIT "
                                             "200");
        const QString ffBmSql = QStringLiteral("SELECT DISTINCT p.url FROM "
                                               "moz_bookmarks b "
                                               "JOIN moz_places p ON b.fk = "
                                               "p.id "
                                               "WHERE ? >= 0 AND p.url LIKE "
                                               "'%youtube.com%' LIMIT 200");
        for (const QString& root : ffRoots) {
            QDir d(root);
            if (!d.exists())
                continue;
            for (const QString& sub :
                 d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                scanSqliteCopy(
                    d.filePath(sub + "/places.sqlite"), ffSql, ffCutoff);
                scanSqliteCopy(d.filePath(sub + "/places.sqlite"), ffBmSql, 0);
            }
        }
    }

    if (checkChrome) {
        const QStringList chRoots = env ? env->chromiumProfileRoots()
                                        : QStringList{};
        const QString chSql = QStringLiteral("SELECT url FROM urls "
                                             "WHERE last_visit_time >= ? AND "
                                             "url LIKE '%youtube.com%' "
                                             "ORDER BY last_visit_time DESC "
                                             "LIMIT 200");
        for (const QString& root : chRoots) {
            QDir d(root);
            if (!d.exists())
                continue;
            for (const QString& sub :
                 d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                scanSqliteCopy(
                    d.filePath(sub + "/History"), chSql, chromeCutoff);
                scanChromeBookmarksFile(d.filePath(sub + "/Bookmarks"));
            }
        }
    }

    // Deduplicate into lookup targets (direct channel paths or watch video IDs)
    static const QRegularExpression chUrlRe(
        "youtube\\.com/((?:channel/UC[a-zA-Z0-9_-]+)|(?:@[a-zA-Z0-9._-]+)|(?:c/"
        "[^/?#]+)|(?:user/[^/?#]+))",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression vidRe("[?&]v=([a-zA-Z0-9_-]{11})");

    QStringList fetchUrls;
    QSet<QString> seenTargets;
    for (const QString& u : candidateUrls) {
        if (fetchUrls.size() >= 45)
            break;
        if (const auto cm = chUrlRe.match(u); cm.hasMatch()) {
            const QString target = QString("https://www.youtube.com/%1")
                                       .arg(cm.captured(1));
            if (!seenTargets.contains(target)) {
                seenTargets.insert(target);
                fetchUrls.append(target);
            }
        } else if (const auto vm = vidRe.match(u); vm.hasMatch()) {
            const QString target = QString("https://www.youtube.com/watch?v=%1")
                                       .arg(vm.captured(1));
            if (!seenTargets.contains(target)) {
                seenTargets.insert(target);
                fetchUrls.append(target);
            }
        }
    }

    if (fetchUrls.isEmpty()) {
        m_browserHistoryLoading = false;
        emit browserHistoryLoadingChanged(false);
        m_browserHistoryStatus = QStringLiteral("No YouTube channels or videos "
                                                "found in browser history "
                                                "(last 30 days).");
        emit browserHistoryStatusChanged(m_browserHistoryStatus);
        return;
    }

    m_browserHistoryStatus = QString("Resolving channels from %1 recent "
                                     "history links...")
                                 .arg(fetchUrls.size());
    emit browserHistoryStatusChanged(m_browserHistoryStatus);

    auto pending = std::make_shared<int>(fetchUrls.size());
    auto seenChannelIds = std::make_shared<QSet<QString>>();
    auto resolved = std::make_shared<QVariantList>();

    for (const QString& targetUrl : fetchUrls) {
        QNetworkRequest req((QUrl(targetUrl)));
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
                      "(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
        req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
        req.setTransferTimeout(8000);
        QNetworkReply* reply = m_nam->get(req);
        connect(
            reply,
            &QNetworkReply::finished,
            this,
            [this, reply, targetUrl, pending, seenChannelIds, resolved]() {
                reply->deleteLater();
                if (reply->error() == QNetworkReply::NoError) {
                    const QString html = QString::fromUtf8(reply->readAll());
                    QString cid;
                    QString title;
                    QString navUrl;
                    QString avatar;

                    if (targetUrl.contains("/watch?v=")) {
                        const QJsonObject pr = extractJsonObject(
                            html, "ytInitialPlayerResponse = ");
                        const QJsonObject vd = pr.value("videoDetails")
                                                   .toObject();
                        cid = vd.value("channelId").toString().trimmed();
                        title = vd.value("author").toString().trimmed();
                        if (!cid.isEmpty()) {
                            navUrl = QString("/channel/%1").arg(cid);
                        }
                    } else {
                        const QJsonObject idata = extractJsonObject(html,
                                                                    "ytInitialD"
                                                                    "ata = ");
                        const QJsonObject meta = idata.value("metadata")
                                                     .toObject()
                                                     .value("channelMetadataRen"
                                                            "derer")
                                                     .toObject();
                        cid = meta.value("externalId").toString().trimmed();
                        title = meta.value("title").toString().trimmed();
                        navUrl = meta.value("vanityChannelUrl")
                                     .toString()
                                     .trimmed();
                        if (navUrl.startsWith("http://www.youtube.com"))
                            navUrl = navUrl.mid(22);
                        else if (navUrl.startsWith("https://www.youtube.com"))
                            navUrl = navUrl.mid(23);
                        const QJsonArray thumbs = meta.value("avatar")
                                                      .toObject()
                                                      .value("thumbnails")
                                                      .toArray();
                        if (!thumbs.isEmpty()) {
                            avatar = thumbs.last()
                                         .toObject()
                                         .value("url")
                                         .toString();
                            if (avatar.startsWith("//"))
                                avatar.prepend("https:");
                        }
                    }

                    if (!cid.isEmpty() && !title.isEmpty()
                        && !seenChannelIds->contains(cid)) {
                        seenChannelIds->insert(cid);
                        resolved->append(QVariantMap{
                            {"id", cid},
                            {"title", title},
                            {"url", navUrl},
                            {"avatar", avatar},
                            {"subscribers", ""},
                            {"isFollowed", isChannelFollowed(cid)},
                        });
                    }
                }

                if (--(*pending) == 0) {
                    std::sort(
                        resolved->begin(),
                        resolved->end(),
                        [](const QVariant& a, const QVariant& b) {
                            return a.toMap().value("title").toString().compare(
                                       b.toMap().value("title").toString(),
                                       Qt::CaseInsensitive)
                                < 0;
                        });
                    m_browserHistoryResults = *resolved;
                    m_browserHistoryLoading = false;
                    emit browserHistoryLoadingChanged(false);
                    emit browserHistoryResultsChanged();
                    m_browserHistoryStatus = QString("Found %1 channels from "
                                                     "last 30 days of browser "
                                                     "history.")
                                                 .arg(m_browserHistoryResults
                                                          .size());
                    emit browserHistoryStatusChanged(m_browserHistoryStatus);
                    addLog(m_browserHistoryStatus);
                }
            });
    }
}
