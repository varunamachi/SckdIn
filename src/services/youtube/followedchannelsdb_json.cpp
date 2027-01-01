#include "followedchannelsdb.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

QJsonObject FollowedChannelsDb::exportToJson(
    const QStringList& sections) const {
    const auto wants = [&sections](const char* key) {
        return sections.isEmpty() || sections.contains(QLatin1String(key));
    };

    QJsonObject root;
    root["version"] = 3;
    root["exported_at"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    root["db_path"] = databasePath();

    if (wants("youtube_channels")) {
        QJsonArray chArr;
        const QVariantList channels = loadChannels();
        for (const QVariant& v : channels) {
            const QVariantMap ch = v.toMap();
            QJsonObject o;
            o["id"] = ch.value("id").toString();
            o["title"] = ch.value("title").toString();
            o["url"] = ch.value("url").toString();
            o["avatar"] = ch.value("avatar").toString();
            o["subscribers"] = ch.value("subscribers").toString();
            o["sort_order"] = ch.value("sortOrder").toInt();
            o["last_published_secs"] = ch.value("lastPublishedSecs")
                                           .toLongLong();
            o["last_published_label"] = ch.value("lastPublishedLabel")
                                            .toString();
            o["exclude_from_latest"] = ch.value("excludeFromLatest").toBool();
            o["high_volume"] = ch.value("highVolume").toBool();
            QJsonArray tArr;
            for (const QString& t : ch.value("tags").toStringList()) {
                tArr.append(t);
            }
            o["tags"] = tArr;
            chArr.append(o);
        }
        root["followed_channels"] = chArr;
    }

    if (wants("youtube_favorites")) {
        QJsonArray favArr;
        const QVariantList favs = loadFavoriteVideos();
        for (const QVariant& v : favs) {
            const QVariantMap fm = v.toMap();
            QJsonObject o;
            o["video_id"] = fm.value("videoId").toString();
            o["title"] = fm.value("title").toString();
            o["channel_id"] = fm.value("channelId").toString();
            o["channel_title"] = fm.value("channelTitle").toString();
            o["thumbnail"] = fm.value("thumbnail").toString();
            o["duration"] = fm.value("duration").toString();
            o["published"] = fm.value("published").toString();
            o["added_at"] = fm.value("addedAt").toLongLong();
            favArr.append(o);
        }
        root["favorite_videos"] = favArr;
    }

    if (m_db.isOpen()) {
        if (wants("youtube_progress")) {
            QJsonArray progArr;
            QSqlQuery qp(m_db);
            if (qp.exec("SELECT video_id, current_time, duration, "
                        "percent_watched, updated_at FROM video_progress")) {
                while (qp.next()) {
                    progArr.append(QJsonObject{
                        {"video_id", qp.value(0).toString()},
                        {"current_time", qp.value(1).toDouble()},
                        {"duration", qp.value(2).toDouble()},
                        {"percent_watched", qp.value(3).toInt()},
                        {"updated_at", qp.value(4).toLongLong()},
                    });
                }
            }
            root["video_progress"] = progArr;
        }

        if (wants("youtube_history")) {
            QJsonArray histArr;
            QSqlQuery qh(m_db);
            if (qh.exec("SELECT video_id, title, channel_id, channel_title, "
                        "thumbnail, duration, published_label, played_at FROM "
                        "video_history ORDER BY played_at DESC")) {
                while (qh.next()) {
                    histArr.append(QJsonObject{
                        {"video_id", qh.value(0).toString()},
                        {"title", qh.value(1).toString()},
                        {"channel_id", qh.value(2).toString()},
                        {"channel_title", qh.value(3).toString()},
                        {"thumbnail", qh.value(4).toString()},
                        {"duration", qh.value(5).toString()},
                        {"published_label", qh.value(6).toString()},
                        {"played_at", qh.value(7).toLongLong()},
                    });
                }
            }
            root["video_history"] = histArr;
        }

        if (wants("app_config")) {
            QJsonObject cfgObj;
            QSqlQuery qc(m_db);
            if (qc.exec("SELECT key, value FROM app_config")) {
                while (qc.next()) {
                    cfgObj.insert(qc.value(0).toString(),
                                  qc.value(1).toString());
                }
            }
            root["app_config"] = cfgObj;
        }

        if (wants("audioaddict")) {
            QJsonArray aaFollowedArr;
            QSqlQuery qaf(m_db);
            if (qaf.exec("SELECT network_key, channel_id, added_at FROM "
                         "aa_followed_channels")) {
                while (qaf.next()) {
                    aaFollowedArr.append(QJsonObject{
                        {"network_key", qaf.value(0).toString()},
                        {"channel_id", qaf.value(1).toInt()},
                        {"added_at", qaf.value(2).toLongLong()},
                    });
                }
            }
            root["aa_followed_channels"] = aaFollowedArr;

            QJsonArray aaLikedArr;
            QSqlQuery qal(m_db);
            if (qal.exec("SELECT track_key, track_id, title, artist, "
                         "network_key, network_name, channel_id, channel_key, "
                         "channel_name, art, liked_at FROM aa_liked_tracks")) {
                while (qal.next()) {
                    aaLikedArr.append(QJsonObject{
                        {"track_key", qal.value(0).toString()},
                        {"track_id", qal.value(1).toInt()},
                        {"title", qal.value(2).toString()},
                        {"artist", qal.value(3).toString()},
                        {"network_key", qal.value(4).toString()},
                        {"network_name", qal.value(5).toString()},
                        {"channel_id", qal.value(6).toInt()},
                        {"channel_key", qal.value(7).toString()},
                        {"channel_name", qal.value(8).toString()},
                        {"art", qal.value(9).toString()},
                        {"liked_at", qal.value(10).toLongLong()},
                    });
                }
            }
            root["aa_liked_tracks"] = aaLikedArr;

            QJsonArray aaDislikedArr;
            QSqlQuery qad(m_db);
            if (qad.exec("SELECT track_key FROM aa_disliked_tracks")) {
                while (qad.next()) {
                    aaDislikedArr.append(qad.value(0).toString());
                }
            }
            root["aa_disliked_tracks"] = aaDislikedArr;

            QJsonArray aaStOrderArr;
            QSqlQuery qas(m_db);
            if (qas.exec("SELECT network_key, sort_order FROM aa_station_order "
                         "ORDER BY sort_order ASC")) {
                while (qas.next()) {
                    aaStOrderArr.append(QJsonObject{
                        {"network_key", qas.value(0).toString()},
                        {"sort_order", qas.value(1).toInt()},
                    });
                }
            }
            root["aa_station_order"] = aaStOrderArr;

            QJsonArray aaChOrderArr;
            QSqlQuery qaco(m_db);
            if (qaco.exec("SELECT network_key, channel_key, sort_order FROM "
                          "aa_channel_order ORDER BY network_key ASC, "
                          "sort_order ASC")) {
                while (qaco.next()) {
                    aaChOrderArr.append(QJsonObject{
                        {"network_key", qaco.value(0).toString()},
                        {"channel_key", qaco.value(1).toString()},
                        {"sort_order", qaco.value(2).toInt()},
                    });
                }
            }
            root["aa_channel_order"] = aaChOrderArr;

            QJsonObject aaSelCatObj;
            QSqlQuery qasc(m_db);
            if (qasc.exec("SELECT network_key, category_id FROM "
                          "aa_selected_category")) {
                while (qasc.next()) {
                    aaSelCatObj.insert(qasc.value(0).toString(),
                                       qasc.value(1).toString());
                }
            }
            root["aa_selected_category"] = aaSelCatObj;
        }

        if (wants("equalizer")) {
            QJsonArray eqArr;
            QSqlQuery qeq(m_db);
            if (qeq.exec("SELECT name, gains_json, preamp_db, updated_at FROM "
                         "eq_presets ORDER BY LOWER(name) ASC, name ASC")) {
                while (qeq.next()) {
                    eqArr.append(QJsonObject{
                        {"name", qeq.value(0).toString()},
                        {"gains_json", qeq.value(1).toString()},
                        {"preamp_db", qeq.value(2).toDouble()},
                        {"updated_at", qeq.value(3).toLongLong()},
                    });
                }
            }
            root["eq_presets"] = eqArr;
        }

        if (wants("local_audio")) {
            const QString rawDirs = getConfigValue(QStringLiteral("local_audio_"
                                                                  "dirs"),
                                                   QString());
            QJsonArray dirsArr;
            if (!rawDirs.trimmed().isEmpty()) {
                const QJsonDocument ddoc = QJsonDocument::fromJson(
                    rawDirs.toUtf8());
                if (ddoc.isArray()) {
                    dirsArr = ddoc.array();
                }
            }
            root["local_audio_dirs"] = dirsArr;

            QJsonArray plArr;
            for (const QVariant& v : loadLocalAudioPlaylists()) {
                const QVariantMap pm = v.toMap();
                const int pid = pm.value(QStringLiteral("id")).toInt();
                QJsonArray items;
                for (const QString& fp : loadLocalAudioPlaylistPaths(pid)) {
                    items.append(fp);
                }
                plArr.append(QJsonObject{
                    {"name", pm.value(QStringLiteral("name")).toString()},
                    {"tracks", items},
                });
            }
            root["local_audio_playlists"] = plArr;

            QJsonArray laFavArr;
            for (const QVariant& v : loadLocalAudioFavorites()) {
                const QVariantMap fm = v.toMap();
                laFavArr.append(QJsonObject{
                    {"item_type",
                     fm.value(QStringLiteral("itemType")).toString()},
                    {"item_key",
                     fm.value(QStringLiteral("itemKey")).toString()},
                    {"artist", fm.value(QStringLiteral("artist")).toString()},
                    {"album", fm.value(QStringLiteral("album")).toString()},
                    {"title", fm.value(QStringLiteral("title")).toString()},
                    {"added_at",
                     fm.value(QStringLiteral("addedAt")).toLongLong()},
                });
            }
            root["local_audio_favorites"] = laFavArr;

            QJsonArray qArr;
            for (const QString& fp : loadLocalAudioPlayQueue()) {
                qArr.append(fp);
            }
            root["local_audio_play_queue"] = qArr;
        }
    }

    return root;
}

bool FollowedChannelsDb::importFromJson(const QJsonObject& root,
                                        int* importedChannels,
                                        int* importedFavorites,
                                        const QStringList& sections) {
    if (!m_db.isOpen()) {
        return false;
    }
    const auto wants = [&sections](const char* key) {
        return sections.isEmpty() || sections.contains(QLatin1String(key));
    };

    int chCount = 0;
    int favCount = 0;

    m_db.transaction();
    // Missing sections and unknown/extra keys are intentionally ignored.
    if (wants("youtube_channels") && root.contains("followed_channels")
        && root.value("followed_channels").isArray()) {
        const QJsonArray chArr = root.value("followed_channels").toArray();
        for (const QJsonValue& val : chArr) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString id = o.value("id").toString().trimmed();
            const QString title = o.value("title").toString().trimmed();
            if (id.isEmpty() || title.isEmpty())
                continue;

            QSqlQuery q(m_db);
            q.prepare("INSERT INTO followed_channels "
                      "(id, title, url, avatar, subscribers, sort_order, "
                      "last_published_secs, last_published_label, added_at, "
                      "exclude_from_latest, high_volume) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                      "ON CONFLICT(id) DO UPDATE SET "
                      "title = excluded.title, "
                      "url = CASE WHEN excluded.url != '' THEN excluded.url "
                      "ELSE followed_channels.url END, "
                      "avatar = CASE WHEN excluded.avatar != '' THEN "
                      "excluded.avatar ELSE followed_channels.avatar END, "
                      "subscribers = CASE WHEN excluded.subscribers != '' THEN "
                      "excluded.subscribers ELSE followed_channels.subscribers "
                      "END, "
                      "sort_order = excluded.sort_order, "
                      "exclude_from_latest = excluded.exclude_from_latest, "
                      "high_volume = excluded.high_volume");
            q.addBindValue(id);
            q.addBindValue(title);
            q.addBindValue(o.value("url").toString().trimmed());
            q.addBindValue(o.value("avatar").toString().trimmed());
            q.addBindValue(o.value("subscribers").toString().trimmed());
            q.addBindValue(o.value("sort_order").toInt());
            q.addBindValue(
                o.value("last_published_secs").toVariant().toLongLong());
            q.addBindValue(
                o.value("last_published_label").toString().trimmed());
            q.addBindValue(QDateTime::currentSecsSinceEpoch());
            q.addBindValue(o.value("exclude_from_latest").toBool() ? 1 : 0);
            q.addBindValue(o.value("high_volume").toBool() ? 1 : 0);
            if (q.exec()) {
                ++chCount;
                if (o.contains("tags") && o.value("tags").isArray()) {
                    QSqlQuery del(m_db);
                    del.prepare("DELETE FROM channel_tags WHERE channel_id = "
                                "?");
                    del.addBindValue(id);
                    del.exec();
                    QSqlQuery ins(m_db);
                    ins.prepare("INSERT OR IGNORE INTO channel_tags "
                                "(channel_id, tag) VALUES (?, ?)");
                    for (const QJsonValue& tv : o.value("tags").toArray()) {
                        const QString t = tv.toString().trimmed();
                        if (!t.isEmpty()) {
                            ins.addBindValue(id);
                            ins.addBindValue(t);
                            ins.exec();
                        }
                    }
                }
            }
        }
    }

    if (wants("youtube_favorites") && root.contains("favorite_videos")
        && root.value("favorite_videos").isArray()) {
        const QJsonArray favArr = root.value("favorite_videos").toArray();
        for (const QJsonValue& val : favArr) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString vid = o.value("video_id").toString().trimmed();
            if (vid.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO favorite_videos "
                      "(video_id, title, channel_id, channel_title, thumbnail, "
                      "duration, published, added_at) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
            q.addBindValue(vid);
            q.addBindValue(o.value("title").toString().trimmed());
            q.addBindValue(o.value("channel_id").toString().trimmed());
            q.addBindValue(o.value("channel_title").toString().trimmed());
            q.addBindValue(o.value("thumbnail").toString().trimmed());
            q.addBindValue(o.value("duration").toString().trimmed());
            q.addBindValue(o.value("published").toString().trimmed());
            const qint64 addedAt = o.value("added_at").toVariant().toLongLong();
            q.addBindValue(addedAt > 0 ? addedAt
                                       : QDateTime::currentSecsSinceEpoch());
            if (q.exec()) {
                ++favCount;
            }
        }
    }

    if (wants("youtube_progress") && root.contains("video_progress")
        && root.value("video_progress").isArray()) {
        for (const QJsonValue& val : root.value("video_progress").toArray()) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString vid = o.value("video_id").toString().trimmed();
            if (vid.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO video_progress (video_id, "
                      "current_time, duration, percent_watched, updated_at) "
                      "VALUES (?, ?, ?, ?, ?)");
            q.addBindValue(vid);
            q.addBindValue(qMax(0.0, o.value("current_time").toDouble()));
            q.addBindValue(qMax(0.0, o.value("duration").toDouble()));
            q.addBindValue(qBound(0, o.value("percent_watched").toInt(), 100));
            const qint64 ts = o.value("updated_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("youtube_history") && root.contains("video_history")
        && root.value("video_history").isArray()) {
        for (const QJsonValue& val : root.value("video_history").toArray()) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString vid = o.value("video_id").toString().trimmed();
            if (vid.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO video_history (video_id, title, "
                      "channel_id, channel_title, thumbnail, duration, "
                      "published_label, played_at) VALUES (?, ?, ?, ?, ?, ?, "
                      "?, ?)");
            q.addBindValue(vid);
            q.addBindValue(o.value("title").toString().trimmed());
            q.addBindValue(o.value("channel_id").toString().trimmed());
            q.addBindValue(o.value("channel_title").toString().trimmed());
            q.addBindValue(o.value("thumbnail").toString().trimmed());
            q.addBindValue(o.value("duration").toString().trimmed());
            q.addBindValue(o.value("published_label").toString().trimmed());
            const qint64 ts = o.value("played_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("app_config") && root.contains("app_config")
        && root.value("app_config").isObject()) {
        const QJsonObject cfg = root.value("app_config").toObject();
        for (auto it = cfg.constBegin(); it != cfg.constEnd(); ++it) {
            const QString k = it.key().trimmed();
            if (k.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO app_config (key, value) VALUES "
                      "(?, ?)");
            q.addBindValue(k);
            q.addBindValue(it.value().toString());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_followed_channels")
        && root.value("aa_followed_channels").isArray()) {
        for (const QJsonValue& val :
             root.value("aa_followed_channels").toArray()) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString net = o.value("network_key").toString().trimmed();
            const int cid = o.value("channel_id").toInt();
            if (net.isEmpty() || cid <= 0)
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_followed_channels "
                      "(network_key, channel_id, added_at) VALUES (?, ?, ?)");
            q.addBindValue(net);
            q.addBindValue(cid);
            const qint64 ts = o.value("added_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_liked_tracks")
        && root.value("aa_liked_tracks").isArray()) {
        for (const QJsonValue& val : root.value("aa_liked_tracks").toArray()) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString tk = o.value("track_key").toString().trimmed();
            if (tk.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_liked_tracks (track_key, "
                      "track_id, title, artist, network_key, network_name, "
                      "channel_id, channel_key, channel_name, art, liked_at) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
            q.addBindValue(tk);
            q.addBindValue(o.value("track_id").toInt());
            q.addBindValue(o.value("title").toString().trimmed());
            q.addBindValue(o.value("artist").toString().trimmed());
            q.addBindValue(o.value("network_key").toString().trimmed());
            q.addBindValue(o.value("network_name").toString().trimmed());
            q.addBindValue(o.value("channel_id").toInt());
            q.addBindValue(o.value("channel_key").toString().trimmed());
            q.addBindValue(o.value("channel_name").toString().trimmed());
            q.addBindValue(o.value("art").toString().trimmed());
            const qint64 ts = o.value("liked_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_disliked_tracks")
        && root.value("aa_disliked_tracks").isArray()) {
        for (const QJsonValue& val :
             root.value("aa_disliked_tracks").toArray()) {
            const QString tk = val.toString().trimmed();
            if (tk.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR IGNORE INTO aa_disliked_tracks (track_key) "
                      "VALUES (?)");
            q.addBindValue(tk);
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_station_order")
        && root.value("aa_station_order").isArray()) {
        for (const QJsonValue& val : root.value("aa_station_order").toArray()) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString net = o.value("network_key").toString().trimmed();
            if (net.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_station_order (network_key, "
                      "sort_order) VALUES (?, ?)");
            q.addBindValue(net);
            q.addBindValue(o.value("sort_order").toInt());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_channel_order")
        && root.value("aa_channel_order").isArray()) {
        for (const QJsonValue& val : root.value("aa_channel_order").toArray()) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString net = o.value("network_key").toString().trimmed();
            const QString ck = o.value("channel_key").toString().trimmed();
            if (net.isEmpty() || ck.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_channel_order (network_key, "
                      "channel_key, sort_order) VALUES (?, ?, ?)");
            q.addBindValue(net);
            q.addBindValue(ck);
            q.addBindValue(o.value("sort_order").toInt());
            q.exec();
        }
    }

    if (wants("audioaddict") && root.contains("aa_selected_category")
        && root.value("aa_selected_category").isObject()) {
        const QJsonObject cats = root.value("aa_selected_category").toObject();
        for (auto it = cats.constBegin(); it != cats.constEnd(); ++it) {
            const QString net = it.key().trimmed();
            if (net.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO aa_selected_category "
                      "(network_key, category_id) VALUES (?, ?)");
            q.addBindValue(net);
            q.addBindValue(it.value().toString().trimmed());
            q.exec();
        }
    }

    if (wants("equalizer") && root.contains("eq_presets")
        && root.value("eq_presets").isArray()) {
        for (const QJsonValue& val : root.value("eq_presets").toArray()) {
            if (!val.isObject())
                continue;
            const QJsonObject o = val.toObject();
            const QString name = o.value("name").toString().trimmed();
            if (name.isEmpty())
                continue;
            QSqlQuery q(m_db);
            q.prepare("INSERT OR REPLACE INTO eq_presets (name, gains_json, "
                      "preamp_db, updated_at) VALUES (?, ?, ?, ?)");
            q.addBindValue(name);
            q.addBindValue(
                o.value("gains_json").toString(QStringLiteral("[]")));
            q.addBindValue(o.value("preamp_db").toDouble(0.0));
            const qint64 ts = o.value("updated_at").toVariant().toLongLong();
            q.addBindValue(ts > 0 ? ts : QDateTime::currentSecsSinceEpoch());
            q.exec();
        }
    }

    if (wants("local_audio")) {
        if (root.contains("local_audio_dirs")
            && root.value("local_audio_dirs").isArray()) {
            QJsonArray validDirs;
            for (const QJsonValue& dv :
                 root.value("local_audio_dirs").toArray()) {
                const QString d = dv.toString().trimmed();
                if (!d.isEmpty() && QDir(d).exists()) {
                    validDirs.append(d);
                }
            }
            if (!validDirs.isEmpty()) {
                QSqlQuery q(m_db);
                q.prepare("INSERT OR REPLACE INTO app_config (key, value) "
                          "VALUES (?, ?)");
                q.addBindValue(QStringLiteral("local_audio_dirs"));
                q.addBindValue(QString::fromUtf8(
                    QJsonDocument(validDirs).toJson(QJsonDocument::Compact)));
                q.exec();
            }
        }

        if (root.contains("local_audio_playlists")
            && root.value("local_audio_playlists").isArray()) {
            for (const QJsonValue& val :
                 root.value("local_audio_playlists").toArray()) {
                if (!val.isObject())
                    continue;
                const QJsonObject o = val.toObject();
                const QString name = o.value("name").toString().trimmed();
                if (name.isEmpty())
                    continue;
                QSqlQuery qpl(m_db);
                qpl.prepare("INSERT OR IGNORE INTO local_audio_playlists "
                            "(name, created_at) VALUES (?, ?)");
                qpl.addBindValue(name);
                qpl.addBindValue(QDateTime::currentSecsSinceEpoch());
                qpl.exec();

                QSqlQuery qid(m_db);
                qid.prepare("SELECT id FROM local_audio_playlists WHERE name = "
                            "?");
                qid.addBindValue(name);
                if (!qid.exec() || !qid.next())
                    continue;
                const int pid = qid.value(0).toInt();

                QSqlQuery delItems(m_db);
                delItems.prepare("DELETE FROM local_audio_playlist_items WHERE "
                                 "playlist_id = ?");
                delItems.addBindValue(pid);
                delItems.exec();

                int order = 0;
                QSqlQuery insItem(m_db);
                insItem.prepare("INSERT OR IGNORE INTO "
                                "local_audio_playlist_items (playlist_id, "
                                "file_path, sort_order) VALUES (?, ?, ?)");
                for (const QJsonValue& tv : o.value("tracks").toArray()) {
                    const QString fp = tv.toString().trimmed();
                    if (fp.isEmpty() || !QFile::exists(fp))
                        continue;
                    insItem.bindValue(0, pid);
                    insItem.bindValue(1, fp);
                    insItem.bindValue(2, order++);
                    insItem.exec();
                }
            }
        }

        if (root.contains("local_audio_favorites")
            && root.value("local_audio_favorites").isArray()) {
            for (const QJsonValue& val :
                 root.value("local_audio_favorites").toArray()) {
                if (!val.isObject())
                    continue;
                const QJsonObject o = val.toObject();
                const QString type = o.value("item_type").toString().trimmed();
                const QString key = o.value("item_key").toString().trimmed();
                if (type.isEmpty() || key.isEmpty())
                    continue;
                if (type == QLatin1String("track") && !QFile::exists(key))
                    continue;
                QSqlQuery q(m_db);
                q.prepare("INSERT OR REPLACE INTO local_audio_favorites "
                          "(item_type, item_key, artist, album, title, "
                          "added_at) VALUES (?, ?, ?, ?, ?, ?)");
                q.addBindValue(type);
                q.addBindValue(key);
                q.addBindValue(o.value("artist").toString());
                q.addBindValue(o.value("album").toString());
                q.addBindValue(o.value("title").toString());
                const qint64 ts = o.value("added_at").toVariant().toLongLong();
                q.addBindValue(ts > 0 ? ts
                                      : QDateTime::currentSecsSinceEpoch());
                q.exec();
            }
        }

        if (root.contains("local_audio_play_queue")
            && root.value("local_audio_play_queue").isArray()) {
            QSqlQuery delQ(m_db);
            delQ.exec("DELETE FROM local_audio_play_queue");
            int order = 0;
            QSqlQuery insQ(m_db);
            insQ.prepare("INSERT INTO local_audio_play_queue (sort_order, "
                         "file_path) VALUES (?, ?)");
            for (const QJsonValue& tv :
                 root.value("local_audio_play_queue").toArray()) {
                const QString fp = tv.toString().trimmed();
                if (fp.isEmpty() || !QFile::exists(fp))
                    continue;
                insQ.bindValue(0, order++);
                insQ.bindValue(1, fp);
                insQ.exec();
            }
        }

        if (root.contains("local_audio_tracks")
            && root.value("local_audio_tracks").isArray()) {
            for (const QJsonValue& val :
                 root.value("local_audio_tracks").toArray()) {
                if (!val.isObject())
                    continue;
                const QJsonObject o = val.toObject();
                const QString fp = o.value("file_path").toString().trimmed();
                if (fp.isEmpty() || !QFile::exists(fp))
                    continue;
                QSqlQuery q(m_db);
                q.prepare("INSERT OR REPLACE INTO local_audio_tracks "
                          "(file_path, title, artist, album, genre, "
                          "track_number, year, duration_secs, bitrate, "
                          "sample_rate, channels, file_size, mtime, art_path, "
                          "art_source, root_dir, added_at) "
                          "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
                          "?, ?, ?)");
                q.addBindValue(fp);
                q.addBindValue(o.value("title").toString());
                q.addBindValue(o.value("artist").toString());
                q.addBindValue(o.value("album").toString());
                q.addBindValue(o.value("genre").toString());
                q.addBindValue(o.value("track_number").toInt());
                q.addBindValue(o.value("year").toInt());
                q.addBindValue(o.value("duration_secs").toDouble());
                q.addBindValue(o.value("bitrate").toInt());
                q.addBindValue(o.value("sample_rate").toInt());
                q.addBindValue(o.value("channels").toInt());
                q.addBindValue(o.value("file_size").toVariant().toLongLong());
                q.addBindValue(o.value("mtime").toVariant().toLongLong());
                q.addBindValue(o.value("art_path").toString());
                q.addBindValue(o.value("art_source").toString());
                q.addBindValue(o.value("root_dir").toString());
                const qint64 ts = o.value("added_at").toVariant().toLongLong();
                q.addBindValue(ts > 0 ? ts
                                      : QDateTime::currentSecsSinceEpoch());
                q.exec();
            }
        }
    }

    m_db.commit();

    if (importedChannels != nullptr)
        *importedChannels = chCount;
    if (importedFavorites != nullptr)
        *importedFavorites = favCount;
    return true;
}

// ======== Dedicated AudioAddict Table Accessors ========
