#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickAsyncImageProvider>
#include <QString>

/**
 * Shared thread-safe in-memory + disk image cache exposed to QML via:
 *   - Image provider: "image://thumbcache/<percent-encoded-url>"
 *   - Context helper: thumbnailCache.url(rawUrl)
 *
 * Cached thumbnails are served directly from memory or disk with zero network
 * requests, so channel thumbnails persist across app restarts.
 */
class ThumbnailCache : public QObject {
    Q_OBJECT
    Q_PROPERTY(int cachedCount READ cachedCount NOTIFY statsChanged)
    Q_PROPERTY(int hits READ hits NOTIFY statsChanged)
    Q_PROPERTY(int misses READ misses NOTIFY statsChanged)
    Q_PROPERTY(int cacheEpoch READ cacheEpoch NOTIFY cacheEpochChanged)

public:
    explicit ThumbnailCache(int maxCostBytes = 64 * 1024 * 1024,
                            QObject* parent = nullptr);

    Q_INVOKABLE QString url(const QString& remoteUrl,
                            const QString& cacheKey = QString()) const;
    Q_INVOKABLE void clear();
    Q_INVOKABLE int clearAudioAddictCache();

    bool contains(const QString& cacheKey) const;
    bool lookup(const QString& cacheKey, QImage& outImage) const;
    void insert(const QString& cacheKey,
                const QImage& image,
                const QByteArray& rawBytes = QByteArray());

    int cachedCount() const;
    int hits() const {
        return m_hits;
    }
    int misses() const {
        return m_misses;
    }
    int cacheEpoch() const {
        return m_cacheEpoch;
    }

signals:
    void statsChanged();
    void cacheEpochChanged();

private:
    QString diskPathForKey(const QString& cacheKey) const;
    void saveToDisk(const QString& cacheKey,
                    const QImage& image,
                    const QByteArray& rawBytes) const;

    QString m_diskCacheDir;
    mutable QMutex m_mutex;
    mutable QCache<QString, QImage> m_cache;
    mutable int m_hits = 0;
    mutable int m_misses = 0;
    int m_cacheEpoch = 0;
};

class ThumbnailCacheProvider : public QQuickAsyncImageProvider {
public:
    explicit ThumbnailCacheProvider(ThumbnailCache* cache);
    QQuickImageResponse* requestImageResponse(
        const QString& id,
        const QSize& requestedSize) override;

private:
    ThumbnailCache* m_cache = nullptr;
};
