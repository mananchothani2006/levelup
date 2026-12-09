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

Backend::Backend(const QString &dbPath, QObject *parent)
    : QObject(parent),
      m_connectionName(QString("levelup_%1").arg(reinterpret_cast<quintptr>(this))) {
    if (!dbPath.isEmpty()) {
        m_dbPath = dbPath;
    } else if (!qEnvironmentVariableIsEmpty("LEVELUP_DB_PATH")) {
        m_dbPath = qEnvironmentVariable("LEVELUP_DB_PATH");
    } else {
        m_dbPath = QDir::homePath() + "/.local/share/levelup/levelup.db";
    }

    m_dhyanaTick.setInterval(1000);
    connect(&m_dhyanaTick, &QTimer::timeout, this, &Backend::refreshDhyanaState);

    if (initDatabase()) {
        refresh();
    }
    initAudioSanctum();
}

Backend::~Backend() {
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen())
                db.close();
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

void Backend::setSelectedIndex(int index) {
    const int clamped = m_tasks.isEmpty() ? -1 : std::clamp(index, 0, static_cast<int>(m_tasks.size()) - 1);
    if (m_selectedIndex != clamped) {
        m_selectedIndex = clamped;
        emit selectedIndexChanged();
    }
}

void Backend::selectNext() {
    if (m_tasks.isEmpty())
        return;
    setSelectedIndex((m_selectedIndex + 1) % m_tasks.size());
}

void Backend::selectPrevious() {
    if (m_tasks.isEmpty())
        return;
    setSelectedIndex((m_selectedIndex - 1 + m_tasks.size()) % m_tasks.size());
}

void Backend::setStatusMessage(const QString &msg) {
    if (m_statusMessage != msg) {
        m_statusMessage = msg;
        emit statusMessageChanged();
    }
}

void Backend::setErrorMessage(const QString &msg) {
    if (m_errorMessage != msg) {
        m_errorMessage = msg;
        emit errorMessageChanged();
    }
}

void Backend::refresh() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    refreshDhyanaState();

    QSqlQuery q(db);

    // Quietly expire opportunistic Side Quests whose expires_at window has elapsed (no failure penalty)
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    QSqlQuery expQ(db);
    expQ.prepare("SELECT id, title FROM quests WHERE status = 'active' "
                 "AND (dismissed_at IS NULL OR dismissed_at = 0) "
                 "AND expires_at IS NOT NULL AND expires_at > 0 AND expires_at <= ?");
    expQ.addBindValue(nowSecs);
    if (expQ.exec()) {
        while (expQ.next()) {
            const int expId = expQ.value(0).toInt();
            const QString expTitle = expQ.value(1).toString();

            QSqlQuery markExp(db);
            markExp.prepare("UPDATE quests SET dismissed_at = ? WHERE id = ?");
            markExp.addBindValue(nowSecs);
            markExp.addBindValue(expId);
            markExp.exec();

            QSqlQuery unlinkQ(db);
            unlinkQ.prepare("UPDATE tasks SET quest_id = NULL WHERE quest_id = ? AND status = 'active'");
            unlinkQ.addBindValue(expId);
            unlinkQ.exec();

            QSqlQuery logExp(db);
            logExp.prepare("INSERT INTO director_log (offered_at, reason, quest_id, title, outcome) "
                           "VALUES (?, 'side_quest', ?, ?, 'expired')");
            logExp.addBindValue(nowSecs);
            logExp.addBindValue(expId);
            logExp.addBindValue(expTitle);
            logExp.exec();
        }
    }
    if (q.exec("SELECT level, rank, total_xp FROM player WHERE id = 1") && q.next()) {
        m_level = q.value(0).toInt();
        m_rank = q.value(1).toString();
        m_totalXp = q.value(2).toInt();
        m_requiredXp = calculateXpRequired(m_level);
        m_xpPercentage = std::min(100, static_cast<int>((m_totalXp * 100.0) / std::max(1, m_requiredXp)));
    }

    const QStringList attrOrder = {"INT", "MASTERY", "VITALITY", "DISCIPLINE", "WISDOM", "CREATIVITY", "FOCUS", "STRENGTH"};
    QMap<QString, int> attrMap;
    if (q.exec("SELECT attribute_name, value FROM player_attributes")) {
        while (q.next()) {
            attrMap.insert(q.value(0).toString(), q.value(1).toInt());
        }
    }
    const Modifiers mods = computeModifiers(attrMap);

    m_attributes.clear();
    for (const QString &name : attrOrder) {
        if (attrMap.contains(name)) {
            QVariantMap item;
            item["name"] = name;
            item["value"] = attrMap.value(name);
            item["effect"] = attributeEffectLabel(name, mods);
            m_attributes.append(item);
        }
    }

    // Compute 7-day rolling Rhythm and comeback state
    const QDate today = QDate::currentDate();
    QSet<QString> keptDays;
    QMap<QString, QString> dayKinds;

    if (q.exec("SELECT day, kind FROM day_state")) {
        while (q.next()) {
            const QString d = q.value(0).toString();
            const QString k = q.value(1).toString();
            dayKinds.insert(d, k);
            if (k == "active" || k == "rest")
                keptDays.insert(d);
        }
    }
    if (q.exec("SELECT DISTINCT date(completed_at, 'localtime') FROM tasks WHERE status = 'completed' AND completed_at IS NOT NULL")) {
        while (q.next()) {
            const QString d = q.value(0).toString();
            if (!d.isEmpty())
                keptDays.insert(d);
        }
    }

    int rhythmCount = 0;
    int activeDaysInWindow = 0;
    int restDaysInWindow = 0;
    for (int i = 0; i < 7; ++i) {
        const QString dStr = today.addDays(-i).toString(Qt::ISODate);
        if (keptDays.contains(dStr)) {
            ++rhythmCount;
            if (dayKinds.value(dStr) == "rest")
                ++restDaysInWindow;
            else
                ++activeDaysInWindow;
        }
    }
    m_rhythmDays = rhythmCount;
    m_todayIsRest = (dayKinds.value(today.toString(Qt::ISODate)) == "rest");

    // Comeback is active if the previous 2 days were idle AND user had prior activity AND completed < 3 tasks today
    int completedToday = 0;
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = date('now', 'localtime')")) {
        if (q.next())
            completedToday = q.value(0).toInt();
    }
    m_dailyDoneCount = completedToday;
    const bool prev1Idle = !keptDays.contains(today.addDays(-1).toString(Qt::ISODate));
    const bool prev2Idle = !keptDays.contains(today.addDays(-2).toString(Qt::ISODate));
    bool hasAnyPriorHistory = false;
    for (const QString &d : keptDays) {
        if (d < today.addDays(-2).toString(Qt::ISODate)) {
            hasAnyPriorHistory = true;
            break;
        }
    }
    m_comebackActive = (hasAnyPriorHistory && prev1Idle && prev2Idle && completedToday < 3);

    // Morning Check-in state for today
    m_todayCheckedIn = false;
    m_todaySleepScore = 0;
    m_todayEnergyScore = 0;
    m_todayIntention.clear();
    {
        QSqlQuery ckQ(db);
        ckQ.prepare("SELECT sleep_score, energy_score, COALESCE(intention, '') FROM daily_checkins WHERE day = ?");
        ckQ.addBindValue(today.toString(Qt::ISODate));
        if (ckQ.exec() && ckQ.next()) {
            m_todayCheckedIn = true;
            m_todaySleepScore = ckQ.value(0).toInt();
            m_todayEnergyScore = ckQ.value(1).toInt();
            m_todayIntention = ckQ.value(2).toString().trimmed();
        }
    }

    // Phase 2: Gunas state (Tamas, Rajas, Sattva)
    const bool lowBatteryToday = m_todayCheckedIn && (m_todayEnergyScore <= 2 || m_todaySleepScore <= 2);
    const int effectiveFatigueThreshold = lowBatteryToday
        ? std::max(2, mods.fatigueThreshold - 2)
        : mods.fatigueThreshold;
    m_sattvaBonusActive = false;
    if (completedToday >= effectiveFatigueThreshold || (activeDaysInWindow >= 6 && restDaysInWindow == 0)) {
        m_gunaState = QStringLiteral("Rajas");
        m_gunaSummary = lowBatteryToday
            ? tr("Rajas (Low-Energy Overdrive) • Take a Rest Day [Shift+R] or stop after this block")
            : tr("Rajas (Overdrive) • Take a Rest Day [Shift+R] or 1 deep block");
    } else if (m_rhythmDays < 2 || m_comebackActive || (lowBatteryToday && completedToday == 0)) {
        m_gunaState = QStringLiteral("Tamas");
        m_gunaSummary = lowBatteryToday
            ? tr("Tamas (Low Battery %1/5) • Start with a 15m !easy activation quest").arg(m_todayEnergyScore)
            : tr("Tamas (Inertia) • Start with a 15m !easy activation quest");
    } else {
        m_gunaState = QStringLiteral("Sattva");
        m_sattvaBonusActive = (m_rhythmDays >= 3 && restDaysInWindow >= 1);
        m_gunaSummary = m_sattvaBonusActive
            ? tr("Sattva (Balanced Flow • +5% Clarity XP)")
            : tr("Sattva (Balanced Flow)");
    }

    // Stage 1: Rebuild gate_progress and reload unlocks before refreshing trials
    rebuildGateProgress();
    loadUnlocks();

    // Phase 3: Compute Calibration, Rank-Up Trials, and Skill Perks before populating m_tasks and m_skills
    refreshPhase3State(attrMap, mods);

    // Stage 2: Load views, shakhas, routines & sync daily/weekday routines
    m_views.clear();
    if (q.exec("SELECT id, name, query FROM views ORDER BY id ASC")) {
        while (q.next()) {
            QVariantMap vm;
            vm["id"] = q.value(0).toInt();
            vm["name"] = q.value(1).toString();
            vm["query"] = q.value(2).toString();
            m_views.append(vm);
        }
    }

    m_shakhas.clear();
    if (q.exec("SELECT s.id, s.name, s.category_id, c.name FROM shakhas s JOIN categories c ON s.category_id = c.id ORDER BY s.name ASC")) {
        while (q.next()) {
            QVariantMap sm;
            sm["id"] = q.value(0).toInt();
            sm["name"] = q.value(1).toString();
            sm["categoryId"] = q.value(2).toInt();
            sm["categoryName"] = q.value(3).toString();
            m_shakhas.append(sm);
        }
    }

    syncRoutinesForDay(today);

    m_routines.clear();
    if (q.exec("SELECT r.id, r.title, r.schedule_type, r.category_id, c.name, COALESCE(r.shakha_id, -1), COALESCE(s.name, ''), "
               "r.difficulty, r.estimated_minutes, COALESCE(r.last_spawned_day, '') "
               "FROM routines r JOIN categories c ON r.category_id = c.id "
               "LEFT JOIN shakhas s ON r.shakha_id = s.id "
               "WHERE r.active = 1 ORDER BY r.id ASC")) {
        while (q.next()) {
            QVariantMap rm;
            rm["id"] = q.value(0).toInt();
            rm["title"] = q.value(1).toString();
            rm["scheduleType"] = q.value(2).toString();
            rm["categoryId"] = q.value(3).toInt();
            rm["categoryName"] = q.value(4).toString();
            rm["shakhaId"] = q.value(5).toInt();
            rm["shakhaName"] = q.value(6).toString();
            rm["difficulty"] = q.value(7).toString();
            rm["estimatedMinutes"] = q.value(8).toInt();
            rm["lastSpawnedDay"] = q.value(9).toString();
            m_routines.append(rm);
        }
    }

    // Stage 3: Mudras, Discoveries, Pustakas
    evaluateMudras();
    evaluateDiscoveries(false);
    syncPustakas();
    reloadPlaybook();
    if (m_mounaEnabled) {
        m_directorOffers.clear();
    }

    // Fetch active tasks sorted by urgency (deadline first, then difficulty/priority, then newest)
    m_tasks.clear();
    int plannedTodayMins = 0;
    int plannedAllMins = 0;
    const QString todayIsoStr = today.toString(Qt::ISODate);
    if (q.exec("SELECT t.id, t.title, c.name, t.difficulty, t.estimated_minutes, COALESCE(t.deadline, ''), "
               "COALESCE(t.tracked_secs, 0), COALESCE(t.quest_id, -1), COALESCE(q.title, ''), "
               "COALESCE(t.source, 'user'), COALESCE(t.director_reason, ''), COALESCE(t.partial_xp_awarded, 0), "
               "COALESCE(t.shakha_id, -1), COALESCE(sk.name, ''), COALESCE(t.routine_id, -1) "
               "FROM tasks t JOIN categories c ON t.category_id = c.id "
               "LEFT JOIN quests q ON t.quest_id = q.id "
               "LEFT JOIN shakhas sk ON t.shakha_id = sk.id "
               "WHERE t.status = 'active' "
               "ORDER BY CASE WHEN t.deadline IS NULL OR t.deadline = '' THEN 1 ELSE 0 END ASC, "
               "t.deadline ASC, "
               "CASE t.difficulty WHEN 'epic' THEN 4 WHEN 'hard' THEN 3 WHEN 'med' THEN 2 ELSE 1 END DESC, "
               "t.priority DESC, t.id DESC")) {
        while (q.next()) {
            const int taskId = q.value(0).toInt();
            const QString title = q.value(1).toString();
            const QString categoryName = q.value(2).toString();
            const QString difficulty = q.value(3).toString();
            const int mins = q.value(4).toInt();
            const QString deadlineIso = q.value(5).toString();
            const int storedTrackedSecs = q.value(6).toInt();
            const int questId = q.value(7).toInt();
            const QString questTitle = q.value(8).toString();
            const QString source = q.value(9).toString();
            const QString directorReason = q.value(10).toString();
            const int partialXpAwarded = q.value(11).toInt();
            const int shakhaId = q.value(12).toInt();
            const QString shakhaName = q.value(13).toString();
            const int routineId = q.value(14).toInt();
            const bool isTiming = (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId);
            const int totalTrackedSecs = storedTrackedSecs + (isTiming ? m_dhyanaElapsedSecs : 0);

            plannedAllMins += mins;
            if (deadlineIso.left(10) == todayIsoStr)
                plannedTodayMins += mins;

            QStringList taskSkills;
            bool hasNovelSkill = false;
            bool hasRustySkill = false;
            QSqlQuery sq(db);
            sq.prepare("SELECT s.name, s.xp, COALESCE(s.last_activity, 0) FROM skills s JOIN task_skills ts ON s.id = ts.skill_id WHERE ts.task_id = ? ORDER BY s.name");
            sq.addBindValue(taskId);
            if (sq.exec()) {
                while (sq.next()) {
                    taskSkills.append("#" + sq.value(0).toString());
                    if (sq.value(1).toInt() == 0)
                        hasNovelSkill = true;
                    const qint64 lastAct = sq.value(2).toLongLong();
                    if (lastAct > 0 && (nowSecs - lastAct) >= 30LL * 86400LL)
                        hasRustySkill = true;
                }
            }

            const int effectivePreviewMins = (totalTrackedSecs >= 60)
                ? std::max(1, static_cast<int>(std::round(totalTrackedSecs / 60.0)))
                : mins;
            int previewXp = calculateTaskXp(difficulty, effectivePreviewMins, completedToday, mods);
            if (!deadlineIso.isEmpty()) {
                const QDate due = QDate::fromString(deadlineIso.left(10), Qt::ISODate);
                if (due.isValid()) {
                    const qint64 daysLeft = today.daysTo(due);
                    if (daysLeft > 0)
                        previewXp = static_cast<int>(std::round(previewXp * (1.0 + mods.earlyBonusPct / 100.0)));
                    else if (daysLeft == 0)
                        previewXp = static_cast<int>(std::round(previewXp * (1.0 + mods.onTimeBonusPct / 100.0)));
                }
            }
            if (m_comebackActive) {
                previewXp = static_cast<int>(std::round(previewXp * mods.comebackMultiplier));
            }
            if (hasNovelSkill) {
                previewXp = static_cast<int>(std::round(previewXp * (1.0 + mods.noveltyBonusPct / 100.0)));
            }
            if (hasRustySkill) {
                previewXp = static_cast<int>(std::round(previewXp * 1.10));
            }
            if (m_sattvaBonusActive) {
                previewXp = static_cast<int>(std::round(previewXp * 1.05));
            }
            if (m_calibrationSampleCount >= 3 && totalTrackedSecs >= 60) {
                const double ratio = static_cast<double>(effectivePreviewMins) / std::max(1, mins);
                if (ratio >= 0.80 && ratio <= 1.20)
                    previewXp = static_cast<int>(std::round(previewXp * 1.05));
            }
            if (partialXpAwarded > 0) {
                previewXp = std::max(5, previewXp - partialXpAwarded);
            }

            int unbankedPartialXp = 0;
            if (totalTrackedSecs >= 60) {
                const int trackedMins = std::max(1, static_cast<int>(std::round(totalTrackedSecs / 60.0)));
                const int fullTrackedXp = calculateTaskXp(difficulty, trackedMins, completedToday, mods);
                unbankedPartialXp = std::max(0, fullTrackedXp - partialXpAwarded);
            }

            QString trackedLabel;
            if (totalTrackedSecs > 0) {
                if (totalTrackedSecs >= 60)
                    trackedLabel = QString("%1m").arg((totalTrackedSecs + 30) / 60);
                else
                    trackedLabel = QString("%1s").arg(totalTrackedSecs);
            }

            QVariantMap item;
            item["id"] = taskId;
            item["title"] = title;
            item["categoryName"] = categoryName;
            item["difficulty"] = difficulty.toUpper();
            item["estimatedMinutes"] = mins;
            item["deadline"] = deadlineIso;
            item["deadlineLabel"] = formatDeadlineLabel(deadlineIso, today);
            item["trackedSecs"] = totalTrackedSecs;
            item["trackedLabel"] = trackedLabel;
            item["isTiming"] = isTiming;
            item["xpReward"] = previewXp;
            item["skills"] = taskSkills.join(' ');
            item["questId"] = questId;
            item["questTitle"] = questTitle;
            item["source"] = source;
            item["shakhaId"] = shakhaId;
            item["shakhaName"] = shakhaName;
            item["routineId"] = routineId;
            item["directorReason"] = directorReason;
            item["partialXpAwarded"] = partialXpAwarded;
            item["unbankedPartialXp"] = unbankedPartialXp;
            m_tasks.append(item);
        }
    }

    // Phase 3: Compute Daily Capacity Hint
    {
        const int targetPlannedMins = (plannedTodayMins > 0) ? plannedTodayMins : plannedAllMins;
        int typicalDailyMins = 240; // 4.0h default baseline
        QSqlQuery capQ(db);
        capQ.prepare("SELECT COUNT(DISTINCT date(started_at, 'unixepoch')), COALESCE(SUM(MAX(0, ended_at - started_at)), 0) "
                     "FROM dhyana_sessions WHERE ended_at IS NOT NULL AND started_at >= ?");
        capQ.addBindValue(nowSecs - 14LL * 86400LL);
        if (capQ.exec() && capQ.next()) {
            const int focusDays = capQ.value(0).toInt();
            const qint64 totalFocusSecs = capQ.value(1).toLongLong();
            if (focusDays >= 2 && totalFocusSecs >= 1800) {
                typicalDailyMins = std::max(30, static_cast<int>(std::round((totalFocusSecs / 60.0) / focusDays)));
            }
        }
        if (m_todayCheckedIn) {
            double energyScale = 1.0;
            if (m_todayEnergyScore <= 2 || (m_todaySleepScore <= 2 && m_todayEnergyScore <= 3))
                energyScale = 0.70;
            else if (m_todayEnergyScore >= 4 && m_todaySleepScore >= 4)
                energyScale = 1.15;
            typicalDailyMins = std::max(30, static_cast<int>(std::round(typicalDailyMins * energyScale)));
        }
        if (targetPlannedMins > typicalDailyMins) {
            m_capacityHint = m_todayCheckedIn
                ? tr("Capacity: Planned quests total %1h (%2m) — today's energy-adjusted focus is ~%3h (%4m)")
                    .arg(QString::number(targetPlannedMins / 60.0, 'f', 1))
                    .arg(targetPlannedMins)
                    .arg(QString::number(typicalDailyMins / 60.0, 'f', 1))
                    .arg(typicalDailyMins)
                : tr("Capacity: Planned quests total %1h (%2m) — typical daily focus is ~%3h (%4m)")
                    .arg(QString::number(targetPlannedMins / 60.0, 'f', 1))
                    .arg(targetPlannedMins)
                    .arg(QString::number(typicalDailyMins / 60.0, 'f', 1))
                    .arg(typicalDailyMins);
        } else {
            m_capacityHint.clear();
        }
    }

    m_skills.clear();
    if (q.exec("SELECT id, name, level, xp, COALESCE(last_activity, 0) FROM skills ORDER BY xp DESC, name ASC")) {
        while (q.next()) {
            const int sId = q.value(0).toInt();
            const QString sName = q.value(1).toString();
            const int sLevel = q.value(2).toInt();
            const int sXp = q.value(3).toInt();
            const qint64 sLastAct = q.value(4).toLongLong();
            const bool isRusty = (sLastAct > 0 && (nowSecs - sLastAct) >= 30LL * 86400LL);

            QVariantList perksForSkill;
            QStringList perkStrings;
            for (const QVariant &pv : m_skillPerks) {
                const QVariantMap pm = pv.toMap();
                if (pm.value("skill").toString() == sName) {
                    perksForSkill.append(pm);
                    perkStrings.append(QString("Lv.%1: %2%3")
                        .arg(pm.value("atLevel").toInt())
                        .arg(pm.value("reward").toString())
                        .arg(pm.value("unlocked").toBool() ? QStringLiteral(" ✓") : QString()));
                }
            }

            QVariantMap item;
            item["id"] = sId;
            item["name"] = sName;
            item["level"] = sLevel;
            item["xp"] = sXp;
            item["lastActivity"] = sLastAct;
            item["isRusty"] = isRusty;
            item["perks"] = perksForSkill;
            item["perkSummary"] = perkStrings.join(QStringLiteral(" • "));
            m_skills.append(item);
        }
    }

    m_recentSessions.clear();
    if (q.exec("SELECT s.id, COALESCE(s.task_id, -1), COALESCE(t.title, 'Unassigned Dhyana'), s.mode, s.started_at, COALESCE(s.ended_at, 0) "
               "FROM dhyana_sessions s LEFT JOIN tasks t ON s.task_id = t.id "
               "WHERE s.ended_at IS NOT NULL ORDER BY s.id DESC LIMIT 6")) {
        while (q.next()) {
            const int sid = q.value(0).toInt();
            const int sTaskId = q.value(1).toInt();
            const QString sTitle = q.value(2).toString();
            const QString sMode = q.value(3).toString();
            const qint64 sStart = q.value(4).toLongLong();
            const qint64 sEnd = q.value(5).toLongLong();
            const int activeSecs = computeSessionElapsedSecs(sid, sStart, sEnd);
            QVariantMap sItem;
            sItem["id"] = sid;
            sItem["taskId"] = sTaskId;
            sItem["taskTitle"] = sTitle;
            sItem["mode"] = sMode.toUpper();
            sItem["activeSecs"] = activeSecs;
            sItem["activeMinutes"] = std::max(1, (activeSecs + 30) / 60);
            sItem["durationLabel"] = formatDurationClock(activeSecs);
            m_recentSessions.append(sItem);
        }
    }

    // Phase 2: Per-quest time breakdown for Dhyana v2
    m_questTimeBreakdown.clear();
    if (q.exec("SELECT t.id, t.title, c.name, t.status, t.estimated_minutes, "
               "COALESCE(t.tracked_secs, 0), COALESCE(t.effective_secs, 0), COALESCE(t.waste_pct, 0.0), "
               "COALESCE(t.partial_xp_awarded, 0), "
               "(SELECT COUNT(*) FROM dhyana_sessions s WHERE s.task_id = t.id AND s.ended_at IS NOT NULL) AS sess_count "
               "FROM tasks t JOIN categories c ON t.category_id = c.id "
               "WHERE COALESCE(t.tracked_secs, 0) > 0 "
               "   OR EXISTS (SELECT 1 FROM dhyana_sessions s2 WHERE s2.task_id = t.id AND s2.ended_at IS NOT NULL) "
               "ORDER BY COALESCE(t.tracked_secs, 0) DESC, t.id DESC LIMIT 8")) {
        while (q.next()) {
            const int tid = q.value(0).toInt();
            const QString tTitle = q.value(1).toString();
            const QString catName = q.value(2).toString();
            const QString st = q.value(3).toString();
            const int estMins = std::max(1, q.value(4).toInt());
            const int storedTracked = q.value(5).toInt();
            const int storedEff = q.value(6).toInt();
            const double wastePct = q.value(7).toDouble();
            const int partialXp = q.value(8).toInt();
            const int sessCount = q.value(9).toInt();
            const bool isTiming = (m_dhyanaSessionId > 0 && m_dhyanaTaskId == tid);
            const int totalTrackedSecs = storedTracked + (isTiming ? m_dhyanaElapsedSecs : 0);
            const int effSecs = (storedEff > 0) ? storedEff : totalTrackedSecs;

            QVariantMap bItem;
            bItem["taskId"] = tid;
            bItem["title"] = tTitle;
            bItem["categoryName"] = catName;
            bItem["status"] = st;
            bItem["sessionCount"] = sessCount;
            bItem["estimatedMinutes"] = estMins;
            bItem["trackedSecs"] = totalTrackedSecs;
            bItem["trackedMinutes"] = std::max(1, (totalTrackedSecs + 30) / 60);
            bItem["trackedLabel"] = formatDurationClock(totalTrackedSecs);
            bItem["effectiveSecs"] = effSecs;
            bItem["effectiveMinutes"] = std::max(1, (effSecs + 30) / 60);
            bItem["wastePct"] = wastePct;
            bItem["partialXpAwarded"] = partialXp;
            m_questTimeBreakdown.append(bItem);
        }
    }

    refreshQuestArcsAndDirector(attrMap, mods);

    if (m_tasks.isEmpty()) {
        m_selectedIndex = -1;
    } else if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size()) {
        m_selectedIndex = 0;
    }

    emit stateChanged();
    emit selectedIndexChanged();
}

void Backend::refreshPhase3State(const QMap<QString, int> &attrMap, const Modifiers &mods) {
    Q_UNUSED(mods);
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    struct GateSpec {
        const char *fromRank;
        const char *toRank;
        int requiredHours;
        const char *minAttr;
        int minAttrVal;
        const char *title;
        int xpReward;
        const char *unlocksPreview;
    };
    static const GateSpec kGates[] = {
        {"E", "D", 25, "DISCIPLINE", 0, "Trial of Rank D: Shishya", 150,
         "Drishti (2), Shakha (3), Pigment Kajal, 1-page Gate Record"},
        {"D", "C", 75, "FOCUS", 15, "Trial of Rank C: Sadhaka", 300,
         "Dinacharya (3), Drishti (4), Deep Samiksha, Pigment Hari, Kala Pages (L10+)"},
        {"C", "B", 150, "MASTERY", 0, "Trial of Rank B: Nipuna", 500,
         "Weekly Counsel, Drishti (6), Shakha (8), Dinacharya (8), Pigment Diya, Adhyaya Summaries"},
        {"B", "A", 300, "INT", 0, "Trial of Rank A: Acharya", 800,
         "Teach (Adhyaya export), Custom Accent & Surface Editor, Year Page"},
        {"A", "S", 500, "STRENGTH", 0, "Trial of Rank S: Siddha", 1200,
         "Drishti (12), Mouna (Quiet Mode), Pustaka Revealed"},
    };

    for (const GateSpec &g : kGates) {
        QSqlQuery cq(db);
        cq.prepare("SELECT id FROM trials WHERE from_rank = ? AND to_rank = ? LIMIT 1");
        cq.addBindValue(QLatin1String(g.fromRank));
        cq.addBindValue(QLatin1String(g.toRank));
        if (!cq.exec() || !cq.next()) {
            QSqlQuery iq(db);
            iq.prepare("INSERT INTO trials (from_rank, to_rank, min_level, min_attr, min_attr_val, status) "
                       "VALUES (?, ?, ?, ?, ?, 'pending')");
            iq.addBindValue(QLatin1String(g.fromRank));
            iq.addBindValue(QLatin1String(g.toRank));
            iq.addBindValue(g.requiredHours);
            iq.addBindValue(QLatin1String(g.minAttr));
            iq.addBindValue(g.minAttrVal);
            iq.exec();
        }
    }

    // Sync any active trial whose linked quest arc has been completed
    QSqlQuery syncQ(db);
    if (syncQ.exec("SELECT t.id, t.quest_id, q.status, t.to_rank FROM trials t "
                   "JOIN quests q ON t.quest_id = q.id WHERE t.status = 'active'")) {
        while (syncQ.next()) {
            const int tid = syncQ.value(0).toInt();
            const QString qStatus = syncQ.value(2).toString();
            const QString syncedToRank = syncQ.value(3).toString();
            if (qStatus == "completed") {
                QSqlQuery uq(db);
                uq.prepare("UPDATE trials SET status = 'passed', completed_at = CURRENT_TIMESTAMP WHERE id = ?");
                uq.addBindValue(tid);
                uq.exec();
                unlockGateRewards(syncedToRank);
            }
        }
    }

    const QString effRank = effectiveRankForLevel(m_level);
    if (effRank != m_rank) {
        m_rank = effRank;
        QSqlQuery ruq(db);
        ruq.prepare("UPDATE player SET rank = ? WHERE id = 1");
        ruq.addBindValue(m_rank);
        ruq.exec();
    }

    // Gather extra gate prerequisites from quests and skills
    int totalAdhyayas = 0;
    int closedAdhyayas = 0;
    int closedAdhyayas10Plus = 0;
    int kalaL10Plus = 0;
    {
        QSqlQuery aq(db);
        if (aq.exec("SELECT q.status, (SELECT COUNT(*) FROM tasks t WHERE t.quest_id = q.id AND t.status = 'completed') "
                    "FROM quests q")) {
            while (aq.next()) {
                totalAdhyayas++;
                if (aq.value(0).toString() == "completed") {
                    closedAdhyayas++;
                    if (aq.value(1).toInt() >= 10)
                        closedAdhyayas10Plus++;
                }
            }
        }
        QSqlQuery sq(db);
        if (sq.exec("SELECT COUNT(*) FROM skills WHERE level >= 10") && sq.next())
            kalaL10Plus = sq.value(0).toInt();
    }

    // 7-day cooldown between gates
    int cooldownDaysRemaining = 0;
    {
        QSqlQuery cdQ(db);
        if (cdQ.exec("SELECT MAX(completed_at) FROM trials WHERE status = 'passed' AND completed_at IS NOT NULL") && cdQ.next()) {
            const QString lastStr = cdQ.value(0).toString();
            if (!lastStr.isEmpty()) {
                QDateTime lastDt = QDateTime::fromString(lastStr, Qt::ISODate);
                if (!lastDt.isValid())
                    lastDt = QDateTime::fromString(lastStr, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
                if (lastDt.isValid()) {
                    lastDt.setTimeZone(QTimeZone::utc());
                    const qint64 secsElapsed = lastDt.secsTo(QDateTime::currentDateTimeUtc());
                    const qint64 cooldownSecs = 7LL * 86400LL;
                    if (secsElapsed < cooldownSecs) {
                        cooldownDaysRemaining = static_cast<int>((cooldownSecs - secsElapsed + 86399) / 86400);
                    }
                }
            }
        }
    }

    m_rankTrials.clear();
    QSqlQuery tq(db);
    if (tq.exec("SELECT id, from_rank, to_rank, min_level, min_attr, min_attr_val, COALESCE(quest_id, -1), status, COALESCE(completed_at, '') "
                "FROM trials ORDER BY id ASC")) {
        while (tq.next()) {
            const int id = tq.value(0).toInt();
            const QString fromRank = tq.value(1).toString();
            const QString toRank = tq.value(2).toString();
            const int dbMinAttrVal = tq.value(5).toInt();
            const int questId = tq.value(6).toInt();
            const QString dbStatus = tq.value(7).toString();
            const QString completedAt = tq.value(8).toString();

            QString trialTitle = QString("Trial of Rank %1").arg(toRank);
            int xpReward = 150;
            int requiredHours = 25;
            QString minAttr = tq.value(4).toString();
            int minAttrVal = dbMinAttrVal;
            QString unlocksPreview;
            for (const GateSpec &g : kGates) {
                if (fromRank == QLatin1String(g.fromRank) && toRank == QLatin1String(g.toRank)) {
                    trialTitle = QString::fromUtf8(g.title);
                    xpReward = g.xpReward;
                    requiredHours = g.requiredHours;
                    minAttr = QLatin1String(g.minAttr);
                    minAttrVal = g.minAttrVal;
                    unlocksPreview = QString::fromUtf8(g.unlocksPreview);
                    break;
                }
            }

            const int requiredSecs = requiredHours * 3600;
            const int countedSecs = countedGateSecsForRequired(requiredSecs);
            const double countedHours = std::round((countedSecs / 3600.0) * 10.0) / 10.0;
            const double liveHours = std::round((m_gateLiveSecs / 3600.0) * 10.0) / 10.0;
            const double logHoursCounted = std::round((std::min(m_gateLogSecs, requiredSecs / 4) / 3600.0) * 10.0) / 10.0;
            const bool hoursMet = countedSecs >= requiredSecs;

            QVariantList checklist;
            auto addCheck = [&checklist](const QString &label, bool met) {
                QVariantMap c;
                c["label"] = label;
                c["met"] = met;
                checklist.append(c);
            };
            addCheck(tr("%1h / %2h counted Dhyana (max 3h/day, log ≤25%)")
                         .arg(countedHours, 0, 'f', 1)
                         .arg(requiredHours),
                     hoursMet);

            bool extraMet = true;
            QString extraSummary;
            const int attrCurrent = attrMap.value(minAttr, 0);
            if (toRank == "D") {
                const bool hasArc = totalAdhyayas >= 1;
                extraMet = hasArc;
                addCheck(tr("Start at least 1 Adhyaya (%1/1)").arg(std::min(1, totalAdhyayas)), hasArc);
                extraSummary = tr("1 Adhyaya started");
            } else if (toRank == "C") {
                const bool focusMet = attrCurrent >= minAttrVal;
                extraMet = focusMet;
                addCheck(tr("FOCUS %1/%2").arg(attrCurrent).arg(minAttrVal), focusMet);
                extraSummary = tr("FOCUS %1/%2").arg(attrCurrent).arg(minAttrVal);
            } else if (toRank == "B") {
                const bool closedMet = closedAdhyayas >= 1;
                extraMet = closedMet;
                addCheck(tr("Close 1 Adhyaya (%1/1)").arg(std::min(1, closedAdhyayas)), closedMet);
                extraSummary = tr("1 closed Adhyaya (%1/1)").arg(std::min(1, closedAdhyayas));
            } else if (toRank == "A") {
                const bool closed10Met = closedAdhyayas10Plus >= 1;
                extraMet = closed10Met;
                addCheck(tr("Close 1 Adhyaya with 10+ Karya (%1/1)").arg(std::min(1, closedAdhyayas10Plus)), closed10Met);
                extraSummary = tr("1 closed Adhyaya w/ 10+ Karya");
            } else if (toRank == "S") {
                const bool twoClosed = closedAdhyayas >= 2;
                const bool kalaMet = kalaL10Plus >= 1;
                extraMet = twoClosed && kalaMet;
                addCheck(tr("Close 2 Adhyayas (%1/2)").arg(std::min(2, closedAdhyayas)), twoClosed);
                addCheck(tr("Reach Lv.10+ in 1 Kala (%1/1)").arg(std::min(1, kalaL10Plus)), kalaMet);
                extraSummary = tr("2 closed Adhyayas + 1 Kala L10+");
            }

            if (cooldownDaysRemaining > 0 && dbStatus == "pending" && m_rank == fromRank) {
                addCheck(tr("7-day gate cooldown (%1d remaining)").arg(cooldownDaysRemaining), false);
            }

            const bool eligible = (dbStatus == "pending") && (m_rank == fromRank) && hoursMet && extraMet && (cooldownDaysRemaining == 0);

            QString uiStatus = dbStatus;
            if (dbStatus == "pending") {
                uiStatus = eligible ? QStringLiteral("ready") : QStringLiteral("locked");
            }

            QVariantMap tm;
            tm["id"] = id;
            tm["fromRank"] = fromRank;
            tm["toRank"] = toRank;
            tm["title"] = trialTitle;
            tm["xpReward"] = xpReward;
            tm["minLevel"] = requiredHours;
            tm["requiredHours"] = requiredHours;
            tm["countedHours"] = countedHours;
            tm["liveHours"] = liveHours;
            tm["logHoursCounted"] = logHoursCounted;
            tm["cooldownDaysRemaining"] = cooldownDaysRemaining;
            tm["checklist"] = checklist;
            tm["unlocksPreview"] = unlocksPreview;
            tm["minAttr"] = minAttr;
            tm["minAttrVal"] = minAttrVal;
            tm["attrCurrent"] = attrCurrent;
            tm["questId"] = questId;
            tm["status"] = uiStatus;
            tm["eligible"] = eligible;
            tm["completedAt"] = completedAt;
            tm["requirementSummary"] = tr("%1h / %2h • %3")
                .arg(countedHours, 0, 'f', 1)
                .arg(requiredHours)
                .arg(extraSummary);
            m_rankTrials.append(tm);
        }
    }

    // Compute Calibration Accuracy across last 25 completed timed/measured quests
    m_calibrationSampleCount = 0;
    m_calibrationAccuracyPct = 0;
    m_avgFocusedMins = 25;
    QSqlQuery calQ(db);
    if (calQ.exec("SELECT estimated_minutes, effective_secs FROM tasks "
                  "WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs >= 60 "
                  "AND (COALESCE(tracked_secs, 0) >= 60 OR effective_source IN ('manual', 'waste_pct')) "
                  "ORDER BY completed_at DESC, id DESC LIMIT 25")) {
        double sumAcc = 0.0;
        double sumEffMins = 0.0;
        int count = 0;
        while (calQ.next()) {
            const int estMins = std::max(1, calQ.value(0).toInt());
            const double effMins = std::max(1.0, calQ.value(1).toInt() / 60.0);
            const double relErr = std::abs(effMins - estMins) / static_cast<double>(estMins);
            const double acc = std::clamp(1.0 - relErr, 0.0, 1.0) * 100.0;
            sumAcc += acc;
            sumEffMins += effMins;
            ++count;
        }
        m_calibrationSampleCount = count;
        if (count > 0) {
            m_calibrationAccuracyPct = static_cast<int>(std::round(sumAcc / count));
            m_avgFocusedMins = std::max(10, static_cast<int>(std::round(sumEffMins / count)));
        }
    }
    if (m_calibrationSampleCount < 3) {
        m_calibrationSummary = tr("Calibrating (%1/3 timed quests)").arg(m_calibrationSampleCount);
    } else {
        m_calibrationSummary = tr("%1% estimate accuracy (%2 quests • avg ~%3m)")
            .arg(m_calibrationAccuracyPct)
            .arg(m_calibrationSampleCount)
            .arg(m_avgFocusedMins);
    }

    // Auto-unlock eligible Skill Perks when skill.level >= skill_perks.at_level
    QSqlQuery unlockQ(db);
    unlockQ.exec("UPDATE skill_perks SET unlocked_at = CURRENT_TIMESTAMP "
                 "WHERE unlocked_at IS NULL AND EXISTS ("
                 "  SELECT 1 FROM skills s WHERE s.id = skill_perks.skill_id AND s.level >= skill_perks.at_level"
                 ")");

    m_skillPerks.clear();
    QSqlQuery spq(db);
    if (spq.exec("SELECT sp.id, sp.skill_id, s.name, s.level, sp.at_level, sp.reward, COALESCE(sp.unlocked_at, '') "
                 "FROM skill_perks sp JOIN skills s ON sp.skill_id = s.id "
                 "ORDER BY s.name ASC, sp.at_level ASC")) {
        while (spq.next()) {
            const QString unlockedAt = spq.value(6).toString();
            QVariantMap pm;
            pm["id"] = spq.value(0).toInt();
            pm["skillId"] = spq.value(1).toInt();
            pm["skill"] = spq.value(2).toString();
            pm["skillName"] = spq.value(2).toString();
            pm["skillLevel"] = spq.value(3).toInt();
            pm["atLevel"] = spq.value(4).toInt();
            pm["reward"] = spq.value(5).toString();
            pm["unlocked"] = !unlockedAt.isEmpty();
            pm["unlockedAt"] = unlockedAt;
            m_skillPerks.append(pm);
        }
    }

    // Weekly Review & Reflection (ISO Week)
    const QDate today = QDate::currentDate();
    int isoYear = today.year();
    const int isoWeek = today.weekNumber(&isoYear);
    const QString weekKey = QString("%1-W%2").arg(isoYear).arg(isoWeek, 2, 10, QChar('0'));

    int completed7d = 0;
    int effSecs7d = 0;
    double avgWaste7d = 0.0;
    QSqlQuery wq(db);
    if (wq.exec("SELECT COUNT(*), COALESCE(SUM(COALESCE(effective_secs, estimated_minutes * 60)), 0), "
                "COALESCE(AVG(COALESCE(waste_pct, 0.0)), 0.0) "
                "FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') >= date('now', 'localtime', '-6 days')") && wq.next()) {
        completed7d = wq.value(0).toInt();
        effSecs7d = wq.value(1).toInt();
        avgWaste7d = wq.value(2).toDouble();
    }

    int xpGained7d = 0;
    if (wq.exec("SELECT COALESCE(SUM(xp_amount), 0) FROM xp_events "
                "WHERE date(timestamp, 'localtime') >= date('now', 'localtime', '-6 days') AND event_type != 'undo'") && wq.next()) {
        xpGained7d = wq.value(0).toInt();
    }

    const QStringList attrOrder = {"INT", "MASTERY", "VITALITY", "DISCIPLINE", "WISDOM", "CREATIVITY", "FOCUS", "STRENGTH"};
    int maxAttrVal = 1;
    for (const QString &a : attrOrder) {
        maxAttrVal = std::max(maxAttrVal, attrMap.value(a, 0));
    }
    QVariantList attrBars;
    for (const QString &a : attrOrder) {
        const int v = attrMap.value(a, 0);
        const int filled = std::clamp(static_cast<int>(std::round((v * 10.0) / maxAttrVal)), 0, 10);
        const QString bar = QString(filled, QChar(0x2588)) + QString(10 - filled, QChar(0x2591));
        QVariantMap ab;
        ab["name"] = a;
        ab["value"] = v;
        ab["bar"] = bar;
        attrBars.append(ab);
    }

    bool reflectionSubmitted = false;
    QString reflectionText;
    QSqlQuery rq(db);
    rq.prepare("SELECT reflection FROM reviews WHERE week = ? LIMIT 1");
    rq.addBindValue(weekKey);
    if (rq.exec() && rq.next()) {
        reflectionSubmitted = true;
        reflectionText = rq.value(0).toString();
    }

    const int effMins7d = (effSecs7d + 30) / 60;
    m_weeklyReview.clear();
    m_weeklyReview["week"] = weekKey;
    m_weeklyReview["completedQuests"] = completed7d;
    m_weeklyReview["totalEffectiveMinutes"] = effMins7d;
    m_weeklyReview["xpGained7d"] = xpGained7d;
    m_weeklyReview["avgWastePct"] = std::round(avgWaste7d * 10.0) / 10.0;
    m_weeklyReview["focusEfficiencyPct"] = std::clamp(static_cast<int>(std::round(100.0 - avgWaste7d)), 0, 100);
    m_weeklyReview["rhythmDays"] = m_rhythmDays;
    m_weeklyReview["gunaState"] = m_gunaState;
    m_weeklyReview["calibrationAccuracyPct"] = m_calibrationAccuracyPct;
    m_weeklyReview["calibrationSampleCount"] = m_calibrationSampleCount;
    m_weeklyReview["calibrationSummary"] = m_calibrationSummary;
    m_weeklyReview["reflectionSubmitted"] = reflectionSubmitted;
    m_weeklyReview["reflectionText"] = reflectionText;
    m_weeklyReview["attrBars"] = attrBars;
    m_weeklyReview["summaryText"] = tr("%1 • %2 quests (%3m focused) • +%4 XP • Rhythm %5/7 (%6)")
        .arg(weekKey)
        .arg(completed7d)
        .arg(effMins7d)
        .arg(xpGained7d)
        .arg(m_rhythmDays)
        .arg(m_gunaState);

    loadChronicleEntries();
}

bool Backend::addTask(const QString &rawSpec) {
    if (rawSpec.trimmed().isEmpty())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    ParsedTask parsed = parseTaskString(rawSpec);
    int shakhaId = -1;
    // Stage 2: Check @branch tokens against custom Shakhas (preserving built-in school & lore aliases)
    {
        static const QSet<QString> kBuiltInCats{
            "academics", "academic", "hetu",
            "work", "shilpa",
            "health", "chikitsa",
            "personal", "vyavahara",
            "self-growth", "selfgrowth", "growth", "adhyatma"
        };
        const QStringList tokens = rawSpec.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        for (const QString &tok : tokens) {
            if (tok.startsWith('@') && tok.size() > 1) {
                const QString tag = tok.mid(1).toLower();
                if (!kBuiltInCats.contains(tag)) {
                    QSqlQuery skQ(db);
                    skQ.prepare("SELECT id, category_id FROM shakhas WHERE LOWER(name) = ? LIMIT 1");
                    skQ.addBindValue(tag);
                    if (skQ.exec() && skQ.next()) {
                        shakhaId = skQ.value(0).toInt();
                        parsed.categoryId = skQ.value(1).toInt();
                    }
                }
            }
        }
    }
    int priority = 1;
    if (parsed.difficulty == "epic") priority = 4;
    else if (parsed.difficulty == "hard") priority = 3;
    else if (parsed.difficulty == "med") priority = 2;

    const int questId = parsed.questArc.isEmpty() ? -1 : ensureQuestArcByName(parsed.questArc);

    QSqlQuery q(db);
    q.prepare("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes, priority, deadline, quest_id, shakha_id) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(parsed.title);
    q.addBindValue(parsed.categoryId);
    q.addBindValue(parsed.difficulty);
    q.addBindValue(parsed.estimatedMinutes);
    q.addBindValue(priority);
    q.addBindValue(parsed.deadline.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(parsed.deadline));
    q.addBindValue(questId > 0 ? QVariant(questId) : QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(shakhaId > 0 ? QVariant(shakhaId) : QVariant(QMetaType(QMetaType::Int)));
    if (!q.exec()) {
        setErrorMessage(tr("Could not add task: %1").arg(q.lastError().text()));
        return false;
    }

    const int taskId = q.lastInsertId().toInt();
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    for (const QString &skill : parsed.skills) {
        QSqlQuery sq(db);
        sq.prepare("INSERT OR IGNORE INTO skills (name, last_activity) VALUES (?, ?)");
        sq.addBindValue(skill);
        sq.addBindValue(nowSecs);
        sq.exec();

        sq.prepare("SELECT id FROM skills WHERE name = ?");
        sq.addBindValue(skill);
        if (sq.exec() && sq.next()) {
            const int skillId = sq.value(0).toInt();
            QSqlQuery lq(db);
            lq.prepare("INSERT OR IGNORE INTO task_skills (task_id, skill_id) VALUES (?, ?)");
            lq.addBindValue(taskId);
            lq.addBindValue(skillId);
            lq.exec();
        }
    }

    refresh();
    for (int i = 0; i < m_tasks.size(); ++i) {
        if (m_tasks.at(i).toMap().value("id").toInt() == taskId) {
            setSelectedIndex(i);
            break;
        }
    }
    if (!parsed.questArc.isEmpty() && !parsed.deadline.isEmpty()) {
        setStatusMessage(tr("Added quest #%1: %2 [%3 • Due %4]").arg(taskId).arg(parsed.title, parsed.questArc, formatDeadlineLabel(parsed.deadline)));
    } else if (!parsed.questArc.isEmpty()) {
        setStatusMessage(tr("Added quest #%1: %2 (Arc: %3)").arg(taskId).arg(parsed.title, parsed.questArc));
    } else if (!parsed.deadline.isEmpty()) {
        setStatusMessage(tr("Added quest #%1: %2 (Due %3)").arg(taskId).arg(parsed.title).arg(formatDeadlineLabel(parsed.deadline)));
    } else {
        setStatusMessage(tr("Added quest #%1: %2").arg(taskId).arg(parsed.title));
    }
    return true;
}

bool Backend::claimSelectedPartialCredit() {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size())
        return false;
    const int taskId = m_tasks.at(m_selectedIndex).toMap().value("id").toInt();
    return claimPartialCredit(taskId);
}

bool Backend::claimPartialCredit(int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || taskId <= 0)
        return false;

    refreshDhyanaState();
    if (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId) {
        stopSession(taskId);
    }

    QSqlQuery q(db);
    q.prepare("SELECT title, difficulty, status, COALESCE(tracked_secs, 0), COALESCE(partial_xp_awarded, 0) FROM tasks WHERE id = ?");
    q.addBindValue(taskId);
    if (!q.exec() || !q.next())
        return false;

    const QString title = q.value(0).toString();
    const QString difficulty = q.value(1).toString();
    const QString status = q.value(2).toString();
    const int trackedSecs = q.value(3).toInt();
    const int alreadyBanked = q.value(4).toInt();
    if (status == "completed" || trackedSecs < 60) {
        setStatusMessage(tr("Log at least 1m of Dhyana on \"%1\" before banking partial XP").arg(title));
        return false;
    }

    QMap<QString, int> attrMap;
    if (q.exec("SELECT attribute_name, value FROM player_attributes")) {
        while (q.next())
            attrMap.insert(q.value(0).toString(), q.value(1).toInt());
    }
    const Modifiers mods = computeModifiers(attrMap);

    int dailyCompleted = 0;
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = date('now', 'localtime')")) {
        if (q.next())
            dailyCompleted = q.value(0).toInt();
    }

    const int trackedMins = std::max(1, static_cast<int>(std::round(trackedSecs / 60.0)));
    const int fullTrackedXp = calculateTaskXp(difficulty, trackedMins, dailyCompleted, mods);
    const int deltaXp = std::max(0, fullTrackedXp - alreadyBanked);
    if (deltaXp <= 0) {
        setStatusMessage(tr("Partial XP for %1m on \"%2\" is already banked").arg(trackedMins).arg(title));
        return false;
    }

    if (!q.exec("SELECT total_xp, level FROM player WHERE id = 1") || !q.next())
        return false;

    int newXp = q.value(0).toInt() + deltaXp;
    int currentLvl = q.value(1).toInt();
    int xpNeeded = calculateXpRequired(currentLvl);
    while (newXp >= xpNeeded) {
        newXp -= xpNeeded;
        currentLvl += 1;
        xpNeeded = calculateXpRequired(currentLvl);
    }
    const QString newRank = effectiveRankForLevel(currentLvl);

    db.transaction();
    QSqlQuery uq(db);
    uq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
    uq.addBindValue(newXp);
    uq.addBindValue(currentLvl);
    uq.addBindValue(newRank);
    uq.exec();

    QSqlQuery tq(db);
    tq.prepare("UPDATE tasks SET partial_xp_awarded = COALESCE(partial_xp_awarded, 0) + ? WHERE id = ?");
    tq.addBindValue(deltaXp);
    tq.addBindValue(taskId);
    tq.exec();

    QSqlQuery dq(db);
    dq.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'active') ON CONFLICT(day) DO UPDATE SET kind = 'active'");
    dq.addBindValue(QDate::currentDate().toString(Qt::ISODate));
    dq.exec();

    QJsonObject modsObj;
    modsObj["partial_credit"] = true;
    modsObj["tracked_secs"] = trackedSecs;
    modsObj["partial_xp_delta"] = deltaXp;

    QSqlQuery eq(db);
    eq.prepare("INSERT INTO xp_events (task_id, event_type, xp_amount, attribute_gains, modifiers_json) "
               "VALUES (?, 'task_complete', ?, '{}', ?)");
    eq.addBindValue(taskId);
    eq.addBindValue(deltaXp);
    eq.addBindValue(QString::fromUtf8(QJsonDocument(modsObj).toJson(QJsonDocument::Compact)));
    eq.exec();

    db.commit();
    refresh();

    setStatusMessage(tr("Banked +%1 partial XP from %2m on \"%3\"").arg(deltaXp).arg(trackedMins).arg(title));
    return true;
}

bool Backend::logCompletedTask(const QString &rawSpec) {
    if (!addTask(rawSpec))
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    QSqlQuery fq(db);
    if (!fq.exec("SELECT id, title, estimated_minutes FROM tasks ORDER BY id DESC LIMIT 1") || !fq.next())
        return false;

    const int taskId = fq.value(0).toInt();
    const QString title = fq.value(1).toString();
    const int estMins = std::max(1, fq.value(2).toInt());

    QSqlQuery uq(db);
    uq.prepare("UPDATE tasks SET tracked_secs = ? WHERE id = ?");
    uq.addBindValue(estMins * 60);
    uq.addBindValue(taskId);
    uq.exec();

    if (!completeTask(taskId))
        return false;

    setStatusMessage(tr("Logged completed quest #%1: \"%2\" (%3m)").arg(taskId).arg(title).arg(estMins));
    return true;
}

bool Backend::needsFocusPrompt(int taskId) const {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || taskId <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("SELECT estimated_minutes, COALESCE(tracked_secs, 0) FROM tasks WHERE id = ?");
    q.addBindValue(taskId);
    if (!q.exec() || !q.next())
        return false;

    const int estMins = std::max(1, q.value(0).toInt());
    int totalTrackedSecs = q.value(1).toInt();
    if (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId) {
        totalTrackedSecs += computeSessionElapsedSecs(
            m_dhyanaSessionId, m_dhyanaStartedAt, QDateTime::currentSecsSinceEpoch());
    }

    const int thresholdSecs = static_cast<int>(std::round(estMins * 60.0 * 1.5));
    return totalTrackedSecs > thresholdSecs;
}

bool Backend::needsFocusPromptForSelected() const {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size())
        return false;
    const int taskId = m_tasks.at(m_selectedIndex).toMap().value("id").toInt();
    return needsFocusPrompt(taskId);
}

bool Backend::completeSelectedTask() {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size())
        return false;
    const int taskId = m_tasks.at(m_selectedIndex).toMap().value("id").toInt();
    return completeTask(taskId);
}

bool Backend::completeTask(int taskId) {
    return completeTaskWithFocus(taskId, QStringLiteral("tracked"), 0.0);
}

bool Backend::completeTaskWithFocus(int taskId, const QString &sourceMode, double value) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    refreshDhyanaState();
    if (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId) {
        stopSession(taskId);
    }

    QSqlQuery q(db);
    q.prepare("SELECT t.title, t.difficulty, t.estimated_minutes, t.status, c.name, COALESCE(t.deadline, ''), "
              "COALESCE(t.tracked_secs, 0), COALESCE(t.quest_id, -1), COALESCE(t.source, 'user'), "
              "COALESCE(t.director_reason, ''), COALESCE(t.partial_xp_awarded, 0) "
              "FROM tasks t JOIN categories c ON t.category_id = c.id WHERE t.id = ?");
    q.addBindValue(taskId);
    if (!q.exec() || !q.next())
        return false;

    const QString title = q.value(0).toString();
    const QString difficulty = q.value(1).toString();
    const int estimatedMinutes = q.value(2).toInt();
    const QString status = q.value(3).toString();
    const QString categoryName = q.value(4).toString();
    const QString deadlineIso = q.value(5).toString();
    const int trackedSecs = q.value(6).toInt();
    const int questId = q.value(7).toInt();
    const QString taskSource = q.value(8).toString();
    const QString directorReason = q.value(9).toString();
    const int partialXpAwarded = q.value(10).toInt();
    if (status == "completed")
        return false;

    // Compute Effective Time vs Tracked Time
    int effectiveSecs = 0;
    double wastePct = 0.0;
    QString effectiveSource = QStringLiteral("tracked");
    if (sourceMode == "waste_pct") {
        wastePct = std::clamp(value, 0.0, 95.0);
        const int baseSecs = (trackedSecs >= 60) ? trackedSecs : (estimatedMinutes * 60);
        effectiveSecs = std::max(60, static_cast<int>(std::round(baseSecs * (1.0 - wastePct / 100.0))));
        effectiveSource = QStringLiteral("waste_pct");
    } else if (sourceMode == "manual") {
        const int manualMins = std::max(1, static_cast<int>(std::round(value)));
        effectiveSecs = manualMins * 60;
        if (trackedSecs > 0 && effectiveSecs < trackedSecs) {
            wastePct = (1.0 - static_cast<double>(effectiveSecs) / trackedSecs) * 100.0;
        }
        effectiveSource = QStringLiteral("manual");
    } else {
        effectiveSecs = (trackedSecs >= 60) ? trackedSecs : (estimatedMinutes * 60);
        wastePct = 0.0;
        effectiveSource = QStringLiteral("tracked");
    }

    const int rewardMinutes = (trackedSecs >= 60 || sourceMode == "manual" || sourceMode == "waste_pct")
        ? std::max(1, static_cast<int>(std::round(effectiveSecs / 60.0)))
        : estimatedMinutes;

    QMap<QString, int> attrMap;
    if (q.exec("SELECT attribute_name, value FROM player_attributes")) {
        while (q.next())
            attrMap.insert(q.value(0).toString(), q.value(1).toInt());
    }
    const Modifiers mods = computeModifiers(attrMap);

    int dailyCompleted = 0;
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = date('now', 'localtime')")) {
        if (q.next())
            dailyCompleted = q.value(0).toInt();
    }

    int xpGained = calculateTaskXp(difficulty, rewardMinutes, dailyCompleted, mods);
    QJsonObject appliedMods;
    appliedMods["base_with_stats"] = xpGained;
    appliedMods["fatigue_threshold"] = mods.fatigueThreshold;
    appliedMods["daily_index"] = dailyCompleted + 1;
    appliedMods["tracked_secs"] = trackedSecs;
    appliedMods["effective_secs"] = effectiveSecs;
    appliedMods["waste_pct"] = wastePct;
    appliedMods["effective_source"] = effectiveSource;

    // Deadline bonus (early or on-time; never a penalty when late)
    QString bonusTag;
    if (!deadlineIso.isEmpty()) {
        const QDate due = QDate::fromString(deadlineIso.left(10), Qt::ISODate);
        const QDate today = QDate::currentDate();
        if (due.isValid()) {
            const qint64 daysLeft = today.daysTo(due);
            if (daysLeft > 0) {
                xpGained = static_cast<int>(std::round(xpGained * (1.0 + mods.earlyBonusPct / 100.0)));
                appliedMods["deadline_bonus_pct"] = mods.earlyBonusPct;
                bonusTag = tr(" • Early +%1%").arg(mods.earlyBonusPct);
            } else if (daysLeft == 0) {
                xpGained = static_cast<int>(std::round(xpGained * (1.0 + mods.onTimeBonusPct / 100.0)));
                appliedMods["deadline_bonus_pct"] = mods.onTimeBonusPct;
                bonusTag = tr(" • On-Time +%1%").arg(mods.onTimeBonusPct);
            }
        }
    }

    // Comeback bonus if returning from 2+ idle days
    if (m_comebackActive) {
        xpGained = static_cast<int>(std::round(xpGained * mods.comebackMultiplier));
        appliedMods["comeback_multiplier"] = mods.comebackMultiplier;
        bonusTag += tr(" • Comeback ×%1").arg(QString::number(mods.comebackMultiplier, 'f', 2));
    }

    // Novelty bonus if task has a brand-new skill with 0 XP, or Rusty Refresh bonus (+10%) if skill untouched >= 30d
    bool hasNovelSkill = false;
    bool hasRustySkill = false;
    QJsonObject prevSkillLastActivity;
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    QSqlQuery nsq(db);
    nsq.prepare("SELECT s.id, s.xp, COALESCE(s.last_activity, 0) FROM skills s JOIN task_skills ts ON s.id = ts.skill_id WHERE ts.task_id = ?");
    nsq.addBindValue(taskId);
    if (nsq.exec()) {
        while (nsq.next()) {
            const int sid = nsq.value(0).toInt();
            const int sxp = nsq.value(1).toInt();
            const qint64 lastAct = nsq.value(2).toLongLong();
            prevSkillLastActivity.insert(QString::number(sid), lastAct);
            if (sxp == 0) {
                hasNovelSkill = true;
            }
            if (lastAct > 0 && (nowSecs - lastAct) >= 30LL * 86400LL) {
                hasRustySkill = true;
            }
        }
    }
    if (!prevSkillLastActivity.isEmpty()) {
        appliedMods["prev_skill_last_activity"] = prevSkillLastActivity;
    }
    if (hasNovelSkill) {
        xpGained = static_cast<int>(std::round(xpGained * (1.0 + mods.noveltyBonusPct / 100.0)));
        appliedMods["novelty_bonus_pct"] = mods.noveltyBonusPct;
    }
    if (hasRustySkill) {
        xpGained = static_cast<int>(std::round(xpGained * 1.10));
        appliedMods["rusty_skill_bonus_pct"] = 10;
        bonusTag += tr(" • Rusty Refresh +10%");
    }

    // Sattva clarity bonus (+5%) when in balanced flow with at least 1 rest day
    if (m_sattvaBonusActive) {
        xpGained = static_cast<int>(std::round(xpGained * 1.05));
        appliedMods["sattva_bonus_pct"] = 5;
        bonusTag += tr(" • Sattva +5%");
    }

    // Phase 3: Calibration Accuracy bonus (+5%) when estimate is within ±20% of effective time (active once >= 3 calibrated quests)
    int priorCalibratedCount = 0;
    QSqlQuery calCountQ(db);
    if (calCountQ.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs >= 60 "
                       "AND (COALESCE(tracked_secs, 0) >= 60 OR effective_source IN ('manual', 'waste_pct'))") && calCountQ.next()) {
        priorCalibratedCount = calCountQ.value(0).toInt();
    }
    const bool hasTimedMeasurement = (trackedSecs >= 60 || sourceMode == "manual" || sourceMode == "waste_pct");
    if (priorCalibratedCount >= 3 && hasTimedMeasurement && estimatedMinutes > 0) {
        const double ratio = static_cast<double>(rewardMinutes) / std::max(1, estimatedMinutes);
        if (ratio >= 0.80 && ratio <= 1.20) {
            xpGained = static_cast<int>(std::round(xpGained * 1.05));
            appliedMods["calibration_bonus_pct"] = 5;
            bonusTag += tr(" • Calibrated +5%");
        }
    }

    // Deduct any partial XP already banked on this quest so XP is never double-counted
    if (partialXpAwarded > 0) {
        xpGained = std::max(5, xpGained - partialXpAwarded);
        appliedMods["partial_xp_deducted"] = partialXpAwarded;
    }

    const QMap<QString, int> attrGains = calculateAttributeGains(categoryName, difficulty, rewardMinutes);

    if (!q.exec("SELECT total_xp, level FROM player WHERE id = 1") || !q.next())
        return false;

    int newXp = q.value(0).toInt() + xpGained;
    int currentLvl = q.value(1).toInt();
    int xpNeeded = calculateXpRequired(currentLvl);
    bool leveledUp = false;

    while (newXp >= xpNeeded) {
        newXp -= xpNeeded;
        currentLvl += 1;
        leveledUp = true;
        xpNeeded = calculateXpRequired(currentLvl);
    }

    QString newRank = effectiveRankForLevel(currentLvl);

    db.transaction();
    QSqlQuery uq(db);
    uq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
    uq.addBindValue(newXp);
    uq.addBindValue(currentLvl);
    uq.addBindValue(newRank);
    uq.exec();

    for (auto it = attrGains.begin(); it != attrGains.end(); ++it) {
        QSqlQuery aq(db);
        aq.prepare("INSERT INTO player_attributes (attribute_name, value) VALUES (?, ?) "
                   "ON CONFLICT(attribute_name) DO UPDATE SET value = value + ?");
        aq.addBindValue(it.key());
        aq.addBindValue(it.value());
        aq.addBindValue(it.value());
        aq.exec();
    }

    // Award XP to linked skills using MASTERY-scaled skillXpPerLevel and update last_activity
    const int fullSkillXp = xpGained + partialXpAwarded;
    QSqlQuery sq(db);
    sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
    sq.addBindValue(taskId);
    if (sq.exec()) {
        while (sq.next()) {
            const int skillId = sq.value(0).toInt();
            QSqlQuery suq(db);
            suq.prepare("UPDATE skills SET xp = xp + ?, level = 1 + ((xp + ?) / ?), last_activity = ? WHERE id = ?");
            suq.addBindValue(fullSkillXp);
            suq.addBindValue(fullSkillXp);
            suq.addBindValue(mods.skillXpPerLevel);
            suq.addBindValue(nowSecs);
            suq.addBindValue(skillId);
            suq.exec();

            // Check if any skill perks unlocked on this skill level-up
            QSqlQuery pkq(db);
            pkq.prepare("SELECT sp.id, sp.reward, s.name, sp.at_level FROM skill_perks sp "
                        "JOIN skills s ON s.id = sp.skill_id "
                        "WHERE sp.skill_id = ? AND sp.unlocked_at IS NULL AND s.level >= sp.at_level");
            pkq.addBindValue(skillId);
            if (pkq.exec()) {
                while (pkq.next()) {
                    const int perkId = pkq.value(0).toInt();
                    const QString perkReward = pkq.value(1).toString();
                    const QString sName = pkq.value(2).toString();
                    const int atLvl = pkq.value(3).toInt();
                    QSqlQuery upk(db);
                    upk.prepare("UPDATE skill_perks SET unlocked_at = CURRENT_TIMESTAMP WHERE id = ?");
                    upk.addBindValue(perkId);
                    upk.exec();
                    bonusTag += tr(" • Perk Unlocked (#%1 Lv.%2: %3)!").arg(sName).arg(atLvl).arg(perkReward);
                }
            }
        }
    }

    QSqlQuery tq(db);
    tq.prepare("UPDATE tasks SET status = 'completed', completed_at = CURRENT_TIMESTAMP, "
               "effective_secs = ?, waste_pct = ?, effective_source = ? WHERE id = ?");
    tq.addBindValue(effectiveSecs);
    tq.addBindValue(wastePct);
    tq.addBindValue(effectiveSource);
    tq.addBindValue(taskId);
    tq.exec();

    QSqlQuery dq(db);
    dq.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'active') "
               "ON CONFLICT(day) DO UPDATE SET kind = 'active'");
    dq.addBindValue(QDate::currentDate().toString(Qt::ISODate));
    dq.exec();

    QJsonObject gainsObj;
    for (auto it = attrGains.begin(); it != attrGains.end(); ++it) {
        gainsObj.insert(it.key(), it.value());
    }
    QSqlQuery eq(db);
    eq.prepare("INSERT INTO xp_events (task_id, quest_id, event_type, xp_amount, attribute_gains, modifiers_json) "
               "VALUES (?, ?, 'task_complete', ?, ?, ?)");
    eq.addBindValue(taskId);
    eq.addBindValue(questId > 0 ? QVariant(questId) : QVariant(QMetaType(QMetaType::Int)));
    eq.addBindValue(xpGained);
    eq.addBindValue(QString::fromUtf8(QJsonDocument(gainsObj).toJson(QJsonDocument::Compact)));
    eq.addBindValue(QString::fromUtf8(QJsonDocument(appliedMods).toJson(QJsonDocument::Compact)));
    eq.exec();

    // If this task came from the System Director, record completion in director_log
    if (taskSource == "director") {
        QSqlQuery dlq(db);
        dlq.prepare("INSERT INTO director_log (offered_at, reason, task_id, title, outcome) VALUES (?, ?, ?, ?, 'completed')");
        dlq.addBindValue(QDateTime::currentSecsSinceEpoch());
        dlq.addBindValue(directorReason.isEmpty() ? QStringLiteral("director") : directorReason);
        dlq.addBindValue(taskId);
        dlq.addBindValue(title);
        dlq.exec();
    }

    // If this task belongs to an active Main Quest arc and all tasks in that arc are now completed, complete the arc!
    if (questId > 0) {
        QSqlQuery arcQ(db);
        arcQ.prepare("SELECT title, xp_reward, status FROM quests WHERE id = ?");
        arcQ.addBindValue(questId);
        if (arcQ.exec() && arcQ.next() && arcQ.value(2).toString() == "active") {
            const QString arcTitle = arcQ.value(0).toString();
            const int arcReward = std::max(0, arcQ.value(1).toInt());

            QSqlQuery remQ(db);
            remQ.prepare("SELECT COUNT(*) FROM tasks WHERE quest_id = ? AND status = 'active'");
            remQ.addBindValue(questId);
            const int activeRemaining = (remQ.exec() && remQ.next()) ? remQ.value(0).toInt() : 1;

            if (activeRemaining == 0) {
                QSqlQuery compArc(db);
                compArc.prepare("UPDATE quests SET status = 'completed', completed_at = CURRENT_TIMESTAMP WHERE id = ?");
                compArc.addBindValue(questId);
                compArc.exec();

                // Phase 3: Check if this completed arc is linked to an active Rank-Up Gate Trial
                int passedTrialId = -1;
                QString trialToRank;
                QSqlQuery trQ(db);
                trQ.prepare("SELECT id, to_rank FROM trials WHERE quest_id = ? AND status != 'passed' LIMIT 1");
                trQ.addBindValue(questId);
                if (trQ.exec() && trQ.next()) {
                    passedTrialId = trQ.value(0).toInt();
                    trialToRank = trQ.value(1).toString();
                    QSqlQuery passQ(db);
                    passQ.prepare("UPDATE trials SET status = 'passed', completed_at = CURRENT_TIMESTAMP WHERE id = ?");
                    passQ.addBindValue(passedTrialId);
                    passQ.exec();
                    unlockGateRewards(trialToRank);
                }

                if (arcReward > 0 || passedTrialId > 0) {
                    newXp += arcReward;
                    while (newXp >= xpNeeded) {
                        newXp -= xpNeeded;
                        currentLvl += 1;
                        leveledUp = true;
                        xpNeeded = calculateXpRequired(currentLvl);
                    }
                    newRank = effectiveRankForLevel(currentLvl);

                    QSqlQuery puq(db);
                    puq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
                    puq.addBindValue(newXp);
                    puq.addBindValue(currentLvl);
                    puq.addBindValue(newRank);
                    puq.exec();

                    QJsonObject arcModsObj;
                    arcModsObj["arc_complete"] = true;
                    if (passedTrialId > 0) {
                        arcModsObj["trial_passed_id"] = passedTrialId;
                        arcModsObj["trial_to_rank"] = trialToRank;
                    }

                    QSqlQuery qeq(db);
                    qeq.prepare("INSERT INTO xp_events (quest_id, event_type, xp_amount, attribute_gains, modifiers_json) "
                                "VALUES (?, 'quest_complete', ?, '{}', ?)");
                    qeq.addBindValue(questId);
                    qeq.addBindValue(arcReward);
                    qeq.addBindValue(QString::fromUtf8(QJsonDocument(arcModsObj).toJson(QJsonDocument::Compact)));
                    qeq.exec();
                }
                if (passedTrialId > 0) {
                    bonusTag += tr(" • RANK TRIAL PASSED (Rank %1 Unlocked, +%2 XP)!").arg(trialToRank).arg(arcReward);
                } else {
                    bonusTag += tr(" • Arc \"%1\" Complete (+%2 XP)!").arg(arcTitle).arg(arcReward);
                }
            }
        }
    }

    db.commit();
    refresh();

    // Record at most one quiet Itihasa chronicle line for today's most notable event
    bool rankedUp = false;
    {
        QVariantMap ctx;
        ctx["title"] = title;
        ctx["xp"] = xpGained;
        if (bonusTag.contains(QStringLiteral("RANK TRIAL PASSED"))) {
            rankedUp = true;
            ctx["force"] = true;
            recordChronicleEvent(QStringLiteral("dvara_opened"), ctx);
            QString pigmentId;
            if (m_rank == "D") pigmentId = QStringLiteral("kajal");
            else if (m_rank == "C") pigmentId = QStringLiteral("hari");
            else if (m_rank == "B") pigmentId = QStringLiteral("diya");
            emit gateCeremonyTriggered(m_rank, pigmentId);
        } else if (questId > 0 && bonusTag.contains(QStringLiteral("Arc \""))) {
            QSqlQuery aq(db);
            aq.prepare("SELECT title, (SELECT COUNT(*) FROM tasks WHERE quest_id = ? AND status = 'completed'), "
                       "(SELECT COALESCE(SUM(tracked_secs), 0) FROM tasks WHERE quest_id = ?) FROM quests WHERE id = ?");
            aq.addBindValue(questId);
            aq.addBindValue(questId);
            aq.addBindValue(questId);
            if (aq.exec() && aq.next()) {
                ctx["arc"] = aq.value(0).toString();
                ctx["arc_quests"] = aq.value(1).toInt();
                ctx["arc_hours"] = QString::number(std::max(1, (aq.value(2).toInt() + 1800) / 3600));
            }
            recordChronicleEvent(QStringLiteral("arc_closed"), ctx);
        } else if (m_comebackActive) {
            ctx["gap_days"] = 3;
            recordChronicleEvent(QStringLiteral("comeback"), ctx);
        } else if (m_rhythmDays >= 7) {
            recordChronicleEvent(QStringLiteral("laya_milestone"), ctx);
        } else {
            recordChronicleEvent(QStringLiteral("quest_completed"), ctx);
        }
    }

    if (trackedSecs > 0) {
        bonusTag += tr(" • %1m eff").arg(rewardMinutes);
    }

    emit questCompletedMoment(xpGained, rankedUp);
    if (m_completionSoundEnabled && qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        static QMediaPlayer *s_pluckPlayer = nullptr;
        static QAudioOutput *s_pluckOut = nullptr;
        if (!s_pluckPlayer) {
            s_pluckPlayer = new QMediaPlayer(QCoreApplication::instance());
            s_pluckOut = new QAudioOutput(QCoreApplication::instance());
            s_pluckOut->setVolume(0.35);
            s_pluckPlayer->setAudioOutput(s_pluckOut);
            s_pluckPlayer->setSource(QUrl(QStringLiteral("qrc:/audio/tanpura_pluck.wav")));
        }
        s_pluckPlayer->setPosition(0);
        s_pluckPlayer->play();
    }

    if (rankedUp) {
        sendDesktopNotification(
            tr("Rank Up! Rank %1").arg(newRank),
            tr("Reached Level %1 (Rank %2) • +%3 XP").arg(currentLvl).arg(newRank).arg(xpGained));
    } else if (leveledUp) {
        sendDesktopNotification(
            tr("Level Up! Level %1").arg(currentLvl),
            tr("Reached Level %1 (Rank %2) • +%3 XP").arg(currentLvl).arg(newRank).arg(xpGained),
            QStringLiteral("low"));
    }

    if (leveledUp) {
        setStatusMessage(tr("LEVEL UP! Reached Level %1 (Rank %2) • +%3 XP%4").arg(currentLvl).arg(newRank).arg(xpGained).arg(bonusTag));
    } else {
        setStatusMessage(tr("Completed \"%1\" • +%2 XP%3").arg(title).arg(xpGained).arg(bonusTag));
    }
    return true;
}

bool Backend::toggleRestDay() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const QString todayIso = QDate::currentDate().toString(Qt::ISODate);
    QSqlQuery q(db);

    if (m_todayIsRest) {
        q.prepare("DELETE FROM day_state WHERE day = ? AND kind = 'rest'");
        q.addBindValue(todayIso);
        q.exec();
        refresh();
        setStatusMessage(tr("Rest day cleared for today (Rhythm %1/7)").arg(m_rhythmDays));
    } else {
        q.prepare("INSERT INTO day_state (day, kind, note) VALUES (?, 'rest', 'Declared rest day') "
                  "ON CONFLICT(day) DO UPDATE SET kind = 'rest'");
        q.addBindValue(todayIso);
        q.exec();
        refresh();
        recordChronicleEvent(QStringLiteral("khali_kept"), {});
        setStatusMessage(tr("Rest day declared — Rhythm preserved (%1/7 days)").arg(m_rhythmDays));
    }
    return true;
}

bool Backend::deleteSelectedTask() {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size())
        return false;
    const int taskId = m_tasks.at(m_selectedIndex).toMap().value("id").toInt();
    return deleteTask(taskId);
}

bool Backend::deleteTask(int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    refreshDhyanaState();
    if (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId) {
        QSqlQuery delSession(db);
        delSession.prepare("DELETE FROM dhyana_sessions WHERE id = ?");
        delSession.addBindValue(m_dhyanaSessionId);
        delSession.exec();
    }

    QSqlQuery q(db);
    q.prepare("DELETE FROM tasks WHERE id = ?");
    q.addBindValue(taskId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    setStatusMessage(tr("Deleted quest #%1").arg(taskId));
    return true;
}

bool Backend::undoLastEvent() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    if (!q.exec("SELECT id, task_id, quest_id, event_type, xp_amount, attribute_gains, COALESCE(modifiers_json, '{}') "
                "FROM xp_events ORDER BY id DESC LIMIT 1") || !q.next()) {
        setStatusMessage(tr("Nothing to undo"));
        return false;
    }

    const int eventId = q.value(0).toInt();
    const QVariant taskIdVar = q.value(1);
    const QVariant questIdVar = q.value(2);
    const QString eventType = q.value(3).toString();
    const int xpAmount = q.value(4).toInt();
    const QJsonObject gainsObj = QJsonDocument::fromJson(q.value(5).toString().toUtf8()).object();
    const QJsonObject modsObj = QJsonDocument::fromJson(q.value(6).toString().toUtf8()).object();

    if (eventType == "undo") {
        setStatusMessage(tr("Nothing to undo"));
        return false;
    }

    if (!q.exec("SELECT total_xp, level FROM player WHERE id = 1") || !q.next())
        return false;

    int currentXp = q.value(0).toInt() - xpAmount;
    int currentLvl = q.value(1).toInt();

    while (currentXp < 0 && currentLvl > 1) {
        currentLvl -= 1;
        currentXp += calculateXpRequired(currentLvl);
    }
    currentXp = std::max(0, currentXp);

    db.transaction();
    for (auto it = gainsObj.begin(); it != gainsObj.end(); ++it) {
        QSqlQuery aq(db);
        aq.prepare("UPDATE player_attributes SET value = MAX(0, value - ?) WHERE attribute_name = ?");
        aq.addBindValue(it.value().toInt());
        aq.addBindValue(it.key());
        aq.exec();
    }

    QMap<QString, int> updatedAttrs;
    if (q.exec("SELECT attribute_name, value FROM player_attributes")) {
        while (q.next())
            updatedAttrs.insert(q.value(0).toString(), q.value(1).toInt());
    }
    const Modifiers mods = computeModifiers(updatedAttrs);

    QString undoneTaskDate = QDate::currentDate().toString(Qt::ISODate);
    if (modsObj.value("weekly_review").toBool(false)) {
        const QString wk = modsObj.value("week").toString();
        if (!wk.isEmpty()) {
            QSqlQuery delRev(db);
            delRev.prepare("DELETE FROM reviews WHERE week = ?");
            delRev.addBindValue(wk);
            delRev.exec();
        }
    } else if (eventType == "quest_complete" && !questIdVar.isNull()) {
        QSqlQuery qq(db);
        qq.prepare("UPDATE quests SET status = 'active', completed_at = NULL WHERE id = ?");
        qq.addBindValue(questIdVar.toInt());
        qq.exec();
        if (modsObj.contains("trial_passed_id")) {
            QSqlQuery trRevert(db);
            trRevert.prepare("UPDATE trials SET status = 'active', completed_at = NULL WHERE id = ?");
            trRevert.addBindValue(modsObj.value("trial_passed_id").toInt());
            trRevert.exec();
            const QString revertedToRank = modsObj.value("trial_to_rank").toString();
            static const QMap<QString, QStringList> kGateUnlockKeys{
                {"D", {"drishti.2", "shakha.3", "pigment.kajal", "record.gate"}},
                {"C", {"dinacharya.3", "drishti.4", "samiksha.deep", "pigment.hari", "record.kala"}},
                {"B", {"counsel.weekly", "drishti.6", "shakha.8", "dinacharya.8", "pigment.diya", "record.adhyaya"}},
                {"A", {"teach.export", "surface.editor", "record.year"}},
                {"S", {"drishti.12", "mouna", "pustaka"}},
            };
            for (const QString &uk : kGateUnlockKeys.value(revertedToRank)) {
                QSqlQuery delUnlock(db);
                delUnlock.prepare("DELETE FROM unlocks WHERE key = ? AND source = 'gate'");
                delUnlock.addBindValue(uk);
                delUnlock.exec();
            }
            loadUnlocks();
        }
    } else if (!taskIdVar.isNull()) {
        const int taskId = taskIdVar.toInt();
        if (modsObj.value("partial_credit").toBool(false)) {
            QSqlQuery pq(db);
            pq.prepare("UPDATE tasks SET partial_xp_awarded = MAX(0, COALESCE(partial_xp_awarded, 0) - ?) WHERE id = ?");
            pq.addBindValue(xpAmount);
            pq.addBindValue(taskId);
            pq.exec();
        } else {
            QSqlQuery dtq(db);
            dtq.prepare("SELECT date(completed_at, 'localtime'), COALESCE(quest_id, -1), COALESCE(partial_xp_awarded, 0) FROM tasks WHERE id = ?");
            dtq.addBindValue(taskId);
            int taskQuestId = -1;
            int priorPartial = 0;
            if (dtq.exec() && dtq.next()) {
                if (!dtq.value(0).toString().isEmpty())
                    undoneTaskDate = dtq.value(0).toString();
                taskQuestId = dtq.value(1).toInt();
                priorPartial = dtq.value(2).toInt();
            }

            QSqlQuery tq(db);
            tq.prepare("UPDATE tasks SET status = 'active', completed_at = NULL, "
                       "effective_secs = NULL, waste_pct = NULL, effective_source = NULL WHERE id = ?");
            tq.addBindValue(taskId);
            tq.exec();

            if (taskQuestId > 0) {
                QSqlQuery rq(db);
                rq.prepare("UPDATE quests SET status = 'active', completed_at = NULL WHERE id = ?");
                rq.addBindValue(taskQuestId);
                rq.exec();

                QSqlQuery trRevert(db);
                trRevert.prepare("UPDATE trials SET status = 'active', completed_at = NULL WHERE quest_id = ? AND status = 'passed'");
                trRevert.addBindValue(taskQuestId);
                trRevert.exec();
            }

            const QJsonObject prevLastActObj = modsObj.value("prev_skill_last_activity").toObject();
            const int skillRevert = xpAmount + priorPartial;
            QSqlQuery sq(db);
            sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
            sq.addBindValue(taskId);
            if (sq.exec()) {
                while (sq.next()) {
                    const int skillId = sq.value(0).toInt();
                    const QString sidKey = QString::number(skillId);
                    if (prevLastActObj.contains(sidKey)) {
                        const qint64 prevAct = prevLastActObj.value(sidKey).toVariant().toLongLong();
                        QSqlQuery suq(db);
                        suq.prepare("UPDATE skills SET xp = MAX(0, xp - ?), level = 1 + (MAX(0, xp - ?) / ?), last_activity = ? WHERE id = ?");
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(mods.skillXpPerLevel);
                        suq.addBindValue(prevAct > 0 ? QVariant(prevAct) : QVariant(QMetaType(QMetaType::LongLong)));
                        suq.addBindValue(skillId);
                        suq.exec();
                    } else {
                        QSqlQuery suq(db);
                        suq.prepare("UPDATE skills SET xp = MAX(0, xp - ?), level = 1 + (MAX(0, xp - ?) / ?) WHERE id = ?");
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(mods.skillXpPerLevel);
                        suq.addBindValue(skillId);
                        suq.exec();
                    }
                    // Revert any skill perks that are now above the skill's reverted level
                    QSqlQuery rpk(db);
                    rpk.prepare("UPDATE skill_perks SET unlocked_at = NULL WHERE skill_id = ? AND at_level > (SELECT level FROM skills WHERE id = ?)");
                    rpk.addBindValue(skillId);
                    rpk.addBindValue(skillId);
                    rpk.exec();
                }
            }
        }
    }

    const QString newRank = effectiveRankForLevel(currentLvl);
    QSqlQuery uq(db);
    uq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
    uq.addBindValue(currentXp);
    uq.addBindValue(currentLvl);
    uq.addBindValue(newRank);
    uq.exec();

    QSqlQuery dq(db);
    dq.prepare("DELETE FROM xp_events WHERE id = ?");
    dq.addBindValue(eventId);
    dq.exec();

    // If no completed tasks remain on undoneTaskDate, remove that date's 'active' day_state entry
    QSqlQuery cq(db);
    cq.prepare("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = ?");
    cq.addBindValue(undoneTaskDate);
    if (cq.exec() && cq.next()) {
        if (cq.value(0).toInt() == 0) {
            QSqlQuery rdq(db);
            rdq.prepare("DELETE FROM day_state WHERE day = ? AND kind = 'active'");
            rdq.addBindValue(undoneTaskDate);
            rdq.exec();
        }
    }

    db.commit();
    refresh();

    setStatusMessage(tr("Undid event #%1 (-%2 XP)").arg(eventId).arg(xpAmount));
    return true;
}
