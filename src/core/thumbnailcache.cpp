#include "thumbnailcache.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

namespace {
class CachedImageResponse : public QQuickImageResponse {
public:
    CachedImageResponse(ThumbnailCache* cache,
                        const QString& cacheKey,
                        const QString& remoteUrl,
                        const QSize& requestedSize)
        : m_cache(cache)
        , m_cacheKey(cacheKey.isEmpty() ? remoteUrl : cacheKey)
        , m_remoteUrl(remoteUrl)
        , m_requestedSize(requestedSize) {
        if (m_remoteUrl.isEmpty()
            || (!m_remoteUrl.startsWith("http://")
                && !m_remoteUrl.startsWith("https://"))) {
            qWarning() << "ThumbnailCache: invalid URL:" << m_remoteUrl;
            finishWithError(QStringLiteral("Invalid thumbnail URL"));
            return;
        }

        QImage hit;
        if ((m_cache != nullptr) && m_cache->lookup(m_cacheKey, hit)) {
            m_image = (m_requestedSize.isValid() && !m_requestedSize.isEmpty())
                ? hit.scaled(m_requestedSize,
                             Qt::KeepAspectRatioByExpanding,
                             Qt::SmoothTransformation)
                : hit;
            emit finished();
            return;
        }

        auto* nam = new QNetworkAccessManager(this);
        QNetworkRequest req((QUrl(m_remoteUrl)));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
                      "(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36");
        req.setTransferTimeout(10000);

        QNetworkReply* reply = nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "ThumbnailCache: download failed for"
                           << m_remoteUrl << ":" << reply->errorString();
                finishWithError(reply->errorString());
                return;
            }
            const QByteArray bytes = reply->readAll();
            QImage img;
            if (!img.loadFromData(bytes)) {
                qWarning() << "ThumbnailCache: image decode failed for"
                           << m_remoteUrl;
                finishWithError(QStringLiteral("Failed to decode thumbnail "
                                               "image"));
                return;
            }
            if (m_cache) {
                m_cache->insert(m_cacheKey, img, bytes);
            }
            m_image = (m_requestedSize.isValid() && !m_requestedSize.isEmpty())
                ? img.scaled(m_requestedSize,
                             Qt::KeepAspectRatioByExpanding,
                             Qt::SmoothTransformation)
                : img;
            emit finished();
        });
    }

    QQuickTextureFactory* textureFactory() const override {
        return m_image.isNull()
            ? nullptr
            : QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override {
        return m_error;
    }

private:
    void finishWithError(const QString& err) {
        m_error = err;
        emit finished();
    }

    ThumbnailCache* m_cache = nullptr;
    QString m_cacheKey;
    QString m_remoteUrl;
    QSize m_requestedSize;
    QImage m_image;
    QString m_error;
};
} // namespace

ThumbnailCache::ThumbnailCache(int maxCostBytes, QObject* parent)
    : QObject(parent)
    , m_cache(maxCostBytes) {
    const QString baseCache = QStandardPaths::writableLocation(
        QStandardPaths::CacheLocation);
    m_diskCacheDir = QDir(baseCache).filePath(QStringLiteral("thumbnails"));
    QDir().mkpath(m_diskCacheDir);
}

QString ThumbnailCache::diskPathForKey(const QString& cacheKey) const {
    if (m_diskCacheDir.isEmpty() || cacheKey.isEmpty()) {
        return {};
    }
    const QByteArray hash = QCryptographicHash::hash(cacheKey.toUtf8(),
                                                     QCryptographicHash::Sha256)
                                .toHex();
    const QString prefix = cacheKey.startsWith(QLatin1String("aa:"))
        ? QStringLiteral("aa_")
        : QString();
    return QDir(m_diskCacheDir)
        .filePath(prefix + QString::fromLatin1(hash) + QStringLiteral(".img"));
}

void ThumbnailCache::saveToDisk(const QString& cacheKey,
                                const QImage& image,
                                const QByteArray& rawBytes) const {
    const QString path = diskPathForKey(cacheKey);
    if (path.isEmpty()) {
        return;
    }
    QDir().mkpath(m_diskCacheDir);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return;
    }
    if (!rawBytes.isEmpty()) {
        f.write(rawBytes);
    } else {
        image.save(&f, "PNG");
    }
    f.commit();
}

QString ThumbnailCache::url(const QString& remoteUrl,
                            const QString& cacheKey) const {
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
    const QString k = cacheKey.trimmed();
    if (!k.isEmpty()) {
        return QStringLiteral("image://thumbcache/k:")
            + QString::fromUtf8(QUrl::toPercentEncoding(k))
            + QStringLiteral("|")
            + QString::fromUtf8(QUrl::toPercentEncoding(u));
    }
    return QStringLiteral("image://thumbcache/")
        + QString::fromUtf8(QUrl::toPercentEncoding(u));
}

void ThumbnailCache::clear() {
    QMutexLocker locker(&m_mutex);
    m_cache.clear();
    m_hits = 0;
    m_misses = 0;
    const QString dirPath = m_diskCacheDir;
    locker.unlock();
    if (!dirPath.isEmpty()) {
        QDir dir(dirPath);
        if (dir.exists()) {
            dir.removeRecursively();
            QDir().mkpath(dirPath);
        }
    }
    ++m_cacheEpoch;
    emit cacheEpochChanged();
    emit statsChanged();
}

int ThumbnailCache::clearAudioAddictCache() {
    int removedFiles = 0;
    {
        QMutexLocker locker(&m_mutex);
        const QStringList keys = m_cache.keys();
        for (const QString& k : keys) {
            if (k.startsWith(QLatin1String("aa:"))) {
                m_cache.remove(k);
            }
        }
    }
    if (!m_diskCacheDir.isEmpty()) {
        QDir dir(m_diskCacheDir);
        if (dir.exists()) {
            const QStringList files = dir.entryList({QStringLiteral("aa_*."
                                                                    "img")},
                                                    QDir::Files);
            for (const QString& fn : files) {
                if (QFile::remove(dir.filePath(fn))) {
                    ++removedFiles;
                }
            }
        }
    }
    ++m_cacheEpoch;
    emit cacheEpochChanged();
    emit statsChanged();
    return removedFiles;
}

bool ThumbnailCache::contains(const QString& cacheKey) const {
    QMutexLocker locker(&m_mutex);
    if (m_cache.contains(cacheKey)) {
        return true;
    }
    locker.unlock();
    const QString path = diskPathForKey(cacheKey);
    return !path.isEmpty() && QFile::exists(path);
}

bool ThumbnailCache::lookup(const QString& cacheKey, QImage& outImage) const {
    bool found = false;
    {
        QMutexLocker locker(&m_mutex);
        if (QImage* img = m_cache.object(cacheKey)) {
            outImage = *img;
            ++m_hits;
            found = true;
        }
    }

    if (!found) {
        const QString path = diskPathForKey(cacheKey);
        QString loadPath = path;
        if (!loadPath.isEmpty() && !QFile::exists(loadPath)
            && cacheKey.startsWith(QLatin1String("aa:"))) {
            const QByteArray hash = QCryptographicHash::hash(
                                        cacheKey.toUtf8(),
                                        QCryptographicHash::Sha256)
                                        .toHex();
            const QString legacyPath = QDir(m_diskCacheDir)
                                           .filePath(QString::fromLatin1(hash)
                                                     + QStringLiteral(".img"));
            if (QFile::exists(legacyPath)) {
                QFile::rename(legacyPath, path);
                loadPath = QFile::exists(path) ? path : legacyPath;
            }
        }
        if (!loadPath.isEmpty() && QFile::exists(loadPath)) {
            QFile f(loadPath);
            if (f.open(QIODevice::ReadOnly)) {
                QImage diskImg;
                if (diskImg.loadFromData(f.readAll())) {
                    outImage = diskImg;
                    const int cost = qMax(
                        1, static_cast<int>(diskImg.sizeInBytes()));
                    QMutexLocker locker(&m_mutex);
                    m_cache.insert(cacheKey, new QImage(diskImg), cost);
                    ++m_hits;
                    found = true;
                }
            }
        }
    }

    if (!found) {
        QMutexLocker locker(&m_mutex);
        ++m_misses;
    }

    QMetaObject::invokeMethod(const_cast<ThumbnailCache*>(this),
                              &ThumbnailCache::statsChanged,
                              Qt::QueuedConnection);
    return found;
}

void ThumbnailCache::insert(const QString& cacheKey,
                            const QImage& image,
                            const QByteArray& rawBytes) {
    if (cacheKey.isEmpty() || image.isNull()) {
        return;
    }
    const int cost = qMax(1, static_cast<int>(image.sizeInBytes()));
    {
        QMutexLocker locker(&m_mutex);
        m_cache.insert(cacheKey, new QImage(image), cost);
    }
    saveToDisk(cacheKey, image, rawBytes);
    emit statsChanged();
}

int ThumbnailCache::cachedCount() const {
    QMutexLocker locker(&m_mutex);
    return m_cache.count();
}

ThumbnailCacheProvider::ThumbnailCacheProvider(ThumbnailCache* cache)
    : m_cache(cache) {
}

QQuickImageResponse* ThumbnailCacheProvider::requestImageResponse(
    const QString& id,
    const QSize& requestedSize) {
    QString decoded = QUrl::fromPercentEncoding(id.toUtf8());
    QString cacheKey;
    QString decodedUrl = decoded;

    if (decoded.startsWith(QLatin1String("k:"))) {
        const int sepIdx = decoded.indexOf(QLatin1Char('|'));
        if (sepIdx > 2) {
            cacheKey = decoded.mid(2, sepIdx - 2);
            decodedUrl = decoded.mid(sepIdx + 1);
        }
    }

    // Fix collapsed scheme slash if QUrl normalized "https://" -> "https:/"
    if (decodedUrl.startsWith("https:/")
        && !decodedUrl.startsWith("https://")) {
        decodedUrl.replace(0, 7, "https://");
    } else if (decodedUrl.startsWith("http:/")
               && !decodedUrl.startsWith("http://")) {
        decodedUrl.replace(0, 6, "http://");
    }
    if (cacheKey.isEmpty()) {
        cacheKey = decodedUrl;
    }
    return new CachedImageResponse(
        m_cache, cacheKey, decodedUrl, requestedSize);
}
