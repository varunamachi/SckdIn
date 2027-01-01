#include "chromecastservice.h"
#include "casthttpserver.h"
#include "debuglog.h"

#include "../services/audioaddict/audioaddictservice.h"
#include "../services/localaudio/localaudioservice.h"
#include "../services/podcasts/podcastservice.h"
#include "../services/radio/internetradioservice.h"
#include "../services/youtube/playercontroller.h"

#include <QAbstractSocket>
#include <QDataStream>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <memory>

namespace {
constexpr const char* kDefaultMediaReceiverAppId = "CC1AD845";
constexpr const char* kSenderId = "sender-0";
constexpr const char* kReceiverId = "receiver-0";
constexpr const char* kNsConnection = "urn:x-cast:com.google.cast.tp."
                                      "connection";
constexpr const char* kNsHeartbeat = "urn:x-cast:com.google.cast.tp.heartbeat";
constexpr const char* kNsReceiver = "urn:x-cast:com.google.cast.receiver";
constexpr const char* kNsMedia = "urn:x-cast:com.google.cast.media";

void writeVarint(QByteArray& out, quint64 v) {
    while (v >= 0x80) {
        out.append(static_cast<char>((v & 0x7F) | 0x80));
        v >>= 7;
    }
    out.append(static_cast<char>(v));
}

bool readVarint(const QByteArray& in, int& pos, quint64& out) {
    out = 0;
    int shift = 0;
    while (pos < in.size()) {
        const unsigned char b = static_cast<unsigned char>(in.at(pos++));
        out |= static_cast<quint64>(b & 0x7F) << shift;
        if ((b & 0x80) == 0)
            return true;
        shift += 7;
        if (shift > 63)
            return false;
    }
    return false;
}

void writePbVarintField(QByteArray& out, int fieldNum, quint64 val) {
    writeVarint(out, static_cast<quint64>((fieldNum << 3) | 0));
    writeVarint(out, val);
}

void writePbStringField(QByteArray& out, int fieldNum, const QByteArray& utf8) {
    writeVarint(out, static_cast<quint64>((fieldNum << 3) | 2));
    writeVarint(out, static_cast<quint64>(utf8.size()));
    out.append(utf8);
}

quint16 readU16BE(const QByteArray& b, int pos) {
    if (pos + 2 > b.size())
        return 0;
    return static_cast<quint16>((static_cast<unsigned char>(b[pos]) << 8)
                                | static_cast<unsigned char>(b[pos + 1]));
}

quint32 readU32BE(const QByteArray& b, int pos) {
    if (pos + 4 > b.size())
        return 0;
    return (static_cast<quint32>(static_cast<unsigned char>(b[pos])) << 24)
        | (static_cast<quint32>(static_cast<unsigned char>(b[pos + 1])) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(b[pos + 2])) << 8)
        | static_cast<quint32>(static_cast<unsigned char>(b[pos + 3]));
}
} // namespace

ChromecastService::ChromecastService(QObject* parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_mdnsTimer(new QTimer(this))
    , m_heartbeatTimer(new QTimer(this))
    , m_statusPollTimer(new QTimer(this))
    , m_eqReloadTimer(new QTimer(this))
    , m_httpServer(new CastHttpServer(m_nam, this)) {
    connect(m_httpServer,
            &CastHttpServer::statusError,
            this,
            &ChromecastService::setStatus);
    m_mdnsTimer->setSingleShot(true);
    connect(m_mdnsTimer, &QTimer::timeout, this, [this]() {
        m_discovering = false;
        emit discoveringChanged(false);
    });

    m_heartbeatTimer->setInterval(5000);
    connect(m_heartbeatTimer,
            &QTimer::timeout,
            this,
            &ChromecastService::onHeartbeatTick);

    m_statusPollTimer->setInterval(1000);
    connect(m_statusPollTimer, &QTimer::timeout, this, [this]() {
        if (m_connected && !m_transportId.isEmpty() && m_mediaSessionId > 0) {
            sendCastMessage(m_transportId,
                            QString::fromLatin1(kNsMedia),
                            QStringLiteral("{\"type\":\"GET_STATUS\","
                                           "\"mediaSessionId\":%1,"
                                           "\"requestId\":%2}")
                                .arg(m_mediaSessionId)
                                .arg(m_requestId++));
        }
    });

    m_eqReloadTimer->setSingleShot(true);
    m_eqReloadTimer->setInterval(350);
    connect(m_eqReloadTimer, &QTimer::timeout, this, [this]() {
        if (!m_connected || !m_pendingMedia.valid || m_transportId.isEmpty())
            return;
        const bool isProxiedOrLocal = m_pendingMedia.url.contains(
                                          QStringLiteral("/media/"))
            || m_pendingMedia.url.contains(QStringLiteral("/proxy/"));
        if (!isProxiedOrLocal)
            return;
        // Cache-bust URL so Chromecast reconnects and picks up the new FFmpeg
        // EQ filter
        QUrl u(m_pendingMedia.url);
        u.setQuery(QStringLiteral("eq=%1").arg(++m_eqReloadSeq));
        m_pendingMedia.url = u.toString();
        m_pendingMedia.startTime = m_pendingMedia.isLive
            ? 0.0
            : qMax(0.0, m_currentTime);
        sendLoadPendingMedia();
    });
}

ChromecastService::~ChromecastService() {
    disconnectFromDevice();
    if (m_httpServer != nullptr) {
        m_httpServer->stop();
    }
}

void ChromecastService::setExtraServices(PodcastService* pod,
                                         InternetRadioService* radio) {
    m_podcasts = pod;
    m_radio = radio;

    if (m_podcasts != nullptr) {
        connect(m_podcasts, &PodcastService::playbackStarted, this, [this]() {
            if (!m_connected || !m_podcasts)
                return;
            const QString url = m_podcasts->currentAudioUrl();
            const QString key = QStringLiteral("pod:") + url;
            if (url.isEmpty() || key == m_lastCastKey)
                return;
            if (!ensureHttpServer())
                return;
            m_lastCastKey = key;
            m_castingYouTube = false;
            emit connectionChanged();
            const QString token = QUuid::createUuid().toString(QUuid::Id128);
            m_httpServer->setProxyUpstream(
                token, url, QStringLiteral("audio/mpeg"));
            const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
            const QString proxyUrl = QString("http://%1:%2/proxy/%3")
                                         .arg(ip)
                                         .arg(m_httpServer->serverPort())
                                         .arg(token);
            const double startPos = qMax(0.0, m_podcasts->position());
            m_currentTime = startPos;
            castStreamUrl(proxyUrl,
                          QStringLiteral("audio/mpeg"),
                          m_podcasts->currentEpisodeTitle(),
                          m_podcasts->currentFeedTitle(),
                          QStringLiteral("Podcasts"),
                          m_podcasts->currentEpisodeArt(),
                          false,
                          startPos);
            m_podcasts->pausePlayback();
        });
    }

    if (m_radio != nullptr) {
        connect(
            m_radio, &InternetRadioService::playbackStarted, this, [this]() {
                if (!m_connected || !m_radio)
                    return;
                const QString url = m_radio->currentStreamUrl();
                const QString key = QStringLiteral("radio:") + url;
                if (url.isEmpty() || key == m_lastCastKey)
                    return;
                if (!ensureHttpServer())
                    return;
                m_lastCastKey = key;
                m_castingYouTube = false;
                emit connectionChanged();
                const QString token = QUuid::createUuid().toString(
                    QUuid::Id128);
                m_httpServer->setProxyUpstream(
                    token, url, QStringLiteral("audio/mpeg"));
                const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
                const QString proxyUrl = QString("http://%1:%2/proxy/%3")
                                             .arg(ip)
                                             .arg(m_httpServer->serverPort())
                                             .arg(token);
                castStreamUrl(proxyUrl,
                              QStringLiteral("audio/mpeg"),
                              m_radio->currentTrackTitle().isEmpty()
                                  ? m_radio->currentStationName()
                                  : m_radio->currentTrackTitle(),
                              m_radio->currentStationName(),
                              QStringLiteral("SomaFM"),
                              m_radio->currentStationArt(),
                              true);
                m_radio->pausePlayback();
            });
    }
}

void ChromecastService::setServices(AudioAddictService* aa,
                                    LocalAudioService* la,
                                    PlayerController* yt) {
    m_audioAddict = aa;
    m_localAudio = la;
    m_youtube = yt;

    if (m_localAudio != nullptr) {
        connect(
            m_localAudio, &LocalAudioService::playbackStarted, this, [this]() {
                if (!m_connected)
                    return;
                const QString fp = m_localAudio->currentTrackPath();
                if (fp.isEmpty() || fp == m_lastCastKey)
                    return;
                m_lastCastKey = fp;
                m_castingYouTube = false;
                emit connectionChanged();
                QString artPath;
                const QString artUrl = m_localAudio->currentTrackArtUrl();
                if (artUrl.startsWith(QStringLiteral("file://")))
                    artPath = QUrl(artUrl).toLocalFile();
                const double startPos = qMax(0.0, m_localAudio->currentTime());
                m_currentTime = startPos;
                castLocalFile(fp,
                              m_localAudio->currentTrackTitle(),
                              m_localAudio->currentTrackArtist(),
                              m_localAudio->currentTrackAlbum(),
                              artPath,
                              startPos);
                m_localAudio->pausePlayback();
                QTimer::singleShot(150, this, [this]() {
                    if (m_connected && m_localAudio
                        && m_localAudio->isPlaying()) {
                        m_localAudio->pausePlayback();
                    }
                });
            });
    }

    if (m_audioAddict != nullptr) {
        auto castAaChannel = [this]() {
            if (!m_connected || !m_audioAddict)
                return;
            const QString chKey = m_audioAddict->currentChannelKey();
            const QString key = QStringLiteral("aa:") + chKey;
            if (chKey.isEmpty() || key == m_lastCastKey)
                return;
            const QString prevUrl = m_httpServer
                ? m_httpServer->proxyUpstreamUrl()
                : QString();
            auto tryCast = std::make_shared<std::function<void(int)>>();
            *tryCast = [this, key, prevUrl, tryCast](int attempt) {
                if (!m_connected || !m_audioAddict)
                    return;
                const QString streamUrl = m_audioAddict->currentStreamUrl();
                if ((streamUrl.isEmpty() || streamUrl == prevUrl)
                    && attempt < 6) {
                    QTimer::singleShot(300, this, [tryCast, attempt]() {
                        (*tryCast)(attempt + 1);
                    });
                    return;
                }
                if (streamUrl.isEmpty() || !ensureHttpServer())
                    return;
                m_lastCastKey = key;
                m_castingYouTube = false;
                emit connectionChanged();
                const QString token = QUuid::createUuid().toString(
                    QUuid::Id128);
                m_httpServer->setProxyUpstream(
                    token, streamUrl, QStringLiteral("audio/mpeg"));
                const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
                const QString proxyUrl = QString("http://%1:%2/proxy/%3")
                                             .arg(ip)
                                             .arg(m_httpServer->serverPort())
                                             .arg(token);
                castStreamUrl(proxyUrl,
                              QStringLiteral("audio/mpeg"),
                              m_audioAddict->currentTrackTitle().isEmpty()
                                  ? m_audioAddict->currentChannelName()
                                  : m_audioAddict->currentTrackTitle(),
                              m_audioAddict->currentTrackArtist().isEmpty()
                                  ? m_audioAddict->currentChannelNetworkName()
                                  : m_audioAddict->currentTrackArtist(),
                              m_audioAddict->currentChannelName(),
                              m_audioAddict->currentChannelArt(),
                              true);
                m_audioAddict->pausePlayback();
                QTimer::singleShot(150, this, [this]() {
                    if (m_connected && m_audioAddict
                        && m_audioAddict->isPlaying()) {
                        m_audioAddict->pausePlayback();
                    }
                });
            };
            (*tryCast)(0);
        };
        connect(m_audioAddict,
                &AudioAddictService::playbackStarted,
                this,
                castAaChannel);
        connect(m_audioAddict,
                &AudioAddictService::currentChannelChanged,
                this,
                castAaChannel);
    }

    if (m_youtube != nullptr) {
        connect(m_youtube,
                &PlayerController::videoIdChanged,
                this,
                [this](const QString& vid) {
                    if (!m_connected || !m_youtube || !m_youtube->isCasting()
                        || vid.isEmpty())
                        return;
                    const QString key = QStringLiteral("yt:") + vid;
                    if (key == m_lastCastKey)
                        return;
                    m_lastCastKey = key;
                    castYouTubeAudio(vid,
                                     m_youtube->videoTitle(),
                                     QStringLiteral("https://i.ytimg.com/vi/%1/"
                                                    "hqdefault.jpg")
                                         .arg(vid));
                });
        connect(m_youtube,
                &PlayerController::isPlayingChanged,
                this,
                [this](bool playing) {
                    // Keep local YouTube video paused while casting its audio
                    // to Chromecast
                    if (m_connected && m_castingYouTube && playing
                        && m_youtube) {
                        QTimer::singleShot(0, this, [this]() {
                            if (m_connected && m_castingYouTube && m_youtube
                                && m_youtube->isPlaying()) {
                                m_youtube->pause();
                            }
                        });
                    }
                });
    }
}

void ChromecastService::setEqualizerFilter(const QString& filterString) {
    const QString next = filterString.trimmed();
    if (m_equalizerFilter == next)
        return;
    m_equalizerFilter = next;
    if (m_httpServer != nullptr) {
        m_httpServer->setEqualizerFilter(next);
    }
    if (m_connected && m_pendingMedia.valid && !m_transportId.isEmpty()
        && (m_eqReloadTimer != nullptr)) {
        m_eqReloadTimer->start();
    }
}

void ChromecastService::setStatus(const QString& msg) {
    if (m_statusText != msg) {
        m_statusText = msg;
        emit statusChanged(m_statusText);
    }
}

QByteArray ChromecastService::encodeCastMessage(const QString& sourceId,
                                                const QString& destinationId,
                                                const QString& ns,
                                                const QString& payloadUtf8) {
    QByteArray pb;
    writePbVarintField(pb, 1, 0); // protocol_version = CASTV2_1_0
    writePbStringField(pb, 2, sourceId.toUtf8());
    writePbStringField(pb, 3, destinationId.toUtf8());
    writePbStringField(pb, 4, ns.toUtf8());
    writePbVarintField(pb, 5, 0); // payload_type = STRING
    writePbStringField(pb, 6, payloadUtf8.toUtf8());

    QByteArray frame;
    frame.reserve(4 + pb.size());
    const quint32 len = static_cast<quint32>(pb.size());
    frame.append(static_cast<char>((len >> 24) & 0xFF));
    frame.append(static_cast<char>((len >> 16) & 0xFF));
    frame.append(static_cast<char>((len >> 8) & 0xFF));
    frame.append(static_cast<char>(len & 0xFF));
    frame.append(pb);
    return frame;
}

bool ChromecastService::decodeCastMessage(const QByteArray& data,
                                          QString& outSource,
                                          QString& outDest,
                                          QString& outNs,
                                          QString& outPayload) {
    int pos = 0;
    while (pos < data.size()) {
        quint64 tag = 0;
        if (!readVarint(data, pos, tag))
            return false;
        const int field = static_cast<int>(tag >> 3);
        const int wire = static_cast<int>(tag & 0x07);
        if (wire == 0) {
            quint64 v = 0;
            if (!readVarint(data, pos, v))
                return false;
        } else if (wire == 2) {
            quint64 len = 0;
            if (!readVarint(data, pos, len))
                return false;
            if (pos + static_cast<int>(len) > data.size())
                return false;
            const QByteArray bytes = data.mid(pos, static_cast<int>(len));
            pos += static_cast<int>(len);
            if (field == 2)
                outSource = QString::fromUtf8(bytes);
            else if (field == 3)
                outDest = QString::fromUtf8(bytes);
            else if (field == 4)
                outNs = QString::fromUtf8(bytes);
            else if (field == 6)
                outPayload = QString::fromUtf8(bytes);
        } else if (wire == 5) {
            pos += 4;
        } else if (wire == 1) {
            pos += 8;
        } else {
            return false;
        }
    }
    return true;
}

QByteArray ChromecastService::buildMdnsPtrQuery(const QString& serviceName) {
    QByteArray pkt;
    // Header: ID=0, Flags=0, QDCOUNT=1, AN/NS/AR=0
    pkt.append(
        QByteArray("\x00\x00\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00", 12));
    for (const QString& label :
         serviceName.split(QLatin1Char('.'), Qt::SkipEmptyParts)) {
        const QByteArray lb = label.toUtf8();
        pkt.append(static_cast<char>(lb.size()));
        pkt.append(lb);
    }
    pkt.append('\x00');
    pkt.append(
        QByteArray("\x00\x0c\x00\x01", 4)); // QTYPE=PTR(12), QCLASS=IN(1)
    return pkt;
}

QString ChromecastService::readDnsName(const QByteArray& pkt,
                                       int& offset,
                                       int depth) {
    if (depth > 8 || offset >= pkt.size())
        return {};
    QStringList labels;
    while (offset < pkt.size()) {
        const unsigned char len = static_cast<unsigned char>(pkt[offset]);
        if (len == 0) {
            ++offset;
            break;
        }
        if ((len & 0xC0) == 0xC0) {
            if (offset + 1 >= pkt.size())
                break;
            int ptr = ((len & 0x3F) << 8)
                | static_cast<unsigned char>(pkt[offset + 1]);
            offset += 2;
            const QString tail = readDnsName(pkt, ptr, depth + 1);
            if (!tail.isEmpty())
                labels.append(tail);
            break;
        }
        ++offset;
        if (offset + len > pkt.size())
            break;
        labels.append(QString::fromUtf8(pkt.mid(offset, len)));
        offset += len;
    }
    return labels.join(QLatin1Char('.'));
}

void ChromecastService::upsertDevice(const QString& host,
                                     int port,
                                     const QString& name,
                                     const QString& model) {
    const QString h = host.trimmed();
    if (h.isEmpty())
        return;
    const int p = (port > 0) ? port : 8009;
    const QString label = name.trimmed().isEmpty() ? h : name.trimmed();

    for (int i = 0; i < m_devices.size(); ++i) {
        QVariantMap d = m_devices[i].toMap();
        if (d.value(QStringLiteral("host")).toString() == h) {
            d["port"] = p;
            if (!name.trimmed().isEmpty())
                d["name"] = label;
            if (!model.trimmed().isEmpty())
                d["model"] = model.trimmed();
            m_devices[i] = d;
            emit devicesChanged();
            return;
        }
    }
    m_devices.append(QVariantMap{
        {"host", h},
        {"port", p},
        {"name", label},
        {"model", model.trimmed()},
    });
    emit devicesChanged();
}

void ChromecastService::discoverDevices() {
    if (m_mdnsSocket == nullptr) {
        m_mdnsSocket = new QUdpSocket(this);
        m_mdnsSocket->bind(QHostAddress::AnyIPv4,
                           0,
                           QUdpSocket::ShareAddress
                               | QUdpSocket::ReuseAddressHint);
        m_mdnsSocket->joinMulticastGroup(QHostAddress(QStringLiteral("224.0.0."
                                                                     "251")));
        connect(m_mdnsSocket,
                &QUdpSocket::readyRead,
                this,
                &ChromecastService::onMdnsReadyRead);
    }

    m_discovering = true;
    emit discoveringChanged(true);
    setStatus(QStringLiteral("Scanning LAN for Chromecast devices..."));

    const QByteArray query = buildMdnsPtrQuery(QStringLiteral("_googlecast._"
                                                              "tcp.local"));
    m_mdnsSocket->writeDatagram(
        query, QHostAddress(QStringLiteral("224.0.0.251")), 5353);
    QTimer::singleShot(600, this, [this, query]() {
        if (m_mdnsSocket && m_discovering) {
            m_mdnsSocket->writeDatagram(
                query, QHostAddress(QStringLiteral("224.0.0.251")), 5353);
        }
    });
    m_mdnsTimer->start(4500);
}

void ChromecastService::onMdnsReadyRead() {
    while ((m_mdnsSocket != nullptr) && m_mdnsSocket->hasPendingDatagrams()) {
        QByteArray pkt;
        pkt.resize(static_cast<int>(m_mdnsSocket->pendingDatagramSize()));
        QHostAddress sender;
        m_mdnsSocket->readDatagram(pkt.data(), pkt.size(), &sender);
        if (pkt.size() < 12)
            continue;

        const int qdCount = readU16BE(pkt, 4);
        const int anCount = readU16BE(pkt, 6);
        const int nsCount = readU16BE(pkt, 8);
        const int arCount = readU16BE(pkt, 10);
        int pos = 12;

        for (int i = 0; i < qdCount; ++i) {
            readDnsName(pkt, pos);
            pos += 4;
        }

        QString fn;
        QString md;
        QString ip = sender.toString();
        int port = 8009;
        bool isCast = false;

        const int totalRecs = anCount + nsCount + arCount;
        for (int i = 0; i < totalRecs && pos + 10 <= pkt.size(); ++i) {
            const QString recName = readDnsName(pkt, pos);
            if (pos + 10 > pkt.size())
                break;
            const quint16 rtype = readU16BE(pkt, pos);
            pos += 4; // type + class
            pos += 4; // ttl
            const quint16 rdlen = readU16BE(pkt, pos);
            pos += 2;
            const int rdataEnd = pos + rdlen;
            if (rdataEnd > pkt.size())
                break;

            if (recName.contains(QStringLiteral("_googlecast._tcp"),
                                 Qt::CaseInsensitive)) {
                isCast = true;
            }
            if (rtype == 1 && rdlen == 4) { // A record
                ip = QString("%1.%2.%3.%4")
                         .arg(static_cast<unsigned char>(pkt[pos]))
                         .arg(static_cast<unsigned char>(pkt[pos + 1]))
                         .arg(static_cast<unsigned char>(pkt[pos + 2]))
                         .arg(static_cast<unsigned char>(pkt[pos + 3]));
            } else if (rtype == 33 && rdlen >= 6) { // SRV
                port = readU16BE(pkt, pos + 4);
            } else if (rtype == 16) { // TXT
                int tp = pos;
                while (tp < rdataEnd) {
                    const int slen = static_cast<unsigned char>(pkt[tp++]);
                    if (tp + slen > rdataEnd)
                        break;
                    const QString kv = QString::fromUtf8(pkt.mid(tp, slen));
                    tp += slen;
                    if (kv.startsWith(QStringLiteral("fn="))) {
                        fn = kv.mid(3);
                        isCast = true;
                    } else if (kv.startsWith(QStringLiteral("md="))) {
                        md = kv.mid(3);
                    }
                }
            }
            pos = rdataEnd;
        }

        if (isCast && !ip.isEmpty()) {
            upsertDevice(ip, port, fn, md);
        }
    }
}

void ChromecastService::addManualDevice(const QString& host,
                                        const QString& name,
                                        int port) {
    const QString h = host.trimmed();
    if (h.isEmpty())
        return;
    upsertDevice(h,
                 port > 0 ? port : 8009,
                 name.trimmed().isEmpty() ? h : name.trimmed(),
                 QStringLiteral("Manual"));
    setStatus(QString("Added Chromecast device %1.").arg(h));
}

QString ChromecastService::bestLocalIpForTarget(
    const QString& targetHost) const {
    const QString targetPrefix = targetHost.section(QLatin1Char('.'), 0, 2);
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp)
            || (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            const QString ip = entry.ip().toString();
            if (!targetPrefix.isEmpty()
                && ip.startsWith(targetPrefix + QLatin1Char('.'))) {
                return ip;
            }
        }
    }
    return m_localIp.isEmpty() ? QStringLiteral("127.0.0.1") : m_localIp;
}

bool ChromecastService::ensureHttpServer() {
    return (m_httpServer != nullptr) && m_httpServer->ensureRunning();
}

void ChromecastService::connectAndCastCurrent(const QString& host,
                                              int port,
                                              const QString& name) {
    const QString h = host.trimmed();
    if (h.isEmpty())
        return;

    disconnectFromDevice();
    m_connectedDeviceHost = h;
    m_connectedDevicePort = (port > 0) ? port : 8009;
    m_connectedDeviceName = name.trimmed().isEmpty() ? h : name.trimmed();
    m_connecting = true;
    m_connected = false;
    SCKD_LOG_INFO() << "[Chromecast] Connecting to" << m_connectedDeviceName
                    << "(" << m_connectedDeviceHost << ":"
                    << m_connectedDevicePort << ")";
    m_recvBuf.clear();
    m_transportId.clear();
    m_mediaSessionId = 0;
    emit connectionChanged();
    setStatus(QString("Connecting to %1...").arg(m_connectedDeviceName));

    m_ssl = new QSslSocket(this);
    m_ssl->setPeerVerifyMode(QSslSocket::VerifyNone);
    connect(m_ssl,
            &QSslSocket::encrypted,
            this,
            &ChromecastService::onSslConnected);
    connect(m_ssl,
            &QSslSocket::disconnected,
            this,
            &ChromecastService::onSslDisconnected);
    connect(m_ssl,
            &QSslSocket::readyRead,
            this,
            &ChromecastService::onSslReadyRead);
    connect(m_ssl,
            &QAbstractSocket::errorOccurred,
            this,
            [this](QAbstractSocket::SocketError) {
                if (m_ssl) {
                    setStatus(
                        QString("Cast error: %1").arg(m_ssl->errorString()));
                }
            });
    m_ssl->connectToHostEncrypted(m_connectedDeviceHost,
                                  static_cast<quint16>(m_connectedDevicePort));
}

void ChromecastService::disconnectFromDevice() {
    if (!m_connectedDeviceHost.isEmpty() || m_connected || m_connecting) {
        SCKD_LOG_INFO() << "[Chromecast] Disconnecting from"
                        << m_connectedDeviceName;
    }
    const bool resumeYt = m_castingYouTube && (m_youtube != nullptr)
        && m_youtube->isCasting();
    const double resumePos = m_currentTime;
    m_heartbeatTimer->stop();
    m_statusPollTimer->stop();
    if (m_ssl != nullptr) {
        if (m_ssl->state() == QAbstractSocket::ConnectedState) {
            if (!m_transportId.isEmpty() && m_mediaSessionId > 0) {
                sendCastMessage(m_transportId,
                                QString::fromLatin1(kNsMedia),
                                QStringLiteral("{\"type\":\"STOP\","
                                               "\"mediaSessionId\":%1,"
                                               "\"requestId\":%2}")
                                    .arg(m_mediaSessionId)
                                    .arg(m_requestId++));
            }
            sendCastMessage(QString::fromLatin1(kReceiverId),
                            QString::fromLatin1(kNsConnection),
                            QStringLiteral("{\"type\":\"CLOSE\"}"));
            m_ssl->flush();
        }
        m_ssl->disconnect(this);
        m_ssl->abort();
        m_ssl->deleteLater();
        m_ssl = nullptr;
    }
    if (m_ytdlpProc != nullptr) {
        m_ytdlpProc->disconnect(this);
        m_ytdlpProc->kill();
        m_ytdlpProc->deleteLater();
        m_ytdlpProc = nullptr;
    }
    m_connected = false;
    m_connecting = false;
    m_isPlaying = false;
    m_castingYouTube = false;
    m_lastCastKey.clear();
    m_currentTime = 0.0;
    m_duration = 0.0;
    if (m_httpServer != nullptr)
        m_httpServer->setProxyUpstream(QString(), QString(), QString());
    m_transportId.clear();
    m_mediaSessionId = 0;
    m_connectedDeviceName.clear();
    m_connectedDeviceHost.clear();
    emit connectionChanged();
    emit playbackStateChanged();

    // Seamlessly continue YouTube playback locally with video when casting
    // stops
    if (resumeYt && (m_youtube != nullptr)) {
        if (resumePos > 1.0) {
            m_youtube->seek(resumePos);
        }
        m_youtube->play();
    }
}

void ChromecastService::onSslConnected() {
    m_connecting = false;
    m_connected = true;
    emit connectionChanged();
    setStatus(QString("Connected to %1. Launching media receiver...")
                  .arg(m_connectedDeviceName));

    sendCastMessage(QString::fromLatin1(kReceiverId),
                    QString::fromLatin1(kNsConnection),
                    QStringLiteral("{\"type\":\"CONNECT\"}"));
    sendCastMessage(QString::fromLatin1(kReceiverId),
                    QString::fromLatin1(kNsReceiver),
                    QStringLiteral("{\"type\":\"LAUNCH\",\"appId\":\"%1\","
                                   "\"requestId\":%2}")
                        .arg(QString::fromLatin1(kDefaultMediaReceiverAppId))
                        .arg(m_requestId++));
    m_heartbeatTimer->start();
    m_statusPollTimer->start();

    // Queue whatever audio is currently active
    castCurrentMedia();
}

void ChromecastService::onSslDisconnected() {
    if (!m_connected && !m_connecting)
        return;
    m_heartbeatTimer->stop();
    m_statusPollTimer->stop();
    if (m_ytdlpProc != nullptr) {
        m_ytdlpProc->disconnect(this);
        m_ytdlpProc->kill();
        m_ytdlpProc->deleteLater();
        m_ytdlpProc = nullptr;
    }
    m_connected = false;
    m_connecting = false;
    m_isPlaying = false;
    m_castingYouTube = false;
    m_lastCastKey.clear();
    m_currentTime = 0.0;
    m_duration = 0.0;
    if (m_httpServer != nullptr)
        m_httpServer->setProxyUpstream(QString(), QString(), QString());
    m_transportId.clear();
    m_mediaSessionId = 0;
    emit connectionChanged();
    emit playbackStateChanged();
    setStatus(QStringLiteral("Disconnected from Chromecast."));
}

void ChromecastService::onHeartbeatTick() {
    if ((m_ssl != nullptr) && m_connected) {
        sendCastMessage(QString::fromLatin1(kReceiverId),
                        QString::fromLatin1(kNsHeartbeat),
                        QStringLiteral("{\"type\":\"PING\"}"));
    }
}

void ChromecastService::sendCastMessage(const QString& destinationId,
                                        const QString& ns,
                                        const QString& jsonPayload) {
    if ((m_ssl == nullptr) || !m_connected)
        return;
    m_ssl->write(encodeCastMessage(
        QString::fromLatin1(kSenderId), destinationId, ns, jsonPayload));
}

void ChromecastService::onSslReadyRead() {
    if (m_ssl == nullptr)
        return;
    m_recvBuf.append(m_ssl->readAll());
    while (m_recvBuf.size() >= 4) {
        const quint32 len = readU32BE(m_recvBuf, 0);
        if (m_recvBuf.size() < 4 + static_cast<int>(len))
            break;
        const QByteArray pkt = m_recvBuf.mid(4, static_cast<int>(len));
        m_recvBuf.remove(0, 4 + static_cast<int>(len));
        handleCastPacket(pkt);
    }
}

void ChromecastService::handleCastPacket(const QByteArray& packet) {
    QString src, dst, ns, payload;
    if (!decodeCastMessage(packet, src, dst, ns, payload))
        return;

    if (ns == QLatin1String(kNsHeartbeat)) {
        if (payload.contains(QStringLiteral("\"PING\""))) {
            sendCastMessage(src, ns, QStringLiteral("{\"type\":\"PONG\"}"));
        }
        return;
    }

    const QJsonObject obj = QJsonDocument::fromJson(payload.toUtf8()).object();
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (ns == QLatin1String(kNsReceiver)
        && type == QLatin1String("RECEIVER_STATUS")) {
        const QJsonObject status = obj.value(QStringLiteral("status"))
                                       .toObject();
        const QJsonObject volObj = status.value(QStringLiteral("volume"))
                                       .toObject();
        if (volObj.contains(QStringLiteral("level"))) {
            m_volume = volObj.value(QStringLiteral("level")).toDouble();
            emit playbackStateChanged();
        }
        const QJsonArray apps = status.value(QStringLiteral("applications"))
                                    .toArray();
        for (const QJsonValue& av : apps) {
            const QJsonObject app = av.toObject();
            if (app.value(QStringLiteral("appId")).toString()
                == QLatin1String(kDefaultMediaReceiverAppId)) {
                const QString tid = app.value(QStringLiteral("transportId"))
                                        .toString();
                if (!tid.isEmpty() && tid != m_transportId) {
                    m_transportId = tid;
                    sendCastMessage(m_transportId,
                                    QString::fromLatin1(kNsConnection),
                                    QStringLiteral("{\"type\":\"CONNECT\"}"));
                    if (m_pendingMedia.valid) {
                        sendLoadPendingMedia();
                    }
                }
            }
        }
    } else if (ns == QLatin1String(kNsMedia)
               && (type == QLatin1String("LOAD_FAILED")
                   || type == QLatin1String("INVALID_REQUEST")
                   || type == QLatin1String("ERROR"))) {
        const QString reason = obj.value(QStringLiteral("reason")).toString();
        const QString detail = QString("Cast media error: %1%2")
                                   .arg(type,
                                        reason.isEmpty()
                                            ? QString()
                                            : (QStringLiteral(" (") + reason
                                               + QStringLiteral(")")));
        qWarning() << "[Chromecast]" << detail << payload;
        setStatus(detail);
    } else if (ns == QLatin1String(kNsMedia)
               && type == QLatin1String("MEDIA_STATUS")) {
        const QJsonArray statuses = obj.value(QStringLiteral("status"))
                                        .toArray();
        if (!statuses.isEmpty()) {
            const QJsonObject st = statuses.first().toObject();
            m_mediaSessionId = static_cast<qint64>(
                st.value(QStringLiteral("mediaSessionId")).toDouble());
            const QString ps = st.value(QStringLiteral("playerState"))
                                   .toString();
            const QString idleReason = st.value(QStringLiteral("idleReason"))
                                           .toString();
            m_isPlaying = (ps == QLatin1String("PLAYING")
                           || ps == QLatin1String("BUFFERING"));
            if (ps == QLatin1String("PLAYING")) {
                m_lastAutoAdvancedSessionId = 0;
            }
            if (st.contains(QStringLiteral("currentTime"))) {
                m_currentTime = m_ffmpegStartOffset
                    + st.value(QStringLiteral("currentTime")).toDouble();
            }
            const QJsonObject mediaObj = st.value(QStringLiteral("media"))
                                             .toObject();
            if (mediaObj.contains(QStringLiteral("duration"))) {
                m_duration = mediaObj.value(QStringLiteral("duration"))
                                 .toDouble();
            }
            emit playbackStateChanged();
            if (!m_castingYouTube && (m_localAudio != nullptr)
                && !m_localAudio->currentTrackPath().isEmpty()
                && m_lastCastKey == m_localAudio->currentTrackPath()) {
                m_localAudio->syncExternalPlaybackProgress(
                    m_localAudio->currentTrackPath(),
                    m_currentTime,
                    m_duration,
                    false);
            }
            setStatus(QString("Casting to %1 (%2)")
                          .arg(m_connectedDeviceName,
                               ps.isEmpty() ? QStringLiteral("READY") : ps));

            if (shouldAutoAdvanceLocalAudio(m_castingYouTube,
                                            m_localAudio != nullptr,
                                            ps,
                                            idleReason,
                                            m_mediaSessionId,
                                            m_lastAutoAdvancedSessionId)
                && !m_localAudio->currentTrackPath().isEmpty()
                && m_lastCastKey == m_localAudio->currentTrackPath()) {
                m_lastAutoAdvancedSessionId = m_mediaSessionId;
                const QString finishedPath = m_localAudio->currentTrackPath();
                if (m_duration > 1.0) {
                    m_localAudio->syncExternalPlaybackProgress(
                        finishedPath, m_duration, m_duration, true);
                }
                if (m_localAudio->repeatMode() == QLatin1String("one")) {
                    m_pendingMedia.startTime = 0.0;
                    m_currentTime = 0.0;
                    sendLoadPendingMedia();
                } else {
                    m_lastCastKey.clear();
                    QTimer::singleShot(0, this, [this]() {
                        if (m_connected && !m_castingYouTube && m_localAudio) {
                            m_localAudio->nextTrack(true);
                        }
                    });
                }
            }
        }
    }
}

bool ChromecastService::castCurrentMedia() {
    if ((m_youtube != nullptr) && m_youtube->isCasting()
        && !m_youtube->videoId().isEmpty()
        && (m_youtube->isPlaying()
            || (((m_localAudio == nullptr) || !m_localAudio->isPlaying())
                && ((m_audioAddict == nullptr)
                    || !m_audioAddict->isPlaying())))) {
        const QString vid = m_youtube->videoId();
        m_lastCastKey = QStringLiteral("yt:") + vid;
        castYouTubeAudio(
            vid,
            m_youtube->videoTitle(),
            QStringLiteral("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(vid));
        return true;
    }

    if ((m_localAudio != nullptr) && !m_localAudio->currentTrackPath().isEmpty()
        && (m_localAudio->isPlaying() || (m_audioAddict == nullptr)
            || !m_audioAddict->isPlaying())) {
        m_castingYouTube = false;
        emit connectionChanged();
        QString artPath;
        const QString artUrl = m_localAudio->currentTrackArtUrl();
        if (artUrl.startsWith(QStringLiteral("file://"))) {
            artPath = QUrl(artUrl).toLocalFile();
        }
        m_lastCastKey = m_localAudio->currentTrackPath();
        const double startPos = qMax(0.0, m_localAudio->currentTime());
        m_currentTime = startPos;
        castLocalFile(m_localAudio->currentTrackPath(),
                      m_localAudio->currentTrackTitle(),
                      m_localAudio->currentTrackArtist(),
                      m_localAudio->currentTrackAlbum(),
                      artPath,
                      startPos);
        m_localAudio->pausePlayback();
        return true;
    }

    if ((m_audioAddict != nullptr)
        && !m_audioAddict->currentChannelKey().isEmpty()) {
        m_castingYouTube = false;
        emit connectionChanged();
        const QString streamUrl = m_audioAddict->currentStreamUrl();
        if (!streamUrl.isEmpty() && ensureHttpServer()) {
            m_lastCastKey = QStringLiteral("aa:")
                + m_audioAddict->currentChannelKey();
            const QString token = QUuid::createUuid().toString(QUuid::Id128);
            m_httpServer->setProxyUpstream(
                token, streamUrl, QStringLiteral("audio/mpeg"));
            const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
            const QString proxyUrl = QString("http://%1:%2/proxy/%3")
                                         .arg(ip)
                                         .arg(m_httpServer->serverPort())
                                         .arg(token);
            castStreamUrl(proxyUrl,
                          QStringLiteral("audio/mpeg"),
                          m_audioAddict->currentTrackTitle().isEmpty()
                              ? m_audioAddict->currentChannelName()
                              : m_audioAddict->currentTrackTitle(),
                          m_audioAddict->currentTrackArtist().isEmpty()
                              ? m_audioAddict->currentChannelNetworkName()
                              : m_audioAddict->currentTrackArtist(),
                          m_audioAddict->currentChannelName(),
                          m_audioAddict->currentChannelArt(),
                          true);
            m_audioAddict->pausePlayback();
            return true;
        }
    }
    if ((m_podcasts != nullptr) && !m_podcasts->currentAudioUrl().isEmpty()
        && m_podcasts->isPlaying()) {
        m_castingYouTube = false;
        emit connectionChanged();
        if (ensureHttpServer()) {
            const QString url = m_podcasts->currentAudioUrl();
            m_lastCastKey = QStringLiteral("pod:") + url;
            const QString token = QUuid::createUuid().toString(QUuid::Id128);
            m_httpServer->setProxyUpstream(
                token, url, QStringLiteral("audio/mpeg"));
            const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
            const QString proxyUrl = QString("http://%1:%2/proxy/%3")
                                         .arg(ip)
                                         .arg(m_httpServer->serverPort())
                                         .arg(token);
            const double startPos = qMax(0.0, m_podcasts->position());
            m_currentTime = startPos;
            castStreamUrl(proxyUrl,
                          QStringLiteral("audio/mpeg"),
                          m_podcasts->currentEpisodeTitle(),
                          m_podcasts->currentFeedTitle(),
                          QStringLiteral("Podcasts"),
                          m_podcasts->currentEpisodeArt(),
                          false,
                          startPos);
            m_podcasts->pausePlayback();
            return true;
        }
    }

    if ((m_radio != nullptr) && !m_radio->currentStreamUrl().isEmpty()
        && m_radio->isPlaying()) {
        m_castingYouTube = false;
        emit connectionChanged();
        if (ensureHttpServer()) {
            const QString url = m_radio->currentStreamUrl();
            m_lastCastKey = QStringLiteral("radio:") + url;
            const QString token = QUuid::createUuid().toString(QUuid::Id128);
            m_httpServer->setProxyUpstream(
                token, url, QStringLiteral("audio/mpeg"));
            const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
            const QString proxyUrl = QString("http://%1:%2/proxy/%3")
                                         .arg(ip)
                                         .arg(m_httpServer->serverPort())
                                         .arg(token);
            castStreamUrl(proxyUrl,
                          QStringLiteral("audio/mpeg"),
                          m_radio->currentTrackTitle().isEmpty()
                              ? m_radio->currentStationName()
                              : m_radio->currentTrackTitle(),
                          m_radio->currentStationName(),
                          QStringLiteral("SomaFM"),
                          m_radio->currentStationArt(),
                          true);
            m_radio->pausePlayback();
            return true;
        }
    }

    setStatus(QStringLiteral("Start a YouTube video, Local Audio track, "
                             "AudioAddict station, SomaFM stream, or podcast "
                             "first."));
    return false;
}

double ChromecastService::resolveYouTubeStartOffset(double currentTime,
                                                    double savedSeconds,
                                                    int savedPercent,
                                                    double duration) {
    if (currentTime > 1.0) {
        return currentTime;
    }
    if (savedSeconds > 5.0 && savedPercent < 95) {
        return savedSeconds;
    }
    if (savedPercent >= 1 && savedPercent < 95 && duration > 1.0) {
        return (savedPercent / 100.0) * duration;
    }
    return 0.0;
}

bool ChromecastService::parseYtDlpDurationAndUrl(const QString& output,
                                                 double& outDuration,
                                                 QString& outUrl) {
    outDuration = 0.0;
    outUrl.clear();
    const QStringList lines = output.split(QLatin1Char('\n'),
                                           Qt::SkipEmptyParts);
    for (const QString& raw : lines) {
        const QString ln = raw.trimmed();
        if (ln.isEmpty()) {
            continue;
        }
        if (ln.startsWith(QStringLiteral("http"))) {
            if (outUrl.isEmpty()) {
                outUrl = ln;
            }
            continue;
        }
        bool ok = false;
        const double d = ln.toDouble(&ok);
        if (ok && d > 0.0) {
            outDuration = d;
        }
    }
    return !outUrl.isEmpty();
}

bool ChromecastService::shouldAutoAdvanceLocalAudio(
    bool castingYouTube,
    bool hasLocalAudio,
    const QString& playerState,
    const QString& idleReason,
    qint64 mediaSessionId,
    qint64 lastAdvancedSessionId) {
    if (castingYouTube || !hasLocalAudio) {
        return false;
    }
    if (mediaSessionId <= 0 || mediaSessionId == lastAdvancedSessionId) {
        return false;
    }
    return playerState == QLatin1String("IDLE")
        && idleReason == QLatin1String("FINISHED");
}

void ChromecastService::castYouTubeAudio(const QString& videoId,
                                         const QString& title,
                                         const QString& thumbnailUrl) {
    const QString cleanId = videoId.trimmed();
    if ((m_youtube == nullptr) || cleanId.isEmpty() || !ensureHttpServer()) {
        setStatus(QStringLiteral("Could not start YouTube audio proxy."));
        return;
    }
    const QString bin = m_youtube->ytdlpPath();
    if (bin.isEmpty()) {
        setStatus(QStringLiteral("yt-dlp not found. Cannot resolve YouTube "
                                 "audio stream."));
        return;
    }

    if (m_ytdlpProc != nullptr) {
        m_ytdlpProc->disconnect(this);
        m_ytdlpProc->kill();
        m_ytdlpProc->deleteLater();
        m_ytdlpProc = nullptr;
    }

    // Capture current playback position or saved progress BEFORE pausing
    const double savedSecs = m_youtube->savedProgressSeconds(cleanId);
    const int watchedPct = qMax(m_youtube->currentVideoWatchedPercent(),
                                m_youtube->savedProgressPercent(cleanId));
    const double dur = m_youtube->duration();
    const double startPos = resolveYouTubeStartOffset(
        qMax(0.0, m_youtube->currentTime()), savedSecs, watchedPct, dur);

    m_youtube->pause();
    m_lastCastKey = QStringLiteral("yt:") + cleanId;
    m_castingYouTube = true;
    m_currentTime = startPos;
    m_duration = dur;
    emit connectionChanged();
    emit playbackStateChanged();
    setStatus(QString("Resolving YouTube audio stream for '%1'...").arg(title));

    QStringList args;
    const QString cookies = m_youtube->cookiesFilePath();
    if (!cookies.isEmpty() && QFile::exists(cookies)) {
        args << QStringLiteral("--cookies") << cookies;
    }
    args << QStringLiteral("--no-warnings") << QStringLiteral("--no-playlist")
         << QStringLiteral("-f")
         << QStringLiteral("bestaudio[protocol=https][ext=m4a]/"
                           "bestaudio[protocol=https][ext=webm]/"
                           "bestaudio[ext=m4a]/bestaudio[ext=webm]/bestaudio")
         << QStringLiteral("--print") << QStringLiteral("%(duration)s")
         << QStringLiteral("--print") << QStringLiteral("%(url)s")
         << QStringLiteral("https://www.youtube.com/watch?v=%1").arg(cleanId);

    auto* proc = new QProcess(this);
    m_ytdlpProc = proc;
    qWarning() << "[Chromecast] Resolving YouTube audio:" << bin << args;
    connect(proc,
            &QProcess::errorOccurred,
            this,
            [this, proc](QProcess::ProcessError err) {
                if (err == QProcess::FailedToStart) {
                    if (m_ytdlpProc == proc)
                        m_ytdlpProc = nullptr;
                    proc->deleteLater();
                    m_castingYouTube = false;
                    emit connectionChanged();
                    setStatus(QStringLiteral("Failed to launch yt-dlp for "
                                             "audio casting."));
                }
            });
    connect(
        proc,
        QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
        this,
        [this, proc, title, thumbnailUrl, startPos, savedSecs, watchedPct](
            int exitCode, QProcess::ExitStatus) {
            const QString out = QString::fromUtf8(proc->readAllStandardOutput())
                                    .trimmed();
            const QString errOut = QString::fromUtf8(
                                       proc->readAllStandardError())
                                       .trimmed();
            if (m_ytdlpProc == proc)
                m_ytdlpProc = nullptr;
            proc->deleteLater();

            if (!m_connected) {
                return;
            }
            m_youtube->pause();
            double resolvedDuration = 0.0;
            QString resolvedUrl;
            const bool parsed = parseYtDlpDurationAndUrl(
                out, resolvedDuration, resolvedUrl);
            if (exitCode != 0 || !parsed) {
                qWarning() << "[Chromecast] yt-dlp failed:" << exitCode
                           << errOut;
                m_castingYouTube = false;
                emit connectionChanged();
                setStatus(QString("yt-dlp failed (%1): %2")
                              .arg(exitCode)
                              .arg(errOut.left(120)));
                return;
            }

            if (resolvedDuration > 1.0) {
                m_duration = resolvedDuration;
            }
            const double finalStartPos = (startPos > 1.0)
                ? startPos
                : resolveYouTubeStartOffset(
                      0.0, savedSecs, watchedPct, resolvedDuration);
            m_currentTime = finalStartPos;
            emit playbackStateChanged();

            const QString ct = resolvedUrl.contains(QStringLiteral("mime=audio%"
                                                                   "2Fwebm"))
                ? QStringLiteral("audio/webm")
                : QStringLiteral("audio/mp4");
            const QString token = QUuid::createUuid().toString(QUuid::Id128);
            m_httpServer->setProxyUpstream(token, resolvedUrl, ct);

            const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
            const quint16 port = m_httpServer->serverPort();
            const QString proxyUrl = QString("http://%1:%2/proxy/%3")
                                         .arg(ip)
                                         .arg(port)
                                         .arg(token);
            qWarning() << "[Chromecast] Casting YouTube proxy URL:" << proxyUrl
                       << "ct=" << ct << "start=" << finalStartPos;
            castStreamUrl(proxyUrl,
                          ct,
                          title,
                          QStringLiteral("YouTube"),
                          QString(),
                          thumbnailUrl,
                          false,
                          finalStartPos);
        });
    proc->start(bin, args);
}

void ChromecastService::castLocalFile(const QString& filePath,
                                      const QString& title,
                                      const QString& artist,
                                      const QString& album,
                                      const QString& artFilePath,
                                      double startTime) {
    if (!QFile::exists(filePath) || !ensureHttpServer()) {
        setStatus(QStringLiteral("Could not start local HTTP server for "
                                 "casting."));
        return;
    }
    const QString token = QUuid::createUuid().toString(QUuid::Id128);
    const bool hasArt = !artFilePath.isEmpty() && QFile::exists(artFilePath);
    m_httpServer->setLocalMedia(
        token, filePath, hasArt ? artFilePath : QString());

    const QString ip = bestLocalIpForTarget(m_connectedDeviceHost);
    const quint16 port = m_httpServer->serverPort();
    const QString mediaUrl = QString("http://%1:%2/media/%3")
                                 .arg(ip)
                                 .arg(port)
                                 .arg(token);
    const QString artUrl = hasArt
        ? QString("http://%1:%2/art/%3").arg(ip).arg(port).arg(token)
        : QString();
    castStreamUrl(mediaUrl,
                  CastHttpServer::mimeTypeForFile(filePath),
                  title,
                  artist,
                  album,
                  artUrl,
                  false,
                  startTime);
}

void ChromecastService::castStreamUrl(const QString& url,
                                      const QString& contentType,
                                      const QString& title,
                                      const QString& artist,
                                      const QString& album,
                                      const QString& artUrl,
                                      bool isLive,
                                      double startTime) {
    m_pendingMedia = PendingMedia{true,
                                  url,
                                  contentType,
                                  title,
                                  artist,
                                  album,
                                  artUrl,
                                  isLive,
                                  startTime};
    if (m_connected && !m_transportId.isEmpty()) {
        sendLoadPendingMedia();
    }
}

void ChromecastService::sendLoadPendingMedia() {
    if (!m_pendingMedia.valid || m_transportId.isEmpty() || !m_connected)
        return;

    QJsonObject meta;
    meta["metadataType"] = 3; // MusicTrackMediaMetadata
    meta["title"] = m_pendingMedia.title;
    meta["artist"] = m_pendingMedia.artist;
    meta["albumName"] = m_pendingMedia.album;
    if (!m_pendingMedia.artUrl.isEmpty()) {
        meta["images"] = QJsonArray{
            QJsonObject{{"url", m_pendingMedia.artUrl}}};
    }

    const bool isLocalOrProxy = m_pendingMedia.url.contains(QStringLiteral("/me"
                                                                           "dia"
                                                                           "/"))
        || m_pendingMedia.url.contains(QStringLiteral("/proxy/"));
    const bool useFfmpegEq = isLocalOrProxy && (m_httpServer != nullptr)
        && m_httpServer->isFfmpegEqActive();

    QString contentId = m_pendingMedia.url;
    QString contentType = m_pendingMedia.contentType;
    double loadCurrentTime = (!m_pendingMedia.isLive
                              && m_pendingMedia.startTime > 1.0)
        ? m_pendingMedia.startTime
        : 0.0;
    if (useFfmpegEq) {
        contentType = QStringLiteral("audio/mpeg");
        QUrl u(contentId);
        QUrlQuery q(u);
        q.removeQueryItem(QStringLiteral("ss"));
        if (!m_pendingMedia.isLive && m_pendingMedia.startTime > 1.0) {
            m_ffmpegStartOffset = m_pendingMedia.startTime;
            q.addQueryItem(QStringLiteral("ss"),
                           QString::number(m_pendingMedia.startTime, 'f', 2));
        } else {
            m_ffmpegStartOffset = 0.0;
        }
        u.setQuery(q);
        contentId = u.toString();
        loadCurrentTime = 0.0; // Seek performed server-side via FFmpeg -ss
    } else {
        m_ffmpegStartOffset = 0.0;
    }

    QJsonObject media;
    media["contentId"] = contentId;
    media["streamType"] = m_pendingMedia.isLive ? QStringLiteral("LIVE")
                                                : QStringLiteral("BUFFERED");
    media["contentType"] = contentType;
    media["metadata"] = meta;

    QJsonObject load;
    load["type"] = "LOAD";
    load["autoplay"] = true;
    load["requestId"] = m_requestId++;
    if (loadCurrentTime > 1.0) {
        load["currentTime"] = loadCurrentTime;
    }
    load["media"] = media;

    m_lastAutoAdvancedSessionId = 0;
    sendCastMessage(
        m_transportId,
        QString::fromLatin1(kNsMedia),
        QString::fromUtf8(QJsonDocument(load).toJson(QJsonDocument::Compact)));
    setStatus(QString("Loading '%1' on %2...")
                  .arg(m_pendingMedia.title, m_connectedDeviceName));
}

void ChromecastService::play() {
    if (!m_connected || m_transportId.isEmpty() || m_mediaSessionId <= 0)
        return;
    sendCastMessage(m_transportId,
                    QString::fromLatin1(kNsMedia),
                    QStringLiteral("{\"type\":\"PLAY\",\"mediaSessionId\":%1,"
                                   "\"requestId\":%2}")
                        .arg(m_mediaSessionId)
                        .arg(m_requestId++));
}

void ChromecastService::pause() {
    if (!m_connected || m_transportId.isEmpty() || m_mediaSessionId <= 0)
        return;
    if (!m_castingYouTube && (m_localAudio != nullptr)
        && !m_localAudio->currentTrackPath().isEmpty()
        && m_lastCastKey == m_localAudio->currentTrackPath()) {
        m_localAudio->syncExternalPlaybackProgress(
            m_localAudio->currentTrackPath(), m_currentTime, m_duration, true);
    }
    sendCastMessage(m_transportId,
                    QString::fromLatin1(kNsMedia),
                    QStringLiteral("{\"type\":\"PAUSE\",\"mediaSessionId\":%1,"
                                   "\"requestId\":%2}")
                        .arg(m_mediaSessionId)
                        .arg(m_requestId++));
}

void ChromecastService::togglePlayPause() {
    if (m_isPlaying)
        pause();
    else
        play();
}

void ChromecastService::stop() {
    if (!m_connected || m_transportId.isEmpty() || m_mediaSessionId <= 0)
        return;
    sendCastMessage(m_transportId,
                    QString::fromLatin1(kNsMedia),
                    QStringLiteral("{\"type\":\"STOP\",\"mediaSessionId\":%1,"
                                   "\"requestId\":%2}")
                        .arg(m_mediaSessionId)
                        .arg(m_requestId++));
}

void ChromecastService::seek(double seconds) {
    if (!m_connected || m_transportId.isEmpty() || m_mediaSessionId <= 0)
        return;
    m_currentTime = qMax(0.0, seconds);
    if (!m_castingYouTube && (m_localAudio != nullptr)
        && !m_localAudio->currentTrackPath().isEmpty()
        && m_lastCastKey == m_localAudio->currentTrackPath()) {
        m_localAudio->syncExternalPlaybackProgress(
            m_localAudio->currentTrackPath(), m_currentTime, m_duration, true);
    }
    emit playbackStateChanged();

    const bool isLocalOrProxy = m_pendingMedia.valid
        && (m_pendingMedia.url.contains(QStringLiteral("/media/"))
            || m_pendingMedia.url.contains(QStringLiteral("/proxy/")));
    const bool useFfmpegEq = isLocalOrProxy && (m_httpServer != nullptr)
        && m_httpServer->isFfmpegEqActive();
    if (useFfmpegEq && !m_pendingMedia.isLive) {
        m_pendingMedia.startTime = m_currentTime;
        QUrl u(m_pendingMedia.url);
        QUrlQuery q(u);
        q.removeQueryItem(QStringLiteral("eq"));
        q.addQueryItem(QStringLiteral("eq"), QString::number(++m_eqReloadSeq));
        u.setQuery(q);
        m_pendingMedia.url = u.toString();
        sendLoadPendingMedia();
        return;
    }

    sendCastMessage(m_transportId,
                    QString::fromLatin1(kNsMedia),
                    QStringLiteral("{\"type\":\"SEEK\",\"mediaSessionId\":%1,"
                                   "\"currentTime\":%2,\"requestId\":%3}")
                        .arg(m_mediaSessionId)
                        .arg(m_currentTime, 0, 'f', 2)
                        .arg(m_requestId++));
}

void ChromecastService::setVolume(double level01) {
    if (!m_connected)
        return;
    const double v = qBound(0.0, level01, 1.0);
    m_volume = v;
    sendCastMessage(QString::fromLatin1(kReceiverId),
                    QString::fromLatin1(kNsReceiver),
                    QStringLiteral("{\"type\":\"SET_VOLUME\",\"volume\":{"
                                   "\"level\":%1},\"requestId\":%2}")
                        .arg(v, 0, 'f', 2)
                        .arg(m_requestId++));
    emit playbackStateChanged();
}
