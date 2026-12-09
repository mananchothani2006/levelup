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

void Backend::setThemePreset(const QString &preset) {
    const QString normalized = preset.trimmed().toLower();
    static const QStringList valid{"omarchy", "nila", "diya", "kajal", "hari"};
    if (!valid.contains(normalized) || m_themePreset == normalized)
        return;
    m_themePreset = normalized;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('theme_preset', :val);");
        q.bindValue(":val", m_themePreset);
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setAccentFollowsOmarchy(bool follow) {
    if (m_accentFollowsOmarchy == follow)
        return;
    m_accentFollowsOmarchy = follow;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('accent_follows_omarchy', :val);");
        q.bindValue(":val", m_accentFollowsOmarchy ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setLoreLevel(const QString &level) {
    const QString normalized = level.trimmed().toLower();
    if ((normalized != "full" && normalized != "light") || m_loreLevel == normalized)
        return;
    m_loreLevel = normalized;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('lore_level', :val);");
        q.bindValue(":val", m_loreLevel);
        q.exec();
    }
    emit themeSettingsChanged();
}

QVariantMap Backend::loreData() const {
    static QVariantMap cached = []() {
        QFile f(QStringLiteral(":/lore/default.json"));
        if (!f.open(QIODevice::ReadOnly))
            return QVariantMap{};
        return QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    }();
    return cached;
}

bool Backend::walkthroughCompleted() const {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_SKIP_WALKTHROUGH"))
        return true;
    return m_walkthroughCompleted;
}

void Backend::setWalkthroughCompleted(bool completed) {
    if (m_walkthroughCompleted == completed)
        return;
    m_walkthroughCompleted = completed;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('walkthrough_completed', :val);");
        q.bindValue(":val", m_walkthroughCompleted ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::loadChronicleEntries() {
    m_chronicleEntries.clear();
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    QSqlQuery q(db);
    if (q.exec("SELECT id, event_type, template_id, line, parva, COALESCE(adhyaya_title, ''), "
               "COALESCE(guna, ''), created_date FROM chronicle_entries ORDER BY id DESC LIMIT 120")) {
        while (q.next()) {
            QVariantMap row;
            row["id"] = q.value(0).toInt();
            row["eventType"] = q.value(1).toString();
            row["templateId"] = q.value(2).toString();
            row["line"] = q.value(3).toString();
            row["parva"] = q.value(4).toString();
            row["adhyayaTitle"] = q.value(5).toString();
            row["guna"] = q.value(6).toString();
            row["createdDate"] = q.value(7).toString();
            m_chronicleEntries.append(row);
        }
    }
}

bool Backend::recordChronicleEvent(const QString &eventType, const QVariantMap &context) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const QDate today = QDate::currentDate();
    const QString todayIso = context.value("dateOverride").toString().isEmpty()
        ? today.toString(Qt::ISODate)
        : context.value("dateOverride").toString();

    // Quiet cadence: at most one entry per day unless explicitly forced (e.g. Dvara gate or Sandbox activation)
    const bool forceChronicle = context.value("force", false).toBool();
    if (!forceChronicle) {
        QSqlQuery dayQ(db);
        dayQ.prepare("SELECT 1 FROM chronicle_entries WHERE created_date = ? LIMIT 1");
        dayQ.addBindValue(todayIso);
        if (dayQ.exec() && dayQ.next())
            return false;
    }

    // Cooldown: never repeat a template within 14 days
    const QString cutoffIso = QDate::fromString(todayIso, Qt::ISODate).addDays(-14).toString(Qt::ISODate);
    QSet<QString> recentTemplates;
    QSqlQuery coolQ(db);
    coolQ.prepare("SELECT template_id FROM chronicle_entries WHERE created_date >= ?");
    coolQ.addBindValue(cutoffIso);
    if (coolQ.exec()) {
        while (coolQ.next())
            recentTemplates.insert(coolQ.value(0).toString());
    }

    static const QJsonArray templates = []() {
        QFile f(QStringLiteral(":/lore/chronicle_templates.json"));
        if (!f.open(QIODevice::ReadOnly))
            return QJsonArray{};
        return QJsonDocument::fromJson(f.readAll()).array();
    }();

    QList<QJsonObject> gunaMatches;
    QList<QJsonObject> anyMatches;
    for (const QJsonValue &val : templates) {
        const QJsonObject obj = val.toObject();
        if (obj.value("event").toString() != eventType)
            continue;
        const QString tid = obj.value("id").toString();
        if (recentTemplates.contains(tid))
            continue;
        const QString tg = obj.value("guna").toString("any");
        if (tg == m_gunaState)
            gunaMatches.append(obj);
        else if (tg == "any")
            anyMatches.append(obj);
    }

    const QList<QJsonObject> &pool = !gunaMatches.isEmpty() ? gunaMatches : anyMatches;
    if (pool.isEmpty())
        return false;

    const int pickIdx = (m_chronicleEntries.size() + today.dayOfYear()) % pool.size();
    const QJsonObject chosen = pool.at(pickIdx);
    const QString templateId = chosen.value("id").toString();
    QString line = chosen.value("text").toString();

    static const QMap<QString, QString> rankNames{
        {"E", "Jijnasu"}, {"D", "Shishya"}, {"C", "Sadhaka"},
        {"B", "Nipuna"},  {"A", "Acharya"}, {"S", "Siddha"}
    };
    const QString parvaName = rankNames.value(m_rank, m_rank);

    line.replace("{title}", context.value("title", "practice").toString());
    line.replace("{xp}", QString::number(context.value("xp", 0).toInt()));
    line.replace("{skill}", context.value("skill", "craft").toString());
    line.replace("{skill_level}", QString::number(context.value("skill_level", 1).toInt()));
    line.replace("{skill_ghatis}", QString::number(context.value("skill_ghatis", 1).toInt()));
    line.replace("{arc}", context.value("arc", "chapter").toString());
    line.replace("{arc_quests}", QString::number(context.value("arc_quests", 1).toInt()));
    line.replace("{arc_hours}", context.value("arc_hours", "1").toString());
    line.replace("{rank}", m_rank);
    line.replace("{parva}", parvaName);
    line.replace("{gap_days}", QString::number(context.value("gap_days", 2).toInt()));
    line.replace("{rhythm}", QString::number(m_rhythmDays));
    line.replace("{minutes}", QString::number(context.value("minutes", 24).toInt()));
    line.replace("{ghatis}", QString::number(context.value("ghatis", 1).toInt()));

    QSqlQuery ins(db);
    ins.prepare("INSERT INTO chronicle_entries (event_type, template_id, line, parva, adhyaya_title, guna, created_date) "
                "VALUES (?, ?, ?, ?, ?, ?, ?)");
    ins.addBindValue(eventType);
    ins.addBindValue(templateId);
    ins.addBindValue(line);
    ins.addBindValue(QString("Rank %1 · %2").arg(m_rank, parvaName));
    ins.addBindValue(context.value("arc").toString());
    ins.addBindValue(m_gunaState);
    ins.addBindValue(todayIso);
    if (!ins.exec())
        return false;

    loadChronicleEntries();
    emit stateChanged();
    return true;
}

void Backend::setReduceMotion(bool reduce) {
    if (m_reduceMotion == reduce)
        return;
    m_reduceMotion = reduce;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('reduce_motion', :val);");
        q.bindValue(":val", m_reduceMotion ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setCompletionSoundEnabled(bool enabled) {
    if (m_completionSoundEnabled == enabled)
        return;
    m_completionSoundEnabled = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('completion_sound', :val);");
        q.bindValue(":val", m_completionSoundEnabled ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setNotificationsEnabled(bool enabled) {
    if (m_notificationsEnabled == enabled)
        return;
    m_notificationsEnabled = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('notifications_enabled', :val);");
        q.bindValue(":val", m_notificationsEnabled ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::openFullApp() {
    const QString exe = QCoreApplication::applicationFilePath();
    if (!exe.isEmpty())
        QProcess::startDetached(exe, {});
}

void Backend::sendDesktopNotification(const QString &title, const QString &body, const QString &urgency) const {
    if (!m_notificationsEnabled)
        return;
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen")
        || !qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")
        || QCoreApplication::applicationName() == QLatin1String("levelup_tests")) {
        return;
    }
#ifdef Q_OS_LINUX
    const QString notifySend = QStandardPaths::findExecutable(QStringLiteral("notify-send"));
    if (!notifySend.isEmpty()) {
        QStringList args{
            QStringLiteral("-a"), QStringLiteral("LevelUp"),
            QStringLiteral("-i"), QStringLiteral("levelup"),
            QStringLiteral("-u"), urgency,
            title,
            body
        };
        QProcess::startDetached(notifySend, args);
    }
#else
    Q_UNUSED(title);
    Q_UNUSED(body);
    Q_UNUSED(urgency);
#endif
}

bool Backend::deleteSkill(int skillId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || skillId <= 0)
        return false;

    QSqlQuery nameQ(db);
    nameQ.prepare("SELECT name FROM skills WHERE id = ?");
    nameQ.addBindValue(skillId);
    if (!nameQ.exec() || !nameQ.next())
        return false;
    const QString skillName = nameQ.value(0).toString();

    db.transaction();
    QSqlQuery q1(db);
    q1.prepare("DELETE FROM task_skills WHERE skill_id = ?");
    q1.addBindValue(skillId);
    q1.exec();

    QSqlQuery q2(db);
    q2.prepare("DELETE FROM skill_perks WHERE skill_id = ?");
    q2.addBindValue(skillId);
    q2.exec();

    QSqlQuery q3(db);
    q3.prepare("DELETE FROM skills WHERE id = ?");
    q3.addBindValue(skillId);
    const bool ok = q3.exec() && q3.numRowsAffected() > 0;
    db.commit();

    if (ok) {
        refresh();
        setStatusMessage(tr("Deleted skill #%1").arg(skillName));
    }
    return ok;
}

bool Backend::assignSession(int sessionId, int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || sessionId <= 0 || taskId <= 0)
        return false;

    QSqlQuery sq(db);
    sq.prepare("SELECT COALESCE(task_id, -1), started_at, COALESCE(ended_at, 0) FROM dhyana_sessions WHERE id = ? AND ended_at IS NOT NULL");
    sq.addBindValue(sessionId);
    if (!sq.exec() || !sq.next())
        return false;

    const int oldTaskId = sq.value(0).toInt();
    const qint64 startedAt = sq.value(1).toLongLong();
    const qint64 endedAt = sq.value(2).toLongLong();
    if (oldTaskId == taskId)
        return false;

    QSqlQuery tq(db);
    tq.prepare("SELECT title FROM tasks WHERE id = ?");
    tq.addBindValue(taskId);
    if (!tq.exec() || !tq.next())
        return false;
    const QString targetTitle = tq.value(0).toString();

    const int activeSecs = computeSessionElapsedSecs(sessionId, startedAt, endedAt);
    db.transaction();
    QSqlQuery uq(db);
    uq.prepare("UPDATE dhyana_sessions SET task_id = ? WHERE id = ?");
    uq.addBindValue(taskId);
    uq.addBindValue(sessionId);
    uq.exec();

    if (oldTaskId > 0) {
        QSqlQuery subQ(db);
        subQ.prepare("UPDATE tasks SET tracked_secs = MAX(0, COALESCE(tracked_secs, 0) - ?) WHERE id = ?");
        subQ.addBindValue(activeSecs);
        subQ.addBindValue(oldTaskId);
        subQ.exec();
    }

    QSqlQuery addQ(db);
    addQ.prepare("UPDATE tasks SET tracked_secs = COALESCE(tracked_secs, 0) + ? WHERE id = ?");
    addQ.addBindValue(activeSecs);
    addQ.addBindValue(taskId);
    addQ.exec();
    db.commit();

    refresh();
    setStatusMessage(tr("Assigned %1 Dhyana session to \"%2\"").arg(formatDurationClock(activeSecs), targetTitle));
    return true;
}

bool Backend::logPastSession(int minutes, int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || minutes <= 0)
        return false;

    const int secs = minutes * 60;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 startedAt = now - secs;

    QString loggedTitle = tr("Unassigned Dhyana");
    if (taskId > 0) {
        QSqlQuery tq(db);
        tq.prepare("SELECT title FROM tasks WHERE id = ?");
        tq.addBindValue(taskId);
        if (!tq.exec() || !tq.next())
            return false;
        loggedTitle = tq.value(0).toString();
    }

    db.transaction();
    QSqlQuery iq(db);
    iq.prepare("INSERT INTO dhyana_sessions (task_id, mode, target_secs, origin, started_at, ended_at, is_log) "
               "VALUES (?, 'timed', ?, ?, ?, ?, 1)");
    iq.addBindValue(taskId > 0 ? QVariant(taskId) : QVariant(QMetaType(QMetaType::Int)));
    iq.addBindValue(secs);
    iq.addBindValue(taskId > 0 ? QStringLiteral("quest") : QStringLiteral("screen"));
    iq.addBindValue(startedAt);
    iq.addBindValue(now);
    if (!iq.exec()) {
        db.rollback();
        return false;
    }

    if (taskId > 0) {
        QSqlQuery uq(db);
        uq.prepare("UPDATE tasks SET tracked_secs = COALESCE(tracked_secs, 0) + ? WHERE id = ?");
        uq.addBindValue(secs);
        uq.addBindValue(taskId);
        uq.exec();
    }
    db.commit();

    refresh();
    if (minutes >= 24) {
        QVariantMap ctx;
        ctx["title"] = loggedTitle;
        ctx["minutes"] = minutes;
        ctx["ghatis"] = std::max(1, minutes / 24);
        recordChronicleEvent(QStringLiteral("dhyana_ghati"), ctx);
    }
    setStatusMessage(tr("Logged %1 on \"%2\"").arg(formatDurationClock(secs), loggedTitle));
    return true;
}

void Backend::rebuildGateProgress() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    struct DayAccum {
        int live = 0;
        int log = 0;
    };
    QMap<QString, DayAccum> byDay;
    QSqlQuery sq(db);
    if (sq.exec("SELECT id, date(started_at, 'unixepoch', 'localtime'), started_at, ended_at, COALESCE(is_log, 0) "
                "FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
        while (sq.next()) {
            const int sid = sq.value(0).toInt();
            const QString day = sq.value(1).toString();
            const qint64 startedAt = sq.value(2).toLongLong();
            const qint64 endedAt = sq.value(3).toLongLong();
            const bool isLog = sq.value(4).toInt() != 0;
            const int elapsed = computeSessionElapsedSecs(sid, startedAt, endedAt);
            if (elapsed <= 0 || day.isEmpty())
                continue;
            if (isLog)
                byDay[day].log += elapsed;
            else
                byDay[day].live += elapsed;
        }
    }

    static constexpr int kMaxGateSecsPerDay = 3 * 3600; // 3 hours/day cap
    int totalLive = 0;
    int totalLog = 0;

    db.transaction();
    QSqlQuery delQ(db);
    delQ.exec("DELETE FROM gate_progress");

    QSqlQuery insQ(db);
    insQ.prepare("INSERT INTO gate_progress (day, live_secs, log_secs) VALUES (?, ?, ?)");
    for (auto it = byDay.cbegin(); it != byDay.cend(); ++it) {
        const int dayLiveCapped = std::min(it.value().live, kMaxGateSecsPerDay);
        const int roomLeft = std::max(0, kMaxGateSecsPerDay - dayLiveCapped);
        const int dayLogCapped = std::min(it.value().log, roomLeft);
        insQ.addBindValue(it.key());
        insQ.addBindValue(dayLiveCapped);
        insQ.addBindValue(dayLogCapped);
        insQ.exec();
        totalLive += dayLiveCapped;
        totalLog += dayLogCapped;
    }
    db.commit();

    m_gateLiveSecs = totalLive;
    m_gateLogSecs = totalLog;
}

int Backend::countedGateSecsForRequired(int requiredSecs) const {
    const int maxLogSecs = requiredSecs / 4; // offline Log time counts for at most 25% of required hours
    return m_gateLiveSecs + std::min(m_gateLogSecs, maxLogSecs);
}

void Backend::loadUnlocks() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    QStringList keys;
    QSqlQuery uq(db);
    if (uq.exec("SELECT key FROM unlocks ORDER BY key ASC")) {
        while (uq.next()) {
            keys.append(uq.value(0).toString());
        }
    }
    m_unlockedKeys = keys;
}

bool Backend::hasUnlock(const QString &key) const {
    if (key.isEmpty() || key == QLatin1String("pigment.nila") || key == QLatin1String("pigment.omarchy"))
        return true;
    if (m_unlockedKeys.contains(key))
        return true;
    if (m_sandboxMode && !key.startsWith(QLatin1String("record.")) && key != QLatin1String("pustaka"))
        return true;
    return false;
}

void Backend::unlockGateRewards(const QString &toRank) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    static const QMap<QString, QStringList> kGateUnlocks{
        {"D", {"drishti.2", "shakha.3", "pigment.kajal", "record.gate"}},
        {"C", {"dinacharya.3", "drishti.4", "samiksha.deep", "pigment.hari", "record.kala"}},
        {"B", {"counsel.weekly", "drishti.6", "shakha.8", "dinacharya.8", "pigment.diya", "record.adhyaya"}},
        {"A", {"teach.export", "surface.editor", "record.year"}},
        {"S", {"drishti.12", "mouna", "pustaka"}},
    };
    const QStringList keys = kGateUnlocks.value(toRank);
    if (keys.isEmpty())
        return;

    QSqlQuery iq(db);
    iq.prepare("INSERT OR IGNORE INTO unlocks (key, source) VALUES (?, 'gate')");
    for (const QString &k : keys) {
        iq.addBindValue(k);
        iq.exec();
    }
    loadUnlocks();
}

void Backend::setSandboxMode(bool enabled) {
    if (m_sandboxMode == enabled)
        return;
    m_sandboxMode = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('sandbox_mode', :val);");
        q.bindValue(":val", m_sandboxMode ? QStringLiteral("1") : QStringLiteral("0"));
        q.exec();
    }
    if (m_sandboxMode) {
        recordChronicleEvent(QStringLiteral("sandbox_enabled"), {{"force", true}});
    }
    emit stateChanged();
}

// ==================== Stage 2: Drishti, Shakha, Dinacharya ====================

int Backend::drishtiSlotLimit() const {
    if (hasUnlock(QStringLiteral("drishti.12"))) return 12;
    if (hasUnlock(QStringLiteral("drishti.6"))) return 6;
    if (hasUnlock(QStringLiteral("drishti.4"))) return 4;
    if (hasUnlock(QStringLiteral("drishti.2"))) return 2;
    return 0;
}

int Backend::shakhaSlotLimit() const {
    if (hasUnlock(QStringLiteral("shakha.8"))) return 8;
    if (hasUnlock(QStringLiteral("shakha.3"))) return 3;
    return 0;
}

int Backend::dinacharyaSlotLimit() const {
    if (hasUnlock(QStringLiteral("dinacharya.8"))) return 8;
    if (hasUnlock(QStringLiteral("dinacharya.3"))) return 3;
    return 0;
}

void Backend::setActiveViewQuery(const QString &query) {
    const QString trimmed = query.trimmed();
    if (m_activeViewQuery == trimmed)
        return;
    m_activeViewQuery = trimmed;
    if (m_activeViewQuery.isEmpty())
        m_activeViewName.clear();
    emit stateChanged();
}

void Backend::setActiveViewName(const QString &name) {
    const QString trimmed = name.trimmed();
    if (m_activeViewName == trimmed)
        return;
    m_activeViewName = trimmed;
    emit stateChanged();
}

bool Backend::addView(const QString &name, const QString &query) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    const QString cleanName = name.trimmed();
    const QString cleanQuery = query.trimmed();
    if (!db.isOpen() || cleanName.isEmpty() || cleanQuery.isEmpty())
        return false;

    const int limit = drishtiSlotLimit();
    if (m_views.size() >= limit) {
        setErrorMessage(limit == 0
            ? tr("Drishti unlocks at Rank D (or open gates in Sandbox)")
            : tr("Drishti slot limit reached (%1/%2)").arg(m_views.size()).arg(limit));
        return false;
    }

    QSqlQuery q(db);
    q.prepare("INSERT INTO views (name, query) VALUES (?, ?)");
    q.addBindValue(cleanName);
    q.addBindValue(cleanQuery);
    if (!q.exec()) {
        setErrorMessage(tr("Could not save Drishti: %1").arg(q.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(tr("Saved Drishti \"%1\"").arg(cleanName));
    return true;
}

bool Backend::deleteView(int viewId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || viewId <= 0)
        return false;

    QString removedQuery;
    for (const QVariant &v : m_views) {
        const QVariantMap vm = v.toMap();
        if (vm.value("id").toInt() == viewId) {
            removedQuery = vm.value("query").toString();
            break;
        }
    }

    QSqlQuery q(db);
    q.prepare("DELETE FROM views WHERE id = ?");
    q.addBindValue(viewId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    if (!removedQuery.isEmpty() && m_activeViewQuery == removedQuery) {
        m_activeViewQuery.clear();
        m_activeViewName.clear();
    }
    refresh();
    return true;
}

void Backend::applyView(int viewId) {
    for (const QVariant &v : m_views) {
        const QVariantMap vm = v.toMap();
        if (vm.value("id").toInt() == viewId) {
            m_activeViewName = vm.value("name").toString();
            m_activeViewQuery = vm.value("query").toString();
            emit stateChanged();
            setStatusMessage(tr("Drishti: %1").arg(m_activeViewName));
            return;
        }
    }
}

void Backend::clearActiveView() {
    if (m_activeViewQuery.isEmpty() && m_activeViewName.isEmpty())
        return;
    m_activeViewQuery.clear();
    m_activeViewName.clear();
    emit stateChanged();
}

bool Backend::taskMatchesViewQuery(const QVariantMap &task, const QString &query) const {
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty())
        return true;

    const QString titleLower = task.value("title").toString().toLower();
    const QString catLower = task.value("categoryName").toString().toLower();
    const QString shakhaLower = task.value("shakhaName").toString().toLower();
    const QString diffLower = task.value("difficulty").toString().toLower();
    const QString skillsLower = task.value("skills").toString().toLower();
    const QString arcLower = task.value("questTitle").toString().toLower();
    const QString deadlineIso = task.value("deadline").toString().left(10);
    const QDate today = QDate::currentDate();

    const QStringList tokens = trimmed.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    for (const QString &tok : tokens) {
        const QString t = tok.toLower();
        if (t.startsWith('@') && t.size() > 1) {
            const QString tag = t.mid(1);
            QString mappedCat;
            if (tag == "academics" || tag == "academic" || tag == "hetu") mappedCat = QStringLiteral("academics");
            else if (tag == "work" || tag == "shilpa") mappedCat = QStringLiteral("work");
            else if (tag == "health" || tag == "chikitsa") mappedCat = QStringLiteral("health");
            else if (tag == "personal" || tag == "vyavahara") mappedCat = QStringLiteral("personal");
            else if (tag == "self-growth" || tag == "selfgrowth" || tag == "growth" || tag == "adhyatma") mappedCat = QStringLiteral("self-growth");

            if (!mappedCat.isEmpty()) {
                if (catLower != mappedCat) return false;
            } else {
                if (shakhaLower != tag && catLower != tag) return false;
            }
        } else if (t.startsWith('#') && t.size() > 1) {
            if (!skillsLower.contains(t)) return false;
        } else if (t.startsWith('!') && t.size() > 1) {
            QString d = t.mid(1);
            if (d == "medium") d = QStringLiteral("med");
            if (diffLower != d) return false;
        } else if (t.startsWith('^') && t.size() > 1) {
            const QString when = t.mid(1);
            if (deadlineIso.isEmpty()) return false;
            const QDate due = QDate::fromString(deadlineIso, Qt::ISODate);
            if (!due.isValid()) return false;
            if (when == "today" && due != today) return false;
            if (when == "tomorrow" && due != today.addDays(1)) return false;
            if (when == "week" && (due < today || due > today.addDays(7))) return false;
            if (when == "overdue" && due >= today) return false;
        } else if (t.startsWith('&') && t.size() > 1) {
            const QString arcToken = t.mid(1).replace('-', ' ').replace('_', ' ');
            if (!arcLower.contains(arcToken)) return false;
        } else {
            if (!titleLower.contains(t) && !catLower.contains(t) && !shakhaLower.contains(t) && !skillsLower.contains(t))
                return false;
        }
    }
    return true;
}

bool Backend::addShakha(const QString &name, int categoryId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QString clean = name.trimmed().toLower();
    if (clean.startsWith('@'))
        clean = clean.mid(1);
    clean.replace(' ', '-');
    if (!db.isOpen() || clean.isEmpty() || categoryId < 1 || categoryId > 5)
        return false;

    const int limit = shakhaSlotLimit();
    if (m_shakhas.size() >= limit) {
        setErrorMessage(limit == 0
            ? tr("Shakhas unlock at Rank D (or open gates in Sandbox)")
            : tr("Shakha slot limit reached (%1/%2)").arg(m_shakhas.size()).arg(limit));
        return false;
    }

    QSqlQuery q(db);
    q.prepare("INSERT INTO shakhas (name, category_id) VALUES (?, ?)");
    q.addBindValue(clean);
    q.addBindValue(categoryId);
    if (!q.exec()) {
        setErrorMessage(tr("Could not create Shakha: %1").arg(q.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(tr("Added Shakha @%1").arg(clean));
    return true;
}

bool Backend::reparentShakha(int shakhaId, int newCategoryId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || shakhaId <= 0 || newCategoryId < 1 || newCategoryId > 5)
        return false;

    // Deliberately does NOT rewrite tasks or xp_events history.
    QSqlQuery q(db);
    q.prepare("UPDATE shakhas SET category_id = ? WHERE id = ?");
    q.addBindValue(newCategoryId);
    q.addBindValue(shakhaId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    return true;
}

bool Backend::deleteShakha(int shakhaId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || shakhaId <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM shakhas WHERE id = ?");
    q.addBindValue(shakhaId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    return true;
}

bool Backend::addRoutine(const QString &title, const QString &scheduleType, int categoryId, int shakhaId, const QString &difficulty, int estimatedMinutes) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    const QString cleanTitle = title.trimmed();
    const QString cleanSched = (scheduleType == QLatin1String("weekdays")) ? QStringLiteral("weekdays") : QStringLiteral("daily");
    const QString cleanDiff = (difficulty == "easy" || difficulty == "hard" || difficulty == "epic") ? difficulty.toLower() : QStringLiteral("med");
    if (!db.isOpen() || cleanTitle.isEmpty() || categoryId < 1 || categoryId > 5)
        return false;

    const int limit = dinacharyaSlotLimit();
    if (m_routines.size() >= limit) {
        setErrorMessage(limit == 0
            ? tr("Dinacharya unlocks at Rank C (or open gates in Sandbox)")
            : tr("Dinacharya slot limit reached (%1/%2)").arg(m_routines.size()).arg(limit));
        return false;
    }

    QSqlQuery q(db);
    q.prepare("INSERT INTO routines (title, schedule_type, category_id, shakha_id, difficulty, estimated_minutes) "
              "VALUES (?, ?, ?, ?, ?, ?)");
    q.addBindValue(cleanTitle);
    q.addBindValue(cleanSched);
    q.addBindValue(categoryId);
    q.addBindValue(shakhaId > 0 ? QVariant(shakhaId) : QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(cleanDiff);
    q.addBindValue(std::max(5, estimatedMinutes));
    if (!q.exec()) {
        setErrorMessage(tr("Could not create Dinacharya: %1").arg(q.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(tr("Added Dinacharya \"%1\"").arg(cleanTitle));
    return true;
}

bool Backend::deleteRoutine(int routineId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || routineId <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM routines WHERE id = ?");
    q.addBindValue(routineId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    return true;
}

bool Backend::syncRoutinesForDay(const QDate &day) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || !day.isValid())
        return false;

    const QString dayIso = day.toString(Qt::ISODate);
    const bool isWeekday = (day.dayOfWeek() >= 1 && day.dayOfWeek() <= 5);

    // Quietly lapse any uncompleted routine tasks from earlier days (no failure state, no penalty)
    QSqlQuery lapseQ(db);
    lapseQ.prepare("DELETE FROM tasks WHERE routine_id IS NOT NULL AND status = 'active' "
                   "AND COALESCE(routine_day, '') != '' AND routine_day != ?");
    lapseQ.addBindValue(dayIso);
    lapseQ.exec();

    // Spawn today's routine tasks if not yet spawned for `dayIso`
    QSqlQuery rq(db);
    if (!rq.exec("SELECT id, title, schedule_type, category_id, COALESCE(shakha_id, -1), difficulty, estimated_minutes, COALESCE(last_spawned_day, '') "
                 "FROM routines WHERE active = 1")) {
        return false;
    }

    while (rq.next()) {
        const int rid = rq.value(0).toInt();
        const QString title = rq.value(1).toString();
        const QString sched = rq.value(2).toString();
        const int catId = rq.value(3).toInt();
        const int shakhaId = rq.value(4).toInt();
        const QString diff = rq.value(5).toString();
        const int estMins = rq.value(6).toInt();
        const QString lastSpawned = rq.value(7).toString();

        if (lastSpawned == dayIso)
            continue;
        if (sched == QLatin1String("weekdays") && !isWeekday)
            continue;

        int priority = 2;
        if (diff == "epic") priority = 4;
        else if (diff == "hard") priority = 3;
        else if (diff == "easy") priority = 1;

        QSqlQuery ins(db);
        ins.prepare("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes, priority, deadline, source, shakha_id, routine_id, routine_day) "
                    "VALUES (?, ?, ?, ?, ?, ?, 'user', ?, ?, ?)");
        ins.addBindValue(title);
        ins.addBindValue(catId);
        ins.addBindValue(diff);
        ins.addBindValue(estMins);
        ins.addBindValue(priority);
        ins.addBindValue(dayIso);
        ins.addBindValue(shakhaId > 0 ? QVariant(shakhaId) : QVariant(QMetaType(QMetaType::Int)));
        ins.addBindValue(rid);
        ins.addBindValue(dayIso);
        if (ins.exec()) {
            QSqlQuery upd(db);
            upd.prepare("UPDATE routines SET last_spawned_day = ? WHERE id = ?");
            upd.addBindValue(dayIso);
            upd.addBindValue(rid);
            upd.exec();
        }
    }
    return true;
}

// ==================== Stage 3: Mouna, Discoveries, Mudras, Pustaka, Teach ====================

static QString toRomanNumeral(int n) {
    static const QList<QPair<int, const char *>> kRomans{
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"},
        {100, "C"},  {90, "XC"},  {50, "L"},  {40, "XL"},
        {10, "X"},   {9, "IX"},   {5, "V"},   {4, "IV"}, {1, "I"}
    };
    QString out;
    int v = std::max(1, n);
    for (const auto &p : kRomans) {
        while (v >= p.first) {
            out += QLatin1String(p.second);
            v -= p.first;
        }
    }
    return out;
}

void Backend::setMounaEnabled(bool enabled) {
    if (enabled && !hasUnlock(QStringLiteral("mouna"))) {
        setErrorMessage(tr("Mouna unlocks at Rank S (or open gates in Sandbox)"));
        return;
    }
    if (m_mounaEnabled == enabled)
        return;
    m_mounaEnabled = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('mouna_enabled', :val);");
        q.bindValue(":val", m_mounaEnabled ? QStringLiteral("1") : QStringLiteral("0"));
        q.exec();
    }
    if (m_mounaEnabled)
        m_directorOffers.clear();
    reloadPlaybook();
    emit stateChanged();
}

bool Backend::pustakaUnlocked() const {
    // Pustaka is strictly gated behind Rank S (never opened by Sandbox)
    return hasUnlock(QStringLiteral("pustaka"));
}

bool Backend::evaluateDiscoveries(bool force) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    auto reloadDiscoveries = [&]() {
        m_discoveries.clear();
        m_latestDiscovery.clear();
        QSqlQuery dq(db);
        if (dq.exec("SELECT id, kind, text, session_count, created_date FROM discoveries ORDER BY id DESC LIMIT 20")) {
            while (dq.next()) {
                QVariantMap dm;
                dm["id"] = dq.value(0).toInt();
                dm["kind"] = dq.value(1).toString();
                dm["text"] = dq.value(2).toString();
                dm["sessionCount"] = dq.value(3).toInt();
                dm["createdDate"] = dq.value(4).toString();
                m_discoveries.append(dm);
            }
        }
        if (!m_discoveries.isEmpty())
            m_latestDiscovery = m_discoveries.first().toMap();
    };

    reloadDiscoveries();
    if (m_mounaEnabled)
        return false;

    // Require at least 10 completed Dhyana sessions
    int sessionCount = 0;
    {
        QSqlQuery cq(db);
        if (cq.exec("SELECT COUNT(*) FROM dhyana_sessions WHERE ended_at IS NOT NULL") && cq.next())
            sessionCount = cq.value(0).toInt();
    }
    if (sessionCount < 10)
        return false;

    const QDate today = QDate::currentDate();
    if (!force && !m_latestDiscovery.isEmpty()) {
        const QDate lastDate = QDate::fromString(m_latestDiscovery.value("createdDate").toString(), Qt::ISODate);
        if (lastDate.isValid() && lastDate.daysTo(today) < 7)
            return false;
    }

    // Kinds unlocked by rank
    QStringList allowedKinds{"busiest_weekday", "longest_session"};
    if (m_rank == "D" || m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S")
        allowedKinds << "time_by_school";
    if (m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S")
        allowedKinds << "time_of_day";
    if (m_rank == "B" || m_rank == "A" || m_rank == "S")
        allowedKinds << "estimate_drift";
    if (m_rank == "A" || m_rank == "S")
        allowedKinds << "laya_vs_output";

    const QString chosenKind = allowedKinds.at(m_discoveries.size() % allowedKinds.size());
    QString insightText;

    if (chosenKind == "busiest_weekday") {
        QMap<int, int> secsByDow;
        QSqlQuery sq(db);
        if (sq.exec("SELECT id, started_at, ended_at FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
            while (sq.next()) {
                const int el = computeSessionElapsedSecs(sq.value(0).toInt(), sq.value(1).toLongLong(), sq.value(2).toLongLong());
                const int dow = QDateTime::fromSecsSinceEpoch(sq.value(1).toLongLong()).date().dayOfWeek();
                secsByDow[dow] += el;
            }
        }
        int bestDow = 1, bestSecs = -1;
        for (auto it = secsByDow.cbegin(); it != secsByDow.cend(); ++it) {
            if (it.value() > bestSecs) { bestSecs = it.value(); bestDow = it.key(); }
        }
        static const QStringList kDays{"", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
        insightText = tr("Based on %1 sessions: your busiest day is %2 (%3h total).")
            .arg(sessionCount).arg(kDays.value(bestDow, "Monday")).arg(bestSecs / 3600.0, 0, 'f', 1);
    } else if (chosenKind == "longest_session") {
        int maxSecs = 0;
        QSqlQuery sq(db);
        if (sq.exec("SELECT id, started_at, ended_at FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
            while (sq.next()) {
                maxSecs = std::max(maxSecs, computeSessionElapsedSecs(sq.value(0).toInt(), sq.value(1).toLongLong(), sq.value(2).toLongLong()));
            }
        }
        insightText = tr("Based on %1 sessions: your longest unbroken session reached %2 minutes.")
            .arg(sessionCount).arg(std::max(1, maxSecs / 60));
    } else if (chosenKind == "time_by_school") {
        QSqlQuery sq(db);
        QString topSchool = QStringLiteral("Work");
        int topSecs = 0;
        if (sq.exec("SELECT c.name, SUM(COALESCE(t.effective_secs, t.tracked_secs, 0)) AS s "
                    "FROM tasks t JOIN categories c ON t.category_id = c.id "
                    "GROUP BY c.id ORDER BY s DESC LIMIT 1") && sq.next()) {
            topSchool = sq.value(0).toString();
            topSecs = sq.value(1).toInt();
        }
        insightText = tr("Based on %1 sessions: %2 holds your deepest time share (%3h).")
            .arg(sessionCount).arg(topSchool).arg(topSecs / 3600.0, 0, 'f', 1);
    } else if (chosenKind == "time_of_day") {
        int morning = 0, afternoon = 0, evening = 0;
        QSqlQuery sq(db);
        if (sq.exec("SELECT started_at FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
            while (sq.next()) {
                const int h = QDateTime::fromSecsSinceEpoch(sq.value(0).toLongLong()).time().hour();
                if (h < 12) morning++;
                else if (h < 18) afternoon++;
                else evening++;
            }
        }
        const QString peak = (morning >= afternoon && morning >= evening) ? tr("morning")
            : ((afternoon >= evening) ? tr("afternoon") : tr("evening"));
        insightText = tr("Based on %1 sessions: most of your Dhyana begins in the %2.").arg(sessionCount).arg(peak);
    } else if (chosenKind == "estimate_drift") {
        insightText = tr("Based on %1 sessions: calibration sits at %2% accuracy across timed estimates.")
            .arg(sessionCount).arg(m_calibrationAccuracyPct);
    } else {
        insightText = tr("Based on %1 sessions: your 7-beat Laya stands at %2/7 active or kept days.")
            .arg(sessionCount).arg(m_rhythmDays);
    }

    QSqlQuery ins(db);
    ins.prepare("INSERT INTO discoveries (kind, text, session_count, created_date) VALUES (?, ?, ?, ?)");
    ins.addBindValue(chosenKind);
    ins.addBindValue(insightText);
    ins.addBindValue(sessionCount);
    ins.addBindValue(today.toString(Qt::ISODate));
    if (!ins.exec())
        return false;

    recordChronicleEvent(QStringLiteral("discovery_insight"), {{"title", insightText}, {"force", true}});
    reloadDiscoveries();
    return true;
}

void Backend::evaluateMudras() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    struct MudraDef {
        const char *id;
        const char *title;
        const char *desc;
        bool hidden;
    };
    static const MudraDef kMudras[] = {
        {"first_khali",          "First Khali Kept",       "Marked your first intentional rest beat in the 7-beat Laya.", false},
        {"first_adhyaya_closed", "First Adhyaya Closed",   "Brought an entire Adhyaya chapter to completion.", false},
        {"first_shakha_karya",   "New Branch Struck",      "Completed a Karya inside a custom @shakha branch.", false},
        {"dinacharya_week",      "Steady Dinacharya",      "Kept recurring Dinacharya practice across 7 completions.", false},
        {"first_drishti",        "First Drishti Saved",    "Saved your first Drishti parser view.", false},
        {"first_ghati",          "One Ghati Held",         "Completed a 24-minute unbroken Dhyana session.", false},
        {"first_muhurta",        "One Muhurta Held",       "Completed a 48-minute unbroken Dhyana session.", false},
        {"first_kala_l5",        "Kala Awakened (Lv.5)",   "Raised a practiced Kala skill to Level 5.", false},
        {"first_kala_l10",       "Kala Mastery (Lv.10)",   "Raised a practiced Kala skill to Level 10.", false},
        {"five_schools_touched", "Fivefold Vidyapith",     "Completed at least one Karya in all five schools.", false},
        {"clean_estimate",       "True Measure",           "Completed a timed Karya within ±10% of its estimate.", false},
        {"full_laya_cycle",      "Complete Tala",          "Held a full 7/7 Laya week.", false},
        {"first_samiksha",       "First Samiksha",         "Recorded your first weekly Samiksha reflection.", false},
        {"gate_shishya",         "Seal of Shishya",        "Crossed Dvara D into Shishya.", true},
        {"gate_sadhaka",         "Seal of Sadhaka",        "Crossed Dvara C into Sadhaka.", true},
        {"gate_nipuna",          "Seal of Nipuna",         "Crossed Dvara B into Nipuna.", true},
        {"gate_acharya",         "Seal of Acharya",        "Crossed Dvara A into Acharya.", true},
        {"gate_siddha",          "Seal of Siddha",         "Crossed Dvara S into Siddha.", true},
        {"all_sattva_week",      "Sattva Clarity",         "Achieved Sattva balance with active clarity bonus.", true},
        {"teach_shared",         "Acharya's Scroll",       "Exported an Adhyaya template via Teach.", true},
    };

    for (const MudraDef &m : kMudras) {
        QSqlQuery iq(db);
        iq.prepare("INSERT OR IGNORE INTO mudras (id, title, description, hidden) VALUES (?, ?, ?, ?)");
        iq.addBindValue(QLatin1String(m.id));
        iq.addBindValue(QLatin1String(m.title));
        iq.addBindValue(QLatin1String(m.desc));
        iq.addBindValue(m.hidden ? 1 : 0);
        iq.exec();
    }

    auto grant = [&](const QString &id) {
        QSqlQuery uq(db);
        uq.prepare("UPDATE mudras SET earned_at = CURRENT_TIMESTAMP WHERE id = ? AND earned_at IS NULL");
        uq.addBindValue(id);
        uq.exec();
    };

    QSqlQuery q(db);
    if (q.exec("SELECT 1 FROM day_state WHERE kind = 'rest' LIMIT 1") && q.next()) grant("first_khali");
    if (q.exec("SELECT 1 FROM quests WHERE status = 'completed' LIMIT 1") && q.next()) grant("first_adhyaya_closed");
    if (q.exec("SELECT 1 FROM tasks WHERE status = 'completed' AND shakha_id IS NOT NULL LIMIT 1") && q.next()) grant("first_shakha_karya");
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND routine_id IS NOT NULL") && q.next() && q.value(0).toInt() >= 7) grant("dinacharya_week");
    if (q.exec("SELECT 1 FROM views LIMIT 1") && q.next()) grant("first_drishti");
    if (q.exec("SELECT 1 FROM dhyana_sessions WHERE ended_at IS NOT NULL AND (ended_at - started_at) >= 1440 LIMIT 1") && q.next()) grant("first_ghati");
    if (q.exec("SELECT 1 FROM dhyana_sessions WHERE ended_at IS NOT NULL AND (ended_at - started_at) >= 2880 LIMIT 1") && q.next()) grant("first_muhurta");
    if (q.exec("SELECT 1 FROM skills WHERE level >= 5 LIMIT 1") && q.next()) grant("first_kala_l5");
    if (q.exec("SELECT 1 FROM skills WHERE level >= 10 LIMIT 1") && q.next()) grant("first_kala_l10");
    if (q.exec("SELECT COUNT(DISTINCT category_id) FROM tasks WHERE status = 'completed'") && q.next() && q.value(0).toInt() >= 5) grant("five_schools_touched");
    if (q.exec("SELECT 1 FROM tasks WHERE status = 'completed' AND estimated_minutes > 0 AND effective_secs > 0 "
               "AND ABS((effective_secs / 60.0) - estimated_minutes) <= (estimated_minutes * 0.10) LIMIT 1") && q.next()) grant("clean_estimate");
    if (m_rhythmDays >= 7) grant("full_laya_cycle");
    if (q.exec("SELECT 1 FROM reviews WHERE TRIM(COALESCE(reflection, '')) != '' LIMIT 1") && q.next()) grant("first_samiksha");
    if (m_rank == "D" || m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S") grant("gate_shishya");
    if (m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S") grant("gate_sadhaka");
    if (m_rank == "B" || m_rank == "A" || m_rank == "S") grant("gate_nipuna");
    if (m_rank == "A" || m_rank == "S") grant("gate_acharya");
    if (m_rank == "S") grant("gate_siddha");
    if (m_sattvaBonusActive) grant("all_sattva_week");

    m_mudras.clear();
    m_earnedMudraCount = 0;
    if (q.exec("SELECT id, title, description, hidden, COALESCE(earned_at, '') FROM mudras ORDER BY rowid ASC")) {
        while (q.next()) {
            const bool hidden = q.value(3).toInt() != 0;
            const QString earnedAt = q.value(4).toString();
            const bool earned = !earnedAt.isEmpty();
            if (earned) m_earnedMudraCount++;
            QVariantMap mm;
            mm["id"] = q.value(0).toString();
            mm["title"] = (hidden && !earned) ? tr("Hidden Mudra") : q.value(1).toString();
            mm["description"] = (hidden && !earned) ? tr("Unrevealed until earned through practice.") : q.value(2).toString();
            mm["hidden"] = hidden;
            mm["earned"] = earned;
            mm["earnedAt"] = earnedAt;
            m_mudras.append(mm);
        }
    }
}

void Backend::syncPustakas() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    m_pustakas.clear();
    if (!pustakaUnlocked())
        return;

    // Total counted effective hours (S opens at 500h; each additional 100h seals current and opens next)
    const int countedSecs = countedGateSecsForRequired(500 * 3600);
    const double totalHours = countedSecs / 3600.0;
    const int extraHundreds = std::max(0, static_cast<int>(std::floor((totalHours - 500.0) / 100.0)));
    const int targetVolume = 1 + extraHundreds;

    int existingCount = 0;
    {
        QSqlQuery cq(db);
        if (cq.exec("SELECT COUNT(*) FROM pustakas") && cq.next())
            existingCount = cq.value(0).toInt();
    }

    for (int vol = 1; vol <= targetVolume; ++vol) {
        QSqlQuery chk(db);
        chk.prepare("SELECT sealed_at FROM pustakas WHERE volume = ?");
        chk.addBindValue(vol);
        const bool exists = chk.exec() && chk.next();
        const QString title = QString("Pustaka %1").arg(toRomanNumeral(vol));

        if (!exists) {
            QSqlQuery ins(db);
            ins.prepare("INSERT INTO pustakas (volume, title, total_hours) VALUES (?, ?, ?)");
            ins.addBindValue(vol);
            ins.addBindValue(title);
            ins.addBindValue(totalHours);
            ins.exec();
            if (vol == 1 && existingCount == 0) {
                emit pustakaSceneTriggered(1);
            }
        }
        if (vol < targetVolume) {
            QSqlQuery sealQ(db);
            sealQ.prepare("UPDATE pustakas SET sealed_at = CURRENT_TIMESTAMP, total_hours = ? WHERE volume = ? AND sealed_at IS NULL");
            sealQ.addBindValue(500.0 + vol * 100.0);
            sealQ.addBindValue(vol);
            if (sealQ.exec() && sealQ.numRowsAffected() > 0) {
                recordChronicleEvent(QStringLiteral("pustaka_sealed"), {
                    {"title", title},
                    {"arc_hours", QString::number(500 + vol * 100)},
                    {"force", true}
                });
            }
        }
    }

    QSqlQuery pq(db);
    if (pq.exec("SELECT volume, title, COALESCE(opened_at, ''), COALESCE(sealed_at, ''), total_hours FROM pustakas ORDER BY volume ASC")) {
        while (pq.next()) {
            QVariantMap pm;
            pm["volume"] = pq.value(0).toInt();
            pm["title"] = pq.value(1).toString();
            pm["openedAt"] = pq.value(2).toString();
            pm["sealedAt"] = pq.value(3).toString();
            pm["sealed"] = !pq.value(3).toString().isEmpty();
            pm["totalHours"] = pq.value(4).toDouble();
            m_pustakas.append(pm);
        }
    }
}

QString Backend::exportPustakaMarkdown(int volume, const QString &targetPath) {
    if (!pustakaUnlocked()) {
        setErrorMessage(tr("Pustaka is sealed until Rank S"));
        return QString();
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return QString();

    const QString volTitle = QString("Pustaka %1").arg(toRomanNumeral(volume));
    QString outPath = targetPath.trimmed();
    if (outPath.isEmpty()) {
        const QString docsDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString baseDir = docsDir.isEmpty() ? QDir::homePath() : docsDir;
        QDir().mkpath(baseDir + "/LevelUp");
        outPath = baseDir + QString("/LevelUp/pustaka_%1.md").arg(volume);
    }

    QStringList md;
    md << QString("# %1").arg(volTitle);
    md << QString("*Active pigment: %1 · All durations represent self-reported effective time.*").arg(m_themePreset);
    md << "";
    md << "## Gate Records";
    for (const QVariant &tv : m_rankTrials) {
        const QVariantMap tm = tv.toMap();
        if (tm.value("status").toString() == "passed") {
            md << QString("- **%1 → %2 (%3)**: %4h self-reported effective time")
                  .arg(tm.value("fromRank").toString(), tm.value("toRank").toString(),
                       tm.value("title").toString())
                  .arg(tm.value("countedHours").toDouble(), 0, 'f', 1);
        }
    }
    md << "";
    md << "## Kala Pages (Lv.10+)";
    for (const QVariant &sv : m_skills) {
        const QVariantMap sm = sv.toMap();
        if (sm.value("level").toInt() >= 10) {
            md << QString("- **#%1** — Lv.%2").arg(sm.value("name").toString()).arg(sm.value("level").toInt());
        }
    }
    md << "";
    md << "## Earned Mudras";
    for (const QVariant &mv : m_mudras) {
        const QVariantMap mm = mv.toMap();
        if (mm.value("earned").toBool()) {
            md << QString("- **%1** — %2").arg(mm.value("title").toString(), mm.value("description").toString());
        }
    }
    md << "";
    md << "## Itihasa Chronicle";
    for (const QVariant &cv : m_chronicleEntries) {
        const QVariantMap cm = cv.toMap();
        md << QString("- `%1` %2").arg(cm.value("createdDate").toString(), cm.value("line").toString());
    }

    QFile file(outPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setErrorMessage(tr("Could not write Pustaka to %1").arg(outPath));
        return QString();
    }
    file.write(md.join('\n').toUtf8());
    file.close();
    setStatusMessage(tr("Exported %1 to %2").arg(volTitle, outPath));
    return outPath;
}

QString Backend::exportAdhyayaTemplate(int questId, const QString &targetPath) {
    if (!hasUnlock(QStringLiteral("teach.export"))) {
        setErrorMessage(tr("Teach unlocks at Rank A (or open gates in Sandbox)"));
        return QString();
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || questId <= 0)
        return QString();

    QSqlQuery qq(db);
    qq.prepare("SELECT title, quest_type, xp_reward FROM quests WHERE id = ?");
    qq.addBindValue(questId);
    if (!qq.exec() || !qq.next())
        return QString();

    QJsonObject root;
    root["title"] = qq.value(0).toString();
    root["quest_type"] = qq.value(1).toString();
    root["xp_reward"] = qq.value(2).toInt();

    QJsonArray taskArr;
    QSqlQuery tq(db);
    tq.prepare("SELECT t.title, c.name, t.difficulty, t.estimated_minutes "
               "FROM tasks t JOIN categories c ON t.category_id = c.id WHERE t.quest_id = ? ORDER BY t.id ASC");
    tq.addBindValue(questId);
    if (tq.exec()) {
        while (tq.next()) {
            QJsonObject to;
            to["title"] = tq.value(0).toString();
            to["category"] = tq.value(1).toString();
            to["difficulty"] = tq.value(2).toString();
            to["estimated_minutes"] = tq.value(3).toInt();
            taskArr.append(to);
        }
    }
    root["tasks"] = taskArr;

    QString outPath = targetPath.trimmed();
    if (outPath.isEmpty()) {
        const QString docsDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString baseDir = docsDir.isEmpty() ? QDir::homePath() : docsDir;
        QDir().mkpath(baseDir + "/LevelUp");
        outPath = baseDir + QString("/LevelUp/adhyaya_%1.json").arg(questId);
    }

    QFile file(outPath);
    if (!file.open(QIODevice::WriteOnly))
        return QString();
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.close();

    QSqlQuery mq(db);
    mq.exec("UPDATE mudras SET earned_at = CURRENT_TIMESTAMP WHERE id = 'teach_shared' AND earned_at IS NULL");
    evaluateMudras();
    emit stateChanged();
    setStatusMessage(tr("Exported Adhyaya template to %1").arg(outPath));
    return outPath;
}

bool Backend::importAdhyayaTemplate(const QString &sourcePath) {
    QFile file(sourcePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const QString title = root.value("title").toString().trimmed();
    if (title.isEmpty())
        return false;

    const int qid = addQuestArc(title, root.value("quest_type").toString("main"), root.value("xp_reward").toInt(100));
    if (qid <= 0)
        return false;

    const QJsonArray tasks = root.value("tasks").toArray();
    for (const QJsonValue &tv : tasks) {
        const QJsonObject to = tv.toObject();
        const QString spec = QString("%1 @%2 !%3 ~%4m")
            .arg(to.value("title").toString(),
                 to.value("category").toString("personal").toLower(),
                 to.value("difficulty").toString("med").toLower())
            .arg(std::max(5, to.value("estimated_minutes").toInt(25)));
        if (addTask(spec) && !m_tasks.isEmpty()) {
            const int tid = m_tasks.first().toMap().value("id").toInt();
            assignTaskToQuestArc(tid, qid);
        }
    }
    return true;
}
