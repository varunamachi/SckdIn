#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickAsyncImageProvider>
#include <QString>

/**
 * Shared thread-safe in-memory image cache exposed to QML via:
 *   - Image provider: "image://thumbcache/<percent-encoded-url>"
 *   - Context helper: thumbnailCache.url(rawUrl)
 *
 * Cached thumbnails are served directly from memory with zero network requests,
 * so only newly seen channels/videos trigger downloads.
 */
class ThumbnailCache : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int cachedCount READ cachedCount NOTIFY statsChanged)
    Q_PROPERTY(int hits READ hits NOTIFY statsChanged)
    Q_PROPERTY(int misses READ misses NOTIFY statsChanged)

public:
    explicit ThumbnailCache(int maxCostBytes = 64 * 1024 * 1024, QObject *parent = nullptr);

    Q_INVOKABLE QString url(const QString &remoteUrl) const;
    Q_INVOKABLE void clear();

    bool contains(const QString &remoteUrl) const;
    bool lookup(const QString &remoteUrl, QImage &outImage) const;
    void insert(const QString &remoteUrl, const QImage &image);

    int cachedCount() const;
    int hits() const { return m_hits; }
    int misses() const { return m_misses; }

signals:
    void statsChanged();

private:
    mutable QMutex m_mutex;
    mutable QCache<QString, QImage> m_cache;
    mutable int m_hits = 0;
    mutable int m_misses = 0;
};

class ThumbnailCacheProvider : public QQuickAsyncImageProvider
{
public:
    explicit ThumbnailCacheProvider(ThumbnailCache *cache);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    ThumbnailCache *m_cache = nullptr;
};
