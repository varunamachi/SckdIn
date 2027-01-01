#include "mpvvideoitem.h"
#include "../../core/platform/platformenvironmentbackend.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QPointer>
#include <QProcess>
#include <QQuickWindow>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QtMath>
#include <algorithm>

#ifdef HAVE_LIBMPV
    #include <clocale>
    #include <mpv/client.h>
    #include <mpv/render_gl.h>
    #include <stdexcept>

namespace {
void* getProcAddressMpv(void* ctx, const char* name) {
    Q_UNUSED(ctx);
    QOpenGLContext* glctx = QOpenGLContext::currentContext();
    if (glctx == nullptr) {
        return nullptr;
    }
    return reinterpret_cast<void*>(glctx->getProcAddress(QByteArray(name)));
}

void onMpvUpdate(void* ctx) {
    auto* item = static_cast<MpvVideoItem*>(ctx);
    QMetaObject::invokeMethod(
        item, &MpvVideoItem::scheduleRender, Qt::QueuedConnection);
}

void onMpvWakeup(void* ctx) {
    auto* item = static_cast<MpvVideoItem*>(ctx);
    QMetaObject::invokeMethod(item, "onMpvEvents", Qt::QueuedConnection);
}

class MpvRenderer : public QQuickFramebufferObject::Renderer {
public:
    explicit MpvRenderer(MpvVideoItem* item)
        : m_item(item) {
    }

    ~MpvRenderer() override {
        if ((m_item != nullptr) && (m_item->renderContext() != nullptr)) {
            mpv_render_context_free(m_item->renderContext());
            m_item->setRenderContext(nullptr);
        }
    }

    QOpenGLFramebufferObject* createFramebufferObject(
        const QSize& size) override {
        if ((m_item != nullptr) && (m_item->mpvHandle() != nullptr)
            && (m_item->renderContext() == nullptr)) {
            mpv_opengl_init_params glInit{getProcAddressMpv, nullptr};
            mpv_render_param params[] = {
                {MPV_RENDER_PARAM_API_TYPE,
                 const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
                {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
                {MPV_RENDER_PARAM_INVALID, nullptr}};
            mpv_render_context* ctx = nullptr;
            if (mpv_render_context_create(&ctx, m_item->mpvHandle(), params)
                >= 0) {
                mpv_render_context_set_update_callback(
                    ctx, onMpvUpdate, m_item);
                m_item->setRenderContext(ctx);
            }
        }
        return QQuickFramebufferObject::Renderer::createFramebufferObject(size);
    }

    void render() override {
        if ((m_item == nullptr) || (m_item->renderContext() == nullptr)) {
            return;
        }
        mpv_render_context* ctx = m_item->renderContext();
        QOpenGLFramebufferObject* fbo = framebufferObject();
        mpv_opengl_fbo mpvFbo{
            static_cast<int>(fbo->handle()), fbo->width(), fbo->height(), 0};
        int flipY = 0;
        mpv_render_param params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &mpvFbo},
                                     {MPV_RENDER_PARAM_FLIP_Y, &flipY},
                                     {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context_render(ctx, params);
        mpv_render_context_report_swap(ctx);
    }

private:
    MpvVideoItem* m_item = nullptr;
};
} // namespace
#else
namespace {
class EmptyRenderer : public QQuickFramebufferObject::Renderer {
public:
    void render() override {
    }
};
} // namespace
#endif

QString MpvVideoItem::resolveYtdlpPath() {
    const auto env = createPlatformEnvironmentBackend();
    const QString dataDir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    if (env) {
        return env->resolveExecutable(QStringLiteral("yt-dlp"),
                                      dataDir,
                                      QCoreApplication::applicationDirPath());
    }
    return QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
}

QString MpvVideoItem::ytdlFormatForQuality(const QString& quality) {
    if (quality == QStringLiteral("highres")
        || quality == QStringLiteral("hd2160")) {
        return QStringLiteral("bestvideo[height<=2160][vcodec^=vp9]+bestaudio/"
                              "bestvideo[height<=2160]+bestaudio/"
                              "best[height<=2160]/bestvideo+bestaudio/best");
    }
    if (quality == QStringLiteral("hd1440")) {
        return QStringLiteral("bestvideo[height<=1440][vcodec^=vp9]+bestaudio/"
                              "bestvideo[height<=1440]+bestaudio/"
                              "best[height<=1440]/bestvideo+bestaudio/best");
    }
    if (quality == QStringLiteral("hd1080")) {
        return QStringLiteral("bestvideo[height<=1080][vcodec^=avc]+bestaudio/"
                              "bestvideo[height<=1080][vcodec^=vp9]+bestaudio/"
                              "bestvideo[height<=1080]+bestaudio/"
                              "best[height<=1080]/bestvideo+bestaudio/best");
    }
    if (quality == QStringLiteral("hd720")) {
        return QStringLiteral("bestvideo[height<=720][vcodec^=avc]+bestaudio/"
                              "bestvideo[height<=720]+bestaudio/"
                              "best[height<=720]/bestvideo+bestaudio/best");
    }
    if (quality == QStringLiteral("large")) {
        return QStringLiteral("bestvideo[height<=480][vcodec^=avc]+bestaudio/"
                              "bestvideo[height<=480]+bestaudio/"
                              "best[height<=480]/bestvideo+bestaudio/best");
    }
    if (quality == QStringLiteral("medium")) {
        return QStringLiteral("bestvideo[height<=360][vcodec^=avc]+bestaudio/"
                              "bestvideo[height<=360]+bestaudio/"
                              "best[height<=360]/bestvideo+bestaudio/best");
    }
    if (quality == QStringLiteral("small")) {
        return QStringLiteral("bestvideo[height<=240][vcodec^=avc]+bestaudio/"
                              "bestvideo[height<=240]+bestaudio/"
                              "best[height<=240]/bestvideo+bestaudio/best");
    }
    // Auto: prefer hardware-friendly H.264/VP9 up to 1080p, falling back to any
    // playable format
    return QStringLiteral("bestvideo[height<=1080][vcodec^=avc]+bestaudio/"
                          "bestvideo[height<=1080][vcodec^=vp9]+bestaudio/"
                          "bestvideo[height<=1080]+bestaudio/"
                          "best[height<=1080]/bestvideo+bestaudio/best");
}

MpvVideoItem::MpvVideoItem(QQuickItem* parent)
    : QQuickFramebufferObject(parent)
    , m_ytdlpPath(resolveYtdlpPath()) {
    setMirrorVertically(false);
    setTextureFollowsItemSize(true);

#ifdef HAVE_LIBMPV
    std::setlocale(LC_NUMERIC, "C");
    m_mpv = mpv_create();
    if (m_mpv == nullptr) {
        return;
    }

    mpv_set_option_string(m_mpv, "terminal", "no");
    mpv_set_option_string(m_mpv, "msg-level", "all=warn");
    mpv_set_option_string(m_mpv, "vo", "libmpv");
    mpv_set_option_string(m_mpv, "hwdec", "auto-safe");
    mpv_set_option_string(m_mpv, "framedrop", "vo");
    mpv_set_option_string(m_mpv, "video-sync", "audio");
    // Lightweight rendering defaults to minimize GPU shader load
    mpv_set_option_string(m_mpv, "scale", "bilinear");
    mpv_set_option_string(m_mpv, "dscale", "bilinear");
    mpv_set_option_string(m_mpv, "cscale", "bilinear");
    mpv_set_option_string(m_mpv, "deband", "no");
    mpv_set_option_string(m_mpv, "dither-depth", "no");
    mpv_set_option_string(m_mpv, "keep-open", "no");
    mpv_set_option_string(m_mpv, "cache", "yes");
    mpv_set_option_string(m_mpv, "cache-pause-initial", "yes");
    mpv_set_option_string(m_mpv, "cache-pause-wait", "0.2");
    mpv_set_option_string(m_mpv, "demuxer-max-bytes", "128MiB");
    mpv_set_option_string(m_mpv, "demuxer-max-back-bytes", "64MiB");
    mpv_set_option_string(m_mpv, "audio-buffer", "0.1");
    mpv_set_option_string(m_mpv, "pulse-buffer", "50");
    mpv_set_option_string(m_mpv, "pause", "yes");
    mpv_set_option_string(m_mpv, "network-timeout", "15");
    mpv_set_option_string(m_mpv,
                          "demuxer-lavf-o",
                          "reconnect=1,reconnect_streamed=1,reconnect_delay_"
                          "max=5");
    mpv_set_option_string(m_mpv, "ytdl", "yes");
    mpv_set_option_string(m_mpv, "ytdl-raw-options", "no-playlist=");
    mpv_set_option_string(m_mpv, "sub-auto", "all");
    mpv_set_option_string(m_mpv, "sub-visibility", "yes");
    mpv_set_option_string(m_mpv,
                          "ytdl-format",
                          ytdlFormatForQuality(m_quality).toUtf8().constData());

    if (!m_ytdlpPath.isEmpty()) {
        const QString opt = QStringLiteral("ytdl_hook-ytdl_path=%1")
                                .arg(m_ytdlpPath);
        mpv_set_option_string(m_mpv, "script-opts", opt.toUtf8().constData());
    }

    mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "track-list", MPV_FORMAT_NODE);
    mpv_set_wakeup_callback(m_mpv, onMpvWakeup, this);

    if (mpv_initialize(m_mpv) < 0) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

MpvVideoItem::~MpvVideoItem() {
    if (m_formatsProc != nullptr) {
        m_formatsProc->kill();
        m_formatsProc->deleteLater();
        m_formatsProc = nullptr;
    }
#ifdef HAVE_LIBMPV
    if (m_mpvGl != nullptr) {
        mpv_render_context_free(m_mpvGl);
        m_mpvGl = nullptr;
    }
    if (m_mpv != nullptr) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
#endif
}

bool MpvVideoItem::mpvAvailable() const {
#ifdef HAVE_LIBMPV
    return m_mpv != nullptr;
#else
    return false;
#endif
}

QQuickFramebufferObject::Renderer* MpvVideoItem::createRenderer() const {
#ifdef HAVE_LIBMPV
    return new MpvRenderer(const_cast<MpvVideoItem*>(this));
#else
    return new EmptyRenderer();
#endif
}

#ifdef HAVE_LIBMPV
void MpvVideoItem::scheduleRender() {
    if (!isVisible()) {
        return;
    }
    QQuickWindow* win = window();
    if (win == nullptr || !win->isVisible()
        || win->windowState() == Qt::WindowMinimized) {
        return;
    }
    update();
}

void MpvVideoItem::setMpvProperty(const char* name, const QVariant& value) {
    if (m_mpv == nullptr) {
        return;
    }
    if (value.typeId() == QMetaType::Bool) {
        int flag = value.toBool() ? 1 : 0;
        mpv_set_property_async(m_mpv, 0, name, MPV_FORMAT_FLAG, &flag);
    } else if (value.typeId() == QMetaType::Double
               || value.typeId() == QMetaType::Float) {
        double d = value.toDouble();
        mpv_set_property_async(m_mpv, 0, name, MPV_FORMAT_DOUBLE, &d);
    } else if (value.typeId() == QMetaType::Int) {
        double d = static_cast<double>(value.toInt());
        mpv_set_property_async(m_mpv, 0, name, MPV_FORMAT_DOUBLE, &d);
    } else {
        const QByteArray utf8 = value.toString().toUtf8();
        const char* str = utf8.constData();
        mpv_set_property_async(m_mpv, 0, name, MPV_FORMAT_STRING, &str);
    }
}

void MpvVideoItem::handleMpvEvent(mpv_event* event) {
    if (event == nullptr) {
        return;
    }
    switch (event->event_id) {
    case MPV_EVENT_PROPERTY_CHANGE: {
        auto* prop = static_cast<mpv_event_property*>(event->data);
        if ((prop == nullptr) || (prop->name == nullptr)) {
            break;
        }
        const QByteArray name(prop->name);
        if (name == "pause" && prop->format == MPV_FORMAT_FLAG) {
            const bool playing = !m_videoId.isEmpty()
                && (*static_cast<int*>(prop->data) == 0);
            if (m_isPlaying != playing) {
                m_isPlaying = playing;
                emit isPlayingChanged(playing);
                emit playbackStateChanged(
                    m_isPlaying, m_currentTime, m_duration);
            }
        } else if (name == "time-pos" && prop->format == MPV_FORMAT_DOUBLE) {
            m_currentTime = *static_cast<double*>(prop->data);
            if (m_lastEmittedTime < 0.0
                || qFabs(m_currentTime - m_lastEmittedTime) >= 0.25) {
                m_lastEmittedTime = m_currentTime;
                emit currentTimeChanged(m_currentTime);
                emit playbackStateChanged(
                    m_isPlaying, m_currentTime, m_duration);
            }
        } else if (name == "duration" && prop->format == MPV_FORMAT_DOUBLE) {
            m_duration = *static_cast<double*>(prop->data);
            emit durationChanged(m_duration);
            emit playbackStateChanged(m_isPlaying, m_currentTime, m_duration);
        } else if (name == "track-list" && prop->format == MPV_FORMAT_NODE) {
            auto* node = static_cast<mpv_node*>(prop->data);
            QVariantList tracks;
            if (node->format == MPV_FORMAT_NODE_ARRAY
                && (node->u.list != nullptr)) {
                for (int i = 0; i < node->u.list->num; ++i) {
                    const mpv_node& item = node->u.list->values[i];
                    if (item.format != MPV_FORMAT_NODE_MAP
                        || (item.u.list == nullptr)) {
                        continue;
                    }
                    QVariantMap tm;
                    for (int j = 0; j < item.u.list->num; ++j) {
                        const QString k = QString::fromUtf8(
                            item.u.list->keys[j]);
                        const mpv_node& v = item.u.list->values[j];
                        if (v.format == MPV_FORMAT_STRING) {
                            tm.insert(k, QString::fromUtf8(v.u.string));
                        } else if (v.format == MPV_FORMAT_INT64) {
                            tm.insert(k, static_cast<qlonglong>(v.u.int64));
                        } else if (v.format == MPV_FORMAT_FLAG) {
                            tm.insert(k, v.u.flag != 0);
                        }
                    }
                    tracks.append(tm);
                }
            }
            applyTrackList(tracks);
        }
        break;
    }
    case MPV_EVENT_END_FILE: {
        auto* ef = static_cast<mpv_event_end_file*>(event->data);
        if ((ef != nullptr) && ef->reason == MPV_END_FILE_REASON_EOF) {
            m_isPlaying = false;
            emit isPlayingChanged(false);
            emit videoEnded();
        } else if ((ef != nullptr) && ef->reason == MPV_END_FILE_REASON_ERROR) {
            const QString errStr = QString::fromUtf8(
                mpv_error_string(ef->error));
            emit errorOccurred(QStringLiteral("mpv error: %1 (if this is a "
                                              "YouTube format error, try "
                                              "updating yt-dlp)")
                                   .arg(errStr));
        }
        break;
    }
    default: break;
    }
}

void MpvVideoItem::applyTrackList(const QVariant& trackList) {
    const QVariantList tracks = trackList.toList();
    QVariantList captions;
    QString activeCaption = QStringLiteral("off");

    for (const QVariant& tv : tracks) {
        const QVariantMap tm = tv.toMap();
        const QString type = tm.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("sub")) {
            const QString id = QString::number(
                tm.value(QStringLiteral("id")).toInt());
            const QString lang = tm.value(QStringLiteral("lang")).toString();
            const QString title = tm.value(QStringLiteral("title")).toString();
            const QString label = !title.isEmpty()
                ? title
                : (!lang.isEmpty() ? lang : QStringLiteral("Track %1").arg(id));
            QVariantMap cap;
            cap.insert(QStringLiteral("id"), id);
            cap.insert(QStringLiteral("label"), label);
            captions.append(cap);
            if (tm.value(QStringLiteral("selected")).toBool()) {
                activeCaption = id;
            }
        }
    }

    if (captions != m_availableCaptions) {
        if (!captions.isEmpty()) {
            m_availableCaptions = captions;
            emit captionInfoChanged(activeCaption, m_availableCaptions);
        }
    }
    if (m_captionLang != QStringLiteral("off")
        && activeCaption == QStringLiteral("off") && !captions.isEmpty()) {
        // Select the loaded subtitle track when a caption language was
        // requested
        const QString firstId = captions.first()
                                    .toMap()
                                    .value(QStringLiteral("id"))
                                    .toString();
        if (!firstId.isEmpty()) {
            setMpvProperty("sid", firstId);
            emit captionInfoChanged(firstId, m_availableCaptions);
        }
    }
}
#endif

void MpvVideoItem::onMpvEvents() {
#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        return;
    }
    while (m_mpv != nullptr) {
        mpv_event* event = mpv_wait_event(m_mpv, 0);
        if ((event == nullptr) || event->event_id == MPV_EVENT_NONE) {
            break;
        }
        handleMpvEvent(event);
    }
#endif
}

void MpvVideoItem::loadVideo(const QString& videoId,
                             double startSeconds,
                             const QString& quality,
                             const QString& captionLang,
                             const QString& cookiesFile) {
    m_videoId = videoId.trimmed();
    m_quality = quality.isEmpty() ? QStringLiteral("auto") : quality;
    m_captionLang = captionLang.isEmpty() ? QStringLiteral("off") : captionLang;
    m_cookiesFile = cookiesFile;
    m_lastEmittedTime = -1.0;
    m_ytdlpPath = resolveYtdlpPath();
    emit ytdlpPathChanged(m_ytdlpPath);

    if (m_videoId.isEmpty()) {
        stop();
        return;
    }

    // Fetch real available video qualities asynchronously via yt-dlp -j
    const int reqId = ++m_formatsRequestId;
    if (m_formatsProc != nullptr) {
        m_formatsProc->kill();
        m_formatsProc->deleteLater();
        m_formatsProc = nullptr;
    }
    if (!m_ytdlpPath.isEmpty()) {
        auto* proc = new QProcess(this);
        m_formatsProc = proc;
        connect(proc,
                &QProcess::errorOccurred,
                this,
                [this, proc](QProcess::ProcessError err) {
                    if (err == QProcess::FailedToStart) {
                        if (m_formatsProc == proc)
                            m_formatsProc = nullptr;
                        proc->deleteLater();
                    }
                });
        QStringList args = {QStringLiteral("-J"),
                            QStringLiteral("--no-playlist"),
                            QStringLiteral("--no-warnings"),
                            QStringLiteral("--skip-download")};
        if (!m_cookiesFile.isEmpty() && QFile::exists(m_cookiesFile)) {
            args << QStringLiteral("--cookies") << m_cookiesFile;
        }
        args << QStringLiteral("https://www.youtube.com/watch?v=%1")
                    .arg(m_videoId);
        connect(
            proc,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this, proc, reqId](int exitCode, QProcess::ExitStatus) {
                if (m_formatsProc == proc) {
                    m_formatsProc = nullptr;
                }
                const QByteArray out = proc->readAllStandardOutput();
                proc->deleteLater();
                if (exitCode != 0 || reqId != m_formatsRequestId) {
                    return;
                }
                const QJsonDocument doc = QJsonDocument::fromJson(out);
                if (!doc.isObject()) {
                    return;
                }
                const QJsonArray formats = doc.object()
                                               .value(QStringLiteral("formats"))
                                               .toArray();
                QSet<int> buckets;
                for (const QJsonValue& fv : formats) {
                    const QJsonObject fm = fv.toObject();
                    const QString vcodec = fm.value(QStringLiteral("vcodec"))
                                               .toString();
                    if (vcodec.isEmpty() || vcodec == QStringLiteral("none")) {
                        continue;
                    }
                    const int h = fm.value(QStringLiteral("height")).toInt();
                    if (h >= 2160)
                        buckets.insert(2160);
                    else if (h >= 1440)
                        buckets.insert(1440);
                    else if (h >= 1080)
                        buckets.insert(1080);
                    else if (h >= 720)
                        buckets.insert(720);
                    else if (h >= 480)
                        buckets.insert(480);
                    else if (h >= 360)
                        buckets.insert(360);
                    else if (h >= 240)
                        buckets.insert(240);
                }
                QList<int> sorted = buckets.values();
                std::sort(sorted.begin(), sorted.end(), std::greater<int>());
                QVariantList qList;
                for (int h : sorted) {
                    if (h == 2160)
                        qList.append(QStringLiteral("hd2160"));
                    else if (h == 1440)
                        qList.append(QStringLiteral("hd1440"));
                    else if (h == 1080)
                        qList.append(QStringLiteral("hd1080"));
                    else if (h == 720)
                        qList.append(QStringLiteral("hd720"));
                    else if (h == 480)
                        qList.append(QStringLiteral("large"));
                    else if (h == 360)
                        qList.append(QStringLiteral("medium"));
                    else if (h == 240)
                        qList.append(QStringLiteral("small"));
                }
                if (!qList.isEmpty()) {
                    m_availableQualities = qList;
                    emit qualityInfoChanged(m_quality, m_availableQualities);
                }

                // Extract available subtitle/CC tracks from the same yt-dlp -J
                // JSON
                QVariantList caps;
                QSet<QString> seenLangs;
                auto addCapObj = [&caps, &seenLangs](const QJsonObject& obj,
                                                     bool isAuto) {
                    for (auto it = obj.constBegin(); it != obj.constEnd();
                         ++it) {
                        const QString code = it.key().trimmed();
                        if (code.isEmpty() || seenLangs.contains(code)) {
                            continue;
                        }
                        if (isAuto && code != QLatin1String("en")
                            && code != QLatin1String("en-orig")) {
                            continue;
                        }
                        QString name = code;
                        QString bestUrl;
                        int bestRank = 999;
                        const QJsonArray arr = it.value().toArray();
                        for (const QJsonValue& fv : arr) {
                            const QJsonObject fo = fv.toObject();
                            const QString n = fo.value(QStringLiteral("name"))
                                                  .toString()
                                                  .trimmed();
                            if (!n.isEmpty() && name == code) {
                                name = n;
                            }
                            const QString u = fo.value(QStringLiteral("url"))
                                                  .toString()
                                                  .trimmed();
                            if (u.isEmpty()) {
                                continue;
                            }
                            const QString ext = fo.value(QStringLiteral("ext"))
                                                    .toString()
                                                    .toLower();
                            int rank = 50;
                            if (ext == QLatin1String("vtt")) {
                                rank = 1;
                            } else if (ext == QLatin1String("srt")) {
                                rank = 2;
                            } else if (ext == QLatin1String("ttml")) {
                                rank = 3;
                            } else if (ext == QLatin1String("ass")) {
                                rank = 4;
                            }
                            if (rank < bestRank) {
                                bestRank = rank;
                                bestUrl = u;
                            }
                        }
                        if (isAuto) {
                            name += QStringLiteral(" (auto)");
                        }
                        if (bestUrl.isEmpty()) {
                            continue;
                        }
                        seenLangs.insert(code);
                        QVariantMap cap;
                        cap.insert(QStringLiteral("id"), code);
                        cap.insert(QStringLiteral("label"), name);
                        cap.insert(QStringLiteral("url"), bestUrl);
                        caps.append(cap);
                    }
                };
                addCapObj(
                    doc.object().value(QStringLiteral("subtitles")).toObject(),
                    false);
                addCapObj(doc.object()
                              .value(QStringLiteral("automatic_captions"))
                              .toObject(),
                          true);
                if (!caps.isEmpty() && caps != m_availableCaptions) {
                    m_availableCaptions = caps;
                    emit captionInfoChanged(m_captionLang, m_availableCaptions);
                }
            });
        // Defer the secondary yt-dlp -J format probe so it doesn't compete
        // with libmpv's own ytdl_hook during video startup.
        QPointer<QProcess> safeProc(proc);
        QTimer::singleShot(3500, this, [this, safeProc, reqId, args]() {
            if (!safeProc || reqId != m_formatsRequestId
                || m_formatsProc != safeProc.data()) {
                return;
            }
            safeProc->start(m_ytdlpPath, args);
        });
    }

#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        emit errorOccurred(QStringLiteral("libmpv failed to initialize."));
        return;
    }
    if (m_ytdlpPath.isEmpty()) {
        emit errorOccurred(QStringLiteral("yt-dlp not found. Install yt-dlp to "
                                          "play YouTube videos."));
        return;
    }
    setMpvProperty("script-opts",
                   QStringLiteral("ytdl_hook-ytdl_path=%1").arg(m_ytdlpPath));
    setMpvProperty("ytdl-format", ytdlFormatForQuality(m_quality));

    QStringList rawOpts = {QStringLiteral("no-playlist=")};
    if (!m_cookiesFile.isEmpty() && QFile::exists(m_cookiesFile)) {
        rawOpts << QStringLiteral("cookies=%1").arg(m_cookiesFile);
    }
    if (m_captionLang != QStringLiteral("off")) {
        rawOpts << QStringLiteral("write-sub=");
        rawOpts << QStringLiteral("write-auto-sub=");
        rawOpts << QStringLiteral("sub-langs=%1").arg(m_captionLang);
    }
    setMpvProperty("ytdl-raw-options", rawOpts.join(QLatin1Char(',')));

    if (startSeconds > 0.0) {
        setMpvProperty("start", QString::number(startSeconds, 'f', 1));
    } else {
        setMpvProperty("start", QStringLiteral("0"));
    }

    const QString url = QStringLiteral("https://www.youtube.com/watch?v=%1")
                            .arg(m_videoId);
    const QByteArray urlUtf8 = url.toUtf8();
    const char* cmd[] = {"loadfile", urlUtf8.constData(), "replace", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    setMpvProperty("af", m_audioFilter);
    m_isPlaying = true;
    emit isPlayingChanged(true);
    setMpvProperty("pause", false);
#else
    emit errorOccurred(QStringLiteral("libmpv is not compiled into this build. "
                                      "Install mpv-devel / libmpv-dev and "
                                      "rebuild."));
#endif
}

void MpvVideoItem::play() {
    if (!m_isPlaying) {
        m_isPlaying = true;
        emit isPlayingChanged(true);
        emit playbackStateChanged(true, m_currentTime, m_duration);
    }
#ifdef HAVE_LIBMPV
    setMpvProperty("pause", false);
#endif
}

void MpvVideoItem::pause() {
    if (m_isPlaying) {
        m_isPlaying = false;
        emit isPlayingChanged(false);
        emit playbackStateChanged(false, m_currentTime, m_duration);
    }
#ifdef HAVE_LIBMPV
    setMpvProperty("pause", true);
#endif
}

void MpvVideoItem::stop() {
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const char* cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#endif
    m_isPlaying = false;
    m_currentTime = 0.0;
    emit isPlayingChanged(false);
    emit currentTimeChanged(0.0);
    emit playbackStateChanged(false, 0.0, m_duration);
}

void MpvVideoItem::seekTo(double seconds) {
#ifdef HAVE_LIBMPV
    if (m_mpv != nullptr) {
        const QByteArray pos = QString::number(qMax(0.0, seconds), 'f', 2)
                                   .toUtf8();
        const char* cmd[] = {"seek", pos.constData(), "absolute", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
#else
    Q_UNUSED(seconds);
#endif
}

void MpvVideoItem::setVolume(int vol) {
    const int clamped = qBound(0, vol, 100);
    if (m_volume != clamped) {
        m_volume = clamped;
        emit volumeChanged(clamped);
    }
#ifdef HAVE_LIBMPV
    setMpvProperty("volume", static_cast<double>(clamped));
#endif
}

void MpvVideoItem::setPlaybackSpeed(double rate) {
    const double clamped = qBound(0.25, rate, 3.0);
    if (!qFuzzyCompare(m_playbackSpeed, clamped)) {
        m_playbackSpeed = clamped;
        emit playbackSpeedChanged(clamped);
    }
#ifdef HAVE_LIBMPV
    setMpvProperty("speed", clamped);
#endif
}

void MpvVideoItem::setQuality(const QString& quality) {
    m_quality = quality.isEmpty() ? QStringLiteral("auto") : quality;
#ifdef HAVE_LIBMPV
    setMpvProperty("ytdl-format", ytdlFormatForQuality(m_quality));
    if (!m_videoId.isEmpty()) {
        loadVideo(
            m_videoId, m_currentTime, m_quality, m_captionLang, m_cookiesFile);
    }
#endif
}

void MpvVideoItem::setCaption(const QString& captionId) {
    m_captionLang = captionId.isEmpty() ? QStringLiteral("off") : captionId;
#ifdef HAVE_LIBMPV
    if (m_mpv == nullptr) {
        return;
    }
    if (m_captionLang == QStringLiteral("off")) {
        setMpvProperty("sid", QStringLiteral("no"));
        setMpvProperty("sub-visibility", QStringLiteral("no"));
        return;
    }
    bool isNumeric = false;
    m_captionLang.toInt(&isNumeric);
    if (isNumeric) {
        setMpvProperty("sid", m_captionLang);
        setMpvProperty("sub-visibility", QStringLiteral("yes"));
        return;
    }
    // Load the subtitle URL directly via mpv's sub-add (instant, no reload)
    for (const QVariant& v : m_availableCaptions) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == m_captionLang) {
            const QString url = m.value(QStringLiteral("url")).toString();
            const QString label = m.value(QStringLiteral("label")).toString();
            if (!url.isEmpty()) {
                setMpvProperty("sub-visibility", QStringLiteral("yes"));
                const QByteArray urlB = url.toUtf8();
                const QByteArray lblB = label.toUtf8();
                const QByteArray langB = m_captionLang.toUtf8();
                const char* cmd[] = {"sub-add",
                                     urlB.constData(),
                                     "select",
                                     lblB.constData(),
                                     langB.constData(),
                                     nullptr};
                mpv_command_async(m_mpv, 0, cmd);
                return;
            }
        }
    }
#endif
}

void MpvVideoItem::setAudioFilter(const QString& af) {
    if (m_audioFilter == af) {
        return;
    }
    m_audioFilter = af;
    emit audioFilterChanged(m_audioFilter);
#ifdef HAVE_LIBMPV
    setMpvProperty("af", m_audioFilter);
#endif
}
