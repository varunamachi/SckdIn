#include "casthttpserver.h"
#include "debuglog.h"
#include "platform/platformenvironmentbackend.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <memory>

namespace {
constexpr qint64 kChunkSize = 65536;
constexpr qint64 kMaxBufferedBytes = 262144;

QString resolveFfmpegPath() {
    const auto env = createPlatformEnvironmentBackend();
    if (!env) {
        return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    }
    return env->resolveExecutable(
        QStringLiteral("ffmpeg"),
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),
        QCoreApplication::applicationDirPath());
}
} // namespace

CastHttpServer::CastHttpServer(QNetworkAccessManager* nam, QObject* parent)
    : QObject(parent)
    , m_nam(nam) {
}

CastHttpServer::~CastHttpServer() {
    stop();
}

bool CastHttpServer::ensureRunning() {
    if (m_server == nullptr) {
        m_server = new QTcpServer(this);
        connect(m_server,
                &QTcpServer::newConnection,
                this,
                &CastHttpServer::onNewConnection);
    }
    if (m_server->isListening()) {
        return true;
    }
    const bool ok = m_server->listen(QHostAddress::AnyIPv4, 0);
    if (ok) {
        SCKD_LOG_INFO() << "[CastHttpServer] Listening on port"
                        << m_server->serverPort();
    } else {
        SCKD_LOG_ERROR() << "[CastHttpServer] Failed to listen:"
                         << m_server->errorString();
    }
    return ok;
}

void CastHttpServer::stop() {
    if (m_server != nullptr) {
        if (m_server->isListening()) {
            SCKD_LOG_INFO() << "[CastHttpServer] Stopped";
        }
        m_server->close();
    }
}

quint16 CastHttpServer::serverPort() const {
    return (m_server != nullptr) ? m_server->serverPort() : 0;
}

void CastHttpServer::setLocalMedia(const QString& token,
                                   const QString& audioPath,
                                   const QString& artPath) {
    m_servedToken = token;
    m_servedAudioPath = audioPath;
    m_servedArtPath = (!artPath.isEmpty() && QFile::exists(artPath))
        ? artPath
        : QString();
}

void CastHttpServer::setProxyUpstream(const QString& token,
                                      const QString& upstreamUrl,
                                      const QString& contentType) {
    m_servedToken = token;
    m_proxyUpstreamUrl = upstreamUrl;
    m_proxyContentType = contentType;
}

void CastHttpServer::setEqualizerFilter(const QString& filterString) {
    m_equalizerFilter = filterString.trimmed();
}

QString CastHttpServer::stripLavfiWrapper(const QString& af) {
    QString s = af.trimmed();
    if (s.startsWith(QStringLiteral("lavfi=["))
        && s.endsWith(QLatin1Char(']'))) {
        s = s.mid(7, s.size() - 8).trimmed();
    }
    return s;
}

bool CastHttpServer::isFfmpegEqActive() const {
    return !stripLavfiWrapper(m_equalizerFilter).isEmpty()
        && !resolveFfmpegPath().isEmpty();
}

QString CastHttpServer::mimeTypeForFile(const QString& filePath) {
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == QLatin1String("mp3"))
        return QStringLiteral("audio/mpeg");
    if (ext == QLatin1String("flac"))
        return QStringLiteral("audio/flac");
    if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4"))
        return QStringLiteral("audio/mp4");
    if (ext == QLatin1String("aac"))
        return QStringLiteral("audio/aac");
    if (ext == QLatin1String("ogg"))
        return QStringLiteral("audio/ogg");
    if (ext == QLatin1String("opus"))
        return QStringLiteral("audio/ogg; codecs=opus");
    if (ext == QLatin1String("wav"))
        return QStringLiteral("audio/wav");
    if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg"))
        return QStringLiteral("image/jpeg");
    if (ext == QLatin1String("png"))
        return QStringLiteral("image/png");
    return QStringLiteral("application/octet-stream");
}

void CastHttpServer::onNewConnection() {
    while ((m_server != nullptr) && m_server->hasPendingConnections()) {
        QTcpSocket* sock = m_server->nextPendingConnection();
        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
            const QByteArray req = sock->readAll();
            const QList<QByteArray> lines = req.split('\n');
            if (lines.isEmpty()) {
                sock->disconnectFromHost();
                return;
            }
            const QList<QByteArray> parts = lines.first().trimmed().split(' ');
            const QByteArray method = (parts.size() >= 1) ? parts[0]
                                                          : QByteArray("GET");
            const QString reqPath = (parts.size() >= 2)
                ? QString::fromUtf8(parts[1])
                : QString();
            const QUrl reqUrl(QStringLiteral("http://localhost") + reqPath);
            const QUrlQuery reqQuery(reqUrl);
            const double reqStartOffset = qMax(
                0.0, reqQuery.queryItemValue(QStringLiteral("ss")).toDouble());
            qWarning() << "[Chromecast] HTTP request:" << method << reqPath;

            QByteArray rangeHeader;
            for (const QByteArray& ln : lines) {
                if (ln.toLower().startsWith("range:")) {
                    rangeHeader = ln.mid(6).trimmed();
                    break;
                }
            }

            if (reqPath.startsWith(QStringLiteral("/media/"))
                && !m_servedToken.isEmpty()
                && reqPath.contains(m_servedToken)) {
                const bool useEq = isFfmpegEqActive();
                if (method == "HEAD") {
                    const QString ct = useEq
                        ? QStringLiteral("audio/mpeg")
                        : mimeTypeForFile(m_servedAudioPath);
                    const QByteArray ranges = useEq ? QByteArray("none")
                                                    : QByteArray("bytes");
                    const QByteArray hdr = "HTTP/1.1 200 OK\r\nContent-Type: "
                        + ct.toUtf8() + "\r\nAccept-Ranges: " + ranges
                        + "\r\nAccess-Control-Allow-Origin: *\r\nConnection: "
                          "close\r\n\r\n";
                    sock->write(hdr);
                    sock->disconnectFromHost();
                } else if (useEq) {
                    serveFfmpegEq(
                        sock, m_servedAudioPath, false, reqStartOffset);
                } else {
                    serveFileAsync(sock,
                                   m_servedAudioPath,
                                   rangeHeader,
                                   mimeTypeForFile(m_servedAudioPath));
                }
            } else if (reqPath.startsWith(QStringLiteral("/art/"))
                       && !m_servedToken.isEmpty()
                       && reqPath.contains(m_servedToken)
                       && !m_servedArtPath.isEmpty()) {
                serveFileAsync(sock,
                               m_servedArtPath,
                               QByteArray(),
                               mimeTypeForFile(m_servedArtPath));
            } else if (reqPath.startsWith(QStringLiteral("/proxy/"))
                       && !m_servedToken.isEmpty()
                       && reqPath.contains(m_servedToken)
                       && !m_proxyUpstreamUrl.isEmpty()) {
                const bool useEq = isFfmpegEqActive();
                if (method == "HEAD") {
                    const QString ct = useEq ? QStringLiteral("audio/mpeg")
                                             : m_proxyContentType;
                    const QByteArray ranges = useEq ? QByteArray("none")
                                                    : QByteArray("bytes");
                    const QByteArray hdr = "HTTP/1.1 200 OK\r\nContent-Type: "
                        + ct.toUtf8() + "\r\nAccept-Ranges: " + ranges
                        + "\r\nAccess-Control-Allow-Origin: *\r\nConnection: "
                          "close\r\n\r\n";
                    sock->write(hdr);
                    sock->disconnectFromHost();
                } else if (useEq) {
                    serveFfmpegEq(
                        sock, m_proxyUpstreamUrl, true, reqStartOffset);
                } else {
                    serveProxy(sock, rangeHeader);
                }
            } else {
                sock->write("HTTP/1.1 404 Not Found\r\nContent-Length: "
                            "0\r\nConnection: close\r\n\r\n");
                sock->disconnectFromHost();
            }
        });
        connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
    }
}

void CastHttpServer::serveFileAsync(QTcpSocket* sock,
                                    const QString& path,
                                    const QByteArray& rangeHeader,
                                    const QString& contentType) {
    auto file = std::make_shared<QFile>(path);
    if (path.isEmpty() || !file->open(QIODevice::ReadOnly)) {
        sock->write("HTTP/1.1 404 Not Found\r\nContent-Length: "
                    "0\r\nConnection: close\r\n\r\n");
        sock->disconnectFromHost();
        return;
    }

    const qint64 total = file->size();
    qint64 start = 0;
    qint64 end = qMax<qint64>(0, total - 1);
    bool partial = false;

    if (rangeHeader.startsWith("bytes=")) {
        const QList<QByteArray> r = rangeHeader.mid(6).split('-');
        if (!r.isEmpty() && !r[0].isEmpty())
            start = r[0].toLongLong();
        if (r.size() > 1 && !r[1].isEmpty())
            end = qMin(end, r[1].toLongLong());
        start = qBound<qint64>(0, start, qMax<qint64>(0, total - 1));
        partial = true;
    }

    const qint64 len = qMax<qint64>(0, end - start + 1);
    QByteArray hdr;
    hdr += partial ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n";
    hdr += "Content-Type: " + contentType.toUtf8() + "\r\n";
    hdr += "Accept-Ranges: bytes\r\n";
    hdr += "Content-Length: " + QByteArray::number(len) + "\r\n";
    if (partial) {
        hdr += "Content-Range: bytes " + QByteArray::number(start) + "-"
            + QByteArray::number(end) + "/" + QByteArray::number(total)
            + "\r\n";
    }
    hdr += "Access-Control-Allow-Origin: *\r\n";
    hdr += "Connection: close\r\n\r\n";
    sock->write(hdr);

    file->seek(start);
    auto remaining = std::make_shared<qint64>(len);
    QPointer<QTcpSocket> safeSock(sock);

    auto pump = [safeSock, file, remaining]() {
        if (!safeSock || safeSock->state() != QAbstractSocket::ConnectedState) {
            return;
        }
        while (*remaining > 0 && safeSock->bytesToWrite() < kMaxBufferedBytes) {
            const QByteArray chunk = file->read(qMin(kChunkSize, *remaining));
            if (chunk.isEmpty()) {
                *remaining = 0;
                break;
            }
            safeSock->write(chunk);
            *remaining -= chunk.size();
        }
        if (*remaining <= 0) {
            file->close();
            safeSock->disconnectFromHost();
        }
    };

    connect(sock, &QTcpSocket::bytesWritten, sock, [pump](qint64) {
        pump();
    });
    pump();
}

void CastHttpServer::serveProxy(QTcpSocket* sock,
                                const QByteArray& rangeHeader) {
    if (m_nam == nullptr) {
        sock->write("HTTP/1.1 502 Bad Gateway\r\nContent-Length: "
                    "0\r\nConnection: close\r\n\r\n");
        sock->disconnectFromHost();
        return;
    }

    QNetworkRequest req((QUrl(m_proxyUpstreamUrl)));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) "
                                 "AppleWebKit/537.36 (KHTML, like Gecko) "
                                 "Chrome/131.0.0.0 Safari/537.36"));
    if (m_proxyUpstreamUrl.contains(QStringLiteral("googlevideo.com"))
        || m_proxyUpstreamUrl.contains(QStringLiteral("youtube.com"))) {
        req.setRawHeader("Referer", "https://www.youtube.com/");
        req.setRawHeader("Origin", "https://www.youtube.com");
    }
    if (!rangeHeader.isEmpty()) {
        req.setRawHeader("Range", rangeHeader);
    }

    QNetworkReply* reply = m_nam->get(req);
    reply->setReadBufferSize(kMaxBufferedBytes);
    QPointer<QNetworkReply> safeReply(reply);
    QPointer<QTcpSocket> safeSock(sock);
    auto headersSent = std::make_shared<bool>(false);
    auto finished = std::make_shared<bool>(false);
    auto scheduledDelete = std::make_shared<bool>(false);
    auto deleteReplyOnce = [safeReply, scheduledDelete]() {
        if (safeReply && !*scheduledDelete) {
            *scheduledDelete = true;
            safeReply->deleteLater();
        }
    };

    auto sendHeaders =
        [safeSock, safeReply, headersSent, ct = m_proxyContentType]() {
            if (*headersSent || !safeSock || !safeReply
                || safeSock->state() != QAbstractSocket::ConnectedState)
                return;
            *headersSent = true;
            const int status = safeReply
                                   ->attribute(
                                       QNetworkRequest::HttpStatusCodeAttribute)
                                   .toInt();
            const bool isPartial = (status == 206);
            QByteArray hdr;
            if (status >= 400) {
                hdr += "HTTP/1.1 " + QByteArray::number(status)
                    + " Upstream Error\r\n";
            } else {
                hdr += isPartial ? "HTTP/1.1 206 Partial Content\r\n"
                                 : "HTTP/1.1 200 OK\r\n";
            }
            const QByteArray
                upstreamCt = safeReply
                                 ->header(QNetworkRequest::ContentTypeHeader)
                                 .toByteArray();
            hdr += "Content-Type: "
                + (upstreamCt.isEmpty() ? ct.toUtf8() : upstreamCt) + "\r\n";
            hdr += "Accept-Ranges: bytes\r\n";
            const QByteArray cl = safeReply->rawHeader("Content-Length");
            if (!cl.isEmpty()) {
                hdr += "Content-Length: " + cl + "\r\n";
            }
            const QByteArray cr = safeReply->rawHeader("Content-Range");
            if (!cr.isEmpty()) {
                hdr += "Content-Range: " + cr + "\r\n";
            }
            hdr += "Access-Control-Allow-Origin: *\r\n";
            hdr += "Connection: close\r\n\r\n";
            safeSock->write(hdr);
        };

    auto pump =
        [safeSock, safeReply, sendHeaders, finished, deleteReplyOnce]() {
            if (!safeReply) {
                return;
            }
            if (!safeSock
                || safeSock->state() != QAbstractSocket::ConnectedState) {
                if (safeReply->isRunning()) {
                    safeReply->abort();
                }
                deleteReplyOnce();
                return;
            }
            sendHeaders();
            while (safeReply->bytesAvailable() > 0
                   && safeSock->bytesToWrite() < kMaxBufferedBytes) {
                const QByteArray chunk = safeReply->read(kChunkSize);
                if (chunk.isEmpty()) {
                    break;
                }
                safeSock->write(chunk);
            }
            if (*finished && safeReply->bytesAvailable() == 0) {
                safeSock->disconnectFromHost();
                deleteReplyOnce();
            }
        };

    connect(reply, &QNetworkReply::metaDataChanged, sock, sendHeaders);
    connect(reply, &QNetworkReply::readyRead, sock, pump);
    connect(sock, &QTcpSocket::bytesWritten, sock, [pump](qint64) {
        pump();
    });
    connect(
        reply,
        &QNetworkReply::finished,
        sock,
        [this, safeReply, pump, finished]() {
            *finished = true;
            if (safeReply && safeReply->error() != QNetworkReply::NoError
                && safeReply->error()
                    != QNetworkReply::OperationCanceledError) {
                const int
                    status = safeReply
                                 ->attribute(
                                     QNetworkRequest::HttpStatusCodeAttribute)
                                 .toInt();
                const QString errStr = safeReply->errorString();
                qWarning() << "[Chromecast] Proxy upstream error HTTP" << status
                           << errStr;
                emit statusError(QString("Proxy upstream error (HTTP %1): %2")
                                     .arg(status)
                                     .arg(errStr));
            }
            pump();
        });
    auto abortReply = [safeReply, deleteReplyOnce]() {
        if (safeReply && safeReply->isRunning()) {
            safeReply->abort();
        }
        deleteReplyOnce();
    };
    connect(sock, &QTcpSocket::disconnected, reply, abortReply);
    connect(sock, &QObject::destroyed, reply, abortReply);
}

void CastHttpServer::serveFfmpegEq(QTcpSocket* sock,
                                   const QString& inputSource,
                                   bool isRemoteUrl,
                                   double startOffsetSecs) {
    const QString ffmpegBin = resolveFfmpegPath();
    const QString rawAf = stripLavfiWrapper(m_equalizerFilter);
    if (ffmpegBin.isEmpty() || rawAf.isEmpty()) {
        if (isRemoteUrl)
            serveProxy(sock, QByteArray());
        else
            serveFileAsync(
                sock, inputSource, QByteArray(), mimeTypeForFile(inputSource));
        return;
    }

    auto* proc = new QProcess(this);
    QPointer<QTcpSocket> safeSock(sock);
    QPointer<QProcess> safeProc(proc);

    QStringList args;
    args << QStringLiteral("-loglevel") << QStringLiteral("warning");
    if (isRemoteUrl) {
        args << QStringLiteral("-reconnect") << QStringLiteral("1")
             << QStringLiteral("-reconnect_streamed") << QStringLiteral("1")
             << QStringLiteral("-reconnect_delay_max") << QStringLiteral("5")
             << QStringLiteral("-user_agent")
             << QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) "
                               "AppleWebKit/537.36 (KHTML, like Gecko) "
                               "Chrome/131.0.0.0 Safari/537.36");
        if (inputSource.contains(QStringLiteral("googlevideo.com"))
            || inputSource.contains(QStringLiteral("youtube.com"))) {
            args << QStringLiteral("-headers")
                 << QStringLiteral("Referer: "
                                   "https://www.youtube.com/\r\nOrigin: "
                                   "https://www.youtube.com\r\n");
        }
    }
    if (startOffsetSecs > 1.0) {
        args << QStringLiteral("-ss")
             << QString::number(startOffsetSecs, 'f', 2);
    }
    args << QStringLiteral("-i") << inputSource << QStringLiteral("-vn")
         << QStringLiteral("-af") << rawAf << QStringLiteral("-c:a")
         << QStringLiteral("libmp3lame") << QStringLiteral("-b:a")
         << QStringLiteral("192k") << QStringLiteral("-f")
         << QStringLiteral("mp3") << QStringLiteral("pipe:1");

    const QByteArray hdr = "HTTP/1.1 200 OK\r\n"
                           "Content-Type: audio/mpeg\r\n"
                           "Accept-Ranges: none\r\n"
                           "Access-Control-Allow-Origin: *\r\n"
                           "Connection: close\r\n\r\n";
    sock->write(hdr);

    auto finished = std::make_shared<bool>(false);
    auto scheduledDelete = std::make_shared<bool>(false);
    auto stderrTail = std::make_shared<QByteArray>();
    auto deleteProcOnce = [safeProc, scheduledDelete]() {
        if (safeProc && !*scheduledDelete) {
            *scheduledDelete = true;
            safeProc->deleteLater();
        }
    };
    auto pump = [safeSock, safeProc, finished, deleteProcOnce]() {
        if (!safeProc) {
            return;
        }
        if (!safeSock || safeSock->state() != QAbstractSocket::ConnectedState) {
            if (safeProc->state() != QProcess::NotRunning) {
                safeProc->kill();
            }
            deleteProcOnce();
            return;
        }
        while (safeProc->bytesAvailable() > 0
               && safeSock->bytesToWrite() < kMaxBufferedBytes) {
            const QByteArray chunk = safeProc->read(kChunkSize);
            if (chunk.isEmpty()) {
                break;
            }
            safeSock->write(chunk);
        }
        if (*finished && safeProc->bytesAvailable() == 0) {
            safeSock->disconnectFromHost();
            deleteProcOnce();
        }
    };

    connect(proc, &QProcess::readyReadStandardOutput, this, pump);
    connect(proc,
            &QProcess::readyReadStandardError,
            this,
            [safeProc, stderrTail]() {
                if (!safeProc)
                    return;
                stderrTail->append(safeProc->readAllStandardError());
                constexpr qsizetype kMaxStderrTail = 4096;
                if (stderrTail->size() > kMaxStderrTail) {
                    *stderrTail = stderrTail->right(kMaxStderrTail);
                }
            });
    connect(sock, &QTcpSocket::bytesWritten, sock, [pump](qint64) {
        pump();
    });
    connect(proc,
            &QProcess::errorOccurred,
            this,
            [safeSock, deleteProcOnce](QProcess::ProcessError err) {
                if (err == QProcess::FailedToStart) {
                    qWarning() << "[Chromecast] FFmpeg failed to start";
                    if (safeSock
                        && safeSock->state()
                            == QAbstractSocket::ConnectedState) {
                        safeSock->disconnectFromHost();
                    }
                    deleteProcOnce();
                }
            });
    connect(proc,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [safeProc, pump, finished, stderrTail](int exitCode,
                                                   QProcess::ExitStatus) {
                *finished = true;
                if (!safeProc)
                    return;
                stderrTail->append(safeProc->readAllStandardError());
                const QByteArray err = stderrTail->trimmed();
                if (exitCode != 0 && !err.isEmpty()) {
                    qWarning() << "[Chromecast] FFmpeg EQ failed (" << exitCode
                               << "):" << err;
                }
                pump();
            });
    auto stopProc = [safeProc, deleteProcOnce]() {
        if (safeProc && safeProc->state() != QProcess::NotRunning) {
            safeProc->kill();
        }
        deleteProcOnce();
    };
    connect(sock, &QTcpSocket::disconnected, proc, stopProc);
    connect(sock, &QObject::destroyed, proc, stopProc);

    qWarning() << "[Chromecast] Streaming with FFmpeg EQ:" << rawAf
               << "startOffset=" << startOffsetSecs;
    proc->start(ffmpegBin, args);
}
