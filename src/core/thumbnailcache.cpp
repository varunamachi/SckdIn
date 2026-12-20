#include "thumbnailcache.h"

#include <QDebug>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace {
class CachedImageResponse : public QQuickImageResponse
{
public:
    CachedImageResponse(ThumbnailCache *cache, const QString &remoteUrl, const QSize &requestedSize)
        : m_cache(cache)
        , m_remoteUrl(remoteUrl)
        , m_requestedSize(requestedSize)
    {
        if (m_remoteUrl.isEmpty() || (!m_remoteUrl.startsWith("http://") && !m_remoteUrl.startsWith("https://"))) {
            qWarning() << "ThumbnailCache: invalid URL:" << m_remoteUrl;
            finishWithError(QStringLiteral("Invalid thumbnail URL"));
            return;
        }

        QImage hit;
        if (m_cache && m_cache->lookup(m_remoteUrl, hit)) {
            m_image = (m_requestedSize.isValid() && !m_requestedSize.isEmpty())
                ? hit.scaled(m_requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                : hit;
            emit finished();
            return;
        }

        auto *nam = new QNetworkAccessManager(this);
        QNetworkRequest req((QUrl(m_remoteUrl)));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
        req.setTransferTimeout(10000);

        QNetworkReply *reply = nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "ThumbnailCache: download failed for" << m_remoteUrl << ":" << reply->errorString();
                finishWithError(reply->errorString());
                return;
            }
            const QByteArray bytes = reply->readAll();
            QImage img;
            if (!img.loadFromData(bytes)) {
                qWarning() << "ThumbnailCache: image decode failed for" << m_remoteUrl;
                finishWithError(QStringLiteral("Failed to decode thumbnail image"));
                return;
            }
            if (m_cache) {
                m_cache->insert(m_remoteUrl, img);
            }
            m_image = (m_requestedSize.isValid() && !m_requestedSize.isEmpty())
                ? img.scaled(m_requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                : img;
            emit finished();
        });
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return m_image.isNull() ? nullptr : QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override
    {
        return m_error;
    }

private:
    void finishWithError(const QString &err)
    {
        m_error = err;
        emit finished();
    }

    ThumbnailCache *m_cache = nullptr;
    QString m_remoteUrl;
    QSize m_requestedSize;
    QImage m_image;
    QString m_error;
};
} // namespace

ThumbnailCache::ThumbnailCache(int maxCostBytes, QObject *parent)
    : QObject(parent)
    , m_cache(maxCostBytes)
{
}

QString ThumbnailCache::url(const QString &remoteUrl) const
{
    QString u = remoteUrl.trimmed();
    if (u.isEmpty()) {
        return {};
    }
    if (u.startsWith("//")) {
        u.prepend("https:");
    }
    if (!u.startsWith("http://") && !u.startsWith("https://")) {
        return u;
    }
    return QStringLiteral("image://thumbcache/") + QString::fromUtf8(QUrl::toPercentEncoding(u));
}

void ThumbnailCache::clear()
{
    QMutexLocker locker(&m_mutex);
    m_cache.clear();
    m_hits = 0;
    m_misses = 0;
    locker.unlock();
    emit statsChanged();
}

bool ThumbnailCache::contains(const QString &remoteUrl) const
{
    QMutexLocker locker(&m_mutex);
    return m_cache.contains(remoteUrl);
}

bool ThumbnailCache::lookup(const QString &remoteUrl, QImage &outImage) const
{
    bool found = false;
    {
        QMutexLocker locker(&m_mutex);
        if (QImage *img = m_cache.object(remoteUrl)) {
            outImage = *img;
            ++m_hits;
            found = true;
        } else {
            ++m_misses;
        }
    }
    QMetaObject::invokeMethod(const_cast<ThumbnailCache *>(this), &ThumbnailCache::statsChanged, Qt::QueuedConnection);
    return found;
}

void ThumbnailCache::insert(const QString &remoteUrl, const QImage &image)
{
    if (remoteUrl.isEmpty() || image.isNull()) {
        return;
    }
    const int cost = qMax(1, static_cast<int>(image.sizeInBytes()));
    {
        QMutexLocker locker(&m_mutex);
        m_cache.insert(remoteUrl, new QImage(image), cost);
    }
    emit statsChanged();
}

int ThumbnailCache::cachedCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_cache.count();
}

ThumbnailCacheProvider::ThumbnailCacheProvider(ThumbnailCache *cache)
    : m_cache(cache)
{
}

QQuickImageResponse *ThumbnailCacheProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    QString decodedUrl = id;
    if (!decodedUrl.startsWith("http://") && !decodedUrl.startsWith("https://")) {
        decodedUrl = QUrl::fromPercentEncoding(id.toUtf8());
    }
    // Fix collapsed scheme slash if QUrl normalized "https://" -> "https:/"
    if (decodedUrl.startsWith("https:/") && !decodedUrl.startsWith("https://")) {
        decodedUrl.replace(0, 7, "https://");
    } else if (decodedUrl.startsWith("http:/") && !decodedUrl.startsWith("http://")) {
        decodedUrl.replace(0, 6, "http://");
    }
    return new CachedImageResponse(m_cache, decodedUrl, requestedSize);
}
