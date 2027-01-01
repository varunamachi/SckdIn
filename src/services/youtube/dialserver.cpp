#include "dialserver.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr char SSDP_MULTICAST_ADDR[] = "239.255.255.250";
constexpr quint16 SSDP_PORT = 1900;
constexpr char DIAL_ST[] = "urn:dial-multiscreen-org:service:dial:1";
constexpr char DIAL_DEVICE_ST[] = "urn:dial-multiscreen-org:device:dial:1";
} // namespace

QString DialServer::getLocalIp(const QString& targetRemote) {
    QUdpSocket probe;
    probe.connectToHost(QHostAddress(targetRemote), 80);
    if (probe.waitForConnected(200)) {
        const QHostAddress addr = probe.localAddress();
        if (!addr.isNull()
            && addr.protocol() == QAbstractSocket::IPv4Protocol) {
            return addr.toString();
        }
    }
    const auto interfaces = QNetworkInterface::allAddresses();
    for (const QHostAddress& addr : interfaces) {
        if (addr.protocol() == QAbstractSocket::IPv4Protocol
            && !addr.isLoopback()) {
            return addr.toString();
        }
    }
    return "127.0.0.1";
}

DialServer::DialServer(const QString& friendlyName,
                       quint16 port,
                       const QString& customIp,
                       const QString& deviceUuid,
                       const QString& screenId,
                       QObject* parent)
    : QObject(parent)
    , m_friendlyName(friendlyName)
    , m_port(port)
    , m_localIp(customIp.isEmpty() ? getLocalIp() : customIp)
    , m_deviceUuid(deviceUuid.isEmpty()
                       ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                       : deviceUuid)
    , m_screenId(screenId.isEmpty()
                     ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                     : screenId) {
}

DialServer::~DialServer() {
    stop();
}

bool DialServer::start() {
    if (m_running) {
        return true;
    }
    m_running = true;
    initHttp();
    initSsdp();
    emit logMessage(QString("DIAL Server started! Friendly Name: '%1'")
                        .arg(m_friendlyName));
    emit logMessage(QString("Device Description URL: http://%1:%2/dd.xml")
                        .arg(m_localIp)
                        .arg(m_port));
    return true;
}

void DialServer::stop() {
    if (!m_running) {
        return;
    }
    m_running = false;
    sendSsdpByeBye();

    if (m_announceTimer != nullptr) {
        m_announceTimer->stop();
        m_announceTimer->deleteLater();
        m_announceTimer = nullptr;
    }
    if (m_ssdpSocket != nullptr) {
        m_ssdpSocket->close();
        m_ssdpSocket->deleteLater();
        m_ssdpSocket = nullptr;
    }
    if (m_httpServer != nullptr) {
        m_httpServer->close();
        m_httpServer->deleteLater();
        m_httpServer = nullptr;
    }
    for (auto it = m_rxBuffers.begin(); it != m_rxBuffers.end(); ++it) {
        if (it.key() != nullptr) {
            it.key()->close();
            it.key()->deleteLater();
        }
    }
    m_rxBuffers.clear();
    emit logMessage("DIAL Server stopped.");
}

void DialServer::initHttp() {
    m_httpServer = new QTcpServer(this);
    connect(m_httpServer,
            &QTcpServer::newConnection,
            this,
            &DialServer::onNewTcpConnection);

    if (!m_httpServer->listen(QHostAddress::AnyIPv4, m_port)) {
        if (m_httpServer->listen(QHostAddress::AnyIPv4, 0)) {
            m_port = m_httpServer->serverPort();
        } else {
            emit logMessage(QString("Failed to start DIAL HTTP server: %1")
                                .arg(m_httpServer->errorString()));
            return;
        }
    }
}

void DialServer::initSsdp() {
    m_ssdpSocket = new QUdpSocket(this);
    if (!m_ssdpSocket->bind(QHostAddress::AnyIPv4,
                            SSDP_PORT,
                            QUdpSocket::ShareAddress
                                | QUdpSocket::ReuseAddressHint)) {
        emit logMessage(QString("Warning: Could not bind to UDP port %1 (%2).")
                            .arg(SSDP_PORT)
                            .arg(m_ssdpSocket->errorString()));
    } else {
        m_ssdpSocket->setSocketOption(QAbstractSocket::MulticastTtlOption, 4);
        const QHostAddress mcast(SSDP_MULTICAST_ADDR);
        QNetworkInterface targetIface;
        for (const QNetworkInterface& iface :
             QNetworkInterface::allInterfaces()) {
            for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
                if (entry.ip().toString() == m_localIp) {
                    targetIface = iface;
                    break;
                }
            }
            if (targetIface.isValid())
                break;
        }
        if (targetIface.isValid()) {
            m_ssdpSocket->setMulticastInterface(targetIface);
            if (!m_ssdpSocket->joinMulticastGroup(mcast, targetIface)) {
                emit logMessage(QString("Warning: Could not join SSDP "
                                        "multicast group on %1 (%2).")
                                    .arg(targetIface.humanReadableName(),
                                         m_ssdpSocket->errorString()));
            }
        } else if (!m_ssdpSocket->joinMulticastGroup(mcast)) {
            emit logMessage(QString("Warning: Could not join SSDP multicast "
                                    "group (%1).")
                                .arg(m_ssdpSocket->errorString()));
        }
        connect(m_ssdpSocket,
                &QUdpSocket::readyRead,
                this,
                &DialServer::onSsdpReadyRead);
    }

    m_announceTimer = new QTimer(this);
    connect(
        m_announceTimer, &QTimer::timeout, this, &DialServer::sendSsdpAlive);
    m_announceTimer->start(30000);
    QTimer::singleShot(100, this, &DialServer::sendSsdpAlive);
}

void DialServer::onSsdpReadyRead() {
    while ((m_ssdpSocket != nullptr) && m_ssdpSocket->hasPendingDatagrams()) {
        QByteArray datagram;
        datagram.resize(int(m_ssdpSocket->pendingDatagramSize()));
        QHostAddress sender;
        quint16 senderPort = 0;
        m_ssdpSocket->readDatagram(
            datagram.data(), datagram.size(), &sender, &senderPort);

        const QString msg = QString::fromUtf8(datagram);
        if (msg.contains("M-SEARCH", Qt::CaseInsensitive)) {
            const bool matches = msg.contains("ssdp:all", Qt::CaseInsensitive)
                || msg.contains(DIAL_ST, Qt::CaseInsensitive)
                || msg.contains(DIAL_DEVICE_ST, Qt::CaseInsensitive)
                || msg.contains("upnp:rootdevice", Qt::CaseInsensitive);
            if (matches) {
                respondToMsearch(sender, senderPort);
            }
        }
    }
}

void DialServer::respondToMsearch(const QHostAddress& sender,
                                  quint16 senderPort) {
    if (m_ssdpSocket == nullptr) {
        return;
    }
    const QString
        location = QString("http://%1:%2/dd.xml").arg(m_localIp).arg(m_port);
    const QString dateStr = QLocale::c().toString(
        QDateTime::currentDateTimeUtc(), "ddd, dd MMM yyyy HH:mm:ss 'GMT'");
    const QString response = QString("HTTP/1.1 200 OK\r\n"
                                     "CACHE-CONTROL: max-age=1800\r\n"
                                     "DATE: %1\r\n"
                                     "EXT:\r\n"
                                     "LOCATION: %2\r\n"
                                     "OPT: "
                                     "\"http://schemas.upnp.org/upnp/1/0/\"; "
                                     "ns=01\r\n"
                                     "SERVER: Linux/6.x UPnP/1.1 "
                                     "QtCastReceiver/1.0\r\n"
                                     "ST: %3\r\n"
                                     "USN: uuid:%4::%3\r\n"
                                     "WAKEUP: "
                                     "MAC=00:00:00:00:00:00;Timeout=10\r\n"
                                     "\r\n")
                                 .arg(dateStr, location, DIAL_ST, m_deviceUuid);

    m_ssdpSocket->writeDatagram(response.toUtf8(), sender, senderPort);
}

void DialServer::sendSsdpAlive() {
    if (!m_running || (m_ssdpSocket == nullptr)) {
        return;
    }
    const QString
        location = QString("http://%1:%2/dd.xml").arg(m_localIp).arg(m_port);
    const QHostAddress mcast(SSDP_MULTICAST_ADDR);
    const QStringList targets = {
        "upnp:rootdevice", QString("uuid:%1").arg(m_deviceUuid), DIAL_ST};

    for (const QString& nt : targets) {
        const QString usn = nt.startsWith("uuid:")
            ? nt
            : QString("uuid:%1::%2").arg(m_deviceUuid, nt);
        const QString notify = QString("NOTIFY * HTTP/1.1\r\n"
                                       "HOST: %1:%2\r\n"
                                       "CACHE-CONTROL: max-age=1800\r\n"
                                       "LOCATION: %3\r\n"
                                       "NT: %4\r\n"
                                       "NTS: ssdp:alive\r\n"
                                       "SERVER: Linux/6.x UPnP/1.1 "
                                       "QtCastReceiver/1.0\r\n"
                                       "USN: %5\r\n"
                                       "\r\n")
                                   .arg(SSDP_MULTICAST_ADDR)
                                   .arg(SSDP_PORT)
                                   .arg(location, nt, usn);
        m_ssdpSocket->writeDatagram(notify.toUtf8(), mcast, SSDP_PORT);
    }
}

void DialServer::sendSsdpByeBye() {
    if (m_ssdpSocket == nullptr) {
        return;
    }
    const QHostAddress mcast(SSDP_MULTICAST_ADDR);
    const QStringList targets = {"upnp:rootdevice", DIAL_ST};
    for (const QString& nt : targets) {
        const QString usn = QString("uuid:%1::%2").arg(m_deviceUuid, nt);
        const QString notify = QString("NOTIFY * HTTP/1.1\r\n"
                                       "HOST: %1:%2\r\n"
                                       "NT: %3\r\n"
                                       "NTS: ssdp:byebye\r\n"
                                       "USN: %4\r\n"
                                       "\r\n")
                                   .arg(SSDP_MULTICAST_ADDR)
                                   .arg(SSDP_PORT)
                                   .arg(nt, usn);
        m_ssdpSocket->writeDatagram(notify.toUtf8(), mcast, SSDP_PORT);
    }
}

void DialServer::onNewTcpConnection() {
    while ((m_httpServer != nullptr) && m_httpServer->hasPendingConnections()) {
        QTcpSocket* socket = m_httpServer->nextPendingConnection();
        m_rxBuffers.insert(socket, QByteArray());
        connect(
            socket, &QTcpSocket::readyRead, this, &DialServer::onTcpReadyRead);
        connect(socket,
                &QTcpSocket::disconnected,
                this,
                &DialServer::onTcpDisconnected);
    }
}

void DialServer::onTcpDisconnected() {
    auto* socket = qobject_cast<QTcpSocket*>(sender());
    if (socket == nullptr) {
        return;
    }
    m_rxBuffers.remove(socket);
    socket->deleteLater();
}

void DialServer::onTcpReadyRead() {
    auto* socket = qobject_cast<QTcpSocket*>(sender());
    if (socket == nullptr) {
        return;
    }
    QByteArray& buf = m_rxBuffers[socket];
    buf.append(socket->readAll());

    const int headerEnd = buf.indexOf("\r\n\r\n");
    if (headerEnd == -1) {
        return;
    }

    const QByteArray headerBlock = buf.left(headerEnd);
    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        return;
    }

    const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
    if (reqLine.size() < 2) {
        return;
    }
    const QString method = QString::fromUtf8(reqLine[0]).toUpper();
    const QString target = QString::fromUtf8(reqLine[1]);

    int contentLength = 0;
    bool isChunked = false;
    bool expectContinue = false;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines[i].trimmed();
        const int colon = line.indexOf(':');
        if (colon > 0) {
            const QByteArray key = line.left(colon).trimmed().toLower();
            const QByteArray val = line.mid(colon + 1).trimmed();
            if (key == "content-length") {
                contentLength = val.toInt();
            } else if (key == "transfer-encoding"
                       && val.toLower().contains("chunked")) {
                isChunked = true;
            } else if (key == "expect"
                       && val.toLower().contains("100-continue")) {
                expectContinue = true;
            }
        }
    }

    QByteArray body;
    int totalNeeded = headerEnd + 4 + contentLength;
    if (expectContinue && buf.size() < totalNeeded) {
        socket->write("HTTP/1.1 100 Continue\r\n\r\n");
        socket->flush();
    }
    if (isChunked) {
        int pos = headerEnd + 4;
        bool done = false;
        while (pos < buf.size()) {
            const int crlf = buf.indexOf("\r\n", pos);
            if (crlf == -1)
                return;
            bool ok = false;
            const int chunkSize = buf.mid(pos, crlf - pos)
                                      .trimmed()
                                      .split(';')
                                      .first()
                                      .toInt(&ok, 16);
            if (!ok)
                break;
            pos = crlf + 2;
            if (chunkSize == 0) {
                if (buf.size() < pos + 2)
                    return;
                totalNeeded = pos + 2;
                done = true;
                break;
            }
            if (buf.size() < pos + chunkSize + 2)
                return;
            body.append(buf.mid(pos, chunkSize));
            pos += chunkSize + 2;
        }
        if (!done)
            return;
    } else {
        if (buf.size() < totalNeeded) {
            return;
        }
        body = buf.mid(headerEnd + 4, contentLength);
    }
    buf.remove(0, totalNeeded);

    handleHttpRequest(socket, method, target, body);
}

void DialServer::handleHttpRequest(QTcpSocket* socket,
                                   const QString& method,
                                   const QString& target,
                                   const QByteArray& body) {
    const QUrl url(target);
    QString path = url.path();
    while (path.size() > 1 && path.endsWith('/')) {
        path.chop(1);
    }

    if (method == "OPTIONS") {
        sendHttpResponse(socket, 204, "No Content", QByteArray(), "text/plain");
        return;
    }

    if (method == "GET") {
        if (path == "/dd.xml" || path == "/ssdp/device-desc.xml") {
            emit logMessage(QString("[DIAL] GET %1").arg(path));
            const QString appUrl = QString("http://%1:%2/apps/")
                                       .arg(m_localIp)
                                       .arg(m_port);
            const QString xml = QString("<?xml version=\"1.0\" "
                                        "encoding=\"utf-8\"?>\n"
                                        "<root "
                                        "xmlns=\"urn:schemas-upnp-org:device-1-"
                                        "0\">\n"
                                        "  "
                                        "<specVersion><major>1</"
                                        "major><minor>0</minor></specVersion>\n"
                                        "  <device>\n"
                                        "    "
                                        "<deviceType>urn:schemas-upnp-org:"
                                        "device:tvdevice:1</deviceType>\n"
                                        "    <friendlyName>%1</friendlyName>\n"
                                        "    <manufacturer>Google Antigravity "
                                        "&amp; Qt</manufacturer>\n"
                                        "    <modelName>Qt YouTube Cast "
                                        "Receiver</modelName>\n"
                                        "    <modelNumber>1.0</modelNumber>\n"
                                        "    <UDN>uuid:%2</UDN>\n"
                                        "    <serviceList>\n"
                                        "      <service>\n"
                                        "        "
                                        "<serviceType>urn:dial-multiscreen-org:"
                                        "service:dial:1</serviceType>\n"
                                        "        "
                                        "<serviceId>urn:dial-multiscreen-org:"
                                        "serviceId:dial</serviceId>\n"
                                        "        "
                                        "<controlURL>/apps</controlURL>\n"
                                        "        <eventSubURL></eventSubURL>\n"
                                        "        <SCPDURL></SCPDURL>\n"
                                        "      </service>\n"
                                        "    </serviceList>\n"
                                        "  </device>\n"
                                        "</root>")
                                    .arg(m_friendlyName.toHtmlEscaped(),
                                         m_deviceUuid);
            sendHttpResponse(socket,
                             200,
                             "OK",
                             xml.toUtf8(),
                             "application/xml; charset=utf-8",
                             {{"Application-URL", appUrl}});
            return;
        }

        if (path == "/apps/YouTube" || path == "/apps/YouTube/run") {
            emit logMessage(
                QString("[DIAL] GET %1 (screenId=%2)").arg(path, m_screenId));
            const QString xml = QString("<?xml version=\"1.0\" "
                                        "encoding=\"UTF-8\"?>\n"
                                        "<service "
                                        "xmlns=\"urn:dial-multiscreen-org:"
                                        "schemas:dial\" dialVer=\"2.2.1\">\n"
                                        "  <name>YouTube</name>\n"
                                        "  <options allowStop=\"true\"/>\n"
                                        "  <state>running</state>\n"
                                        "  <link rel=\"run\" href=\"run\"/>\n"
                                        "  <additionalData>\n"
                                        "    <screenId>%1</screenId>\n"
                                        "    <deviceId>%2</deviceId>\n"
                                        "    <theme>cl</theme>\n"
                                        "  </additionalData>\n"
                                        "</service>")
                                    .arg(m_screenId.toHtmlEscaped(),
                                         m_deviceUuid.toHtmlEscaped());
            sendHttpResponse(socket,
                             200,
                             "OK",
                             xml.toUtf8(),
                             "application/xml; charset=utf-8");
            return;
        }

        if (path == "/player.html" || path == "/web/player.html"
            || path == "/") {
            sendHttpResponse(socket,
                             200,
                             "OK",
                             "SckdIn DIAL receiver (native libmpv playback)",
                             "text/plain; charset=utf-8");
            return;
        }
    } else if (method == "POST"
               && (path == "/apps/YouTube" || path == "/apps/YouTube/run")) {
        const QVariantMap params = parseRequestParams(url.query(), body);
        const QString paramsStr = QString::fromUtf8(
            QJsonDocument::fromVariant(params).toJson(QJsonDocument::Compact));
        emit logMessage(QString("[DIAL] Received Launch POST %1 params=%2")
                            .arg(path, paramsStr));
        emit castRequested(params);
        const QString runUrl = QString("http://%1:%2/apps/YouTube/run")
                                   .arg(m_localIp)
                                   .arg(m_port);
        sendHttpResponse(socket,
                         201,
                         "Created",
                         "Created",
                         "text/plain",
                         {{"Location", runUrl}});
        return;
    } else if (method == "DELETE"
               && (path == "/apps/YouTube" || path == "/apps/YouTube/run")) {
        emit stopRequested();
        sendHttpResponse(socket, 200, "OK", "Stopped", "text/plain");
        return;
    }

    sendHttpResponse(socket, 404, "Not Found", "Not Found", "text/plain");
}

void DialServer::sendHttpResponse(
    QTcpSocket* socket,
    int statusCode,
    const QString& statusText,
    const QByteArray& body,
    const QString& contentType,
    const QList<QPair<QString, QString>>& extraHeaders) {
    QByteArray resp;
    resp.append(
        QString("HTTP/1.1 %1 %2\r\n").arg(statusCode).arg(statusText).toUtf8());
    resp.append("Server: QtCastReceiver/1.0\r\n");
    resp.append("Access-Control-Allow-Origin: *\r\n");
    resp.append("Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n");
    resp.append("Access-Control-Allow-Headers: Content-Type, Authorization, "
                "X-Requested-With\r\n");
    resp.append("Access-Control-Expose-Headers: Application-URL, Location\r\n");
    if (!contentType.isEmpty()) {
        resp.append(QString("Content-Type: %1\r\n").arg(contentType).toUtf8());
    }
    for (const auto& hdr : extraHeaders) {
        resp.append(QString("%1: %2\r\n").arg(hdr.first, hdr.second).toUtf8());
    }
    resp.append(QString("Content-Length: %1\r\n").arg(body.size()).toUtf8());
    resp.append("Connection: close\r\n\r\n");
    resp.append(body);

    socket->write(resp);
    socket->flush();
    socket->disconnectFromHost();
}

QVariantMap DialServer::parseRequestParams(const QString& query,
                                           const QByteArray& body) const {
    QVariantMap out;
    if (!query.isEmpty()) {
        const QUrlQuery uq(query);
        for (const auto& pair : uq.queryItems(QUrl::FullyDecoded)) {
            out.insert(pair.first, pair.second);
        }
    }

    const QByteArray trimmed = body.trimmed();
    if (!trimmed.isEmpty()) {
        bool parsedJson = false;
        if (trimmed.startsWith('{') && trimmed.endsWith('}')) {
            const QJsonDocument doc = QJsonDocument::fromJson(trimmed);
            if (doc.isObject()) {
                const QVariantMap objMap = doc.object().toVariantMap();
                for (auto it = objMap.constBegin(); it != objMap.constEnd();
                     ++it) {
                    out.insert(it.key(), it.value());
                }
                parsedJson = true;
            }
        }
        if (!parsedJson) {
            const QUrlQuery bq(QString::fromUtf8(trimmed));
            for (const auto& pair : bq.queryItems(QUrl::FullyDecoded)) {
                out.insert(pair.first, pair.second);
            }
        }
    }
    return out;
}

QString DialServer::resolvePlayerHtmlPath() const {
    const QStringList candidates = {
        QDir(QCoreApplication::applicationDirPath())
            .filePath("web/player.html"),
        QDir::current().filePath("web/player.html"),
#ifdef SCKDIN_SOURCE_DIR
        QDir(QStringLiteral(SCKDIN_SOURCE_DIR)).filePath("web/player.html"),
#endif
    };
    for (const QString& path : candidates) {
        if (QFile::exists(path)) {
            return path;
        }
    }
    return candidates.last();
}
