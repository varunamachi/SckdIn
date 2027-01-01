#include "loungeservice.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr char LOUNGE_API_BASE[] = "https://www.youtube.com/api/lounge";
constexpr char TV_USER_AGENT[] = "Mozilla/5.0 (SmartTV; QtPlayer/1.0)";
void applyLoungeHeaders(QNetworkRequest& req) {
    req.setHeader(QNetworkRequest::UserAgentHeader, TV_USER_AGENT);
    req.setRawHeader("Origin", "https://www.youtube.com");
    req.setRawHeader("Referer", "https://www.youtube.com/tv");
}
} // namespace

LoungeService::LoungeService(const QString& screenId,
                             const QString& deviceName,
                             QObject* parent,
                             const QString& screenIdSecret)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_reconnectTimer(new QTimer(this))
    , m_deviceName(deviceName)
    , m_screenId(screenId.isEmpty()
                     ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                     : screenId)
    , m_screenIdSecret(screenIdSecret) {
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &LoungeService::pollNext);
}

LoungeService::~LoungeService() {
    stop();
}

void LoungeService::log(const QString& msg) {
    emit logMessage(QString("[Lounge] %1").arg(msg));
}

void LoungeService::initialize() {
    ensureScreenId([this]() {
        fetchPairingCode([this]() {
            fetchLoungeToken([this](bool) {
                startChannelListener();
            });
        });
    });
}

void LoungeService::stop() {
    m_running = false;
    if (m_reconnectTimer != nullptr) {
        m_reconnectTimer->stop();
    }
    if (m_listenReply != nullptr) {
        m_listenReply->abort();
        if (m_listenReply != nullptr)
            m_listenReply->deleteLater();
        m_listenReply = nullptr;
    }

    if (!m_sid.isEmpty() && !m_loungeToken.isEmpty()) {
        m_rid += 1;
        QUrlQuery params;
        params.addQueryItem("device", "LOUNGE_SCREEN");
        params.addQueryItem("app", "youtube");
        params.addQueryItem("id", m_screenId);
        params.addQueryItem("name", m_deviceName);
        params.addQueryItem("loungeIdToken", m_loungeToken);
        params.addQueryItem("VER", "8");
        params.addQueryItem("RID", QString::number(m_rid));
        params.addQueryItem("SID", m_sid);
        params.addQueryItem("AID", QString::number(m_aid));
        params.addQueryItem("TYPE", "terminate");
        appendSecretParams(params);
        if (!m_gsessionid.isEmpty()) {
            params.addQueryItem("gsessionid", m_gsessionid);
        }

        QUrl url(QString("%1/bc/bind").arg(LOUNGE_API_BASE));
        url.setQuery(params);

        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader, TV_USER_AGENT);
        req.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/x-www-form-urlencoded");
        req.setRawHeader("X-YouTube-LoungeId-Token", m_loungeToken.toUtf8());
        req.setTransferTimeout(1200);

        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        QNetworkReply* reply = m_nam->post(req, QByteArray());
        QObject::connect(
            reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        timeout.start(1200);
        loop.exec();
        reply->deleteLater();
        m_sid.clear();
        m_gsessionid.clear();
    }
}

void LoungeService::appendSecretParams(QUrlQuery& params) const {
    params.addQueryItem("theme", "cl");
    if (!m_screenIdSecret.isEmpty()) {
        params.addQueryItem("screenIdSecret", m_screenIdSecret);
        params.addQueryItem("enforce_screen_id_secret_validation", "true");
    }
}

void LoungeService::ensureScreenId(std::function<void()> onDone,
                                   bool forceNew) {
    if (!forceNew && !m_screenId.isEmpty() && !m_screenId.contains('-')
        && !m_screenIdSecret.isEmpty()) {
        if (onDone) {
            onDone();
        }
        return;
    }

    QNetworkRequest req(QUrl(QString("%1/pairing/"
                                     "generate_screen_id?enable_screen_id_"
                                     "secret_generation="
                                     "true")
                                 .arg(LOUNGE_API_BASE)));
    applyLoungeHeaders(req);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded");
    req.setTransferTimeout(5000);

    QNetworkReply* reply = m_nam->post(req, QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply, onDone]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray raw = reply->readAll().trimmed();
            QString sid;
            QString secret;
            const QJsonDocument doc = QJsonDocument::fromJson(raw);
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                sid = obj.value("screenId").toString().trimmed();
                secret = obj.value("screenIdSecret").toString().trimmed();
            } else {
                sid = QString::fromUtf8(raw).trimmed();
            }
            if (!sid.isEmpty()) {
                m_screenId = sid;
                m_screenIdSecret = secret;
                log(QString("Acquired Screen ID from YouTube: %1 (secret=%2)")
                        .arg(m_screenId, secret.isEmpty() ? "none" : "yes"));
                emit screenIdUpdated(m_screenId);
            }
        } else {
            log(QString("Using local Screen ID (%1): %2")
                    .arg(reply->errorString(), m_screenId));
        }
        if (onDone) {
            onDone();
        }
    });
}

void LoungeService::regenerateScreenAndReconnect() {
    if (m_regeneratingScreen || !m_running) {
        return;
    }
    m_regeneratingScreen = true;
    m_screenIdSecret.clear();
    m_loungeToken.clear();
    m_sid.clear();
    m_gsessionid.clear();
    m_aid = 0;

    log("Regenerating YouTube Lounge Screen ID after repeated auth/secret "
        "errors...");
    ensureScreenId(
        [this]() {
            fetchPairingCode([this]() {
                fetchLoungeToken([this](bool ok) {
                    m_regeneratingScreen = false;
                    if (ok) {
                        scheduleReconnect(500);
                    } else {
                        scheduleReconnect(30000);
                    }
                });
            });
        },
        /*forceNew=*/true);
}

void LoungeService::refreshPairingCode() {
    fetchPairingCode();
}

void LoungeService::fetchPairingCode(std::function<void()> onDone) {
    QNetworkRequest req(
        QUrl(QString("%1/pairing/get_pairing_code").arg(LOUNGE_API_BASE)));
    req.setHeader(QNetworkRequest::UserAgentHeader, TV_USER_AGENT);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded");
    req.setTransferTimeout(5000);

    QUrlQuery body;
    body.addQueryItem("ctx", "standalone");
    body.addQueryItem("screen_id", m_screenId);
    body.addQueryItem("access_type", "permanent");

    QNetworkReply* reply = m_nam->post(
        req, body.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, onDone]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const QString rawCode = QString::fromUtf8(reply->readAll())
                                        .trimmed();
            QString clean = rawCode;
            clean.remove(QRegularExpression("[^\\d]"));
            if (clean.size() == 12) {
                m_pairingCode = QString("%1 %2 %3 %4")
                                    .arg(clean.mid(0, 3),
                                         clean.mid(3, 3),
                                         clean.mid(6, 3),
                                         clean.mid(9, 3));
            } else {
                m_pairingCode = rawCode;
            }
            log(QString("Active TV Pairing Code: %1").arg(m_pairingCode));
        } else {
            m_pairingCode = "Unavailable (Offline)";
            log(QString("Could not fetch pairing code: %1")
                    .arg(reply->errorString()));
        }
        emit pairingCodeUpdated(m_pairingCode);
        if (onDone) {
            onDone();
        }
    });
}

void LoungeService::registerPairingCode(const QString& codeFromPhone) {
    if (codeFromPhone.isEmpty()) {
        return;
    }
    log(QString("Registering phone pairing code: %1 with screen_id: %2...")
            .arg(codeFromPhone, m_screenId));

    QNetworkRequest req(
        QUrl(QString("%1/pairing/register_pairing_code").arg(LOUNGE_API_BASE)));
    applyLoungeHeaders(req);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded");
    if (!m_loungeToken.isEmpty()) {
        req.setRawHeader("X-YouTube-LoungeId-Token", m_loungeToken.toUtf8());
    }
    req.setTransferTimeout(8000);

    QUrlQuery body;
    body.addQueryItem("access_type", "permanent");
    body.addQueryItem("pairing_code", codeFromPhone);
    body.addQueryItem("screen_id", m_screenId);
    body.addQueryItem("app", "lb-v4");
    if (!m_loungeToken.isEmpty()) {
        body.addQueryItem("lounge_token", m_loungeToken);
    }

    QNetworkReply* reply = m_nam->post(
        req, body.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray respBytes = reply->readAll();
        if (reply->error() == QNetworkReply::NoError) {
            log(QString("Pairing registration response: %1")
                    .arg(respBytes.isEmpty() ? "OK (200)"
                                             : QString::fromUtf8(respBytes)));
            const QJsonDocument doc = QJsonDocument::fromJson(respBytes);
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                QString tok = obj.value("loungeToken").toString();
                if (tok.isEmpty()) {
                    tok = obj.value("screen")
                              .toObject()
                              .value("loungeToken")
                              .toString();
                }
                if (!tok.isEmpty()) {
                    const bool tokenChanged = (tok != m_loungeToken);
                    m_loungeToken = tok;
                    log(QString("Lounge Token acquired from pairing response: "
                                "%1...")
                            .arg(tok.left(12)));
                    if (tokenChanged && m_running) {
                        m_sid.clear();
                        m_gsessionid.clear();
                        if (m_listenReply) {
                            m_listenReply->abort();
                        }
                    }
                }
            }
        } else {
            log(QString("Pairing registration error (%1)")
                    .arg(reply->errorString()));
        }

        if (m_loungeToken.isEmpty()) {
            fetchLoungeToken([this](bool ok) {
                if (ok) {
                    m_sid.clear();
                    m_gsessionid.clear();
                }
                startChannelListener();
            });
        } else {
            startChannelListener();
        }
    });
}

void LoungeService::fetchLoungeToken(std::function<void(bool)> onDone) {
    QNetworkRequest req(QUrl(
        QString("%1/pairing/get_lounge_token_batch").arg(LOUNGE_API_BASE)));
    applyLoungeHeaders(req);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded");
    req.setTransferTimeout(5000);

    QUrlQuery body;
    body.addQueryItem("screen_ids", m_screenId);

    QNetworkReply* reply = m_nam->post(
        req, body.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, onDone]() {
        reply->deleteLater();
        bool ok = false;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonArray screens = doc.object().value("screens").toArray();
            if (!screens.isEmpty()) {
                const QString tok = screens.first()
                                        .toObject()
                                        .value("loungeToken")
                                        .toString();
                if (!tok.isEmpty()) {
                    m_loungeToken = tok;
                    log(QString("Lounge Token acquired: %1...")
                            .arg(tok.left(12)));
                    ok = true;
                }
            }
        } else {
            log(QString("Could not fetch lounge token: %1")
                    .arg(reply->errorString()));
        }
        if (onDone) {
            onDone(ok);
        }
    });
}

void LoungeService::startChannelListener() {
    if (m_running) {
        return;
    }
    m_running = true;
    log("Lounge channel listener active.");
    pollNext();
}

void LoungeService::scheduleReconnect(int delayMs) {
    if (m_running && !m_reconnectTimer->isActive()) {
        m_reconnectTimer->start(delayMs);
    }
}

void LoungeService::pollNext() {
    if (!m_running) {
        return;
    }
    if (m_loungeToken.isEmpty()) {
        fetchLoungeToken([this](bool ok) {
            if (ok) {
                pollNext();
            } else {
                scheduleReconnect(10000);
            }
        });
        return;
    }
    if (m_sid.isEmpty()) {
        doInitialBind();
    } else {
        listenForEvents();
    }
}

void LoungeService::doInitialBind() {
    m_rid += 1;
    m_ofs = 0;

    QUrlQuery params;
    params.addQueryItem("device", "LOUNGE_SCREEN");
    params.addQueryItem("app", "lb-v4");
    params.addQueryItem("name", m_deviceName);
    params.addQueryItem("screen_id", m_screenId);
    params.addQueryItem("id", m_screenId);
    params.addQueryItem("loungeIdToken", m_loungeToken);
    params.addQueryItem("VER", "8");
    params.addQueryItem("RID", QString::number(m_rid));
    params.addQueryItem("CVER", "1");
    appendSecretParams(params);

    QUrl url(QString("%1/bc/bind").arg(LOUNGE_API_BASE));
    url.setQuery(params);

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    applyLoungeHeaders(req);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded");
    req.setRawHeader("X-YouTube-LoungeId-Token", m_loungeToken.toUtf8());
    req.setTransferTimeout(10000);

    QNetworkReply* reply = m_nam->post(req, QByteArray("count=0"));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int status = reply
                               ->attribute(
                                   QNetworkRequest::HttpStatusCodeAttribute)
                               .toInt();
        if (reply->error() != QNetworkReply::NoError) {
            const QString errStr = reply->errorString();
            if (status == 401 || status == 403
                || errStr.contains("secret", Qt::CaseInsensitive)) {
                m_secretErrorCount += 1;
                m_loungeToken.clear();
                m_sid.clear();
                m_gsessionid.clear();
                m_aid = 0;
                if (m_secretErrorCount == 1) {
                    log(QString("Lounge auth/secret error (%1, HTTP %2). "
                                "Refreshing token...")
                            .arg(errStr)
                            .arg(status));
                    scheduleReconnect(2000);
                } else if (m_secretErrorCount == 2) {
                    log(QString("Lounge auth/secret error persists (%1, HTTP "
                                "%2). Regenerating Screen ID...")
                            .arg(errStr)
                            .arg(status));
                    regenerateScreenAndReconnect();
                } else {
                    log(QString("Lounge auth/secret error (%1, HTTP %2). "
                                "Backing off 30s...")
                            .arg(errStr)
                            .arg(status));
                    scheduleReconnect(30000);
                }
                return;
            }
            log(QString("Lounge initial bind error (%1). Reconnecting...")
                    .arg(errStr));
            scheduleReconnect(5000);
            return;
        }
        m_secretErrorCount = 0;
        parseBindChunks(reply->readAll());
        scheduleReconnect(50);
    });
}

void LoungeService::listenForEvents() {
    if (m_listenReply != nullptr) {
        m_listenReply->abort();
        m_listenReply->deleteLater();
        m_listenReply = nullptr;
    }
    m_streamBuffer.clear();

    QUrlQuery params;
    params.addQueryItem("device", "LOUNGE_SCREEN");
    params.addQueryItem("app", "lb-v4");
    params.addQueryItem("id", m_screenId);
    params.addQueryItem("name", m_deviceName);
    params.addQueryItem("loungeIdToken", m_loungeToken);
    params.addQueryItem("VER", "8");
    params.addQueryItem("RID", "rpc");
    params.addQueryItem("SID", m_sid);
    params.addQueryItem("CI", "0");
    params.addQueryItem("AID", QString::number(m_aid));
    params.addQueryItem("TYPE", "xmlhttp");
    appendSecretParams(params);
    if (!m_gsessionid.isEmpty()) {
        params.addQueryItem("gsessionid", m_gsessionid);
    }

    QUrl url(QString("%1/bc/bind").arg(LOUNGE_API_BASE));
    url.setQuery(params);

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    req.setHeader(QNetworkRequest::UserAgentHeader, TV_USER_AGENT);
    req.setRawHeader("X-YouTube-LoungeId-Token", m_loungeToken.toUtf8());
    req.setTransferTimeout(45000);

    m_listenReply = m_nam->get(req);
    connect(m_listenReply,
            &QNetworkReply::readyRead,
            this,
            &LoungeService::onListenReadyRead);
    connect(m_listenReply,
            &QNetworkReply::finished,
            this,
            &LoungeService::onListenFinished);
}

void LoungeService::onListenReadyRead() {
    if (m_listenReply == nullptr) {
        return;
    }
    m_streamBuffer.append(m_listenReply->readAll());

    // BrowserChannel <length>\n<payload> counts length in Unicode characters,
    // not UTF-8 bytes
    QString text = QString::fromUtf8(m_streamBuffer);
    int pos = 0;
    while (pos < text.size()) {
        const int nl = text.indexOf('\n', pos);
        if (nl == -1) {
            break;
        }
        const QString lenLine = text.mid(pos, nl - pos).trimmed();
        bool isNum = false;
        const int length = lenLine.toInt(&isNum);
        if (!isNum || length <= 0) {
            pos = nl + 1;
            continue;
        }
        if (text.size() < nl + 1 + length) {
            // Wait for remaining characters of this chunk
            break;
        }
        const QString chunk = text.mid(nl + 1, length);
        pos = nl + 1 + length;
        parseBindChunks(chunk.toUtf8());
    }
    if (pos > 0) {
        m_streamBuffer = text.mid(pos).toUtf8();
    }
}

void LoungeService::onListenFinished() {
    if (m_listenReply == nullptr) {
        return;
    }
    if (!m_streamBuffer.isEmpty()) {
        parseBindChunks(m_streamBuffer);
        m_streamBuffer.clear();
    }
    QNetworkReply* reply = m_listenReply;
    m_listenReply = nullptr;
    reply->deleteLater();

    if (!m_running) {
        return;
    }

    const int status = reply
                           ->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                           .toInt();
    if (status == 401 || status == 403) {
        m_secretErrorCount += 1;
        m_loungeToken.clear();
        m_sid.clear();
        m_gsessionid.clear();
        m_aid = 0;
        if (m_secretErrorCount >= 2) {
            log(QString("Lounge listener auth error HTTP %1. Regenerating "
                        "Screen ID...")
                    .arg(status));
            regenerateScreenAndReconnect();
        } else {
            log(QString("Lounge authorization error HTTP %1. Refreshing "
                        "token...")
                    .arg(status));
            scheduleReconnect(2000);
        }
        return;
    }
    if (status == 400) {
        log("Lounge session expired (HTTP 400). Resetting session...");
        m_sid.clear();
        m_gsessionid.clear();
        m_aid = 0;
        scheduleReconnect(2000);
        return;
    }

    if (reply->error() != QNetworkReply::NoError
        && reply->error() != QNetworkReply::TimeoutError) {
        log(QString("Lounge channel reconnecting (%1)...")
                .arg(reply->errorString()));
        scheduleReconnect(3000);
        return;
    }

    // Immediate re-poll after normal long-poll completion
    scheduleReconnect(50);
}

void LoungeService::reportState(const QString& videoId,
                                double currentTime,
                                double duration,
                                bool isPlaying) {
    if (!m_running || m_sid.isEmpty() || m_loungeToken.isEmpty()
        || videoId.isEmpty()) {
        return;
    }

    m_rid += 1;
    const int ofs = m_ofs++;

    QUrlQuery params;
    params.addQueryItem("device", "LOUNGE_SCREEN");
    params.addQueryItem("app", "lb-v4");
    params.addQueryItem("id", m_screenId);
    params.addQueryItem("name", m_deviceName);
    params.addQueryItem("loungeIdToken", m_loungeToken);
    params.addQueryItem("VER", "8");
    params.addQueryItem("RID", QString::number(m_rid));
    params.addQueryItem("SID", m_sid);
    params.addQueryItem("AID", QString::number(m_aid));
    params.addQueryItem("CVER", "1");
    appendSecretParams(params);
    if (!m_gsessionid.isEmpty()) {
        params.addQueryItem("gsessionid", m_gsessionid);
    }

    QUrl url(QString("%1/bc/bind").arg(LOUNGE_API_BASE));
    url.setQuery(params);

    QUrlQuery form;
    form.addQueryItem("count", "1");
    form.addQueryItem("ofs", QString::number(ofs));
    form.addQueryItem("req0__sc", "onStateChange");
    form.addQueryItem("req0_currentTime",
                      QString::number(qMax(0.0, currentTime), 'f', 3));
    form.addQueryItem("req0_duration",
                      QString::number(qMax(0.0, duration), 'f', 3));
    form.addQueryItem("req0_state", isPlaying ? "1" : "2");
    form.addQueryItem("req0_videoId", videoId);

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    req.setHeader(QNetworkRequest::UserAgentHeader, TV_USER_AGENT);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded");
    req.setRawHeader("X-YouTube-LoungeId-Token", m_loungeToken.toUtf8());
    req.setTransferTimeout(5000);

    QNetworkReply* reply = m_nam->post(
        req, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(
        reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
}

void LoungeService::parseBindChunks(const QByteArray& text) {
    const QByteArray stripped = text.trimmed();
    if (stripped.isEmpty()) {
        return;
    }

    QList<QJsonArray> arrays;
    if (stripped.startsWith('[') && stripped.endsWith(']')) {
        const QJsonDocument doc = QJsonDocument::fromJson(stripped);
        if (doc.isArray()) {
            arrays.append(doc.array());
        }
    }

    if (arrays.isEmpty()) {
        int pos = 0;
        while (pos < text.size()) {
            const int nl = text.indexOf('\n', pos);
            if (nl == -1) {
                break;
            }
            bool isNum = false;
            const int len = text.mid(pos, nl - pos).trimmed().toInt(&isNum);
            if (!isNum || len <= 0) {
                pos = nl + 1;
                continue;
            }
            const QByteArray chunk = text.mid(nl + 1, len);
            const QJsonDocument doc = QJsonDocument::fromJson(chunk);
            if (doc.isArray()) {
                arrays.append(doc.array());
            }
            pos = nl + 1 + len;
        }
    }

    for (const QJsonArray& chunk : arrays) {
        if (chunk.size() == 2 && chunk[0].isDouble()
            && (chunk[1].isArray() || chunk[1].isObject())) {
            processEventItem(chunk);
        } else if (!chunk.isEmpty() && chunk[0].isString()) {
            QJsonArray wrapped;
            wrapped.append(0);
            wrapped.append(chunk);
            processEventItem(wrapped);
        } else {
            for (const QJsonValue& val : chunk) {
                if (val.isArray()) {
                    processEventItem(val.toArray());
                }
            }
        }
    }
}

void LoungeService::processEventItem(const QJsonArray& item) {
    if (item.isEmpty()) {
        return;
    }
    if (item[0].isDouble()) {
        m_aid = qMax(m_aid, item[0].toInt());
    }

    QString eventType;
    QJsonObject eventPayload;
    QJsonArray eventData;

    if (item.size() > 1 && item[1].isArray()) {
        eventData = item[1].toArray();
        if (eventData.isEmpty()) {
            return;
        }
        eventType = eventData[0].toString();
        if (eventData.size() > 1 && eventData[1].isObject()) {
            eventPayload = eventData[1].toObject();
        }
    } else if (item.size() > 1 && item[1].isString()) {
        eventType = item[1].toString();
        if (item.size() > 2 && item[2].isObject()) {
            eventPayload = item[2].toObject();
        }
    } else {
        return;
    }

    if (eventType == "c") {
        if (eventData.size() > 1) {
            m_sid = eventData[1].toString();
        }
        if (eventData.size() > 2 && !eventData[2].toString().isEmpty()) {
            m_gsessionid = eventData[2].toString();
        }
        log(QString("Connected to Lounge channel session: %1...")
                .arg(m_sid.left(8)));
    } else if (eventType == "S") {
        if (eventData.size() > 1) {
            m_gsessionid = eventData[1].toString();
        }
        log("Lounge session group ID (gsessionid) set.");
    } else if (eventType == "setPlaylist" || eventType == "updatePlaylist"
               || eventType == "setVideo" || eventType == "setVideoId"
               || eventType == "playVideo" || eventType == "nowPlaying"
               || eventType == "addVideo" || eventType == "insertVideos") {
        QString videoId;
        double startTime = 0.0;
        QString listId;
        extractVideoInfo(eventPayload, videoId, startTime, listId);
        log(QString("Received Command: %1 videoId=%2, startTime=%3")
                .arg(eventType, videoId)
                .arg(startTime));
        if (!videoId.isEmpty()) {
            emit videoReceived(videoId, startTime, listId);
        }
    } else if (eventType == "remoteConnected") {
        const QString name = eventPayload.value("name").toString("Remote "
                                                                 "Device");
        const QString user = eventPayload.value("user").toString();
        log(QString("Remote connected: %1 (%2)").arg(name, user));
        emit remoteConnected(name, user);
    } else if (eventType == "remoteDisconnected") {
        const QString name = eventPayload.value("name").toString("Remote "
                                                                 "Device");
        log(QString("Remote disconnected: %1").arg(name));
        emit remoteDisconnected(name);
    } else if (eventType == "loungeStatus") {
        const QJsonArray devices = eventPayload.value("devices").toArray();
        for (const QJsonValue& val : devices) {
            const QJsonObject dev = val.toObject();
            const QString type = dev.value("type").toString();
            if (type.contains("REMOTE") || type.contains("PHONE")) {
                const QString name = dev.value("name").toString("Mobile "
                                                                "Device");
                const QString user = dev.value("user").toString();
                emit remoteConnected(name, user);
            }
        }
    } else if (eventType == "play") {
        log("Received Command: play");
        emit playRequested();
    } else if (eventType == "pause") {
        log("Received Command: pause");
        emit pauseRequested();
    } else if (eventType == "seekTo") {
        const double
            offset = eventPayload.value("newTime").toVariant().toDouble();
        log(QString("Received Command: seekTo %1s").arg(offset));
        emit seekRequested(offset);
    } else if (eventType == "stop" || eventType == "stopVideo"
               || eventType == "clearPlaylist") {
        log(QString("Received Command: %1").arg(eventType));
        emit stopRequested();
    }
}

void LoungeService::extractVideoInfo(const QJsonObject& payload,
                                     QString& outVideoId,
                                     double& outStartTime,
                                     QString& outListId) const {
    outVideoId = payload.value("videoId").toString();
    if (outVideoId.isEmpty()) {
        outVideoId = payload.value("v").toString();
    }

    if (outVideoId.isEmpty()) {
        const QJsonValue vidsVal = payload.value("videoIds");
        const int idx = payload.value("currentIndex").toVariant().toInt();
        if (vidsVal.isArray()) {
            const QJsonArray arr = vidsVal.toArray();
            if (!arr.isEmpty()) {
                outVideoId = (idx >= 0 && idx < arr.size())
                    ? arr[idx].toString()
                    : arr[0].toString();
            }
        } else if (vidsVal.isString()) {
            const QStringList parts = vidsVal.toString().split(
                ',', Qt::SkipEmptyParts);
            if (!parts.isEmpty()) {
                outVideoId = (idx >= 0 && idx < parts.size())
                    ? parts[idx].trimmed()
                    : parts[0].trimmed();
            }
        }
    }

    if (outVideoId.isEmpty() && payload.value("params").isObject()) {
        const QJsonObject p = payload.value("params").toObject();
        outVideoId = p.value("videoId").toString();
        if (outVideoId.isEmpty()) {
            outVideoId = p.value("v").toString();
        }
    }

    if (outVideoId.isEmpty()) {
        outVideoId = payload.value("encryptedVideoId").toString();
    }
    if (outVideoId.isEmpty()) {
        outVideoId = payload.value("currentVideoId").toString();
    }
    if (outVideoId.isEmpty()) {
        outVideoId = payload.value("id").toString();
    }
    outVideoId = outVideoId.trimmed();

    QVariant timeVar = payload.value("currentTime").toVariant();
    if (!timeVar.isValid() || timeVar.toString().isEmpty()) {
        timeVar = payload.value("newTime").toVariant();
    }
    if (!timeVar.isValid() || timeVar.toString().isEmpty()) {
        timeVar = payload.value("watchTime").toVariant();
    }
    outStartTime = timeVar.toDouble();
    outListId = payload.value("listId").toString();
}
