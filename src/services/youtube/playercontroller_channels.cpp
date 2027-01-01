#include "playercontroller.h"
#include "../../core/debuglog.h"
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

QString PlayerController::loadLastChannelId() const {
    return getConfigValue(QStringLiteral("last_channel_id"), QString());
}

void PlayerController::saveLastChannelId(const QString& channelId) const {
    if (m_followedDb != nullptr) {
        m_followedDb->setConfigValue(QStringLiteral("last_channel_id"),
                                     channelId);
    }
}

void PlayerController::reloadFollowedFromDb(bool autoSelectIfEmpty) {
    m_allFollowedChannels = (m_followedDb != nullptr)
        ? m_followedDb->loadChannels()
        : QVariantList{};
    m_localProgressMap = (m_followedDb != nullptr)
        ? m_followedDb->loadAllVideoProgress()
        : QHash<QString, int>{};
    m_localProgressTimeMap = (m_followedDb != nullptr)
        ? m_followedDb->loadAllVideoProgressTimes()
        : QHash<QString, double>{};
    m_favoriteVideoIds.clear();
    if (m_followedDb != nullptr) {
        const QVariantList favs = m_followedDb->loadFavoriteVideos();
        for (const QVariant& v : favs) {
            m_favoriteVideoIds.insert(v.toMap().value("videoId").toString());
        }
    }
    emit favoritesChanged();
    const QStringList tags = (m_followedDb != nullptr) ? m_followedDb->allTags()
                                                       : QStringList{};
    if (tags != m_allTags) {
        m_allTags = tags;
        emit allTagsChanged();
    }
    if (!m_selectedTag.isEmpty()) {
        bool stillExists = false;
        for (const QString& t : m_allTags) {
            if (t.compare(m_selectedTag, Qt::CaseInsensitive) == 0) {
                stillExists = true;
                m_selectedTag = t;
                break;
            }
        }
        if (!stillExists) {
            m_selectedTag.clear();
            emit selectedTagChanged(m_selectedTag);
        }
    }
    rebuildFilteredFollowedChannels();

    if (autoSelectIfEmpty && m_selectedChannelId.isEmpty()) {
        QString targetId = loadLastChannelId();
        bool valid = (targetId == allLatestChannelId()
                      || targetId == highVolumeChannelId()
                      || targetId == favoritesChannelId()
                      || targetId == historyChannelId()
                      || targetId == searchChannelId());
        if (!valid && !targetId.isEmpty()) {
            for (const QVariant& v : m_allFollowedChannels) {
                if (v.toMap().value("id").toString() == targetId) {
                    valid = true;
                    break;
                }
            }
        }
        if (!valid) {
            targetId = allLatestChannelId();
        }
        m_selectedChannelId = targetId;
        emit selectedChannelIdChanged(m_selectedChannelId);
        if (!m_allFollowedChannels.isEmpty() || targetId == allLatestChannelId()
            || targetId == highVolumeChannelId()
            || targetId == favoritesChannelId()
            || targetId == historyChannelId()
            || targetId == searchChannelId()) {
            selectChannel(targetId);
        }
    }
}

void PlayerController::rebuildFilteredFollowedChannels() {
    QVariantList list;
    // Always add the pseudo channels at the top
    list.append(QVariantMap{
        {"id", allLatestChannelId()},
        {"title", "Latest from Followed"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel",
         m_selectedTag.isEmpty() ? QStringLiteral("All followed channels")
                                 : QStringLiteral("Tag: ") + m_selectedTag},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    list.append(QVariantMap{
        {"id", highVolumeChannelId()},
        {"title", "High Volume"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel",
         QStringLiteral("Latest from high volume channels (last 3 days)")},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    const int favCount = m_favoriteVideoIds.size();
    list.append(QVariantMap{
        {"id", favoritesChannelId()},
        {"title", "Favourites"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel",
         favCount == 1 ? QStringLiteral("1 saved video")
                       : QString("%1 saved videos").arg(favCount)},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    const int histCount = historyVideosCount();
    list.append(QVariantMap{
        {"id", historyChannelId()},
        {"title", "History"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel",
         histCount == 1 ? QStringLiteral("1 recent video")
                        : QString("%1 recent videos").arg(histCount)},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });
    list.append(QVariantMap{
        {"id", searchChannelId()},
        {"title", "Search"},
        {"url", ""},
        {"avatar", ""},
        {"subscribers", ""},
        {"lastPublishedSecs", 0},
        {"lastPublishedLabel", QStringLiteral("Search all of YouTube")},
        {"tags", QStringList{}},
        {"isPseudo", true},
    });

    for (const QVariant& v : m_allFollowedChannels) {
        const QVariantMap ch = v.toMap();
        if (m_selectedTag.isEmpty()) {
            list.append(ch);
            continue;
        }
        const QStringList tags = ch.value("tags").toStringList();
        for (const QString& t : tags) {
            if (t.compare(m_selectedTag, Qt::CaseInsensitive) == 0) {
                list.append(ch);
                break;
            }
        }
    }

    m_followedChannels = list;
    emit followedChannelsChanged();
    emit subscribedChannelsChanged();
}

void PlayerController::setSelectedTag(const QString& tag) {
    const QString cleaned = (tag.compare("All", Qt::CaseInsensitive) == 0)
        ? QString()
        : tag.trimmed();
    if (m_selectedTag == cleaned) {
        return;
    }
    m_selectedTag = cleaned;
    emit selectedTagChanged(m_selectedTag);
    rebuildFilteredFollowedChannels();
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

void PlayerController::moveFollowedChannel(const QString& channelId,
                                           int toRealIndex) {
    if (channelId.isEmpty() || channelId == allLatestChannelId()
        || (m_followedDb == nullptr)) {
        return;
    }
    int fromIdx = -1;
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        if (m_allFollowedChannels[i].toMap().value("id").toString()
            == channelId) {
            fromIdx = i;
            break;
        }
    }
    if (fromIdx == -1) {
        return;
    }
    const int clampedTo = qBound(
        0, toRealIndex, m_allFollowedChannels.size() - 1);
    if (fromIdx == clampedTo) {
        return;
    }
    const QVariant item = m_allFollowedChannels.takeAt(fromIdx);
    m_allFollowedChannels.insert(clampedTo, item);

    QStringList orderedIds;
    orderedIds.reserve(m_allFollowedChannels.size());
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        QVariantMap ch = m_allFollowedChannels[i].toMap();
        ch["sortOrder"] = i;
        m_allFollowedChannels[i] = ch;
        orderedIds.append(ch.value("id").toString());
    }
    m_followedDb->setChannelOrder(orderedIds);
    rebuildFilteredFollowedChannels();
}

void PlayerController::moveFollowedChannelToFilteredIndex(
    const QString& channelId,
    int targetFilteredIndex) {
    if (channelId.isEmpty() || channelId == allLatestChannelId()
        || channelId == favoritesChannelId() || channelId == historyChannelId()
        || (m_followedDb == nullptr)) {
        return;
    }
    int firstReal = 0;
    while (
        firstReal < m_followedChannels.size()
        && m_followedChannels[firstReal].toMap().value("isPseudo").toBool()) {
        ++firstReal;
    }
    const int realCount = m_followedChannels.size() - firstReal;
    if (realCount < 2) {
        return;
    }
    const int clampedFiltered = qBound(
        firstReal, targetFilteredIndex, m_followedChannels.size() - 1);
    const QString targetChannelId = m_followedChannels[clampedFiltered]
                                        .toMap()
                                        .value("id")
                                        .toString();
    if (targetChannelId.isEmpty() || targetChannelId == channelId) {
        return;
    }

    int targetRealIdx = -1;
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        if (m_allFollowedChannels[i].toMap().value("id").toString()
            == targetChannelId) {
            targetRealIdx = i;
            break;
        }
    }
    if (targetRealIdx != -1) {
        moveFollowedChannel(channelId, targetRealIdx);
    }
}

void PlayerController::moveFollowedChannelByOffset(const QString& channelId,
                                                   int delta) {
    if (channelId.isEmpty() || channelId == allLatestChannelId()
        || delta == 0) {
        return;
    }
    // Find current position in the filtered list (excluding pseudo channel at
    // index 0)
    QList<int> realIndices;
    int posInFiltered = -1;
    for (int i = 1; i < m_followedChannels.size(); ++i) {
        const QString
            cid = m_followedChannels[i].toMap().value("id").toString();
        if (cid == channelId) {
            posInFiltered = realIndices.size();
        }
        for (int r = 0; r < m_allFollowedChannels.size(); ++r) {
            if (m_allFollowedChannels[r].toMap().value("id").toString()
                == cid) {
                realIndices.append(r);
                break;
            }
        }
    }
    if (posInFiltered == -1 || realIndices.size() < 2) {
        return;
    }
    const int targetPos = qBound(
        0, posInFiltered + delta, realIndices.size() - 1);
    if (targetPos == posInFiltered) {
        return;
    }
    moveFollowedChannel(channelId, realIndices[targetPos]);
}

void PlayerController::addChannelTag(const QString& channelId,
                                     const QString& tag) {
    if ((m_followedDb == nullptr) || channelId.isEmpty()
        || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->addTagToChannel(channelId, tag);
    reloadFollowedFromDb(false);
}

void PlayerController::removeChannelTag(const QString& channelId,
                                        const QString& tag) {
    if ((m_followedDb == nullptr) || channelId.isEmpty()
        || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->removeTagFromChannel(channelId, tag);
    reloadFollowedFromDb(false);
}

void PlayerController::setChannelTags(const QString& channelId,
                                      const QStringList& tags) {
    if ((m_followedDb == nullptr) || channelId.isEmpty()
        || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->setChannelTags(channelId, tags);
    reloadFollowedFromDb(false);
}

void PlayerController::setChannelExcludeFromLatest(const QString& channelId,
                                                   bool excluded) {
    if ((m_followedDb == nullptr) || channelId.isEmpty()
        || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->setExcludeFromLatest(channelId, excluded);
    m_cachedLatestVideos.clear();
    m_cachedLatestLastLoadSecs = 0;
    m_cachedHighVolumeVideos.clear();
    m_cachedHighVolumeLastLoadSecs = 0;
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

void PlayerController::setChannelHighVolume(const QString& channelId,
                                            bool highVolume) {
    if ((m_followedDb == nullptr) || channelId.isEmpty()
        || channelId == allLatestChannelId()
        || channelId == highVolumeChannelId()) {
        return;
    }
    m_followedDb->setHighVolume(channelId, highVolume);
    m_cachedLatestVideos.clear();
    m_cachedLatestLastLoadSecs = 0;
    m_cachedHighVolumeVideos.clear();
    m_cachedHighVolumeLastLoadSecs = 0;
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

bool PlayerController::isChannelFollowed(const QString& channelId) const {
    for (const QVariant& v : m_allFollowedChannels) {
        if (v.toMap().value("id").toString() == channelId) {
            return true;
        }
    }
    return false;
}

QStringList PlayerController::tagsForChannel(const QString& channelId) const {
    if ((m_followedDb == nullptr) || channelId.isEmpty()) {
        return {};
    }
    return m_followedDb->channelTags(channelId);
}

void PlayerController::clearChannelSearch() {
    m_channelSearchResults.clear();
    emit channelSearchResultsChanged();
    if (m_channelSearchLoading) {
        m_channelSearchLoading = false;
        emit channelSearchLoadingChanged(false);
    }
}

void PlayerController::clearVideoSearch() {
    if (m_videoSearchProc != nullptr) {
        QProcess* old = m_videoSearchProc;
        m_videoSearchProc = nullptr;
        old->disconnect(this);
        old->kill();
        old->deleteLater();
    }
    const bool hadQuery = !m_videoSearchQuery.isEmpty();
    m_videoSearchQuery.clear();
    m_videoSearchResults.clear();
    emit videoSearchResultsChanged();
    if (m_videoSearchLoading) {
        m_videoSearchLoading = false;
        emit videoSearchLoadingChanged(false);
    }
    if (hadQuery) {
        emit videoSearchQueryChanged();
    }
}

void PlayerController::searchVideos(const QString& query) {
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        clearVideoSearch();
        return;
    }

    if (m_videoSearchProc != nullptr) {
        QProcess* old = m_videoSearchProc;
        m_videoSearchProc = nullptr;
        old->disconnect(this);
        old->kill();
        old->deleteLater();
    }

    const QString bin = ytdlpPath();
    if (bin.isEmpty()) {
        addLog(QStringLiteral("Video search requires yt-dlp, which was not "
                              "found."));
        emit toastRequested(QStringLiteral("yt-dlp not found. Update/install "
                                           "it in Settings → YouTube."),
                            true);
        return;
    }

    m_videoSearchQuery = q;
    m_videoSearchResults.clear();
    m_videoSearchLoading = true;
    emit videoSearchQueryChanged();
    emit videoSearchResultsChanged();
    emit videoSearchLoadingChanged(true);

    auto* proc = new QProcess(this);
    m_videoSearchProc = proc;
    connect(proc,
            &QProcess::errorOccurred,
            this,
            [this, proc](QProcess::ProcessError err) {
                if (err == QProcess::FailedToStart) {
                    if (m_videoSearchProc == proc)
                        m_videoSearchProc = nullptr;
                    proc->deleteLater();
                    m_videoSearchLoading = false;
                    emit videoSearchLoadingChanged(false);
                }
            });
    connect(
        proc,
        QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
        this,
        [this, proc, q](int exitCode, QProcess::ExitStatus) {
            const QByteArray stdoutData = proc->readAllStandardOutput();
            const QByteArray stderrData = proc->readAllStandardError();
            if (m_videoSearchProc == proc) {
                m_videoSearchProc = nullptr;
            }
            proc->deleteLater();

            if (m_videoSearchQuery != q) {
                return;
            }

            QVariantList results;
            if (exitCode == 0 && !stdoutData.isEmpty()) {
                const QJsonDocument doc = QJsonDocument::fromJson(stdoutData);
                const QJsonArray entries = doc.object()
                                               .value(QStringLiteral("entries"))
                                               .toArray();
                for (const QJsonValue& val : entries) {
                    const QJsonObject e = val.toObject();
                    const QString vid = e.value(QStringLiteral("id"))
                                            .toString()
                                            .trimmed();
                    if (vid.isEmpty()) {
                        continue;
                    }
                    const QString title = e.value(QStringLiteral("title"))
                                              .toString()
                                              .trimmed();
                    const QString channelTitle = e.value(QStringLiteral("channe"
                                                                        "l"))
                                                     .toString()
                                                     .isEmpty()
                        ? e.value(QStringLiteral("uploader")).toString()
                        : e.value(QStringLiteral("channel")).toString();
                    const QString channelId = e.value(QStringLiteral("channel_"
                                                                     "id"))
                                                  .toString();
                    const double durSecs = e.value(QStringLiteral("duration"))
                                               .toDouble();
                    const QString durText = durSecs > 0.0
                        ? formatTimestamp(durSecs)
                        : QString();
                    QString thumb;
                    const QJsonArray thumbs = e.value(QStringLiteral("thumbnail"
                                                                     "s"))
                                                  .toArray();
                    if (!thumbs.isEmpty()) {
                        thumb = thumbs.last()
                                    .toObject()
                                    .value(QStringLiteral("url"))
                                    .toString();
                    }
                    if (thumb.isEmpty()) {
                        thumb = QStringLiteral("https://i.ytimg.com/vi/%1/"
                                               "hqdefault.jpg")
                                    .arg(vid);
                    }
                    const qint64 viewCount = e.value(QStringLiteral("view_"
                                                                    "count"))
                                                 .toVariant()
                                                 .toLongLong();
                    QString published;
                    if (viewCount >= 1000000) {
                        published = QStringLiteral("%1M views")
                                        .arg(viewCount / 1000000.0, 0, 'f', 1);
                    } else if (viewCount >= 1000) {
                        published = QStringLiteral("%1K views")
                                        .arg(viewCount / 1000);
                    } else if (viewCount > 0) {
                        published = QStringLiteral("%1 views").arg(viewCount);
                    }

                    QVariantMap item;
                    item.insert(QStringLiteral("videoId"), vid);
                    item.insert(QStringLiteral("id"), vid);
                    item.insert(QStringLiteral("title"), title);
                    item.insert(QStringLiteral("channelId"), channelId);
                    item.insert(QStringLiteral("channelTitle"), channelTitle);
                    item.insert(QStringLiteral("thumbnail"), thumb);
                    item.insert(QStringLiteral("duration"), durText);
                    item.insert(QStringLiteral("published"), published);
                    item.insert(QStringLiteral("publishedLabel"), published);
                    item.insert(QStringLiteral("progress"),
                                m_localProgressMap.value(vid, 0));
                    results.append(item);
                }
            } else {
                const QString err = QString::fromUtf8(stderrData).trimmed();
                addLog(QStringLiteral("YouTube video search failed (%1): %2")
                           .arg(exitCode)
                           .arg(err.left(200)));
            }

            m_videoSearchResults = results;
            m_videoSearchLoading = false;
            emit videoSearchResultsChanged();
            emit videoSearchLoadingChanged(false);
        });

    proc->start(bin,
                {QStringLiteral("--flat-playlist"),
                 QStringLiteral("--no-warnings"),
                 QStringLiteral("-J"),
                 QStringLiteral("ytsearch20:") + q});
}

void PlayerController::searchChannels(const QString& query) {
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        clearChannelSearch();
        return;
    }
    m_channelSearchLoading = true;
    emit channelSearchLoadingChanged(true);
    m_channelSearchResults.clear();
    emit channelSearchResultsChanged();

    // Direct channel link, @handle, or UC... channel ID lookup support
    QUrl searchUrl;
    bool isDirectChannelLookup = false;
    static const QRegularExpression ucRe("^(UC[a-zA-Z0-9_-]{20,})$");
    static const QRegularExpression handleRe("^@[a-zA-Z0-9._-]+$");
    static const QRegularExpression ytChannelUrlRe(
        "^(?:https?://)?(?:www\\.|m\\.)?youtube\\.com/((?:channel/"
        "UC[a-zA-Z0-9_-]+)|(?:@[a-zA-Z0-9._-]+)|(?:c/[^/?#]+)|(?:user/[^/"
        "?#]+))",
        QRegularExpression::CaseInsensitiveOption);

    if (const auto um = ytChannelUrlRe.match(q); um.hasMatch()) {
        searchUrl = QUrl(
            QString("https://www.youtube.com/%1").arg(um.captured(1)));
        isDirectChannelLookup = true;
    } else if (ucRe.match(q).hasMatch()) {
        searchUrl = QUrl(QString("https://www.youtube.com/channel/%1").arg(q));
        isDirectChannelLookup = true;
    } else if (handleRe.match(q).hasMatch()) {
        searchUrl = QUrl(QString("https://www.youtube.com/%1").arg(q));
        isDirectChannelLookup = true;
    } else {
        searchUrl = QUrl("https://www.youtube.com/results");
        QUrlQuery uq;
        uq.addQueryItem("search_query", q);
        uq.addQueryItem("sp", "EgIQAg=="); // YouTube filter: Channels
        searchUrl.setQuery(uq);
    }

    QNetworkRequest req(searchUrl);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, "
                  "like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    QNetworkReply* reply = m_nam->get(req);
    connect(
        reply,
        &QNetworkReply::finished,
        this,
        [this, reply, q, isDirectChannelLookup]() {
            reply->deleteLater();
            m_channelSearchLoading = false;
            emit channelSearchLoadingChanged(false);
            if (reply->error() != QNetworkReply::NoError) {
                addLog(QString("Channel search failed (%1): %2")
                           .arg(q, reply->errorString()));
                return;
            }
            const QString html = QString::fromUtf8(reply->readAll());
            const QJsonObject initialData = extractJsonObject(html,
                                                              "ytInitialData "
                                                              "= ");

            QVariantList results;
            if (isDirectChannelLookup && !initialData.isEmpty()) {
                const QJsonObject meta = initialData.value("metadata")
                                             .toObject()
                                             .value("channelMetadataRenderer")
                                             .toObject();
                const QString
                    id = meta.value("externalId").toString().trimmed();
                const QString title = meta.value("title").toString().trimmed();
                QString navUrl = meta.value("vanityChannelUrl")
                                     .toString()
                                     .trimmed();
                if (navUrl.isEmpty()) {
                    navUrl = meta.value("channelUrl").toString().trimmed();
                }
                if (navUrl.startsWith("http://www.youtube.com")) {
                    navUrl = navUrl.mid(
                        QStringLiteral("http://www.youtube.com").size());
                } else if (navUrl.startsWith("https://www.youtube.com")) {
                    navUrl = navUrl.mid(
                        QStringLiteral("https://www.youtube.com").size());
                }
                QString avatar;
                const QJsonArray thumbs = meta.value("avatar")
                                              .toObject()
                                              .value("thumbnails")
                                              .toArray();
                if (!thumbs.isEmpty()) {
                    avatar = thumbs.last().toObject().value("url").toString();
                    if (avatar.startsWith("//")) {
                        avatar.prepend("https:");
                    }
                }
                if (!id.isEmpty() && !title.isEmpty()) {
                    results.append(QVariantMap{
                        {"id", id},
                        {"title", title},
                        {"url", navUrl},
                        {"avatar", avatar},
                        {"subscribers", ""},
                    });
                }
            }
            if (results.isEmpty() && !initialData.isEmpty()) {
                results = extractSubscribedChannels(initialData);
            }
            if (results.isEmpty()) {
                addLog(QString("Channel search '%1': 0 results.").arg(q));
                return;
            }
            // Mark whether each result is already followed
            for (int i = 0; i < results.size(); ++i) {
                QVariantMap m = results[i].toMap();
                m["isFollowed"] = isChannelFollowed(m.value("id").toString());
                results[i] = m;
            }
            m_channelSearchResults = results;
            emit channelSearchResultsChanged();
            addLog(QString("Channel search '%1': %2 results.")
                       .arg(q)
                       .arg(results.size()));
        });
}

void PlayerController::followChannel(const QVariantMap& channel) {
    followChannelWithTags(channel, {});
}

void PlayerController::fetchChannelThumbnail(const QString& channelId) {
    const QString cid = channelId.trimmed();
    if ((m_followedDb == nullptr) || (m_nam == nullptr) || cid.isEmpty()) {
        return;
    }

    QString title;
    QString rawUrl;
    for (const QVariant& v : m_allFollowedChannels) {
        const QVariantMap ch = v.toMap();
        if (ch.value("id").toString() == cid) {
            title = ch.value("title").toString();
            rawUrl = ch.value("url").toString().trimmed();
            break;
        }
    }
    if (title.isEmpty()) {
        title = cid;
    }
    const QUrl chUrl(
        rawUrl.isEmpty()
            ? QString("https://www.youtube.com/channel/%1").arg(cid)
            : rawUrl);

    QNetworkRequest req(chUrl);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) "
                                 "AppleWebKit/537.36 (KHTML, like Gecko) "
                                 "Chrome/131.0.0.0 Safari/537.36"));
    req.setTransferTimeout(10000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cid, title]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || !m_followedDb) {
            emit toastRequested(
                QStringLiteral("Failed to fetch thumbnail for %1").arg(title),
                true);
            return;
        }
        const QByteArray htmlBytes = reply->readAll();
        const QString html = QString::fromUtf8(htmlBytes);
        QString effectiveTitle = title;
        const QString canonicalTitle = SckdYouTube::extractChannelTitleFromHtml(
            htmlBytes);
        bool titleUpdated = false;
        if (!canonicalTitle.isEmpty() && canonicalTitle != effectiveTitle) {
            SCKD_LOG_INFO()
                << "[YouTube] Corrected channel title for" << cid << "from"
                << effectiveTitle << "to" << canonicalTitle;
            effectiveTitle = canonicalTitle;
            m_followedDb->updateChannelTitle(cid, canonicalTitle);
            titleUpdated = true;
        }
        static const QRegularExpression ogImgRe(QStringLiteral("<meta\\s+"
                                                               "property=[\"']"
                                                               "og:image[\"']"
                                                               "\\s+content=["
                                                               "\"']([^\"']+)["
                                                               "\"']"));
        static const QRegularExpression ogImgRevRe(QStringLiteral("<meta\\s+"
                                                                  "content=[\"'"
                                                                  "]([^\"']+)["
                                                                  "\"']\\s+"
                                                                  "property=["
                                                                  "\"']og:"
                                                                  "image[\"'"
                                                                  "]"));
        QRegularExpressionMatch m = ogImgRe.match(html);
        if (!m.hasMatch())
            m = ogImgRevRe.match(html);
        const QString avatarUrl = m.hasMatch() ? m.captured(1).trimmed()
                                               : QString();
        if (avatarUrl.isEmpty()) {
            if (titleUpdated) {
                reloadFollowedFromDb(false);
                emit toastRequested(QStringLiteral("Updated channel name to %1")
                                        .arg(effectiveTitle),
                                    false);
                return;
            }
            emit toastRequested(
                QStringLiteral("No thumbnail found for %1").arg(effectiveTitle),
                true);
            return;
        }
        m_followedDb->upsertChannel(QVariantMap{
            {"id", cid},
            {"title", effectiveTitle},
            {"avatar", avatarUrl},
        });
        reloadFollowedFromDb(false);
        emit toastRequested(titleUpdated ? QStringLiteral("Updated name & "
                                                          "thumbnail for %1")
                                               .arg(effectiveTitle)
                                         : QStringLiteral("Updated thumbnail "
                                                          "for %1")
                                               .arg(effectiveTitle),
                            false);
    });
}

void PlayerController::followChannelWithTags(const QVariantMap& channel,
                                             const QStringList& tags) {
    if (m_followedDb == nullptr) {
        return;
    }
    const QString cid = channel.value("id").toString().trimmed();
    const QString title = channel.value("title").toString().trimmed();
    if (cid.isEmpty() || title.isEmpty()) {
        return;
    }
    const bool inserted = m_followedDb->upsertChannel(channel);
    if (!tags.isEmpty()) {
        m_followedDb->setChannelTags(cid, tags);
    }
    addLog(inserted ? QString("Followed channel: %1").arg(title)
                    : QString("Updated followed channel: %1").arg(title));

    // Fetch channel avatar asynchronously if missing (e.g., followed from video
    // search results)
    if (channel.value("avatar").toString().trimmed().isEmpty()) {
        fetchChannelThumbnail(cid);
    }

    // Update isFollowed flag in search results
    bool searchChanged = false;
    for (int i = 0; i < m_channelSearchResults.size(); ++i) {
        QVariantMap m = m_channelSearchResults[i].toMap();
        if (m.value("id").toString() == cid
            && !m.value("isFollowed").toBool()) {
            m["isFollowed"] = true;
            m_channelSearchResults[i] = m;
            searchChanged = true;
        }
    }
    if (searchChanged) {
        emit channelSearchResultsChanged();
    }

    // Update isFollowed flag in browser history results
    bool histChanged = false;
    for (int i = 0; i < m_browserHistoryResults.size(); ++i) {
        QVariantMap m = m_browserHistoryResults[i].toMap();
        if (m.value("id").toString() == cid
            && !m.value("isFollowed").toBool()) {
            m["isFollowed"] = true;
            m_browserHistoryResults[i] = m;
            histChanged = true;
        }
    }
    if (histChanged) {
        emit browserHistoryResultsChanged();
    }

    reloadFollowedFromDb(false);
    fetchChannelLatestTimestamps();
}

void PlayerController::unfollowChannel(const QString& channelId) {
    if ((m_followedDb == nullptr) || channelId.isEmpty()
        || channelId == allLatestChannelId()) {
        return;
    }
    m_followedDb->removeChannel(channelId);
    addLog(QString("Unfollowed channel: %1").arg(channelId));

    // Update isFollowed flag in search results
    bool searchChanged = false;
    for (int i = 0; i < m_channelSearchResults.size(); ++i) {
        QVariantMap m = m_channelSearchResults[i].toMap();
        if (m.value("id").toString() == channelId
            && m.value("isFollowed").toBool()) {
            m["isFollowed"] = false;
            m_channelSearchResults[i] = m;
            searchChanged = true;
        }
    }
    if (searchChanged) {
        emit channelSearchResultsChanged();
    }

    if (m_selectedChannelId == channelId) {
        m_selectedChannelId = allLatestChannelId();
        emit selectedChannelIdChanged(m_selectedChannelId);
    }
    reloadFollowedFromDb(false);
    if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
    }
}

void PlayerController::mergeAndFinalizeAccountSubscriptions(
    const QVariantList& channels,
    const QString& sourceLabel) {
    // One-way merge: add NEW account subscriptions to local DB, NEVER remove
    // unsubscribed local FCs, and NEVER sync local FCs back to YouTube
    // subscriptions.
    const int added = (m_followedDb != nullptr)
        ? m_followedDb->mergeAccountSubscriptions(channels)
        : 0;
    addLog(QString("Fetched %1 account subscriptions (%2); added %3 new to "
                   "Followed Channels.")
               .arg(channels.size())
               .arg(sourceLabel)
               .arg(added));
    reloadFollowedFromDb(false);
    fetchChannelLatestTimestamps();
}

void PlayerController::refreshSubscriptions() {
    if (m_subscriptionsLoading) {
        return;
    }
    // Sidebar refresh only updates channel upload timestamps; account
    // subscription import is on-demand.
    m_subscriptionsLoading = true;
    emit subscriptionsLoadingChanged(true);
    fetchChannelLatestTimestamps();
}

void PlayerController::syncAccountSubscriptions() {
    if (m_subscriptionsLoading) {
        return;
    }
    if (!m_isSignedIn) {
        addLog("Cannot sync account subscriptions: not signed in.");
        return;
    }
    m_subscriptionsLoading = true;
    emit subscriptionsLoadingChanged(true);

    QNetworkRequest req(QUrl("https://www.youtube.com/feed/channels"));
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, "
                  "like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_subscriptionsLoading = false;
            emit subscriptionsLoadingChanged(false);
            addLog(QString("Subscriptions HTTP fallback (%1)")
                       .arg(reply->errorString()));
            emit subscriptionsFallbackRequested();
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());
        const QJsonObject initialData = extractJsonObject(html,
                                                          "ytInitialData = ");
        const QVariantList channels = initialData.isEmpty()
            ? QVariantList{}
            : extractSubscribedChannels(initialData);
        if (channels.isEmpty()) {
            m_subscriptionsLoading = false;
            emit subscriptionsLoadingChanged(false);
            addLog("Subscriptions: 0 channels returned via HTTP (check "
                   "imported YouTube cookies).");
            emit toastRequested(QStringLiteral("No subscriptions found via "
                                               "HTTP. Try re-importing browser "
                                               "cookies."),
                                true);
            return;
        }
        mergeAndFinalizeAccountSubscriptions(channels, QStringLiteral("HTTP"));
    });
}

void PlayerController::parseSubscriptionsJson(const QString& jsonStr) {
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (!doc.isObject()) {
        return;
    }
    const QVariantList channels = extractSubscribedChannels(doc.object());
    if (channels.isEmpty()) {
        m_subscriptionsLoading = false;
        emit subscriptionsLoadingChanged(false);
        return;
    }
    mergeAndFinalizeAccountSubscriptions(channels, QStringLiteral("WebEngine"));
}

void PlayerController::fetchChannelLatestTimestamps() {
    if (m_allFollowedChannels.isEmpty()) {
        finalizeSubscribedChannels();
        return;
    }
    if (m_timestampsFetchRunning) {
        SCKD_LOG() << "[YouTube:Timestamps] sweep already running, skipping "
                      "duplicate call";
        return;
    }
    m_timestampsFetchRunning = true;

    auto queue = std::make_shared<QStringList>();
    for (int i = 0; i < m_allFollowedChannels.size(); ++i) {
        const QString
            cid = m_allFollowedChannels[i].toMap().value("id").toString();
        if (!cid.isEmpty()) {
            queue->append(cid);
        }
    }
    if (queue->isEmpty()) {
        m_timestampsFetchRunning = false;
        finalizeSubscribedChannels();
        return;
    }

    SCKD_LOG_INFO() << "[YouTube:Timestamps] Starting throttled sweep for"
                    << queue->size() << "channel(s)";

    auto startNext = std::make_shared<std::function<void()>>();
    *startNext = [this, queue, startNext]() {
        if (queue->isEmpty()) {
            m_timestampsFetchRunning = false;
            finalizeSubscribedChannels();
            return;
        }
        const QString cid = queue->takeFirst();
        QNetworkRequest req(QUrl(QString("https://www.youtube.com/feeds/"
                                         "videos.xml?channel_id=%1")
                                     .arg(cid)));
        // Respect YouTube's 15-min CDN cache (cache-control: max-age=900)
        // to avoid triggering HTTP 503 rate limits.
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::PreferCache);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) "
                                     "AppleWebKit/537.36 (KHTML, like Gecko) "
                                     "Chrome/131.0.0.0 Safari/537.36"));
        req.setRawHeader("Accept",
                         "application/atom+xml,application/xml;q=0.9,*/"
                         "*;q=0.8");
        req.setTransferTimeout(8000);
        QNetworkReply* reply = m_nam->get(req);
        connect(
            reply,
            &QNetworkReply::finished,
            this,
            [this, reply, cid, startNext]() {
                reply->deleteLater();
                const int
                    status = reply
                                 ->attribute(
                                     QNetworkRequest::HttpStatusCodeAttribute)
                                 .toInt();
                int nextDelayMs = 600;
                if (status == 429 || status == 503) {
                    SCKD_LOG_WARN() << "[YouTube:Timestamps] HTTP" << status
                                    << "for" << cid << "— backing off 3s";
                    nextDelayMs = 3000;
                } else if (reply->error() == QNetworkReply::NoError) {
                    const QString xml = QString::fromUtf8(reply->readAll());
                    static const QRegularExpression entryPubRe(
                        "<entry>.*?<published>([^<]+)</published>",
                        QRegularExpression::DotMatchesEverythingOption);
                    QDateTime latestDt;
                    qint64 maxSecs = 0;
                    auto it = entryPubRe.globalMatch(xml);
                    while (it.hasNext()) {
                        const auto m = it.next();
                        const QDateTime dt = QDateTime::fromString(
                            m.captured(1).trimmed(), Qt::ISODate);
                        if (dt.isValid() && dt.toSecsSinceEpoch() > maxSecs) {
                            maxSecs = dt.toSecsSinceEpoch();
                            latestDt = dt;
                        }
                    }
                    if (latestDt.isValid()) {
                        const QString label = formatAgeLabel(latestDt);
                        if (m_followedDb) {
                            m_followedDb->updateChannelTimestamp(
                                cid, maxSecs, label);
                        }
                        for (int j = 0; j < m_allFollowedChannels.size(); ++j) {
                            QVariantMap ch = m_allFollowedChannels[j].toMap();
                            if (ch.value("id").toString() == cid) {
                                ch["lastPublishedSecs"] = maxSecs;
                                ch["lastPublishedLabel"] = label;
                                m_allFollowedChannels[j] = ch;
                                break;
                            }
                        }
                    }
                }
                QTimer::singleShot(nextDelayMs, this, [startNext]() {
                    (*startNext)();
                });
            });
    };
    (*startNext)();
}

void PlayerController::finalizeSubscribedChannels() {
    m_subscriptionsLoading = false;
    emit subscriptionsLoadingChanged(false);
    // Preserve user-defined manual sort order from DB (do NOT re-sort by
    // lastPublishedSecs)
    rebuildFilteredFollowedChannels();

    if (m_selectedChannelId.isEmpty()) {
        selectChannel(allLatestChannelId());
    } else if (m_selectedChannelId == allLatestChannelId()) {
        fetchAllLatestVideos();
    }
}

void PlayerController::syncVideoProgressFromAccount(const QString& videoId) {
    if (!m_isSignedIn) {
        addLog(QStringLiteral("Cannot sync video progress from account: not "
                              "signed in."));
        emit toastRequested(QStringLiteral("Sign in to YouTube to sync "
                                           "progress."),
                            true);
        return;
    }
    const QString vid = videoId.trimmed();
    if (vid.isEmpty()) {
        return;
    }

    auto applyProgress = [this, vid](double secs, double dur, int pct) {
        const int clampedPct = qBound(0, pct, 100);
        m_localProgressMap.insert(vid, clampedPct);
        if (secs > 0.0) {
            m_localProgressTimeMap.insert(vid, secs);
        } else {
            // Clear stale local timestamp so playback resumes from the synced
            // percentage rather than an old second offset
            m_localProgressTimeMap.remove(vid);
        }
        if (m_followedDb) {
            m_followedDb->saveVideoProgress(vid, secs, dur, clampedPct);
        }

        for (int i = 0; i < m_allChannelVideos.size(); ++i) {
            QVariantMap vm = m_allChannelVideos[i].toMap();
            if (vm.value("videoId").toString() == vid) {
                vm["percentWatched"] = clampedPct;
                vm["remotePercentWatched"] = clampedPct;
                m_allChannelVideos[i] = vm;
                break;
            }
        }
        for (int i = 0; i < m_channelVideos.size(); ++i) {
            QVariantMap cvm = m_channelVideos[i].toMap();
            if (cvm.value("videoId").toString() == vid) {
                cvm["percentWatched"] = clampedPct;
                cvm["remotePercentWatched"] = clampedPct;
                m_channelVideos[i] = cvm;
                break;
            }
        }
        emit channelVideosChanged();

        if (m_videoId == vid) {
            m_currentVideoWatchedPercent = clampedPct;
            emit currentVideoWatchedPercentChanged(clampedPct);
            if (secs > 0.0 && (dur <= 0.0 || secs < dur - 5.0)) {
                seek(secs);
            } else if (m_duration > 1.0 && clampedPct >= 1 && clampedPct < 95) {
                seek((clampedPct / 100.0) * m_duration);
            }
        }
        addLog(QString("Synced progress for %1 from YouTube account to local "
                       "(%2%).")
                   .arg(vid)
                   .arg(clampedPct));
        emit toastRequested(
            QString("Synced progress from YouTube (%1%)").arg(clampedPct),
            false);
    };

    int remotePct = 0;
    for (int i = 0; i < m_allChannelVideos.size(); ++i) {
        const QVariantMap vm = m_allChannelVideos[i].toMap();
        if (vm.value("videoId").toString() == vid) {
            remotePct = vm.value("remotePercentWatched").toInt();
            break;
        }
    }
    if (remotePct > 0) {
        applyProgress(0.0, 0.0, remotePct);
        return;
    }

    // Fetch live account watch progress from the signed-in watch page
    // (required for Latest Videos, High Volume, Favourites, and History views
    // where RSS/local DB entries do not include account progress).
    if (m_nam == nullptr) {
        emit toastRequested(QStringLiteral("Network unavailable for progress "
                                           "sync."),
                            true);
        return;
    }
    QUrl url(QString("https://www.youtube.com/watch?v=%1")
                 .arg(QString::fromUtf8(QUrl::toPercentEncoding(vid))));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
                  "(KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    addLog(QString("Fetching account watch progress for %1...").arg(vid));
    QNetworkReply* reply = m_nam->get(req);
    connect(reply,
            &QNetworkReply::finished,
            this,
            [this, reply, vid, applyProgress]() {
                reply->deleteLater();
                if (reply->error() != QNetworkReply::NoError) {
                    addLog(QString("Account progress fetch failed for %1: %2")
                               .arg(vid)
                               .arg(reply->errorString()));
                    emit toastRequested(QStringLiteral("Failed to fetch "
                                                       "progress from "
                                                       "YouTube."),
                                        true);
                    return;
                }
                const QString html = QString::fromUtf8(reply->readAll());
                const QJsonObject playerResp = extractJsonObject(
                    html, QStringLiteral("ytInitialPlayerResponse = "));
                const QJsonObject initialData = extractJsonObject(
                    html, QStringLiteral("ytInitialData = "));

                double secs = 0.0;
                double dur = 0.0;
                int pct = 0;
                if (!SckdYouTube::extractAccountWatchProgress(
                        playerResp, initialData, secs, dur, pct)) {
                    addLog(QString("No account watch progress available for "
                                   "%1.")
                               .arg(vid));
                    emit toastRequested(QStringLiteral("No saved progress "
                                                       "found on YouTube "
                                                       "account."),
                                        true);
                    return;
                }
                applyProgress(secs, dur, pct);
            });
}

void PlayerController::applyChannelVideos(const QVariantList& allVideos,
                                          bool resetLimit) {
    QVariantList enriched = allVideos;
    for (int i = 0; i < enriched.size(); ++i) {
        QVariantMap vm = enriched[i].toMap();
        const QString vid = vm.value("videoId").toString();
        // Keep YouTube's remote progress separately; always display local
        // progress state
        vm["remotePercentWatched"] = vm.value("percentWatched").toInt();
        vm["percentWatched"] = m_localProgressMap.value(vid, 0);
        enriched[i] = vm;
    }
    m_allChannelVideos = enriched;
    if (resetLimit) {
        m_visibleVideoLimit = 30;
    }
    const int count = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
    m_channelVideos = m_allChannelVideos.mid(0, count);
    m_channelVideosLoading = false;
    emit channelVideosLoadingChanged(false);
    emit channelVideosChanged();
}

void PlayerController::loadMoreVideos() {
    if (m_channelVideos.size() < m_allChannelVideos.size()) {
        const int prevSize = m_channelVideos.size();
        if (m_selectedChannelId == allLatestChannelId()) {
            m_latestWindowMaxAgeSecs = SckdYouTube::nextLatestMaxAgeSecs(
                m_latestWindowMaxAgeSecs);
            const int expandedLimit = SckdYouTube::countWithinMaxAge(
                m_allChannelVideos,
                QDateTime::currentSecsSinceEpoch(),
                m_latestWindowMaxAgeSecs);
            m_visibleVideoLimit = qMax(m_visibleVideoLimit, expandedLimit);
            SCKD_LOG() << "[YouTube:Latest] loadMore windowDays="
                       << (m_latestWindowMaxAgeSecs / 86400LL)
                       << "prevSize=" << prevSize
                       << "newLimit=" << m_visibleVideoLimit
                       << "total=" << m_allChannelVideos.size();
        } else {
            m_visibleVideoLimit += 20;
        }
        const int count = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
        m_channelVideos = m_allChannelVideos.mid(0, count);
        emit channelVideosChanged();
        QStringList missingDurIds;
        for (int i = prevSize; i < m_channelVideos.size(); ++i) {
            const QVariantMap vm = m_channelVideos[i].toMap();
            if (vm.value("duration").toString().isEmpty()) {
                const QString vid = vm.value("videoId").toString();
                if (!vid.isEmpty()) {
                    missingDurIds.append(vid);
                }
            }
        }
        if (!missingDurIds.isEmpty()) {
            fetchDurationsForVideos(missingDurIds);
        }
        return;
    }
    if (!m_channelContinuationToken.isEmpty() && !m_loadingMoreChannelVideos) {
        fetchNextChannelVideosPage();
    }
}

QString PlayerController::extractContinuationToken(const QJsonObject& data) {
    QString token;
    std::function<void(const QJsonValue&)> walk = [&](const QJsonValue& node) {
        if (!token.isEmpty())
            return;
        if (node.isObject()) {
            const QJsonObject obj = node.toObject();
            if (obj.contains("continuationItemRenderer")
                && obj.value("continuationItemRenderer").isObject()) {
                const QJsonObject cir = obj.value("continuationItemRenderer")
                                            .toObject();
                const QString t = cir.value("continuationEndpoint")
                                      .toObject()
                                      .value("continuationCommand")
                                      .toObject()
                                      .value("token")
                                      .toString()
                                      .trimmed();
                if (!t.isEmpty()) {
                    token = t;
                    return;
                }
            }
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                walk(it.value());
                if (!token.isEmpty())
                    return;
            }
        } else if (node.isArray()) {
            for (const QJsonValue& v : node.toArray()) {
                walk(v);
                if (!token.isEmpty())
                    return;
            }
        }
    };
    walk(data);
    return token;
}

void PlayerController::fetchNextChannelVideosPage() {
    if (m_channelContinuationToken.isEmpty() || m_loadingMoreChannelVideos) {
        return;
    }
    const QString chId = m_selectedChannelId;
    const QString token = m_channelContinuationToken;
    m_loadingMoreChannelVideos = true;
    m_channelVideosLoading = true;
    emit channelVideosLoadingChanged(true);

    QNetworkRequest req(QUrl("https://www.youtube.com/youtubei/v1/"
                             "browse?prettyPrint=false"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, "
                  "like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    const QJsonObject body{
        {"context",
         QJsonObject{{"client",
                      QJsonObject{{"clientName", "WEB"},
                                  {"clientVersion", "2.20240501.00.00"},
                                  {"hl", "en"},
                                  {"gl", "US"}}}}},
        {"continuation", token}};

    QNetworkReply* reply = m_nam->post(
        req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, chId]() {
        reply->deleteLater();
        m_loadingMoreChannelVideos = false;
        m_channelVideosLoading = false;
        emit channelVideosLoadingChanged(false);

        if (chId != m_selectedChannelId) {
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            addLog(QString("Load more channel videos failed: %1")
                       .arg(reply->errorString()));
            emit channelVideosChanged();
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            m_channelContinuationToken.clear();
            emit channelVideosChanged();
            return;
        }
        const QJsonObject data = doc.object();
        const QVariantList moreVids = extractChannelVideos(data);
        QSet<QString> existingIds;
        for (const QVariant& v : m_allChannelVideos) {
            existingIds.insert(v.toMap().value("videoId").toString());
        }
        int added = 0;
        for (const QVariant& v : moreVids) {
            const QString vid = v.toMap().value("videoId").toString();
            if (!vid.isEmpty() && !existingIds.contains(vid)) {
                existingIds.insert(vid);
                m_allChannelVideos.append(v);
                ++added;
            }
        }
        const QString nextToken = extractContinuationToken(data);
        m_channelContinuationToken = (added > 0
                                      && nextToken
                                          != m_channelContinuationToken)
            ? nextToken
            : QString();
        m_visibleVideoLimit += 20;
        const int count = qMin(m_visibleVideoLimit, m_allChannelVideos.size());
        m_channelVideos = m_allChannelVideos.mid(0, count);
        addLog(QString("Loaded %1 more videos for channel %2.")
                   .arg(added)
                   .arg(chId));
        emit channelVideosChanged();
    });
}

void PlayerController::fetchAllLatestVideos(bool highVolumeOnly) {
    const QString targetPseudoId = highVolumeOnly ? highVolumeChannelId()
                                                  : allLatestChannelId();
    // Filter by the active tag selection and split normal vs high-volume
    // channels. For Latest, skip channels whose known lastPublishedSecs is
    // older than the configured recent days window (unknown <= 0 is always
    // fetched).
    const qint64 nowEpochSecs = QDateTime::currentSecsSinceEpoch();
    const qint64 recentMaxAgeSecs = static_cast<qint64>(m_latestVideosDays)
        * 86400LL;
    int skippedStaleCount = 0;
    QVariantList targetChannels;
    for (const QVariant& v : m_followedChannels) {
        const QVariantMap ch = v.toMap();
        if (ch.value("isPseudo").toBool()
            || ch.value("excludeFromLatest").toBool()) {
            continue;
        }
        const bool isHv = ch.value("highVolume").toBool();
        if (highVolumeOnly ? isHv : !isHv) {
            if (!highVolumeOnly) {
                const qint64 lastPub = ch.value(QStringLiteral("lastPublishedSe"
                                                               "cs"))
                                           .toLongLong();
                if (!SckdYouTube::shouldFetchChannelForLatest(
                        lastPub, nowEpochSecs, recentMaxAgeSecs)) {
                    ++skippedStaleCount;
                    SCKD_LOG_TRACE() << "[YouTube:Latest:Trace] skipping stale "
                                        "channel"
                                     << ch.value("title").toString()
                                     << "lastPub=" << lastPub;
                    continue;
                }
            }
            targetChannels.append(ch);
        }
    }
    if (skippedStaleCount > 0) {
        SCKD_LOG_INFO() << "[YouTube:Latest] Skipped" << skippedStaleCount
                        << "channel(s) with no uploads in the last"
                        << m_latestVideosDays << "day(s)";
    }

    if (targetChannels.isEmpty()) {
        applyChannelVideos({}, true);
        return;
    }

    const quint64 gen = ++m_latestFetchGeneration;
    const QString requestTag = m_selectedTag;
    const qint64 fetchStartSecs = QDateTime::currentSecsSinceEpoch();
    QVariantList& cacheRef = highVolumeOnly ? m_cachedHighVolumeVideos
                                            : m_cachedLatestVideos;
    QString& cacheTagRef = highVolumeOnly ? m_cachedHighVolumeTag
                                          : m_cachedLatestTag;
    qint64& lastLoadSecsRef = highVolumeOnly ? m_cachedHighVolumeLastLoadSecs
                                             : m_cachedLatestLastLoadSecs;
    if (!highVolumeOnly) {
        m_latestWindowMaxAgeSecs = static_cast<qint64>(m_latestVideosDays)
            * 86400LL;
    }
    auto computeLatestLimit = [this](const QVariantList& list) {
        const int recent = SckdYouTube::countWithinMaxAge(
            list, QDateTime::currentSecsSinceEpoch(), m_latestWindowMaxAgeSecs);
        return (recent > 0) ? recent : qMin(30, static_cast<int>(list.size()));
    };

    const bool hasCache = !cacheRef.isEmpty() && cacheTagRef == requestTag;
    if (!m_channelVideosLoading) {
        m_channelVideosLoading = true;
        emit channelVideosLoadingChanged(true);
    }
    const qint64 sinceSecs = (hasCache && lastLoadSecsRef > 0) ? lastLoadSecsRef
                                                               : 0;
    SCKD_LOG() << "[YouTube:Latest] start gen=" << gen
               << "mode=" << (highVolumeOnly ? "HighVolume" : "Latest")
               << "tag=" << (requestTag.isEmpty() ? "<all>" : requestTag)
               << "channels=" << targetChannels.size()
               << "hasCache=" << hasCache << "cachedItems=" << cacheRef.size()
               << "sinceSecs=" << sinceSecs;
    if (hasCache) {
        // Show cached videos immediately and run update silently in background.
        if (!highVolumeOnly) {
            m_visibleVideoLimit = computeLatestLimit(cacheRef);
            applyChannelVideos(cacheRef, false);
        } else {
            applyChannelVideos(cacheRef, true);
        }
        QStringList cachedMissingDurIds;
        for (int i = 0; i < m_channelVideos.size(); ++i) {
            const QVariantMap vm = m_channelVideos[i].toMap();
            if (vm.value("duration").toString().isEmpty()) {
                const QString vid = vm.value("videoId").toString();
                if (!vid.isEmpty())
                    cachedMissingDurIds.append(vid);
            }
        }
        if (!cachedMissingDurIds.isEmpty()) {
            fetchDurationsForVideos(cachedMissingDurIds);
        }
    }

    auto aggregated = std::make_shared<QVariantList>();
    auto seenIds = std::make_shared<QSet<QString>>();
    auto pending = std::make_shared<int>(targetChannels.size());
    auto failedCount = std::make_shared<int>(0);
    auto lastEmitMs = std::make_shared<qint64>(0);

    auto publishAggregated = [this,
                              gen,
                              requestTag,
                              targetPseudoId,
                              highVolumeOnly,
                              hasCache,
                              fetchStartSecs,
                              computeLatestLimit,
                              aggregated,
                              pending,
                              failedCount,
                              lastEmitMs](bool finalUpdate,
                                          bool showFailureToast = true) {
        if (gen != m_latestFetchGeneration
            || m_selectedChannelId != targetPseudoId
            || m_selectedTag != requestTag) {
            SCKD_LOG() << "[YouTube:Latest] publish ignored (stale) gen=" << gen
                       << "curGen=" << m_latestFetchGeneration
                       << "selectedCh=" << m_selectedChannelId
                       << "targetPseudo=" << targetPseudoId
                       << "tag=" << m_selectedTag << "reqTag=" << requestTag;
            return;
        }
        if (!finalUpdate) {
            // Stream partial results progressively when no cache is displayed
            if (hasCache || aggregated->isEmpty()) {
                return;
            }
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            if (*lastEmitMs > 0 && (nowMs - *lastEmitMs) < 1000) {
                return;
            }
            *lastEmitMs = nowMs;
            QVariantList snapshot = *aggregated;
            std::sort(snapshot.begin(),
                      snapshot.end(),
                      [](const QVariant& a, const QVariant& b) {
                          return a.toMap().value("publishedSecs").toLongLong()
                              > b.toMap().value("publishedSecs").toLongLong();
                      });
            if (!highVolumeOnly) {
                m_visibleVideoLimit = computeLatestLimit(snapshot);
                applyChannelVideos(snapshot, false);
            } else {
                applyChannelVideos(snapshot, true);
            }
            if (!m_channelVideosLoading) {
                m_channelVideosLoading = true;
                emit channelVideosLoadingChanged(true);
            }
            return;
        }

        QVariantList& targetCache = highVolumeOnly ? m_cachedHighVolumeVideos
                                                   : m_cachedLatestVideos;
        QString& targetCacheTag = highVolumeOnly ? m_cachedHighVolumeTag
                                                 : m_cachedLatestTag;
        qint64& targetLastLoadSecs = highVolumeOnly
            ? m_cachedHighVolumeLastLoadSecs
            : m_cachedLatestLastLoadSecs;

        if (hasCache && targetCacheTag == requestTag) {
            if (!SckdYouTube::hasNewVideos(targetCache, *aggregated)) {
                if (showFailureToast && *failedCount == 0) {
                    targetLastLoadSecs = fetchStartSecs;
                }
                SCKD_LOG() << "[YouTube:Latest] incremental refresh no new "
                              "videos gen="
                           << gen << "lastLoadSecs=" << targetLastLoadSecs;
                addLog(QString("Background refresh for %1: no new videos.")
                           .arg(highVolumeOnly ? QStringLiteral("High Volume")
                                               : QStringLiteral("Latest")));
                QStringList missingDurIds;
                for (int i = 0; i < m_channelVideos.size(); ++i) {
                    const QVariantMap vm = m_channelVideos[i].toMap();
                    if (vm.value("duration").toString().isEmpty()) {
                        const QString vid = vm.value("videoId").toString();
                        if (!vid.isEmpty())
                            missingDurIds.append(vid);
                    }
                }
                if (!missingDurIds.isEmpty()) {
                    fetchDurationsForVideos(missingDurIds);
                }
                return;
            }
            QVariantList merged = SckdYouTube::mergeVideosByNewest(*aggregated,
                                                                   targetCache);
            if (highVolumeOnly) {
                const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
                QVariantList trimmed;
                for (const QVariant& v : merged) {
                    const qint64 pubSecs = v.toMap()
                                               .value(QStringLiteral("published"
                                                                     "Secs"))
                                               .toLongLong();
                    if (pubSecs > 0
                        && SckdYouTube::isWithinMaxAge(
                            QDateTime::fromSecsSinceEpoch(pubSecs).toUTC(),
                            nowUtc,
                            SckdYouTube::kHighVolumeMaxAgeSecs)) {
                        trimmed.append(v);
                    }
                }
                merged = trimmed;
            }
            targetCache = merged;
            targetCacheTag = requestTag;
            if (showFailureToast && *failedCount == 0) {
                targetLastLoadSecs = fetchStartSecs;
            }
            SCKD_LOG() << "[YouTube:Latest] incremental refresh merged gen="
                       << gen << "addedCandidates=" << aggregated->size()
                       << "totalCached=" << targetCache.size()
                       << "lastLoadSecs=" << targetLastLoadSecs;
            addLog(QString("Background refresh for %1: new videos found, "
                           "updating list.")
                       .arg(highVolumeOnly ? QStringLiteral("High Volume")
                                           : QStringLiteral("Latest")));
            if (!highVolumeOnly) {
                m_visibleVideoLimit = computeLatestLimit(targetCache);
                applyChannelVideos(targetCache, false);
            } else {
                applyChannelVideos(targetCache, true);
            }
        } else {
            std::sort(aggregated->begin(),
                      aggregated->end(),
                      [](const QVariant& a, const QVariant& b) {
                          return a.toMap().value("publishedSecs").toLongLong()
                              > b.toMap().value("publishedSecs").toLongLong();
                      });
            targetCache = *aggregated;
            targetCacheTag = requestTag;
            if (showFailureToast && *failedCount == 0) {
                targetLastLoadSecs = fetchStartSecs;
            }
            if (!highVolumeOnly) {
                // Initially show only the last 3 days; fall back to first 30
                // items if no videos are within the 3-day window.
                m_visibleVideoLimit = computeLatestLimit(*aggregated);
                SCKD_LOG_INFO()
                    << "[YouTube:Latest] Loaded" << aggregated->size()
                    << "videos (showing" << m_visibleVideoLimit
                    << ", failed=" << *failedCount << ")";
                applyChannelVideos(*aggregated, false);
            } else {
                applyChannelVideos(*aggregated, true);
            }
            if (showFailureToast && *failedCount > 0) {
                const QString msg = QString("Loaded latest videos (%1 "
                                            "channel(s) failed to respond — "
                                            "refresh to retry).")
                                        .arg(*failedCount);
                addLog(msg);
                emit toastRequested(msg, true);
            }
        }
        QStringList missingDurIds;
        for (int i = 0; i < m_channelVideos.size(); ++i) {
            const QVariantMap vm = m_channelVideos[i].toMap();
            if (vm.value("duration").toString().isEmpty()) {
                const QString vid = vm.value("videoId").toString();
                if (!vid.isEmpty())
                    missingDurIds.append(vid);
            }
        }
        if (!missingDurIds.isEmpty()) {
            fetchDurationsForVideos(missingDurIds);
        }
    };

    auto parseFeed = [this, aggregated, seenIds, highVolumeOnly, sinceSecs](
                         const QByteArray& data,
                         const QString& cid,
                         const QString& chTitle,
                         bool* outParseError) -> int {
        if (outParseError) {
            *outParseError = false;
        }
        QXmlStreamReader xml(data);
        bool inEntry = false;
        int added = 0;
        QString vid, title, author, thumb, linkHref;
        QDateTime pubDt;

        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                const QString name = xml.name().toString();
                if (name == "entry") {
                    inEntry = true;
                    vid.clear();
                    title.clear();
                    author = chTitle;
                    thumb.clear();
                    linkHref.clear();
                    pubDt = QDateTime();
                } else if (inEntry) {
                    if (name == "videoId") {
                        vid = xml.readElementText().trimmed();
                    } else if (name == "title") {
                        title = xml.readElementText().trimmed();
                    } else if (name == "name") {
                        const QString a = xml.readElementText().trimmed();
                        if (!a.isEmpty()) {
                            author = a;
                            if (!SckdYouTube::looksLikeChannelId(a)
                                && (chTitle.isEmpty()
                                    || SckdYouTube::looksLikeChannelId(
                                        chTitle))) {
                                if (m_followedDb) {
                                    m_followedDb->updateChannelTitle(cid, a);
                                }
                                bool titleHealed = false;
                                for (int i = 0;
                                     i < m_allFollowedChannels.size();
                                     ++i) {
                                    QVariantMap cm = m_allFollowedChannels[i]
                                                         .toMap();
                                    if (cm.value(QStringLiteral("id"))
                                            .toString()
                                        == cid) {
                                        if (cm.value(QStringLiteral("title"))
                                                .toString()
                                            != a) {
                                            cm[QStringLiteral("title")] = a;
                                            m_allFollowedChannels[i] = cm;
                                            titleHealed = true;
                                        }
                                        break;
                                    }
                                }
                                if (titleHealed) {
                                    rebuildFilteredFollowedChannels();
                                }
                            }
                        }
                    } else if (name == "published") {
                        pubDt = QDateTime::fromString(
                            xml.readElementText().trimmed(), Qt::ISODate);
                    } else if (name == "thumbnail") {
                        const QString u = xml.attributes()
                                              .value("url")
                                              .toString()
                                              .trimmed();
                        if (!u.isEmpty())
                            thumb = u;
                    } else if (name == "link") {
                        const QString href = xml.attributes()
                                                 .value("href")
                                                 .toString()
                                                 .trimmed();
                        if (!href.isEmpty())
                            linkHref = href;
                    }
                }
            } else if (xml.isEndElement()
                       && xml.name() == QLatin1String("entry") && inEntry) {
                inEntry = false;
                if (!vid.isEmpty() && !title.isEmpty()
                    && !seenIds->contains(vid)
                    && !SckdYouTube::isShortEntry(linkHref, title)) {
                    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
                    if (highVolumeOnly
                        && !SckdYouTube::isWithinMaxAge(
                            pubDt,
                            nowUtc,
                            SckdYouTube::kHighVolumeMaxAgeSecs)) {
                        continue;
                    }
                    seenIds->insert(vid);
                    if (thumb.isEmpty()) {
                        thumb = QString("https://i.ytimg.com/vi/%1/"
                                        "hqdefault.jpg")
                                    .arg(vid);
                    }
                    const qint64 pubSecs = pubDt.isValid()
                        ? pubDt.toSecsSinceEpoch()
                        : 0;
                    if (!SckdYouTube::isPublishedSince(pubSecs, sinceSecs)) {
                        SCKD_LOG_TRACE()
                            << "[YouTube:RSS:Trace] skip old vid=" << vid
                            << "pubSecs=" << pubSecs
                            << "sinceSecs=" << sinceSecs;
                        continue;
                    }
                    const qint64 ageSecs = pubDt.isValid()
                        ? qMax<qint64>(0, pubDt.secsTo(nowUtc))
                        : std::numeric_limits<qint64>::max();
                    aggregated->append(QVariantMap{
                        {"videoId", vid},
                        {"title", title},
                        {"channelId", cid},
                        {"channelTitle", author},
                        {"thumbnail", thumb},
                        {"duration", ""},
                        {"published", formatAgeLabel(pubDt)},
                        {"publishedSecs", pubSecs},
                        {"views", ""},
                        {"percentWatched", 0},
                        {"ageSeconds", ageSecs},
                    });
                    ++added;
                }
            }
        }
        if (xml.hasError() && outParseError) {
            *outParseError = true;
        }
        return added;
    };

    auto queue = std::make_shared<QVariantList>(targetChannels);
    auto retryQueue = std::make_shared<QVariantList>();
    auto passIndex = std::make_shared<int>(0);
    auto inFlight = std::make_shared<int>(0);
    auto throttled = std::make_shared<bool>(!highVolumeOnly
                                            && targetChannels.size() > 15);
    auto startNext = std::make_shared<std::function<void()>>();

    auto finishPass = [this,
                       gen,
                       queue,
                       retryQueue,
                       passIndex,
                       pending,
                       failedCount,
                       aggregated,
                       publishAggregated,
                       startNext]() {
        if (gen != m_latestFetchGeneration) {
            SCKD_LOG() << "[YouTube:Latest] finishPass aborted (stale gen="
                       << gen << "curGen=" << m_latestFetchGeneration << ")";
            return;
        }
        SCKD_LOG() << "[YouTube:Latest] finishPass gen=" << gen
                   << "pass=" << (*passIndex + 1)
                   << "aggregated=" << aggregated->size()
                   << "failed=" << *failedCount
                   << "toRetry=" << retryQueue->size();
        // Publish whatever we have so far immediately; only clear loading and
        // warn if failures remain after all deferred retry passes complete.
        const bool allDone = retryQueue->isEmpty();
        publishAggregated(true, allDone);

        if (!allDone) {
            if (!m_channelVideosLoading) {
                m_channelVideosLoading = true;
                emit channelVideosLoadingChanged(true);
            }
            const int delayMs = SckdYouTube::rssRetryDelayMs(*passIndex);
            const int retryCount = retryQueue->size();
            addLog(QString("Retrying %1 failed RSS feed(s) in %2ms (pass "
                           "%3)...")
                       .arg(retryCount)
                       .arg(delayMs)
                       .arg(*passIndex + 2));
            *queue = *retryQueue;
            retryQueue->clear();
            *pending = queue->size();
            *failedCount = 0;
            ++(*passIndex);
            QTimer::singleShot(delayMs, this, [this, gen, startNext]() {
                if (gen == m_latestFetchGeneration) {
                    (*startNext)();
                }
            });
        }
    };

    auto fetchOne = std::make_shared<
        std::function<void(const QString&, const QString&, int)>>();
    *fetchOne = [this,
                 gen,
                 pending,
                 failedCount,
                 retryQueue,
                 aggregated,
                 seenIds,
                 highVolumeOnly,
                 sinceSecs,
                 parseFeed,
                 publishAggregated,
                 finishPass,
                 inFlight,
                 throttled,
                 passIndex,
                 startNext,
                 fetchOne](
                    const QString& cid, const QString& chTitle, int attempt) {
        if (gen != m_latestFetchGeneration) {
            return;
        }
        if (cid.isEmpty()) {
            --(*inFlight);
            if (--(*pending) == 0)
                finishPass();
            else
                (*startNext)();
            return;
        }
        SCKD_LOG() << "[YouTube:RSS] GET pass=" << (*passIndex + 1)
                   << "attempt=" << attempt << "cid=" << cid
                   << "title=" << chTitle;

        QNetworkRequest req(QUrl(QString("https://www.youtube.com/feeds/"
                                         "videos.xml?channel_id=%1")
                                     .arg(cid)));
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::PreferCache);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) "
                                     "AppleWebKit/537.36 (KHTML, like Gecko) "
                                     "Chrome/131.0.0.0 Safari/537.36"));
        req.setRawHeader("Accept",
                         "application/atom+xml,application/xml;q=0.9,*/"
                         "*;q=0.8");
        req.setTransferTimeout(12000);

        QNetworkReply* reply = m_nam->get(req);
        connect(
            reply,
            &QNetworkReply::finished,
            this,
            [this,
             reply,
             cid,
             chTitle,
             attempt,
             gen,
             pending,
             failedCount,
             retryQueue,
             aggregated,
             seenIds,
             highVolumeOnly,
             sinceSecs,
             parseFeed,
             publishAggregated,
             finishPass,
             inFlight,
             throttled,
             passIndex,
             startNext]() {
                const auto err = reply->error();
                const QString errStr = reply->errorString();
                const int
                    status = reply
                                 ->attribute(
                                     QNetworkRequest::HttpStatusCodeAttribute)
                                 .toInt();
                const QByteArray body = (err == QNetworkReply::NoError)
                    ? reply->readAll()
                    : QByteArray();
                reply->deleteLater();

                if (gen != m_latestFetchGeneration) {
                    SCKD_LOG()
                        << "[YouTube:RSS] reply ignored (stale gen=" << gen
                        << "curGen=" << m_latestFetchGeneration << "cid=" << cid
                        << ")";
                    return;
                }

                bool parseError = false;
                const bool isTimeout = (err == QNetworkReply::TimeoutError);
                const int pacingMs = (*passIndex == 0) ? 150 : 250;
                if (err == QNetworkReply::NoError && !body.isEmpty()) {
                    const int addedCount = parseFeed(
                        body, cid, chTitle, &parseError);
                    SCKD_LOG()
                        << "[YouTube:RSS] OK HTTP=" << status
                        << "bytes=" << body.size() << "added=" << addedCount
                        << "parseError=" << parseError << "cid=" << cid
                        << "title=" << chTitle;
                    if (addedCount > 0) {
                        publishAggregated(false);
                    }
                    if (!parseError) {
                        --(*inFlight);
                        if (--(*pending) == 0) {
                            finishPass();
                        } else {
                            QTimer::singleShot(
                                pacingMs, this, [gen, startNext, this]() {
                                    if (gen == m_latestFetchGeneration) {
                                        (*startNext)();
                                    }
                                });
                        }
                        return;
                    }
                } else {
                    parseError = (err == QNetworkReply::NoError
                                  && body.isEmpty());
                    SCKD_LOG()
                        << "[YouTube:RSS] FAIL HTTP=" << status << "err=" << err
                        << errStr << "bytes=" << body.size() << "cid=" << cid
                        << "title=" << chTitle;
                }

                if (status == 429 || status == 503) {
                    *throttled = true;
                    // Fallback directly to Innertube channel videos tab
                    // (YouTube's RSS server often returns 503 for uncached
                    // feeds while /youtubei/v1/browse returns HTTP 200).
                    SCKD_LOG_INFO()
                        << "[YouTube:RSS] HTTP" << status << "for" << chTitle
                        << "— falling back to Innertube browse";
                    QNetworkRequest browseReq(QUrl(QStringLiteral("https://"
                                                                  "www.youtube."
                                                                  "com/"
                                                                  "youtubei/"
                                                                  "v1/"
                                                                  "browse")));
                    browseReq.setHeader(QNetworkRequest::ContentTypeHeader,
                                        QStringLiteral("application/json"));
                    browseReq.setHeader(QNetworkRequest::UserAgentHeader,
                                        QStringLiteral("Mozilla/5.0 (X11; "
                                                       "Linux x86_64) "
                                                       "AppleWebKit/537.36 "
                                                       "(KHTML, like Gecko) "
                                                       "Chrome/131.0.0.0 "
                                                       "Safari/537.36"));
                    browseReq.setTransferTimeout(15000);
                    const QJsonObject payload{
                        {QStringLiteral("context"),
                         QJsonObject{{QStringLiteral("client"),
                                      QJsonObject{{QStringLiteral("clientName"),
                                                   QStringLiteral("WEB")},
                                                  {QStringLiteral("clientVersio"
                                                                  "n"),
                                                   QStringLiteral("2.20250101."
                                                                  "00.00")},
                                                  {QStringLiteral("hl"),
                                                   QStringLiteral("en")},
                                                  {QStringLiteral("gl"),
                                                   QStringLiteral("US")}}}}},
                        {QStringLiteral("browseId"), cid},
                        {QStringLiteral("params"),
                         QStringLiteral("EgZ2aWRlb3PyBgQKAjoA")},
                    };
                    QNetworkReply* bReply = m_nam->post(
                        browseReq,
                        QJsonDocument(payload).toJson(QJsonDocument::Compact));
                    connect(
                        bReply,
                        &QNetworkReply::finished,
                        this,
                        [this,
                         bReply,
                         cid,
                         chTitle,
                         gen,
                         pending,
                         failedCount,
                         aggregated,
                         seenIds,
                         highVolumeOnly,
                         sinceSecs,
                         publishAggregated,
                         finishPass,
                         inFlight,
                         startNext]() {
                            const auto bErr = bReply->error();
                            const QByteArray bBody = (bErr
                                                      == QNetworkReply::NoError)
                                ? bReply->readAll()
                                : QByteArray();
                            const int
                                bStatus = bReply
                                              ->attribute(
                                                  QNetworkRequest::
                                                      HttpStatusCodeAttribute)
                                              .toInt();
                            bReply->deleteLater();
                            if (gen != m_latestFetchGeneration) {
                                return;
                            }
                            if (bErr == QNetworkReply::NoError
                                && !bBody.isEmpty()) {
                                const QJsonDocument
                                    doc = QJsonDocument::fromJson(bBody);
                                const QVariantList
                                    extracted = extractChannelVideos(
                                        doc.object());
                                const qint64 nowSecs = QDateTime::
                                    currentSecsSinceEpoch();
                                int added = 0;
                                qint64 newestPub = 0;
                                QString newestLabel;
                                for (const QVariant& item : extracted) {
                                    QVariantMap vm = item.toMap();
                                    const QString vid = vm.value(QStringLiteral(
                                                                     "videoId"))
                                                            .toString();
                                    if (vid.isEmpty()
                                        || seenIds->contains(vid)) {
                                        continue;
                                    }
                                    const qint64 ageSecs = vm.value(
                                                                 QStringLiteral(
                                                                     "ageSecond"
                                                                     "s"))
                                                               .toLongLong();
                                    const qint64 pubSecs = (ageSecs >= 0
                                                            && ageSecs < 365LL
                                                                    * 10LL
                                                                    * 86400LL)
                                        ? (nowSecs - ageSecs)
                                        : 0;
                                    if (pubSecs > newestPub) {
                                        newestPub = pubSecs;
                                        newestLabel = vm.value(QStringLiteral(
                                                                   "published"))
                                                          .toString();
                                    }
                                    if (highVolumeOnly
                                        && (pubSecs <= 0
                                            || (nowSecs - pubSecs)
                                                > SckdYouTube::
                                                    kHighVolumeMaxAgeSecs)) {
                                        continue;
                                    }
                                    if (!SckdYouTube::isPublishedSince(
                                            pubSecs, sinceSecs)) {
                                        continue;
                                    }
                                    seenIds->insert(vid);
                                    vm[QStringLiteral("channelId")] = cid;
                                    vm[QStringLiteral(
                                        "channelTitle")] = chTitle;
                                    vm[QStringLiteral(
                                        "publishedSecs")] = pubSecs;
                                    aggregated->append(vm);
                                    ++added;
                                }
                                if (newestPub > 0 && m_followedDb) {
                                    m_followedDb->updateChannelTimestamp(
                                        cid, newestPub, newestLabel);
                                }
                                SCKD_LOG_INFO()
                                    << "[YouTube:BrowseFallback] OK HTTP="
                                    << bStatus
                                    << "extracted=" << extracted.size()
                                    << "added=" << added << "cid=" << cid
                                    << "title=" << chTitle;
                                if (added > 0) {
                                    publishAggregated(false);
                                }
                            } else {
                                ++(*failedCount);
                                SCKD_LOG_WARN() << "[YouTube:BrowseFallback] "
                                                   "FAIL HTTP="
                                                << bStatus << "cid=" << cid
                                                << "title=" << chTitle;
                                addLog(QString("Latest videos failed for %1 "
                                               "(RSS 503, Innertube HTTP %2)")
                                           .arg(chTitle)
                                           .arg(bStatus));
                            }
                            --(*inFlight);
                            if (--(*pending) == 0) {
                                finishPass();
                            } else {
                                QTimer::singleShot(
                                    250, this, [gen, startNext, this]() {
                                        if (gen == m_latestFetchGeneration) {
                                            (*startNext)();
                                        }
                                    });
                            }
                        });
                    return;
                }
                const int effectivePacingMs = *throttled ? qMax(pacingMs, 600)
                                                         : pacingMs;
                if (SckdYouTube::shouldRetryRssFetch(
                        attempt, status, isTimeout, parseError)) {
                    // Defer retry until after the current burst finishes so
                    // YouTube's rate limiter has time to reset.
                    retryQueue->append(QVariantMap{
                        {QStringLiteral("id"), cid},
                        {QStringLiteral("title"), chTitle},
                        {QStringLiteral("attempt"), attempt + 1},
                    });
                } else {
                    ++(*failedCount);
                    addLog(QString("Latest RSS failed for %1 (HTTP %2): %3")
                               .arg(chTitle)
                               .arg(status)
                               .arg(parseError ? QStringLiteral("invalid/empty "
                                                                "XML")
                                               : errStr));
                }

                --(*inFlight);
                if (--(*pending) == 0) {
                    finishPass();
                } else {
                    QTimer::singleShot(
                        effectivePacingMs, this, [gen, startNext, this]() {
                            if (gen == m_latestFetchGeneration) {
                                (*startNext)();
                            }
                        });
                }
            });
    };

    // Pass 1: 2 concurrent RSS requests with 150ms pacing (drops to 1
    // concurrent / 600ms pacing automatically on large Latest lists or after
    // any HTTP 429/503). Retry passes: 1 concurrent request after backoff.
    *startNext = [this,
                  gen,
                  queue,
                  inFlight,
                  throttled,
                  pending,
                  passIndex,
                  finishPass,
                  fetchOne]() {
        if (gen != m_latestFetchGeneration) {
            return;
        }
        const int maxConc = (*passIndex == 0 && !*throttled) ? 2 : 1;
        while (*inFlight < maxConc && !queue->isEmpty()) {
            const QVariantMap ch = queue->takeFirst().toMap();
            ++(*inFlight);
            (*fetchOne)(ch.value("id").toString(),
                        ch.value("title").toString(),
                        ch.value(QStringLiteral("attempt")).toInt());
        }
        if (queue->isEmpty() && *inFlight == 0 && *pending > 0) {
            *pending = 0;
            finishPass();
        }
    };
    (*startNext)();
}

void PlayerController::fetchDurationsForVideos(const QStringList& videoIds) {
    if ((m_nam == nullptr) || videoIds.isEmpty()) {
        return;
    }
    auto queue = std::make_shared<QStringList>(videoIds);
    auto inFlight = std::make_shared<int>(0);
    auto startNext = std::make_shared<std::function<void()>>();
    const quint64 gen = m_latestFetchGeneration;
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    SCKD_LOG() << "[YouTube:Durations] start count=" << videoIds.size()
               << "gen=" << gen << "hasCookies=" << !cookieHdr.isEmpty();
    constexpr int kMaxConcurrent = 3;

    auto applyDuration = [this](const QString& vid, double secs) {
        if (secs <= 0.0) {
            return;
        }
        const QString durText = formatTimestamp(secs);
        auto patchList = [&vid, &durText](QVariantList& list) -> bool {
            bool updated = false;
            for (int i = 0; i < list.size(); ++i) {
                QVariantMap vm = list[i].toMap();
                if (vm.value("videoId").toString() == vid) {
                    if (vm.value("duration").toString() != durText) {
                        vm["duration"] = durText;
                        list[i] = vm;
                        updated = true;
                    }
                    break;
                }
            }
            return updated;
        };
        patchList(m_allChannelVideos);
        patchList(m_cachedLatestVideos);
        patchList(m_cachedHighVolumeVideos);
        if (patchList(m_channelVideos)) {
            if (!m_durationEmitTimer) {
                m_durationEmitTimer = new QTimer(this);
                m_durationEmitTimer->setSingleShot(true);
                m_durationEmitTimer->setInterval(250);
                connect(m_durationEmitTimer,
                        &QTimer::timeout,
                        this,
                        &PlayerController::channelVideosChanged);
            }
            if (!m_durationEmitTimer->isActive()) {
                m_durationEmitTimer->start();
            }
        }
    };

    *startNext = [this,
                  queue,
                  inFlight,
                  startNext,
                  applyDuration,
                  gen,
                  cookieHdr]() {
        if (gen != m_latestFetchGeneration) {
            return;
        }
        while (*inFlight < kMaxConcurrent && !queue->isEmpty()) {
            const QString vid = queue->takeFirst();
            ++(*inFlight);

            QNetworkRequest req(QUrl(QStringLiteral("https://www.youtube.com/"
                                                    "youtubei/v1/"
                                                    "player?prettyPrint="
                                                    "false")));
            req.setHeader(QNetworkRequest::ContentTypeHeader,
                          "application/json");
            req.setHeader(QNetworkRequest::UserAgentHeader,
                          "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
                          "(KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36");
            req.setRawHeader("Accept-Encoding", "identity");
            if (!cookieHdr.isEmpty()) {
                req.setRawHeader("Cookie", cookieHdr);
            }
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
            req.setTransferTimeout(8000);

            const QJsonObject body{
                {"videoId", vid},
                {"context",
                 QJsonObject{{"client",
                              QJsonObject{{"clientName", "WEB"},
                                          {"clientVersion", "2.20250101.00.00"},
                                          {"hl", "en"},
                                          {"gl", "US"}}}}}};

            QNetworkReply* reply = m_nam->post(
                req, QJsonDocument(body).toJson(QJsonDocument::Compact));
            connect(
                reply,
                &QNetworkReply::finished,
                this,
                [this,
                 reply,
                 vid,
                 inFlight,
                 startNext,
                 applyDuration,
                 gen,
                 cookieHdr]() {
                    const QByteArray raw = reply->readAll();
                    const bool netOk = (reply->error()
                                        == QNetworkReply::NoError);
                    const int
                        playerStatus = reply
                                           ->attribute(
                                               QNetworkRequest::
                                                   HttpStatusCodeAttribute)
                                           .toInt();
                    const QString playerErr = netOk ? QString()
                                                    : reply->errorString();
                    reply->deleteLater();

                    double secs = 0.0;
                    if (netOk) {
                        const QJsonDocument doc = QJsonDocument::fromJson(raw);
                        if (doc.isObject()) {
                            const QJsonObject rootObj = doc.object();
                            QString lenStr = rootObj.value("videoDetails")
                                                 .toObject()
                                                 .value("lengthSeconds")
                                                 .toString();
                            if (lenStr.isEmpty()) {
                                lenStr = rootObj.value("microformat")
                                             .toObject()
                                             .value("playerMicroformatRenderer")
                                             .toObject()
                                             .value("lengthSeconds")
                                             .toString();
                            }
                            bool ok = false;
                            const double parsed = lenStr.toDouble(&ok);
                            if (ok && parsed > 0.0) {
                                secs = parsed;
                            }
                        }
                    }

                    if (secs > 0.0) {
                        SCKD_LOG()
                            << "[YouTube:Durations] player API OK vid=" << vid
                            << "secs=" << secs << "HTTP=" << playerStatus;
                        applyDuration(vid, secs);
                        --(*inFlight);
                        (*startNext)();
                        return;
                    }
                    SCKD_LOG()
                        << "[YouTube:Durations] player API miss vid=" << vid
                        << "HTTP=" << playerStatus << "err=" << playerErr
                        << "bytes=" << raw.size() << "-> trying watch HTML";

                    // Fallback: fetch watch HTML and extract lengthSeconds or
                    // meta itemprop="duration" when youtubei/v1/player omits
                    // videoDetails.
                    if (gen != m_latestFetchGeneration) {
                        --(*inFlight);
                        return;
                    }
                    QNetworkRequest htmlReq(QUrl(QStringLiteral("https://"
                                                                "www.youtube."
                                                                "com/"
                                                                "watch?v=%1&hl="
                                                                "en")
                                                     .arg(vid)));
                    htmlReq.setHeader(QNetworkRequest::UserAgentHeader,
                                      "Mozilla/5.0 (X11; Linux x86_64) "
                                      "AppleWebKit/537.36 (KHTML, like Gecko) "
                                      "Chrome/131.0.0.0 Safari/537.36");
                    htmlReq.setRawHeader("Accept-Language", "en-US,en;q=0.9");
                    htmlReq.setRawHeader("Accept-Encoding", "identity");
                    if (!cookieHdr.isEmpty()) {
                        htmlReq.setRawHeader("Cookie", cookieHdr);
                    }
                    htmlReq.setAttribute(
                        QNetworkRequest::RedirectPolicyAttribute,
                        QNetworkRequest::NoLessSafeRedirectPolicy);
                    htmlReq.setTransferTimeout(8000);
                    QNetworkReply* htmlReply = m_nam->get(htmlReq);
                    connect(
                        htmlReply,
                        &QNetworkReply::finished,
                        this,
                        [htmlReply,
                         vid,
                         playerStatus,
                         playerErr,
                         rawSize = raw.size(),
                         inFlight,
                         startNext,
                         applyDuration]() {
                            const QByteArray html = htmlReply->readAll();
                            const bool ok = (htmlReply->error()
                                             == QNetworkReply::NoError);
                            const int htmlStatus
                                = htmlReply
                                      ->attribute(QNetworkRequest::
                                                      HttpStatusCodeAttribute)
                                      .toInt();
                            htmlReply->deleteLater();
                            if (ok) {
                                const double hSecs = SckdYouTube::
                                    extractDurationSecondsFromHtml(html);
                                if (hSecs > 0.0) {
                                    applyDuration(vid, hSecs);
                                } else {
                                    qWarning()
                                        << "[YouTube] Duration missing in both "
                                           "player API (HTTP"
                                        << playerStatus << playerErr
                                        << "bytes=" << rawSize
                                        << ") and watch HTML (HTTP"
                                        << htmlStatus << "bytes=" << html.size()
                                        << ") for" << vid
                                        << "htmlHead=" << html.left(120);
                                }
                            } else {
                                qWarning() << "[YouTube] Duration fallback "
                                              "fetch "
                                              "failed for"
                                           << vid << htmlReply->errorString();
                            }
                            --(*inFlight);
                            (*startNext)();
                        });
                });
        }
    };
    (*startNext)();
}

void PlayerController::refreshCurrentChannelVideos() {
    if (m_selectedChannelId == allLatestChannelId()) {
        m_cachedLatestVideos.clear();
        m_cachedLatestTag.clear();
        m_cachedLatestLastLoadSecs = 0;
    } else if (m_selectedChannelId == highVolumeChannelId()) {
        m_cachedHighVolumeVideos.clear();
        m_cachedHighVolumeTag.clear();
        m_cachedHighVolumeLastLoadSecs = 0;
    }
    if (!m_selectedChannelId.isEmpty()) {
        selectChannel(m_selectedChannelId);
    }
}

void PlayerController::parseChannelVideosJson(const QString& channelId,
                                              const QString& jsonStr) {
    if (channelId != m_selectedChannelId) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    m_channelContinuationToken = extractContinuationToken(obj);
    applyChannelVideos(extractChannelVideos(obj), true);
}

void PlayerController::selectChannel(const QString& channelId) {
    if (channelId.isEmpty()) {
        return;
    }

    if (videoSearchActive()) {
        clearVideoSearch();
    }

    if (m_selectedChannelId != channelId) {
        m_selectedChannelId = channelId;
        emit selectedChannelIdChanged(channelId);
    }
    saveLastChannelId(channelId);

    m_allChannelVideos.clear();
    m_channelVideos.clear();
    m_channelContinuationToken.clear();
    m_loadingMoreChannelVideos = false;
    m_visibleVideoLimit = 30;
    emit channelVideosChanged();
    m_channelVideosLoading = true;
    emit channelVideosLoadingChanged(true);

    if (channelId == allLatestChannelId()) {
        fetchAllLatestVideos(false);
        return;
    }
    if (channelId == highVolumeChannelId()) {
        fetchAllLatestVideos(true);
        return;
    }
    if (channelId == favoritesChannelId()) {
        applyChannelVideos((m_followedDb != nullptr)
                               ? m_followedDb->loadFavoriteVideos()
                               : QVariantList{},
                           true);
        return;
    }
    if (channelId == historyChannelId()) {
        applyChannelVideos((m_followedDb != nullptr)
                               ? m_followedDb->loadVideoHistory()
                               : QVariantList{},
                           true);
        return;
    }
    if (channelId == searchChannelId()) {
        m_channelVideosLoading = false;
        emit channelVideosLoadingChanged(false);
        return;
    }

    QString channelUrl;
    for (const QVariant& v : m_allFollowedChannels) {
        const QVariantMap ch = v.toMap();
        if (ch.value("id").toString() == channelId) {
            channelUrl = ch.value("url").toString();
            break;
        }
    }
    if (channelUrl.startsWith("https://www.youtube.com")) {
        channelUrl = channelUrl.mid(
            QStringLiteral("https://www.youtube.com").size());
    }
    const int qIdx = channelUrl.indexOf('?');
    if (qIdx != -1) {
        channelUrl = channelUrl.left(qIdx);
    }
    if (channelUrl.isEmpty()) {
        channelUrl = QString("/channel/%1").arg(channelId);
    }
    if (!channelUrl.endsWith("/videos")) {
        if (channelUrl.endsWith('/')) {
            channelUrl.chop(1);
        }
        channelUrl.append("/videos");
    }

    const QString fullUrl = QString("https://www.youtube.com%1")
                                .arg(channelUrl);

    QNetworkRequest req((QUrl(fullUrl)));
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, "
                  "like Gecko) Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    const QByteArray cookieHdr = buildYouTubeCookieHeader();
    if (!cookieHdr.isEmpty()) {
        req.setRawHeader("Cookie", cookieHdr);
    }
    req.setTransferTimeout(10000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply,
            &QNetworkReply::finished,
            this,
            [this, reply, channelId, fullUrl]() {
                reply->deleteLater();
                if (channelId != m_selectedChannelId) {
                    return;
                }

                if (reply->error() != QNetworkReply::NoError) {
                    addLog(QString("Channel videos HTTP error (%1)")
                               .arg(reply->errorString()));
                    m_channelVideosLoading = false;
                    emit channelVideosLoadingChanged(false);
                    return;
                }
                const QString html = QString::fromUtf8(reply->readAll());
                const QJsonObject initialData = extractJsonObject(html,
                                                                  "ytInitialDat"
                                                                  "a = ");
                if (initialData.isEmpty()) {
                    addLog("Channel videos: ytInitialData missing in HTTP "
                           "response.");
                    m_channelVideosLoading = false;
                    emit channelVideosLoadingChanged(false);
                    return;
                }
                const QVariantList vids = extractChannelVideos(initialData);
                if (vids.isEmpty()) {
                    addLog("Channel videos: 0 videos in HTTP response.");
                    m_channelVideosLoading = false;
                    emit channelVideosLoadingChanged(false);
                    return;
                }
                m_channelContinuationToken = extractContinuationToken(
                    initialData);
                applyChannelVideos(vids, true);
            });
}

QVariantList PlayerController::extractSubscribedChannels(
    const QJsonObject& data) {
    QVariantList channels;
    QSet<QString> seen;
    static const QStringList rendererKeys = {"channelRenderer",
                                             "gridChannelRenderer",
                                             "compactChannelRenderer",
                                             "channelListItemRenderer"};

    std::function<void(const QJsonValue&)> walk = [&](const QJsonValue& node) {
        if (node.isObject()) {
            const QJsonObject obj = node.toObject();
            for (const QString& rk : rendererKeys) {
                if (obj.contains(rk) && obj.value(rk).isObject()) {
                    const QJsonObject ch = obj.value(rk).toObject();
                    QString id = ch.value("channelId").toString();
                    if (id.isEmpty()) {
                        id = ch.value("navigationEndpoint")
                                 .toObject()
                                 .value("browseEndpoint")
                                 .toObject()
                                 .value("browseId")
                                 .toString();
                    }
                    QString title = extractJsonText(ch.value("title"));
                    if (title.isEmpty()) {
                        title = ch.value("title").toString();
                    }
                    const QString subs = extractJsonText(ch.value("subscriberCo"
                                                                  "untText"));
                    const QString navUrl = ch.value("navigationEndpoint")
                                               .toObject()
                                               .value("commandMetadata")
                                               .toObject()
                                               .value("webCommandMetadata")
                                               .toObject()
                                               .value("url")
                                               .toString();
                    QString avatar;
                    const QJsonArray thumbs = ch.value("thumbnail")
                                                  .toObject()
                                                  .value("thumbnails")
                                                  .toArray();
                    if (!thumbs.isEmpty()) {
                        avatar = thumbs.last()
                                     .toObject()
                                     .value("url")
                                     .toString();
                        if (avatar.startsWith("//")) {
                            avatar.prepend("https:");
                        }
                    }
                    if (!id.isEmpty() && !title.isEmpty()
                        && !seen.contains(id)) {
                        seen.insert(id);
                        channels.append(QVariantMap{
                            {"id", id},
                            {"title", title},
                            {"url", navUrl},
                            {"avatar", avatar},
                            {"subscribers", subs},
                        });
                    }
                }
            }
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                walk(it.value());
            }
        } else if (node.isArray()) {
            for (const QJsonValue& v : node.toArray()) {
                walk(v);
            }
        }
    };
    walk(data);
    return channels;
}

QVariantList PlayerController::extractChannelVideos(const QJsonObject& data) {
    QVariantList videos;
    QSet<QString> seen;
    static const QStringList rendererKeys = {
        "videoRenderer", "gridVideoRenderer", "compactVideoRenderer"};

    std::function<void(const QJsonValue&)> walk = [&](const QJsonValue& node) {
        if (node.isObject()) {
            const QJsonObject obj = node.toObject();
            for (const QString& rk : rendererKeys) {
                if (obj.contains(rk) && obj.value(rk).isObject()) {
                    const QJsonObject vr = obj.value(rk).toObject();
                    if (SckdYouTube::isMembersOnlyVideoRenderer(vr)) {
                        SCKD_LOG_TRACE() << "[YouTube:Filter:Trace] skipping "
                                            "members-only video:"
                                         << vr.value("videoId").toString();
                        continue;
                    }
                    const QString vid = vr.value("videoId").toString();
                    const QString title = extractJsonText(vr.value("title"));
                    QString dur = extractJsonText(vr.value("lengthText"));
                    const QString pub = extractJsonText(vr.value("publishedTime"
                                                                 "Text"));
                    const QString views = extractJsonText(vr.value("viewCountTe"
                                                                   "xt"));
                    int percentWatched = 0;
                    const QJsonArray overlays = vr.value("thumbnailOverlays")
                                                    .toArray();
                    for (const QJsonValue& ov : overlays) {
                        const QJsonObject ovObj = ov.toObject();
                        if (ovObj.contains("thumbnailOverlayResumePlaybackRende"
                                           "rer")) {
                            percentWatched = qMax(percentWatched,
                                                  ovObj
                                                      .value("thumbnailOverlayR"
                                                             "esumePlaybackRend"
                                                             "erer")
                                                      .toObject()
                                                      .value("percentDurationWa"
                                                             "tched")
                                                      .toInt());
                        } else if (ovObj.contains("thumbnailOverlayPlaybackStat"
                                                  "usRenderer")) {
                            const QString st = extractJsonText(
                                ovObj
                                    .value("thumbnailOverlayPlaybackStatusRende"
                                           "rer")
                                    .toObject()
                                    .value("text"));
                            if (st.contains("WATCHED", Qt::CaseInsensitive)) {
                                percentWatched = 100;
                            }
                        } else if (dur.isEmpty()
                                   && ovObj.contains("thumbnailOverlayTimeStatu"
                                                     "sRenderer")) {
                            dur = extractJsonText(ovObj
                                                      .value("thumbnailOverlayT"
                                                             "imeStatusRendere"
                                                             "r")
                                                      .toObject()
                                                      .value("text"));
                        }
                    }
                    QString thumb;
                    const QJsonArray thumbs = vr.value("thumbnail")
                                                  .toObject()
                                                  .value("thumbnails")
                                                  .toArray();
                    if (!thumbs.isEmpty()) {
                        thumb = thumbs.last()
                                    .toObject()
                                    .value("url")
                                    .toString();
                        if (thumb.startsWith("//")) {
                            thumb.prepend("https:");
                        }
                    }
                    if (!vid.isEmpty() && !title.isEmpty()
                        && !seen.contains(vid)) {
                        seen.insert(vid);
                        qint64 ageSec = std::numeric_limits<qint64>::max();
                        const QString displayDate = formatPublishedDate(pub,
                                                                        ageSec);
                        videos.append(QVariantMap{
                            {"videoId", vid},
                            {"title", title},
                            {"thumbnail", thumb},
                            {"duration", dur},
                            {"published", displayDate},
                            {"views", views},
                            {"percentWatched", percentWatched},
                            {"ageSeconds", ageSec},
                        });
                    }
                }
            }
            if (obj.contains("lockupViewModel")
                && obj.value("lockupViewModel").isObject()) {
                const QJsonObject lv = obj.value("lockupViewModel").toObject();
                const QString vid = lv.value("contentId").toString();
                const QString ctype = lv.value("contentType").toString();
                if (!vid.isEmpty()
                    && (ctype.isEmpty() || ctype.contains("VIDEO"))
                    && !seen.contains(vid)) {
                    const QJsonObject meta = lv.value("metadata")
                                                 .toObject()
                                                 .value("lockupMetadataViewMode"
                                                        "l")
                                                 .toObject();
                    const QString title = meta.value("title")
                                              .toObject()
                                              .value("content")
                                              .toString();
                    QString views;
                    QString pub;
                    const QJsonArray rows = meta.value("metadata")
                                                .toObject()
                                                .value("contentMetadataViewMode"
                                                       "l")
                                                .toObject()
                                                .value("metadataRows")
                                                .toArray();
                    for (const QJsonValue& rowVal : rows) {
                        const QJsonArray parts = rowVal.toObject()
                                                     .value("metadataParts")
                                                     .toArray();
                        for (const QJsonValue& partVal : parts) {
                            const QString txt = partVal.toObject()
                                                    .value("text")
                                                    .toObject()
                                                    .value("content")
                                                    .toString()
                                                    .trimmed();
                            if (txt.isEmpty())
                                continue;
                            if (txt.contains("ago", Qt::CaseInsensitive)
                                || txt.contains("just now",
                                                Qt::CaseInsensitive)) {
                                pub = txt;
                            } else if (txt.contains("view",
                                                    Qt::CaseInsensitive)) {
                                views = txt;
                            }
                        }
                    }
                    QString dur;
                    int percentWatched = 0;
                    const QJsonValue thumbModel = lv.value("contentImage")
                                                      .toObject()
                                                      .value("thumbnailViewMode"
                                                             "l");
                    std::function<void(const QJsonValue&)> walkThumb =
                        [&](const QJsonValue& n) {
                            if (n.isObject()) {
                                const QJsonObject o = n.toObject();
                                if (dur.isEmpty()
                                    && o.contains("thumbnailBadgeViewModel")) {
                                    const QString txt = o.value("thumbnailBadge"
                                                                "ViewModel")
                                                            .toObject()
                                                            .value("text")
                                                            .toString()
                                                            .trimmed();
                                    static const QRegularExpression durRe("^\\d"
                                                                          "+(?:"
                                                                          ":\\d"
                                                                          "{2})"
                                                                          "+$");
                                    if (durRe.match(txt).hasMatch()
                                        || txt.compare("LIVE",
                                                       Qt::CaseInsensitive)
                                            == 0) {
                                        dur = txt;
                                    }
                                }
                                if (dur.isEmpty()
                                    && o.contains("thumbnailOverlayTimeStatusRe"
                                                  "nderer")) {
                                    const QString txt = extractJsonText(
                                        o.value("thumbnailOverlayTimeStatusRend"
                                                "erer")
                                            .toObject()
                                            .value("text"));
                                    if (!txt.isEmpty())
                                        dur = txt;
                                }
                                if (o.contains("thumbnailOverlayProgressBarView"
                                               "Model")) {
                                    const QJsonObject pb = o.value("thumbnailOv"
                                                                   "erlayProgre"
                                                                   "ssBarViewMo"
                                                                   "del")
                                                               .toObject();
                                    int pct = pb.value("startPercent").toInt();
                                    if (pct <= 0)
                                        pct = pb.value("progressPercent")
                                                  .toInt();
                                    if (pct <= 0)
                                        pct = pb.value("percentage").toInt();
                                    if (pct <= 0)
                                        pct = pb.value("percentDurationWatched")
                                                  .toInt();
                                    percentWatched = qMax(percentWatched, pct);
                                }
                                for (auto it = o.constBegin();
                                     it != o.constEnd();
                                     ++it) {
                                    walkThumb(it.value());
                                }
                            } else if (n.isArray()) {
                                for (const QJsonValue& item : n.toArray()) {
                                    walkThumb(item);
                                }
                            }
                        };
                    walkThumb(thumbModel);
                    if (dur.isEmpty()) {
                        // Fallback: parse duration from accessibility label if
                        // present
                        const QString acc = lv.value("contentImage")
                                                .toObject()
                                                .value("thumbnailViewModel")
                                                .toObject()
                                                .value("image")
                                                .toObject()
                                                .value("accessibilityLabel")
                                                .toString();
                        static const QRegularExpression accDurRe("(\\d+(?::\\d{"
                                                                 "2})+)");
                        if (const auto am = accDurRe.match(acc);
                            am.hasMatch()) {
                            dur = am.captured(1);
                        }
                    }
                    QString thumb;
                    const QJsonArray sources = lv.value("contentImage")
                                                   .toObject()
                                                   .value("thumbnailViewModel")
                                                   .toObject()
                                                   .value("image")
                                                   .toObject()
                                                   .value("sources")
                                                   .toArray();
                    if (!sources.isEmpty()) {
                        thumb = sources.last()
                                    .toObject()
                                    .value("url")
                                    .toString();
                        if (thumb.startsWith("//")) {
                            thumb.prepend("https:");
                        }
                    }
                    if (!title.isEmpty()) {
                        seen.insert(vid);
                        qint64 ageSec = std::numeric_limits<qint64>::max();
                        const QString displayDate = formatPublishedDate(pub,
                                                                        ageSec);
                        videos.append(QVariantMap{
                            {"videoId", vid},
                            {"title", title},
                            {"thumbnail", thumb},
                            {"duration", dur},
                            {"published", displayDate},
                            {"views", views},
                            {"percentWatched", percentWatched},
                            {"ageSeconds", ageSec},
                        });
                    }
                }
            }
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                walk(it.value());
            }
        } else if (node.isArray()) {
            for (const QJsonValue& v : node.toArray()) {
                walk(v);
            }
        }
    };
    walk(data);
    std::stable_sort(
        videos.begin(), videos.end(), [](const QVariant& a, const QVariant& b) {
            return a.toMap().value("ageSeconds").toLongLong()
                < b.toMap().value("ageSeconds").toLongLong();
        });
    return videos;
}
