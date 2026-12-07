#include "backend.h"

#include <QAudioOutput>
#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QMediaPlayer>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QThread>
#include <QTime>
#include <QUrl>
#include <QVector>
#include <algorithm>
#include <cmath>

// ============================================================================
// Dhyana Audio Sanctum: Dual Cliamp + Blanket Integration
// ============================================================================

struct BlanketSoundDef {
    const char *id;
    const char *title;
    const char *category;
    const char *icon;
};

static const BlanketSoundDef kBlanketSoundDefs[] = {
    {"rain",         "Rain",         "Nature",    "rain"},
    {"storm",        "Storm",        "Nature",    "storm"},
    {"wind",         "Wind",         "Nature",    "wind"},
    {"waves",        "Waves",        "Nature",    "waves"},
    {"stream",       "Stream",       "Nature",    "stream"},
    {"birds",        "Birds",        "Nature",    "birds"},
    {"summer-night", "Summer Night", "Nature",    "summer-night"},
    {"train",        "Train",        "Travel",    "train"},
    {"boat",         "Boat",         "Travel",    "boat"},
    {"city",         "City",         "Travel",    "city"},
    {"coffee-shop",  "Coffee Shop",  "Interiors", "coffee-shop"},
    {"fireplace",    "Fireplace",    "Interiors", "fireplace"},
    {"pink-noise",   "Pink Noise",   "Noise",     "pink-noise"},
    {"white-noise",  "White Noise",  "Noise",     "white-noise"}
};

QString Backend::cliampConfigDir() const {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_CLIAMP_CONFIG_DIR"))
        return qEnvironmentVariable("LEVELUP_CLIAMP_CONFIG_DIR");
    return QDir::homePath() + QStringLiteral("/.config/cliamp");
}

QString Backend::cliampSocketPath() const {
    return QDir(cliampConfigDir()).filePath(QStringLiteral("cliamp.sock"));
}

void Backend::initAudioSanctum() {
    m_cliampInstalled = !QStandardPaths::findExecutable(QStringLiteral("cliamp")).isEmpty()
        || QFileInfo::exists(QStringLiteral("/usr/bin/cliamp"));
    m_blanketInstalled = !QStandardPaths::findExecutable(QStringLiteral("blanket")).isEmpty()
        || QFileInfo::exists(QStringLiteral("/usr/bin/blanket"))
        || QFileInfo::exists(QStringLiteral("/usr/share/blanket/blanket.gresource"));

    for (const auto &def : kBlanketSoundDefs) {
        const QString id = QString::fromLatin1(def.id);
        m_blanketVolumes.insert(id, 0);
        m_blanketPrevVolumes.insert(id, 50);
    }

    m_blanketPresets.clear();
    auto addPreset = [this](const QString &id, const QString &title, const QString &subtitle) {
        QVariantMap p;
        p["id"] = id;
        p["title"] = title;
        p["subtitle"] = subtitle;
        m_blanketPresets.append(p);
    };
    addPreset(QStringLiteral("rainy-study"),  tr("Rainy Study"),  tr("Rain 55% · Storm 25% · Fireplace 35%"));
    addPreset(QStringLiteral("coffee-rain"),  tr("Coffee & Rain"), tr("Coffee Shop 45% · Rain 40%"));
    addPreset(QStringLiteral("forest-stream"),tr("Forest Stream"), tr("Stream 55% · Birds 35% · Wind 25%"));
    addPreset(QStringLiteral("night-train"),  tr("Night Train"),   tr("Train 50% · Rain 35% · Summer Night 25%"));
    addPreset(QStringLiteral("deep-noise"),   tr("Deep Noise"),    tr("Pink Noise 45% · Waves 30%"));

    loadBlanketStateFromGSettings();
    rebuildBlanketSoundModels();

    m_cliampJobTimer.setInterval(80);
    connect(&m_cliampJobTimer, &QTimer::timeout, this, &Backend::pollCliampPendingJob);

    m_cliampProvider = QStringLiteral("local");
    reloadCliampPlaylistsAndTracks();

    pollCliampSocketState();
    if (m_cliampRunning) {
        m_cliampProvider = QStringLiteral("spotify");
        refreshCliampProviderPlaylists();
    }

    m_audioPollTimer.setInterval(1500);
    connect(&m_audioPollTimer, &QTimer::timeout, this, &Backend::pollCliampSocketState);
    if (qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        m_audioPollTimer.start();
    }
}

void Backend::setActiveAudioApp(const QString &app) {
    const QString clean = (app.trimmed().toLower() == "blanket") ? QStringLiteral("blanket") : QStringLiteral("cliamp");
    if (m_activeAudioApp == clean)
        return;
    m_activeAudioApp = clean;
    emit audioChanged();
}

void Backend::setSyncAudioWithDhyana(bool sync) {
    if (m_syncAudioWithDhyana == sync)
        return;
    m_syncAudioWithDhyana = sync;
    emit audioChanged();
    setStatusMessage(sync
        ? tr("Audio Sanctum linked to Dhyana focus timer")
        : tr("Audio Sanctum unlinked from Dhyana focus timer"));
}

QString Backend::audioSummaryLabel() const {
    QStringList parts;
    if (m_cliampRunning && (m_cliampState == "playing" || m_cliampState == "paused")) {
        const QString icon = (m_cliampState == "playing") ? QStringLiteral("♫ ") : QStringLiteral("⏸ ");
        const QString track = m_cliampTitle.isEmpty() ? tr("Cliamp") : m_cliampTitle;
        parts.append(icon + track);
    }
    const int activeBlanket = blanketActiveSoundCount();
    if (m_blanketPlaying && activeBlanket > 0) {
        parts.append(tr("🌧 %1 ambient").arg(activeBlanket));
    }
    return parts.join(QStringLiteral("  ·  "));
}

QString Backend::cliampFormattedProgress() const {
    return QString("%1 / %2")
        .arg(formatDurationClock(std::max(0, m_cliampPositionSecs)),
             formatDurationClock(std::max(0, m_cliampDurationSecs)));
}

int Backend::blanketActiveSoundCount() const {
    int count = 0;
    for (auto it = m_blanketVolumes.constBegin(); it != m_blanketVolumes.constEnd(); ++it) {
        if (it.value() > 0)
            count += 1;
    }
    return count;
}

void Backend::setCliampProvider(const QString &provider) {
    QString clean = provider.trimmed().toLower();
    if (clean != "spotify" && clean != "cliamp" && clean != "local")
        clean = QStringLiteral("spotify");
    if (m_cliampProvider == clean && !m_allCliampPlaylists.isEmpty())
        return;

    m_cliampProvider = clean;
    m_cliampPlaylistFilter.clear();
    m_cliampTrackFilter.clear();
    if (clean == "local") {
        m_cliampLoading = false;
        m_cliampLoadingStatus.clear();
        reloadCliampPlaylistsAndTracks();
        emit audioChanged();
        return;
    }

    if (m_cachedProviderPlaylists.contains(clean) && !m_cachedProviderPlaylists.value(clean).isEmpty()) {
        m_allCliampPlaylists = m_cachedProviderPlaylists.value(clean);
        applyCliampFilters();
        emit audioChanged();
        if (!m_allCliampPlaylists.isEmpty()) {
            const QVariantMap firstPl = m_allCliampPlaylists.first().toMap();
            selectCliampPlaylist(firstPl.value("id").toString(), firstPl.value("name").toString(), clean, false);
        }
        return;
    }

    refreshCliampProviderPlaylists();
}

void Backend::setCliampPlaylistFilter(const QString &filter) {
    if (m_cliampPlaylistFilter == filter)
        return;
    m_cliampPlaylistFilter = filter;
    applyCliampFilters();
    emit audioChanged();
}

void Backend::setCliampTrackFilter(const QString &filter) {
    if (m_cliampTrackFilter == filter)
        return;
    m_cliampTrackFilter = filter;
    applyCliampFilters();
    emit audioChanged();
}

void Backend::setSelectedCliampPlaylist(const QString &playlistName) {
    const QString clean = playlistName.trimmed();
    if (clean.isEmpty())
        return;
    // Look up matching playlist ID if present in m_allCliampPlaylists
    for (const QVariant &v : m_allCliampPlaylists) {
        const QVariantMap m = v.toMap();
        if (m.value("name").toString().compare(clean, Qt::CaseInsensitive) == 0
            || m.value("id").toString().compare(clean, Qt::CaseInsensitive) == 0) {
            selectCliampPlaylist(m.value("id").toString(), m.value("name").toString(), m.value("provider").toString(), false);
            return;
        }
    }
    m_selectedCliampPlaylist = clean;
    m_selectedCliampPlaylistId = clean;
    reloadCliampPlaylistsAndTracks();
    emit audioChanged();
}

static QVariantMap buildTrackItemMap(int rawIndex,
                                     const QString &title,
                                     const QString &artist,
                                     const QString &album,
                                     const QString &path,
                                     int durationSecs,
                                     const QString &activePath) {
    QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty()) {
        if (path.startsWith(QStringLiteral("spotify:track:"))) {
            cleanTitle = QString("Spotify Track (%1)").arg(path.mid(14, 8));
        } else {
            const QString base = QFileInfo(path).completeBaseName();
            cleanTitle = base.isEmpty() ? path : base;
        }
    }

    QString source = QStringLiteral("LOCAL");
    if (path.startsWith(QStringLiteral("spotify:"))) {
        source = QStringLiteral("SPOTIFY");
    } else if (path.startsWith(QStringLiteral("http://")) || path.startsWith(QStringLiteral("https://"))) {
        source = QStringLiteral("STREAM");
    } else if (path.startsWith(QStringLiteral("yt:")) || path.contains(QStringLiteral("youtube.com"))) {
        source = QStringLiteral("YOUTUBE");
    }

    QVariantMap item;
    item["rawIndex"] = rawIndex;
    item["index"] = rawIndex + 1;
    item["title"] = cleanTitle;
    item["artist"] = artist.trimmed().isEmpty() ? QStringLiteral("Unknown Artist") : artist.trimmed();
    item["album"] = album.trimmed();
    item["path"] = path;
    item["durationSecs"] = durationSecs;
    item["durationLabel"] = durationSecs > 0 ? Backend::formatDurationClock(durationSecs) : QStringLiteral("--:--");
    item["source"] = source;
    item["isPlaying"] = (!activePath.isEmpty() && path == activePath);
    return item;
}

static QVariantList parseCliampTomlEntries(const QString &filePath, const QString &activePath) {
    QVariantList out;
    QFile f(filePath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return out;

    const QString content = QString::fromUtf8(f.readAll());
    f.close();

    static const QRegularExpression kBlockSplit(QStringLiteral(R"(\[\[(?:entry|track)\]\])"));
    static const QRegularExpression kKvRegex(QStringLiteral(R"(^\s*([A-Za-z0-9_]+)\s*=\s*(.+?)\s*$)"));

    const QStringList blocks = content.split(kBlockSplit, Qt::SkipEmptyParts);
    int rawIdx = 0;
    for (const QString &block : blocks) {
        if (!block.contains('='))
            continue;
        QString path;
        QString title;
        QString artist;
        QString album;
        int durationSecs = 0;

        const QStringList lines = block.split('\n');
        for (const QString &line : lines) {
            const QRegularExpressionMatch m = kKvRegex.match(line);
            if (!m.hasMatch())
                continue;
            const QString key = m.captured(1).trimmed();
            QString val = m.captured(2).trimmed();
            if (val.startsWith('"') && val.endsWith('"') && val.size() >= 2) {
                val = val.mid(1, val.size() - 2);
                val.replace(QStringLiteral("\\\""), QStringLiteral("\""));
            }
            if (key == "path" || key == "url" || key == "uri") {
                path = val;
            } else if (key == "title" || key == "name") {
                title = val;
            } else if (key == "artist") {
                artist = val;
            } else if (key == "album") {
                album = val;
            } else if (key == "duration_secs" || key == "duration") {
                durationSecs = val.toInt();
            }
        }

        if (path.isEmpty() && title.isEmpty())
            continue;

        out.append(buildTrackItemMap(rawIdx, title, artist, album, path, durationSecs, activePath));
        rawIdx += 1;
    }
    return out;
}

void Backend::applyCliampFilters() {
    const QString plFilter = m_cliampPlaylistFilter.trimmed();
    QVariantList filteredPlaylists;
    for (const QVariant &v : m_allCliampPlaylists) {
        QVariantMap m = v.toMap();
        const QString id = m.value("id").toString();
        const QString name = m.value("name").toString();
        const QString section = m.value("section").toString();
        m["isSelected"] = (id.compare(m_selectedCliampPlaylistId, Qt::CaseInsensitive) == 0
                           || name.compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0);
        if (!plFilter.isEmpty()
            && !name.contains(plFilter, Qt::CaseInsensitive)
            && !section.contains(plFilter, Qt::CaseInsensitive)) {
            continue;
        }
        filteredPlaylists.append(m);
    }
    m_cliampPlaylists = filteredPlaylists;

    const QString trFilter = m_cliampTrackFilter.trimmed();
    QVariantList filteredTracks;
    for (const QVariant &v : m_allCliampTracks) {
        QVariantMap m = v.toMap();
        const QString path = m.value("path").toString();
        m["isPlaying"] = (!m_cliampPath.isEmpty() && path == m_cliampPath);
        if (!trFilter.isEmpty()) {
            const QString title = m.value("title").toString();
            const QString artist = m.value("artist").toString();
            const QString album = m.value("album").toString();
            if (!title.contains(trFilter, Qt::CaseInsensitive)
                && !artist.contains(trFilter, Qt::CaseInsensitive)
                && !album.contains(trFilter, Qt::CaseInsensitive)) {
                continue;
            }
        }
        filteredTracks.append(m);
    }
    m_cliampTracks = filteredTracks;
}

void Backend::reloadCliampPlaylistsAndTracks() {
    if (m_cliampProvider != "local" && !m_allCliampPlaylists.isEmpty()) {
        applyCliampFilters();
        return;
    }

    const QDir cfgDir(cliampConfigDir());
    const QString historyFile = cfgDir.filePath(QStringLiteral("history.toml"));
    const QVariantList recentTracks = parseCliampTomlEntries(historyFile, m_cliampPath);

    QVariantList playlists;
    auto appendPlaylist = [&](const QString &name, int count, const QString &section) {
        QVariantMap pl;
        pl["id"] = name;
        pl["name"] = name;
        pl["provider"] = QStringLiteral("local");
        pl["section"] = section;
        pl["trackCount"] = count;
        pl["isSelected"] = (name.compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0);
        playlists.append(pl);
    };

    appendPlaylist(QStringLiteral("Recently Played"), recentTracks.size(), QStringLiteral("History"));

    const QString favFile = cfgDir.filePath(QStringLiteral("playlists/Favorites.toml"));
    const QVariantList favTracks = parseCliampTomlEntries(favFile, m_cliampPath);
    appendPlaylist(QStringLiteral("Favorites"), favTracks.size(), QStringLiteral("Saved"));

    QDir plDir(cfgDir.filePath(QStringLiteral("playlists")));
    if (plDir.exists()) {
        const QFileInfoList files = plDir.entryInfoList(QStringList() << QStringLiteral("*.toml"), QDir::Files, QDir::Name);
        for (const QFileInfo &fi : files) {
            const QString base = fi.completeBaseName();
            if (base.compare(QStringLiteral("Favorites"), Qt::CaseInsensitive) == 0
                || base.compare(QStringLiteral("Recently Played"), Qt::CaseInsensitive) == 0) {
                continue;
            }
            const QVariantList customTracks = parseCliampTomlEntries(fi.absoluteFilePath(), m_cliampPath);
            appendPlaylist(base, customTracks.size(), QStringLiteral("Local TOML"));
        }
    }

    m_allCliampPlaylists = playlists;
    m_cachedProviderPlaylists[QStringLiteral("local")] = playlists;

    if (m_selectedCliampPlaylist.isEmpty() || m_cliampProvider == "local") {
        bool found = false;
        for (const QVariant &v : playlists) {
            if (v.toMap().value("name").toString().compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            m_selectedCliampPlaylist = QStringLiteral("Recently Played");
            m_selectedCliampPlaylistId = QStringLiteral("Recently Played");
        }
    }

    if (m_selectedCliampPlaylist.compare(QStringLiteral("Recently Played"), Qt::CaseInsensitive) == 0) {
        m_allCliampTracks = recentTracks;
    } else {
        const QString plPath = cfgDir.filePath(QString("playlists/%1.toml").arg(m_selectedCliampPlaylist));
        m_allCliampTracks = parseCliampTomlEntries(plPath, m_cliampPath);
    }
    applyCliampFilters();
}

QJsonObject Backend::sendCliampRpcRaw(const QJsonObject &requestObj, int timeoutMs) const {
    const QString sockPath = cliampSocketPath();
    if (!QFileInfo::exists(sockPath))
        return {};

    QLocalSocket sock;
    sock.connectToServer(sockPath);
    if (!sock.waitForConnected(150))
        return {};

    const QByteArray payload = QJsonDocument(requestObj).toJson(QJsonDocument::Compact) + '\n';
    sock.write(payload);
    sock.flush();

    QByteArray resp;
    while (!resp.contains('\n')) {
        if (!sock.waitForReadyRead(timeoutMs))
            break;
        resp.append(sock.readAll());
    }
    sock.disconnectFromServer();

    const int nl = resp.indexOf('\n');
    if (nl >= 0)
        resp = resp.left(nl);
    const QJsonDocument doc = QJsonDocument::fromJson(resp.trimmed());
    return doc.isObject() ? doc.object() : QJsonObject();
}

bool Backend::submitCliampAsyncJob(const QString &operation, const QVariantMap &params, const QString &jobType) {
    if (!QFileInfo::exists(cliampSocketPath())) {
        if (!startCliampDaemon(m_cliampProvider == "local" ? QStringLiteral("spotify") : m_cliampProvider))
            return false;
    }

    QJsonObject req;
    req[QStringLiteral("version")] = 2;
    req[QStringLiteral("id")] = QStringLiteral("cliamp");
    req[QStringLiteral("method")] = QStringLiteral("operation.submit");
    req[QStringLiteral("operation")] = operation;
    req[QStringLiteral("params")] = QJsonObject::fromVariantMap(params);

    const QJsonObject resp = sendCliampRpcRaw(req, 400);
    if (resp.isEmpty())
        return false;

    const QJsonObject jobObj = resp.value(QStringLiteral("job")).toObject();
    if (jobObj.isEmpty())
        return resp.value(QStringLiteral("ok")).toBool(false);

    QString state = jobObj.value(QStringLiteral("state")).toString();
    if (state.isEmpty())
        state = jobObj.value(QStringLiteral("status")).toString();
    m_pendingCliampJobType = jobType;
    if (state == "succeeded" || state == "failed" || state == "cancelled") {
        m_pendingCliampJobId.clear();
        m_cliampJobTimer.stop();
        handleCliampJobResult(jobObj);
        return (state == "succeeded");
    }

    m_pendingCliampJobId = jobObj.value(QStringLiteral("id")).toString();
    m_cliampJobTimer.start();
    return true;
}

void Backend::pollCliampPendingJob() {
    if (m_pendingCliampJobId.isEmpty()) {
        m_cliampJobTimer.stop();
        return;
    }

    QJsonObject req;
    req[QStringLiteral("version")] = 2;
    req[QStringLiteral("id")] = QStringLiteral("cliamp");
    req[QStringLiteral("method")] = QStringLiteral("job.get");
    req[QStringLiteral("job_id")] = m_pendingCliampJobId;

    const QJsonObject resp = sendCliampRpcRaw(req, 350);
    if (resp.isEmpty())
        return;

    const QJsonObject jobObj = resp.value(QStringLiteral("job")).toObject();
    QString state = jobObj.value(QStringLiteral("state")).toString();
    if (state.isEmpty())
        state = jobObj.value(QStringLiteral("status")).toString();
    if (state == "queued" || state == "running" || state == "pending")
        return;

    m_pendingCliampJobId.clear();
    m_cliampJobTimer.stop();
    handleCliampJobResult(jobObj);
}

void Backend::handleCliampJobResult(const QJsonObject &jobObj) {
    QString state = jobObj.value(QStringLiteral("state")).toString();
    if (state.isEmpty())
        state = jobObj.value(QStringLiteral("status")).toString();
    const QJsonObject res = jobObj.value(QStringLiteral("result")).toObject();
    const QString jobType = m_pendingCliampJobType;

    if (state != "succeeded" || !res.value(QStringLiteral("ok")).toBool(true)) {
        m_cliampLoading = false;
        const QString errMsg = jobObj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
        m_cliampLoadingStatus = errMsg.isEmpty() ? tr("Provider request failed") : errMsg;
        emit audioChanged();
        return;
    }

    if (jobType == "playlists") {
        const QJsonArray arr = res.value(QStringLiteral("playlists")).toArray();
        QVariantList list;
        for (const QJsonValue &val : arr) {
            const QJsonObject po = val.toObject();
            const QString id = po.value(QStringLiteral("id")).toString();
            const QString name = po.value(QStringLiteral("name")).toString(id);
            const QString prov = po.value(QStringLiteral("provider")).toString(m_pendingJobProvider);
            const QString section = po.value(QStringLiteral("section")).toString();
            const int count = po.value(QStringLiteral("track_count")).toInt(0);
            if (id.isEmpty())
                continue;
            QVariantMap item;
            item["id"] = id;
            item["name"] = name;
            item["provider"] = prov;
            item["section"] = section;
            item["trackCount"] = count;
            item["isSelected"] = false;
            list.append(item);
        }

        // Also include local playlists (Recently Played, Favorites, custom TOML) when in Spotify view
        if (m_pendingJobProvider == "spotify") {
            const QVariantList localPlaylists = m_cachedProviderPlaylists.value(QStringLiteral("local"));
            for (const QVariant &lv : localPlaylists) {
                list.append(lv);
            }
        }

        m_allCliampPlaylists = list;
        m_cachedProviderPlaylists[m_pendingJobProvider] = list;
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("%1 playlists loaded").arg(list.size());
        applyCliampFilters();
        emit audioChanged();

        bool currentExists = false;
        for (const QVariant &v : list) {
            const QVariantMap m = v.toMap();
            if (m.value("id").toString().compare(m_selectedCliampPlaylistId, Qt::CaseInsensitive) == 0
                || m.value("name").toString().compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0) {
                currentExists = true;
                break;
            }
        }
        if ((!currentExists || m_allCliampTracks.isEmpty()) && !list.isEmpty()) {
            const QVariantMap firstPl = list.first().toMap();
            selectCliampPlaylist(firstPl.value("id").toString(),
                                 firstPl.value("name").toString(),
                                 firstPl.value("provider").toString(),
                                 false);
        }
        return;
    }

    if (jobType == "tracks") {
        const int total = res.value(QStringLiteral("total")).toInt(0);
        const QJsonArray arr = res.value(QStringLiteral("tracks")).toArray();

        if (m_pendingTracksOffset == 0) {
            m_allCliampTracks.clear();
        }

        const int idxOffset = m_pendingTracksOffset;
        for (int i = 0; i < arr.size(); ++i) {
            const QJsonObject to = arr.at(i).toObject();
            const QString path = to.value(QStringLiteral("path")).toString();
            const QString title = to.value(QStringLiteral("title")).toString();
            const QString artist = to.value(QStringLiteral("artist")).toString();
            const QString album = to.value(QStringLiteral("album")).toString();
            const int dur = static_cast<int>(std::round(to.value(QStringLiteral("duration_secs")).toDouble(0.0)));
            const bool unplayableSpotify = path.startsWith(QStringLiteral("spotify:"))
                && ((to.contains(QStringLiteral("playable")) && !to.value(QStringLiteral("playable")).toBool(true))
                    || (title.trimmed().isEmpty() && artist.trimmed().isEmpty() && dur <= 0));
            if (unplayableSpotify)
                continue;
            m_allCliampTracks.append(buildTrackItemMap(idxOffset + i, title, artist, album, path, dur, m_cliampPath));
        }

        applyCliampFilters();

        // Automatically paginate next 200-song batch until all 600 / 1,000+ songs are loaded!
        const int nextOffset = m_pendingTracksOffset + arr.size();
        if (!arr.isEmpty() && nextOffset < total) {
            m_pendingTracksOffset = nextOffset;
            m_cliampLoading = true;
            m_cliampLoadingStatus = tr("Loading songs (%1 / %2)...")
                .arg(m_allCliampTracks.size())
                .arg(total);
            emit audioChanged();

            QVariantMap nextParams;
            nextParams[QStringLiteral("provider")] = m_pendingJobProvider;
            nextParams[QStringLiteral("playlist")] = m_pendingJobPlaylistId;
            nextParams[QStringLiteral("offset")] = m_pendingTracksOffset;
            nextParams[QStringLiteral("limit")] = 200;
            submitCliampAsyncJob(QStringLiteral("provider.tracks"), nextParams, QStringLiteral("tracks"));
            return;
        }

        const QString cacheKey = m_pendingJobProvider + QStringLiteral(":") + m_pendingJobPlaylistId;
        m_cachedPlaylistTracks[cacheKey] = m_allCliampTracks;
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("%1 songs loaded").arg(m_allCliampTracks.size());
        emit audioChanged();
        return;
    }

    if (jobType == "provider_load") {
        const QString cacheKey = m_pendingJobProvider + QStringLiteral(":") + m_pendingJobPlaylistId;
        m_loadedCliampPlaylistKey = cacheKey;
        const QJsonArray arr = res.value(QStringLiteral("tracks")).toArray();
        if (!arr.isEmpty() && m_selectedCliampPlaylistId == m_pendingJobPlaylistId) {
            QVariantList fullTracks;
            fullTracks.reserve(arr.size());
            for (int i = 0; i < arr.size(); ++i) {
                const QJsonObject to = arr.at(i).toObject();
                const QString path = to.value(QStringLiteral("path")).toString();
                const QString title = to.value(QStringLiteral("title")).toString();
                const QString artist = to.value(QStringLiteral("artist")).toString();
                const int dur = static_cast<int>(std::round(to.value(QStringLiteral("duration_secs")).toDouble(0.0)));
                const bool unplayableSpotify = path.startsWith(QStringLiteral("spotify:"))
                    && ((to.contains(QStringLiteral("playable")) && !to.value(QStringLiteral("playable")).toBool(true))
                        || (title.trimmed().isEmpty() && artist.trimmed().isEmpty() && dur <= 0));
                if (unplayableSpotify)
                    continue;
                fullTracks.append(buildTrackItemMap(
                    i,
                    title,
                    artist,
                    to.value(QStringLiteral("album")).toString(),
                    path,
                    dur,
                    m_cliampPath));
            }
            m_allCliampTracks = fullTracks;
            m_cachedPlaylistTracks[cacheKey] = fullTracks;
            applyCliampFilters();
        }
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("Playing \"%1\" (%2 songs)")
            .arg(m_pendingJobPlaylistName)
            .arg(m_allCliampTracks.size());
        pollCliampSocketState();
        emit audioChanged();
    }
}

bool Backend::refreshCliampProviderPlaylists() {
    if (m_cliampProvider == "local") {
        reloadCliampPlaylistsAndTracks();
        emit audioChanged();
        return true;
    }

    m_pendingJobProvider = m_cliampProvider;
    m_cliampLoading = true;
    m_cliampLoadingStatus = tr("Loading %1 playlists...").arg(m_cliampProvider.toUpper());
    emit audioChanged();

    QVariantMap params;
    params[QStringLiteral("provider")] = m_cliampProvider;
    params[QStringLiteral("offset")] = 0;
    params[QStringLiteral("limit")] = 500;
    return submitCliampAsyncJob(QStringLiteral("provider.playlists"), params, QStringLiteral("playlists"));
}

bool Backend::selectCliampPlaylist(const QString &playlistId,
                                   const QString &playlistName,
                                   const QString &provider,
                                   bool forceReload) {
    const QString cleanId = playlistId.trimmed();
    if (cleanId.isEmpty())
        return false;

    const QString cleanProv = provider.trimmed().isEmpty() ? m_cliampProvider : provider.trimmed().toLower();
    const QString cleanName = playlistName.trimmed().isEmpty() ? cleanId : playlistName.trimmed();

    m_selectedCliampPlaylistId = cleanId;
    m_selectedCliampPlaylist = cleanName;
    m_cliampTrackFilter.clear();

    if (cleanProv == "local") {
        m_cliampLoading = false;
        const QDir cfgDir(cliampConfigDir());
        if (cleanName.compare(QStringLiteral("Recently Played"), Qt::CaseInsensitive) == 0) {
            m_allCliampTracks = parseCliampTomlEntries(cfgDir.filePath(QStringLiteral("history.toml")), m_cliampPath);
        } else {
            m_allCliampTracks = parseCliampTomlEntries(cfgDir.filePath(QString("playlists/%1.toml").arg(cleanName)), m_cliampPath);
        }
        if (m_cliampProvider == "local") {
            reloadCliampPlaylistsAndTracks();
        } else {
            applyCliampFilters();
        }
        m_cliampLoadingStatus = tr("%1 songs loaded").arg(m_allCliampTracks.size());
        emit audioChanged();
        return true;
    }

    m_cliampProvider = cleanProv;
    if (m_cachedProviderPlaylists.contains(cleanProv) && !m_cachedProviderPlaylists.value(cleanProv).isEmpty()) {
        m_allCliampPlaylists = m_cachedProviderPlaylists.value(cleanProv);
    }

    const QString cacheKey = cleanProv + QStringLiteral(":") + cleanId;
    if (!forceReload && m_cachedPlaylistTracks.contains(cacheKey) && !m_cachedPlaylistTracks.value(cacheKey).isEmpty()) {
        m_allCliampTracks = m_cachedPlaylistTracks.value(cacheKey);
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("%1 songs loaded").arg(m_allCliampTracks.size());
        applyCliampFilters();
        emit audioChanged();
        return true;
    }

    m_pendingJobProvider = cleanProv;
    m_pendingJobPlaylistId = cleanId;
    m_pendingJobPlaylistName = cleanName;
    m_pendingTracksOffset = 0;
    m_allCliampTracks.clear();
    applyCliampFilters();

    m_cliampLoading = true;
    m_cliampLoadingStatus = tr("Loading songs from \"%1\"...").arg(cleanName);
    emit audioChanged();

    QVariantMap params;
    params[QStringLiteral("provider")] = cleanProv;
    params[QStringLiteral("playlist")] = cleanId;
    params[QStringLiteral("offset")] = 0;
    params[QStringLiteral("limit")] = 200;
    return submitCliampAsyncJob(QStringLiteral("provider.tracks"), params, QStringLiteral("tracks"));
}

bool Backend::cliampPlayPlaylistTrack(int rawIndex,
                                      const QString &pathOrUri,
                                      const QString &titleHint,
                                      const QString &artistHint) {
    const int safeIdx = std::max(0, rawIndex);
    bool selectedIsLocal = (m_cliampProvider == "local");
    for (const QVariant &v : m_allCliampPlaylists) {
        const QVariantMap m = v.toMap();
        if (m.value("id").toString() == m_selectedCliampPlaylistId
            || m.value("name").toString() == m_selectedCliampPlaylist) {
            if (m.value("provider").toString() == "local")
                selectedIsLocal = true;
            break;
        }
    }
    if (selectedIsLocal) {
        return cliampPlayTrack(pathOrUri, titleHint, artistHint);
    }

    const QString cacheKey = m_cliampProvider + QStringLiteral(":") + m_selectedCliampPlaylistId;
    if (!titleHint.trimmed().isEmpty())
        m_cliampTitle = titleHint.trimmed();
    if (!artistHint.trimmed().isEmpty())
        m_cliampArtist = artistHint.trimmed();
    if (!pathOrUri.trimmed().isEmpty())
        m_cliampPath = pathOrUri.trimmed();
    applyCliampFilters();
    emit audioChanged();

    // If this provider playlist is already loaded in cliamp's live queue, jump directly via queue.play
    const bool liveQueueMatchesSelected =
        (m_loadedCliampPlaylistKey == cacheKey)
        && (m_cliampTrackTotal > safeIdx)
        && (m_cliampPlaylist.isEmpty() || m_cliampPlaylist == m_selectedCliampPlaylist)
        && (m_allCliampTracks.isEmpty() || m_cliampTrackTotal == m_allCliampTracks.size());
    if (liveQueueMatchesSelected) {
        QVariantMap qParams;
        qParams[QStringLiteral("index")] = safeIdx;
        const bool ok = sendCliampOperation(QStringLiteral("queue.play"), qParams);
        if (ok) {
            setStatusMessage(tr("Playing #%1: %2").arg(safeIdx + 1).arg(m_cliampTitle));
            return true;
        }
    }

    // Otherwise load the full provider playlist starting right at safeIdx!
    m_pendingJobProvider = m_cliampProvider;
    m_pendingJobPlaylistId = m_selectedCliampPlaylistId;
    m_pendingJobPlaylistName = m_selectedCliampPlaylist;
    m_cliampLoading = true;
    m_cliampLoadingStatus = tr("Loading & playing #%1 in \"%2\"...").arg(safeIdx + 1).arg(m_selectedCliampPlaylist);
    emit audioChanged();

    QVariantMap params;
    params[QStringLiteral("provider")] = m_cliampProvider;
    params[QStringLiteral("playlist")] = m_selectedCliampPlaylistId;
    params[QStringLiteral("index")] = safeIdx;
    return submitCliampAsyncJob(QStringLiteral("provider.load"), params, QStringLiteral("provider_load"));
}

void Backend::pollCliampSocketState() {
    const QJsonObject req{
        {QStringLiteral("version"), 2},
        {QStringLiteral("id"), QStringLiteral("cliamp")},
        {QStringLiteral("method"), QStringLiteral("state.get")}
    };
    const QJsonObject root = sendCliampRpcRaw(req, 200);
    if (root.isEmpty()) {
        const bool changed = m_cliampRunning || m_cliampState != "offline";
        m_cliampRunning = false;
        m_cliampState = QStringLiteral("offline");
        if (changed) {
            emit audioChanged();
        }
        return;
    }

    const QJsonObject snap = root.contains(QStringLiteral("snapshot"))
        ? root.value(QStringLiteral("snapshot")).toObject()
        : root;

    const QString prevPath = m_cliampPath;
    m_cliampRunning = true;
    m_cliampState = snap.value(QStringLiteral("state")).toString(QStringLiteral("stopped"));
    m_cliampPlaylist = snap.value(QStringLiteral("playlist")).toString();
    m_cliampTrackIndex = snap.value(QStringLiteral("index")).toInt(0);
    m_cliampTrackTotal = snap.value(QStringLiteral("total")).toInt(0);
    m_cliampPositionSecs = static_cast<int>(std::round(snap.value(QStringLiteral("position")).toDouble(0.0)));
    m_cliampVolumeDb = static_cast<int>(std::round(snap.value(QStringLiteral("volume")).toDouble(0.0)));
    m_cliampShuffle = snap.value(QStringLiteral("shuffle")).toBool(false);
    m_cliampRepeat = snap.value(QStringLiteral("repeat")).toString(QStringLiteral("Off"));

    const QJsonObject trackObj = snap.value(QStringLiteral("track")).toObject();
    if (!trackObj.isEmpty()) {
        m_cliampPath = trackObj.value(QStringLiteral("path")).toString();
        m_cliampTitle = trackObj.value(QStringLiteral("title")).toString(m_cliampPath);
        m_cliampArtist = trackObj.value(QStringLiteral("artist")).toString();
        m_cliampAlbum = trackObj.value(QStringLiteral("album")).toString();
        m_cliampDurationSecs = static_cast<int>(std::round(trackObj.value(QStringLiteral("duration_secs")).toDouble(0.0)));
    } else if (m_cliampState == "stopped" && m_cliampTrackTotal == 0) {
        m_cliampPath.clear();
        m_cliampTitle.clear();
        m_cliampArtist.clear();
        m_cliampAlbum.clear();
        m_cliampDurationSecs = 0;
    }

    if (prevPath != m_cliampPath) {
        applyCliampFilters();
    }
    emit audioChanged();
}

bool Backend::sendCliampOperation(const QString &operation, const QVariantMap &params) {
    const QString sockPath = cliampSocketPath();
    if (!QFileInfo::exists(sockPath)) {
        if (!startCliampDaemon()) {
            setErrorMessage(tr("Cliamp daemon is not running"));
            return false;
        }
    }

    QJsonObject msg;
    msg[QStringLiteral("version")] = 2;
    msg[QStringLiteral("id")] = QStringLiteral("cliamp");
    msg[QStringLiteral("method")] = QStringLiteral("operation.submit");
    msg[QStringLiteral("operation")] = operation;
    msg[QStringLiteral("params")] = QJsonObject::fromVariantMap(params);

    const QJsonObject resp = sendCliampRpcRaw(msg, 300);
    const bool ok = resp.isEmpty() ? false : resp.value(QStringLiteral("ok")).toBool(true);
    pollCliampSocketState();
    return ok;
}

bool Backend::startCliampDaemon(const QString &provider) {
    const QString sockPath = cliampSocketPath();
    if (QFileInfo::exists(sockPath)) {
        QLocalSocket probe;
        probe.connectToServer(sockPath);
        if (probe.waitForConnected(150)) {
            probe.disconnectFromServer();
            pollCliampSocketState();
            if (m_cliampProvider != "local" && m_allCliampPlaylists.isEmpty()) {
                refreshCliampProviderPlaylists();
            }
            setStatusMessage(tr("Connected to running cliamp daemon"));
            return true;
        }
        QFile::remove(sockPath);
    }

    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        setErrorMessage(tr("Cliamp socket not listening in test mode"));
        return false;
    }

    QStringList args;
    const QString cleanProv = provider.trimmed().toLower();
    if (!cleanProv.isEmpty()) {
        args << QStringLiteral("--provider") << cleanProv;
    }
    args << QStringLiteral("--daemon");

    const bool started = QProcess::startDetached(QStringLiteral("cliamp"), args);
    if (!started) {
        setErrorMessage(tr("Failed to launch cliamp --daemon"));
        return false;
    }

    // Wait up to 800ms for cliamp.sock to appear
    for (int i = 0; i < 16; ++i) {
        if (QFileInfo::exists(sockPath)) {
            QLocalSocket probe;
            probe.connectToServer(sockPath);
            if (probe.waitForConnected(100)) {
                probe.disconnectFromServer();
                break;
            }
        }
        QThread::msleep(50);
    }

    pollCliampSocketState();
    if (m_cliampRunning) {
        if (!cleanProv.isEmpty() && (cleanProv == "spotify" || cleanProv == "cliamp")) {
            m_cliampProvider = cleanProv;
        }
        refreshCliampProviderPlaylists();
    }
    setStatusMessage(tr("Cliamp daemon started (%1)").arg(cleanProv.isEmpty() ? QStringLiteral("spotify") : cleanProv));
    return m_cliampRunning;
}

bool Backend::stopCliampDaemon() {
    if (m_cliampRunning) {
        sendCliampOperation(QStringLiteral("stop"));
    }
    const QString pidFile = QDir(cliampConfigDir()).filePath(QStringLiteral("cliamp.sock.pid"));
    if (QFileInfo::exists(pidFile)) {
        QFile pf(pidFile);
        if (pf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const qint64 pid = QString::fromUtf8(pf.readAll()).trimmed().toLongLong();
            pf.close();
            if (pid > 0 && qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
                QProcess::execute(QStringLiteral("kill"), {QString::number(pid)});
            }
        }
    }
    QFile::remove(cliampSocketPath());
    m_cliampRunning = false;
    m_cliampState = QStringLiteral("offline");
    emit audioChanged();
    setStatusMessage(tr("Cliamp daemon stopped"));
    return true;
}

bool Backend::cliampTogglePlay() {
    if (!m_cliampRunning && !startCliampDaemon())
        return false;
    if (m_cliampTrackTotal == 0 && !m_selectedCliampPlaylistId.isEmpty()) {
        return cliampLoadPlaylist(m_selectedCliampPlaylist);
    }
    const bool ok = sendCliampOperation(QStringLiteral("toggle"));
    if (ok) {
        setStatusMessage(m_cliampState == "playing"
            ? tr("Cliamp playing: %1").arg(m_cliampTitle.isEmpty() ? tr("Track") : m_cliampTitle)
            : tr("Cliamp paused"));
    }
    return ok;
}

bool Backend::cliampNext() {
    const bool ok = sendCliampOperation(QStringLiteral("next"));
    if (ok)
        setStatusMessage(tr("Cliamp → Next track (%1)").arg(m_cliampTitle));
    return ok;
}

bool Backend::cliampPrev() {
    const bool ok = sendCliampOperation(QStringLiteral("prev"));
    if (ok)
        setStatusMessage(tr("Cliamp → Previous track (%1)").arg(m_cliampTitle));
    return ok;
}

bool Backend::cliampStop() {
    const bool ok = sendCliampOperation(QStringLiteral("stop"));
    if (ok)
        setStatusMessage(tr("Cliamp playback stopped"));
    return ok;
}

bool Backend::cliampSetVolume(int db) {
    const int clamped = std::clamp(db, -30, 6);
    QVariantMap params;
    params[QStringLiteral("value")] = clamped;
    const bool ok = sendCliampOperation(QStringLiteral("volume"), params);
    if (ok) {
        m_cliampVolumeDb = clamped;
        emit audioChanged();
        setStatusMessage(tr("Cliamp volume: %1%2 dB").arg(clamped > 0 ? "+" : "").arg(clamped));
    }
    return ok;
}

bool Backend::cliampSeekRelative(int deltaSecs) {
    if (deltaSecs == 0)
        return true;
    if (!m_cliampRunning && !startCliampDaemon())
        return false;

    const int basePos = m_cliampPositionSecs;
    QVariantMap params;
    params[QStringLiteral("value")] = deltaSecs;
    const bool ok = sendCliampOperation(QStringLiteral("seek"), params);
    if (ok) {
        int nextPos = std::max(0, basePos + deltaSecs);
        if (m_cliampDurationSecs > 0)
            nextPos = std::min(m_cliampDurationSecs, nextPos);
        m_cliampPositionSecs = nextPos;
        emit audioChanged();
        setStatusMessage(tr("Seek %1%2s (%3)").arg(deltaSecs > 0 ? "+" : "").arg(deltaSecs).arg(formatDurationClock(nextPos)));
    }
    return ok;
}

bool Backend::cliampSeekAbsolute(int targetSecs) {
    if (!m_cliampRunning && !startCliampDaemon())
        return false;

    int clamped = std::max(0, targetSecs);
    if (m_cliampDurationSecs > 0)
        clamped = std::min(m_cliampDurationSecs, clamped);

    QVariantMap params;
    params[QStringLiteral("value")] = clamped;
    const bool ok = sendCliampOperation(QStringLiteral("seek.absolute"), params);
    if (ok) {
        m_cliampPositionSecs = clamped;
        emit audioChanged();
        setStatusMessage(tr("Seek to %1").arg(formatDurationClock(clamped)));
    }
    return ok;
}

bool Backend::cliampToggleShuffle() {
    QVariantMap params;
    params[QStringLiteral("name")] = QStringLiteral("toggle");
    const bool ok = sendCliampOperation(QStringLiteral("shuffle"), params);
    if (ok) {
        setStatusMessage(tr("Cliamp shuffle: %1").arg(m_cliampShuffle ? tr("ON") : tr("OFF")));
    }
    return ok;
}

bool Backend::cliampCycleRepeat() {
    QString nextMode = QStringLiteral("all");
    if (m_cliampRepeat.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0) {
        nextMode = QStringLiteral("one");
    } else if (m_cliampRepeat.compare(QStringLiteral("One"), Qt::CaseInsensitive) == 0) {
        nextMode = QStringLiteral("off");
    }
    QVariantMap params;
    params[QStringLiteral("name")] = nextMode;
    const bool ok = sendCliampOperation(QStringLiteral("repeat"), params);
    if (ok) {
        setStatusMessage(tr("Cliamp repeat: %1").arg(nextMode.toUpper()));
    }
    return ok;
}

bool Backend::cliampLoadPlaylist(const QString &playlistName) {
    const QString clean = playlistName.trimmed().isEmpty() ? m_selectedCliampPlaylist : playlistName.trimmed();
    if (clean.isEmpty())
        return false;

    // Check if clean matches a non-local provider playlist in m_allCliampPlaylists
    if (m_cliampProvider != "local") {
        QString targetId;
        QString targetName;
        QString targetProv;
        for (const QVariant &v : m_allCliampPlaylists) {
            const QVariantMap m = v.toMap();
            if (m.value("name").toString().compare(clean, Qt::CaseInsensitive) == 0
                || m.value("id").toString().compare(clean, Qt::CaseInsensitive) == 0) {
                targetId = m.value("id").toString();
                targetName = m.value("name").toString();
                targetProv = m.value("provider").toString();
                break;
            }
        }
        if (!targetId.isEmpty() && !targetProv.isEmpty() && targetProv != "local") {
            m_selectedCliampPlaylistId = targetId;
            m_selectedCliampPlaylist = targetName;
            m_pendingJobProvider = targetProv;
            m_pendingJobPlaylistId = targetId;
            m_pendingJobPlaylistName = targetName;
            m_cliampLoading = true;
            m_cliampLoadingStatus = tr("Loading playlist \"%1\"...").arg(targetName);
            emit audioChanged();

            QVariantMap p;
            p[QStringLiteral("provider")] = targetProv;
            p[QStringLiteral("playlist")] = targetId;
            p[QStringLiteral("index")] = 0;
            return submitCliampAsyncJob(QStringLiteral("provider.load"), p, QStringLiteral("provider_load"));
        }
    }

    m_selectedCliampPlaylist = clean;
    m_selectedCliampPlaylistId = clean;
    reloadCliampPlaylistsAndTracks();

    QVariantMap params;
    params[QStringLiteral("playlist")] = clean;
    const bool ok = sendCliampOperation(QStringLiteral("load"), params);
    if (ok) {
        m_loadedCliampPlaylistKey = QStringLiteral("local:") + clean;
        sendCliampOperation(QStringLiteral("play"));
        setStatusMessage(tr("Cliamp loaded playlist \"%1\"").arg(clean));
    }
    return ok;
}

bool Backend::cliampPlayTrack(const QString &pathOrUri, const QString &titleHint, const QString &artistHint) {
    const QString clean = pathOrUri.trimmed();
    if (clean.isEmpty())
        return false;

    QVariantMap params;
    params[QStringLiteral("path")] = clean;
    const bool ok = sendCliampOperation(QStringLiteral("queue"), params);
    if (ok) {
        m_loadedCliampPlaylistKey.clear();
        sendCliampOperation(QStringLiteral("play"));
        if (!titleHint.trimmed().isEmpty())
            m_cliampTitle = titleHint.trimmed();
        if (!artistHint.trimmed().isEmpty())
            m_cliampArtist = artistHint.trimmed();
        m_cliampPath = clean;
        applyCliampFilters();
        emit audioChanged();
        setStatusMessage(tr("Cliamp queued & playing: %1").arg(m_cliampTitle.isEmpty() ? clean : m_cliampTitle));
    }
    return ok;
}

void Backend::refreshAudioState() {
    pollCliampSocketState();
    if (m_cliampProvider == "local") {
        reloadCliampPlaylistsAndTracks();
    } else if (m_allCliampPlaylists.isEmpty()) {
        refreshCliampProviderPlaylists();
    } else {
        applyCliampFilters();
    }
    rebuildBlanketSoundModels();
    emit audioChanged();
}

// ============================================================================
// Blanket Ambient Soundscape Engine (14 Channels + Presets + GSettings Sync)
// ============================================================================

void Backend::rebuildBlanketSoundModels() {
    QVariantList activeList;
    QVariantList inactiveList;
    for (const auto &def : kBlanketSoundDefs) {
        const QString id = QString::fromLatin1(def.id);
        const int vol = std::clamp(m_blanketVolumes.value(id, 0), 0, 100);
        QVariantMap item;
        item["id"] = id;
        item["title"] = QString::fromUtf8(def.title);
        item["category"] = QString::fromUtf8(def.category);
        item["icon"] = QString::fromUtf8(def.icon);
        item["volume"] = vol;
        item["active"] = (vol > 0);
        if (vol > 0) {
            activeList.append(item);
        } else {
            inactiveList.append(item);
        }
    }
    activeList.append(inactiveList);
    m_blanketSounds = activeList;
}

QString Backend::ensureBlanketSoundExtracted(const QString &soundId) const {
    const QString gresPath = QStringLiteral("/usr/share/blanket/blanket.gresource");
    if (!QFileInfo::exists(gresPath))
        return {};

    const QString cacheDir = QDir::homePath() + QStringLiteral("/.cache/levelup/blanket-sounds");
    QDir().mkpath(cacheDir);
    const QString outFile = QDir(cacheDir).filePath(soundId + QStringLiteral(".ogg"));
    if (QFileInfo::exists(outFile) && QFileInfo(outFile).size() > 1024)
        return outFile;

    QProcess proc;
    proc.setStandardOutputFile(outFile);
    proc.start(QStringLiteral("gresource"),
               {QStringLiteral("extract"),
                gresPath,
                QString("/com/rafaelmardojai/Blanket/sounds/%1.ogg").arg(soundId)});
    if (!proc.waitForFinished(3000) || proc.exitCode() != 0) {
        QFile::remove(outFile);
        return {};
    }
    return outFile;
}

void Backend::syncBlanketAudioEngine() {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE"))
        return;

    const double masterScale = std::clamp(m_blanketMasterVolume, 0, 100) / 100.0;
    for (const auto &def : kBlanketSoundDefs) {
        const QString id = QString::fromLatin1(def.id);
        const int volPct = std::clamp(m_blanketVolumes.value(id, 0), 0, 100);
        const bool shouldPlay = m_blanketPlaying && (volPct > 0) && (masterScale > 0.0);

        auto *player = qobject_cast<QMediaPlayer *>(m_blanketPlayers.value(id, nullptr));
        auto *audioOut = qobject_cast<QAudioOutput *>(m_blanketAudioOutputs.value(id, nullptr));

        if (!shouldPlay) {
            if (player && player->playbackState() == QMediaPlayer::PlayingState) {
                player->pause();
            }
            continue;
        }

        if (!player) {
            const QString oggPath = ensureBlanketSoundExtracted(id);
            if (oggPath.isEmpty())
                continue;
            audioOut = new QAudioOutput(this);
            player = new QMediaPlayer(this);
            player->setAudioOutput(audioOut);
            player->setSource(QUrl::fromLocalFile(oggPath));
            player->setLoops(QMediaPlayer::Infinite);
            m_blanketAudioOutputs.insert(id, audioOut);
            m_blanketPlayers.insert(id, player);
        }

        if (audioOut) {
            audioOut->setVolume(static_cast<float>((volPct / 100.0) * masterScale));
        }
        if (player && player->playbackState() != QMediaPlayer::PlayingState) {
            player->play();
        }
    }
}

void Backend::loadBlanketStateFromGSettings() {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE"))
        return;

    QProcess proc;
    proc.start(QStringLiteral("dconf"), {QStringLiteral("read"), QStringLiteral("/com/rafaelmardojai/Blanket/default/volumes")});
    if (proc.waitForFinished(400) && proc.exitCode() == 0) {
        const QString raw = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        static const QRegularExpression kPairRx(QStringLiteral(R"('([a-z0-9\-]+)'\s*:\s*([0-9]*\.?[0-9]+))"));
        auto it = kPairRx.globalMatch(raw);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QString sid = m.captured(1);
            const double val = m.captured(2).toDouble();
            const int pct = std::clamp(static_cast<int>(std::round(val <= 1.0 ? val * 100.0 : val)), 0, 100);
            if (m_blanketVolumes.contains(sid)) {
                m_blanketVolumes[sid] = pct;
                if (pct > 0)
                    m_blanketPrevVolumes[sid] = pct;
            }
        }
    }
}

void Backend::saveBlanketStateToGSettings() {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE"))
        return;

    QStringList entries;
    for (auto it = m_blanketVolumes.constBegin(); it != m_blanketVolumes.constEnd(); ++it) {
        if (it.value() > 0) {
            entries.append(QString("'%1': %2").arg(it.key(), QString::number(it.value() / 100.0, 'f', 2)));
        }
    }
    const QString dictVariant = entries.isEmpty()
        ? QStringLiteral("@a{sd} {}")
        : QString("{%1}").arg(entries.join(QStringLiteral(", ")));

    QProcess::startDetached(QStringLiteral("dconf"),
                            {QStringLiteral("write"),
                             QStringLiteral("/com/rafaelmardojai/Blanket/default/volumes"),
                             dictVariant});
    QProcess::startDetached(QStringLiteral("dconf"),
                            {QStringLiteral("write"),
                             QStringLiteral("/com/rafaelmardojai/Blanket/volume"),
                             QString::number(m_blanketMasterVolume / 100.0, 'f', 2)});
}

bool Backend::blanketTogglePlay() {
    m_blanketPlaying = !m_blanketPlaying;
    if (m_blanketPlaying && blanketActiveSoundCount() == 0) {
        // Default to gentle Rain + Coffee Shop if user presses Play with 0 active sounds
        m_blanketVolumes[QStringLiteral("rain")] = 50;
        m_blanketVolumes[QStringLiteral("coffee-shop")] = 35;
        m_blanketActivePreset = QStringLiteral("coffee-rain");
    }
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(m_blanketPlaying
        ? tr("Blanket ambient playing (%1 active sounds)").arg(blanketActiveSoundCount())
        : tr("Blanket ambient paused"));
    return true;
}

bool Backend::blanketSetMasterVolume(int volumePct) {
    m_blanketMasterVolume = std::clamp(volumePct, 0, 100);
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(tr("Blanket master volume: %1%").arg(m_blanketMasterVolume));
    return true;
}

bool Backend::blanketSetSoundVolume(const QString &soundId, int volumePct) {
    const QString clean = soundId.trimmed().toLower();
    if (!m_blanketVolumes.contains(clean))
        return false;

    const int clamped = std::clamp(volumePct, 0, 100);
    m_blanketVolumes[clean] = clamped;
    if (clamped > 0) {
        m_blanketPrevVolumes[clean] = clamped;
        if (!m_blanketPlaying)
            m_blanketPlaying = true;
    } else if (blanketActiveSoundCount() == 0) {
        m_blanketPlaying = false;
    }

    m_blanketActivePreset = QStringLiteral("custom");
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    return true;
}

bool Backend::blanketToggleSound(const QString &soundId) {
    const QString clean = soundId.trimmed().toLower();
    if (!m_blanketVolumes.contains(clean))
        return false;

    const int current = m_blanketVolumes.value(clean, 0);
    if (current > 0) {
        m_blanketPrevVolumes[clean] = current;
        return blanketSetSoundVolume(clean, 0);
    }
    const int restore = std::clamp(m_blanketPrevVolumes.value(clean, 50), 15, 100);
    return blanketSetSoundVolume(clean, restore);
}

bool Backend::blanketApplyPreset(const QString &presetId) {
    const QString clean = presetId.trimmed().toLower();
    for (auto it = m_blanketVolumes.begin(); it != m_blanketVolumes.end(); ++it) {
        it.value() = 0;
    }

    if (clean == "rainy-study") {
        m_blanketVolumes[QStringLiteral("rain")] = 55;
        m_blanketVolumes[QStringLiteral("storm")] = 25;
        m_blanketVolumes[QStringLiteral("fireplace")] = 35;
    } else if (clean == "coffee-rain") {
        m_blanketVolumes[QStringLiteral("coffee-shop")] = 45;
        m_blanketVolumes[QStringLiteral("rain")] = 40;
    } else if (clean == "forest-stream") {
        m_blanketVolumes[QStringLiteral("stream")] = 55;
        m_blanketVolumes[QStringLiteral("birds")] = 35;
        m_blanketVolumes[QStringLiteral("wind")] = 25;
    } else if (clean == "night-train") {
        m_blanketVolumes[QStringLiteral("train")] = 50;
        m_blanketVolumes[QStringLiteral("rain")] = 35;
        m_blanketVolumes[QStringLiteral("summer-night")] = 25;
    } else if (clean == "deep-noise") {
        m_blanketVolumes[QStringLiteral("pink-noise")] = 45;
        m_blanketVolumes[QStringLiteral("waves")] = 30;
    } else {
        return false;
    }

    m_blanketActivePreset = clean;
    m_blanketPlaying = true;
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(tr("Blanket preset active: %1").arg(clean));
    return true;
}

bool Backend::blanketResetAll() {
    for (auto it = m_blanketVolumes.begin(); it != m_blanketVolumes.end(); ++it) {
        it.value() = 0;
    }
    m_blanketPlaying = false;
    m_blanketActivePreset = QStringLiteral("custom");
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(tr("Blanket ambient sounds reset"));
    return true;
}

bool Backend::launchBlanketApp() {
    saveBlanketStateToGSettings();
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        setStatusMessage(tr("Synced preset volumes to Blanket app"));
        return true;
    }
    // Pause internal mixer so external Blanket app doesn't double-play audio
    if (m_blanketPlaying) {
        m_blanketPlaying = false;
        syncBlanketAudioEngine();
        emit audioChanged();
    }
    const bool ok = QProcess::startDetached(QStringLiteral("blanket"), {});
    if (ok) {
        setStatusMessage(tr("Launched standalone Blanket app with synced mix"));
    } else {
        setErrorMessage(tr("Could not launch /usr/bin/blanket"));
    }
    return ok;
}
