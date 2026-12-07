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

QString Backend::formatDurationClock(int totalSecs) {
    const int clamped = std::max(0, totalSecs);
    const int hours = clamped / 3600;
    const int mins = (clamped % 3600) / 60;
    const int secs = clamped % 60;
    if (hours > 0) {
        return QString("%1:%2:%3")
            .arg(hours, 2, 10, QChar('0'))
            .arg(mins, 2, 10, QChar('0'))
            .arg(secs, 2, 10, QChar('0'));
    }
    return QString("%1:%2")
        .arg(mins, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'));
}

QString Backend::dhyanaFormattedTime() const {
    if (m_dhyanaSessionId <= 0)
        return QStringLiteral("00:00");
    if (m_dhyanaMode == "timed" && m_dhyanaTargetSecs > 0) {
        if (m_dhyanaElapsedSecs <= m_dhyanaTargetSecs) {
            return formatDurationClock(m_dhyanaTargetSecs - m_dhyanaElapsedSecs);
        }
        return QStringLiteral("+") + formatDurationClock(m_dhyanaElapsedSecs - m_dhyanaTargetSecs);
    }
    return formatDurationClock(m_dhyanaElapsedSecs);
}

int Backend::computeSessionElapsedSecs(int sessionId, qint64 startedAt, qint64 endedAtOrNow) const {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || sessionId <= 0)
        return 0;

    const qint64 span = std::max<qint64>(0, endedAtOrNow - startedAt);
    qint64 pausedTotal = 0;

    QSqlQuery q(db);
    q.prepare("SELECT paused_at, COALESCE(resumed_at, ?) FROM dhyana_pauses WHERE session_id = ?");
    q.addBindValue(endedAtOrNow);
    q.addBindValue(sessionId);
    if (q.exec()) {
        while (q.next()) {
            const qint64 pStart = q.value(0).toLongLong();
            const qint64 pEnd = q.value(1).toLongLong();
            if (pEnd > pStart)
                pausedTotal += (pEnd - pStart);
        }
    }
    return static_cast<int>(std::max<qint64>(0, span - pausedTotal));
}

void Backend::refreshDhyanaState() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    QSqlQuery q(db);
    if (q.exec("SELECT s.id, COALESCE(s.task_id, -1), COALESCE(t.title, ''), s.mode, COALESCE(s.target_secs, 0), s.started_at "
               "FROM dhyana_sessions s LEFT JOIN tasks t ON s.task_id = t.id "
               "WHERE s.ended_at IS NULL ORDER BY s.id DESC LIMIT 1") && q.next()) {
        m_dhyanaSessionId = q.value(0).toInt();
        m_dhyanaTaskId = q.value(1).toInt();
        m_dhyanaTaskTitle = q.value(2).toString();
        if (m_dhyanaTaskTitle.isEmpty())
            m_dhyanaTaskTitle = tr("Unassigned Dhyana");
        m_dhyanaMode = q.value(3).toString();
        m_dhyanaTargetSecs = q.value(4).toInt();
        m_dhyanaStartedAt = q.value(5).toLongLong();

        QSqlQuery pq(db);
        pq.prepare("SELECT id FROM dhyana_pauses WHERE session_id = ? AND resumed_at IS NULL LIMIT 1");
        pq.addBindValue(m_dhyanaSessionId);
        m_dhyanaPaused = (pq.exec() && pq.next());

        m_dhyanaElapsedSecs = computeSessionElapsedSecs(
            m_dhyanaSessionId, m_dhyanaStartedAt, QDateTime::currentSecsSinceEpoch());

        if (m_dhyanaPaused) {
            if (m_dhyanaTick.isActive())
                m_dhyanaTick.stop();
        } else {
            if (!m_dhyanaTick.isActive())
                m_dhyanaTick.start();
            if (m_dhyanaMode == "timed" && m_dhyanaTargetSecs > 0
                && m_dhyanaElapsedSecs >= m_dhyanaTargetSecs
                && m_notifiedDhyanaSessionId != m_dhyanaSessionId) {
                m_notifiedDhyanaSessionId = m_dhyanaSessionId;
                sendDesktopNotification(
                    tr("Dhyana Block Complete"),
                    tr("%1 reached %2 — wrap up or continue in overtime.")
                        .arg(m_dhyanaTaskTitle, formatDurationClock(m_dhyanaTargetSecs)));
            }
        }
    } else {
        m_dhyanaSessionId = -1;
        m_notifiedDhyanaSessionId = -1;
        m_dhyanaTaskId = -1;
        m_dhyanaTaskTitle.clear();
        m_dhyanaMode = "endless";
        m_dhyanaTargetSecs = 0;
        m_dhyanaStartedAt = 0;
        m_dhyanaPaused = false;
        m_dhyanaElapsedSecs = 0;
        if (m_dhyanaTick.isActive())
            m_dhyanaTick.stop();
    }
    emit dhyanaChanged();
}

void Backend::refreshQuestArcsAndDirector(const QMap<QString, int> &attrMap, const Modifiers &mods) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    m_questArcs.clear();
    QSqlQuery qq(db);
    if (qq.exec("SELECT id, title, quest_type, xp_reward, COALESCE(source, 'user'), COALESCE(focus_attribute, ''), COALESCE(expires_at, 0) "
                "FROM quests WHERE status = 'active' AND (dismissed_at IS NULL OR dismissed_at = 0) "
                "ORDER BY CASE quest_type WHEN 'main' THEN 0 WHEN 'daily' THEN 1 ELSE 2 END ASC, id DESC")) {
        while (qq.next()) {
            const int qid = qq.value(0).toInt();
            const QString qTitle = qq.value(1).toString();
            const QString qType = qq.value(2).toString();
            const int qReward = qq.value(3).toInt();
            const QString qSource = qq.value(4).toString();
            const QString qAttr = qq.value(5).toString();
            const qint64 qExpiresAt = qq.value(6).toLongLong();

            int totalTasks = 0;
            int completedTasks = 0;
            int activeTasks = 0;
            int totalEstMins = 0;
            int remainingMins = 0;

            QSqlQuery tq(db);
            tq.prepare("SELECT status, category_id, difficulty, estimated_minutes, COALESCE(tracked_secs, 0), COALESCE(effective_secs, 0) "
                       "FROM tasks WHERE quest_id = ? ORDER BY id ASC");
            tq.addBindValue(qid);
            if (tq.exec()) {
                while (tq.next()) {
                    ++totalTasks;
                    const QString st = tq.value(0).toString();
                    const int catId = tq.value(1).toInt();
                    const QString diff = tq.value(2).toString();
                    const int estMins = std::max(1, tq.value(3).toInt());
                    const int trackedSecs = tq.value(4).toInt();
                    const int effSecs = tq.value(5).toInt();

                    const int sugMins = suggestedMinutesFor(catId, diff);
                    const int linkedEst = (sugMins > 0) ? sugMins : estMins;
                    if (st == "completed") {
                        ++completedTasks;
                        const int actualMins = (effSecs >= 60)
                            ? std::max(1, (effSecs + 30) / 60)
                            : linkedEst;
                        totalEstMins += actualMins;
                    } else {
                        ++activeTasks;
                        totalEstMins += linkedEst;
                        const int alreadyMins = trackedSecs / 60;
                        remainingMins += std::max(1, linkedEst - alreadyMins);
                    }
                }
            }

            const int progressPct = (totalTasks > 0) ? ((completedTasks * 100) / totalTasks) : 0;
            QVariantMap arc;
            arc["id"] = qid;
            arc["title"] = qTitle;
            arc["questType"] = qType.toUpper();
            arc["xpReward"] = qReward;
            arc["source"] = qSource;
            arc["focusAttribute"] = qAttr;
            arc["expiresAt"] = qExpiresAt;
            arc["isExpiring"] = (qExpiresAt > 0);
            arc["totalTasks"] = totalTasks;
            arc["completedTasks"] = completedTasks;
            arc["activeTasks"] = activeTasks;
            arc["progressPct"] = progressPct;
            arc["totalEstimatedMinutes"] = totalEstMins;
            arc["remainingMinutes"] = remainingMins;
            m_questArcs.append(arc);
        }
    }

    // Build deterministic System Director offers
    m_directorOffers.clear();
    const QDate today = QDate::currentDate();
    const qint64 startOfTodaySecs = QDateTime(today, QTime(0, 0)).toSecsSinceEpoch();

    QSet<QString> handledToday;
    QSqlQuery lq(db);
    lq.prepare("SELECT reason, COALESCE(title, '') FROM director_log "
               "WHERE outcome IN ('accepted', 'dismissed') AND offered_at >= ?");
    lq.addBindValue(startOfTodaySecs);
    if (lq.exec()) {
        while (lq.next()) {
            handledToday.insert(lq.value(0).toString() + ":" + lq.value(1).toString().toLower());
        }
    }

    QSet<QString> activeTitlesLower;
    for (const QVariant &tv : m_tasks) {
        activeTitlesLower.insert(tv.toMap().value("title").toString().toLower());
    }

    auto maybeAddOffer = [&](const QString &reason, const QString &reasonLabel, const QString &title,
                             const QString &spec, const QString &focusAttr, const QString &difficulty, int mins) {
        if (m_directorOffers.size() >= 3)
            return;
        const QString key = reason + ":" + title.toLower();
        if (handledToday.contains(key) || activeTitlesLower.contains(title.toLower()))
            return;
        QVariantMap offer;
        offer["reason"] = reason;
        offer["reasonLabel"] = reasonLabel;
        offer["title"] = title;
        offer["spec"] = spec;
        offer["focusAttribute"] = focusAttr;
        offer["difficulty"] = difficulty;
        offer["estimatedMinutes"] = mins;
        m_directorOffers.append(offer);
    };

    // Phase 3: Adaptive offer sizing based on Calibration Accuracy & Average Session Duration
    QString adaptiveDiffToken = QStringLiteral("!med");
    QString adaptiveDiffLabel = QStringLiteral("MED");
    int adaptiveAttrMins = 20;
    int adaptiveSkillMins = 25;
    if (m_calibrationSampleCount >= 3) {
        if (m_calibrationAccuracyPct < 60 || m_avgFocusedMins <= 18) {
            adaptiveDiffToken = QStringLiteral("!easy");
            adaptiveDiffLabel = QStringLiteral("EASY");
            adaptiveAttrMins = 15;
            adaptiveSkillMins = 15;
        } else if (m_calibrationAccuracyPct >= 80 && m_avgFocusedMins >= 35) {
            adaptiveDiffToken = QStringLiteral("!hard");
            adaptiveDiffLabel = QStringLiteral("HARD");
            adaptiveAttrMins = 35;
            adaptiveSkillMins = 40;
        }
    }

    // 1. Comeback / Tamas activation offer or Rajas recovery offer
    if (m_comebackActive || m_gunaState == "Tamas") {
        const QString reason = m_comebackActive ? QStringLiteral("comeback") : QStringLiteral("activation");
        const QString label = m_comebackActive
            ? tr("Comeback momentum (×%1 XP on first 3 quests)").arg(QString::number(mods.comebackMultiplier, 'f', 2))
            : tr("Tamas inertia breaker (15m activation)");
        const QString title = QStringLiteral("Momentum Spark: 15m focused warmup");
        const QString spec = QStringLiteral("Momentum Spark: 15m focused warmup @personal !easy ~15m ^today");
        maybeAddOffer(reason, label, title, spec, QStringLiteral("DISCIPLINE"), QStringLiteral("EASY"), 15);
    } else if (m_gunaState == "Rajas") {
        const QString recTitle = QStringLiteral("Mindful decompression & system review");
        const QString recSpec = QStringLiteral("Mindful decompression & system review @self-growth !easy ~15m ^today");
        maybeAddOffer(
            QStringLiteral("recovery"),
            tr("Rajas overdrive detected — prevent burnout"),
            recTitle,
            recSpec,
            QStringLiteral("WISDOM"),
            QStringLiteral("EASY"),
            15);
    }

    // 2. Attribute balance nudge (lowest attribute in attrMap)
    const QStringList attrOrder = {"INT", "MASTERY", "VITALITY", "DISCIPLINE", "WISDOM", "CREATIVITY", "FOCUS", "STRENGTH"};
    QString lowestAttr = QStringLiteral("INT");
    int lowestVal = attrMap.value(lowestAttr, 0);
    int highestVal = lowestVal;
    for (const QString &a : attrOrder) {
        const int v = attrMap.value(a, 0);
        if (v < lowestVal) {
            lowestVal = v;
            lowestAttr = a;
        }
        if (v > highestVal) {
            highestVal = v;
        }
    }
    QString attrTitle = QStringLiteral("Deep Study Sprint: Concept Review");
    QString attrCat = QStringLiteral("@academics");
    if (lowestAttr == "MASTERY") {
        attrTitle = QStringLiteral("Core Craft: Deliberate Practice Block");
        attrCat = QStringLiteral("@work");
    } else if (lowestAttr == "VITALITY") {
        attrTitle = QStringLiteral("Vitality Reset: Mobility & Conditioning");
        attrCat = QStringLiteral("@health");
    } else if (lowestAttr == "DISCIPLINE") {
        attrTitle = QStringLiteral("System Order: Clear Top Backlog Item");
        attrCat = QStringLiteral("@personal");
    } else if (lowestAttr == "WISDOM") {
        attrTitle = QStringLiteral("Reflective Synthesis & Notes Review");
        attrCat = QStringLiteral("@self-growth");
    } else if (lowestAttr == "CREATIVITY") {
        attrTitle = QStringLiteral("Creative Prototype & Design Sketch");
        attrCat = QStringLiteral("@work");
    } else if (lowestAttr == "FOCUS") {
        attrTitle = QStringLiteral("Unbroken Dhyana Focus Block");
        attrCat = QStringLiteral("@academics");
    } else if (lowestAttr == "STRENGTH") {
        attrTitle = QStringLiteral("Strength & Conditioning Session");
        attrCat = QStringLiteral("@health");
    }
    const QString attrReasonLabel = (highestVal > lowestVal)
        ? tr("Neglected %1 (%2 vs max %3) — balance your build").arg(lowestAttr).arg(lowestVal).arg(highestVal)
        : tr("Build foundation in %1 (%2)").arg(lowestAttr).arg(lowestVal);
    maybeAddOffer(
        QStringLiteral("attr_gap"),
        attrReasonLabel,
        attrTitle,
        QString("%1 %2 %3 ~%4m ^today").arg(attrTitle, attrCat, adaptiveDiffToken).arg(adaptiveAttrMins),
        lowestAttr,
        adaptiveDiffLabel,
        adaptiveAttrMins);

    // 3. Stalled skill reminder (skill with 0 active tasks)
    QSqlQuery ssq(db);
    if (ssq.exec("SELECT s.name, s.level FROM skills s "
                 "WHERE NOT EXISTS (SELECT 1 FROM task_skills ts JOIN tasks t ON ts.task_id = t.id "
                 "                  WHERE ts.skill_id = s.id AND t.status = 'active') "
                 "ORDER BY s.xp ASC, s.id ASC LIMIT 1") && ssq.next()) {
        const QString skillName = ssq.value(0).toString();
        const int skillLevel = ssq.value(1).toInt();
        const QString skillTitle = QString("Sharpen #%1 fundamentals").arg(skillName);
        const QString skillSpec = QString("Sharpen %1 fundamentals @work %2 ~%3m ^today #%1")
            .arg(skillName, adaptiveDiffToken)
            .arg(adaptiveSkillMins);
        maybeAddOffer(
            QStringLiteral("stalled_skill"),
            tr("Skill #%1 (Lv.%2) has no active quests").arg(skillName).arg(skillLevel),
            skillTitle,
            skillSpec,
            QStringLiteral("MASTERY"),
            adaptiveDiffLabel,
            adaptiveSkillMins);
    }

    // 4. Approaching deadline with 0 tracked time
    if (m_directorOffers.size() < 3) {
        QSqlQuery dlq(db);
        if (dlq.exec("SELECT title, deadline FROM tasks "
                     "WHERE status = 'active' AND deadline IS NOT NULL AND deadline != '' "
                     "AND COALESCE(tracked_secs, 0) = 0 ORDER BY deadline ASC LIMIT 1") && dlq.next()) {
            const QString dueTitle = dlq.value(0).toString();
            const QString dueIso = dlq.value(1).toString();
            const QDate dueDate = QDate::fromString(dueIso.left(10), Qt::ISODate);
            if (dueDate.isValid() && today.daysTo(dueDate) <= 2) {
                const QString sprintTitle = QString("First 20m sprint on %1").arg(dueTitle);
                const QString sprintSpec = QString("First 20m sprint on %1 @work !easy ~20m ^today").arg(dueTitle);
                maybeAddOffer(
                    QStringLiteral("deadline"),
                    tr("Deadline %1 has 0m logged").arg(formatDeadlineLabel(dueIso, today)),
                    sprintTitle,
                    sprintSpec,
                    QStringLiteral("FOCUS"),
                    QStringLiteral("EASY"),
                    20);
            }
        }
    }

    // 5. Rajas recovery offer if overdrive
    if (m_directorOffers.size() < 3 && m_gunaState == "Rajas") {
        const QString recTitle = QStringLiteral("Mindful decompression & system review");
        const QString recSpec = QStringLiteral("Mindful decompression & system review @self-growth !easy ~15m ^today");
        maybeAddOffer(
            QStringLiteral("recovery"),
            tr("Rajas overdrive detected — prevent burnout"),
            recTitle,
            recSpec,
            QStringLiteral("WISDOM"),
            QStringLiteral("EASY"),
            15);
    }

    // Build single-row Quest & Director strip summary
    QStringList stripParts;
    stripParts.append(tr("Today %1/3").arg(m_dailyDoneCount));
    if (!m_questArcs.isEmpty()) {
        const QVariantMap topArc = m_questArcs.first().toMap();
        const int tot = topArc.value("totalTasks").toInt();
        if (tot > 0) {
            stripParts.append(tr("Main: %1 %2% (%3/%4 · ~%5m left)")
                .arg(topArc.value("title").toString())
                .arg(topArc.value("progressPct").toInt())
                .arg(topArc.value("completedTasks").toInt())
                .arg(tot)
                .arg(topArc.value("remainingMinutes").toInt()));
        } else {
            stripParts.append(tr("Main: %1 (0 tasks)").arg(topArc.value("title").toString()));
        }
    } else {
        stripParts.append(tr("Main: None (tag &arc)"));
    }
    stripParts.append(m_sattvaBonusActive ? QStringLiteral("Sattva +5%") : m_gunaState);
    for (const QVariant &tv : m_rankTrials) {
        const QVariantMap tm = tv.toMap();
        if (tm.value("status").toString() == "ready") {
            stripParts.append(tr("Trial Ready: Rank %1").arg(tm.value("toRank").toString()));
            break;
        }
    }
    if (!m_directorOffers.isEmpty()) {
        const QVariantMap topOffer = m_directorOffers.first().toMap();
        stripParts.append(tr("Director: %1").arg(topOffer.value("title").toString()));
    }
    m_questStripSummary = stripParts.join(QStringLiteral(" · "));
}

int Backend::ensureQuestArcByName(const QString &arcName) {
    const QString clean = arcName.trimmed();
    if (clean.isEmpty())
        return -1;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return -1;

    QSqlQuery q(db);
    q.prepare("SELECT id FROM quests WHERE lower(title) = lower(?) AND status = 'active' AND (dismissed_at IS NULL OR dismissed_at = 0) LIMIT 1");
    q.addBindValue(clean);
    if (q.exec() && q.next())
        return q.value(0).toInt();

    QSqlQuery iq(db);
    iq.prepare("INSERT INTO quests (title, quest_type, status, xp_reward, source) VALUES (?, 'main', 'active', 100, 'user')");
    iq.addBindValue(clean);
    if (!iq.exec())
        return -1;
    return iq.lastInsertId().toInt();
}

int Backend::addQuestArc(const QString &title, const QString &questType, int xpReward, qint64 expiresAt) {
    const QString clean = title.trimmed();
    if (clean.isEmpty())
        return -1;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return -1;

    QSqlQuery existing(db);
    existing.prepare("SELECT id FROM quests WHERE lower(title) = lower(?) AND status = 'active' AND (dismissed_at IS NULL OR dismissed_at = 0) LIMIT 1");
    existing.addBindValue(clean);
    if (existing.exec() && existing.next()) {
        const int id = existing.value(0).toInt();
        refresh();
        setStatusMessage(tr("Quest arc \"%1\" is already active (#%2)").arg(clean).arg(id));
        return id;
    }

    QString qType = questType.trimmed().toLower();
    if (qType != "main" && qType != "daily" && qType != "side")
        qType = QStringLiteral("main");

    qint64 finalExpiresAt = 0;
    if (expiresAt > 0) {
        finalExpiresAt = expiresAt;
    } else if (qType == "side") {
        finalExpiresAt = QDateTime::currentSecsSinceEpoch() + 86400;
    }

    QSqlQuery q(db);
    q.prepare("INSERT INTO quests (title, quest_type, status, xp_reward, source, expires_at) VALUES (?, ?, 'active', ?, 'user', ?)");
    q.addBindValue(clean);
    q.addBindValue(qType);
    q.addBindValue(std::max(0, xpReward));
    q.addBindValue(finalExpiresAt > 0 ? QVariant(finalExpiresAt) : QVariant(QMetaType(QMetaType::LongLong)));
    if (!q.exec()) {
        setErrorMessage(tr("Could not create quest arc: %1").arg(q.lastError().text()));
        return -1;
    }
    const int id = q.lastInsertId().toInt();
    refresh();
    setStatusMessage(tr("Created %1 quest arc #%2: %3 (+%4 XP bonus)").arg(qType.toUpper()).arg(id).arg(clean).arg(std::max(0, xpReward)));
    return id;
}

bool Backend::assignTaskToQuestArc(int taskId, int questId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || taskId <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("UPDATE tasks SET quest_id = ? WHERE id = ?");
    q.addBindValue(questId > 0 ? QVariant(questId) : QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(taskId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    setStatusMessage(questId > 0
        ? tr("Assigned quest #%1 to arc #%2").arg(taskId).arg(questId)
        : tr("Unassigned quest #%1 from arc").arg(taskId));
    return true;
}

bool Backend::deleteQuestArc(int questId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || questId <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM quests WHERE id = ?");
    q.addBindValue(questId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    setStatusMessage(tr("Deleted quest arc #%1").arg(questId));
    return true;
}

bool Backend::acceptDirectorOffer(int index) {
    if (index < 0 || index >= m_directorOffers.size())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const QVariantMap offer = m_directorOffers.at(index).toMap();
    const QString reason = offer.value("reason").toString();
    const QString title = offer.value("title").toString();
    const QString spec = offer.value("spec").toString();

    if (!addTask(spec))
        return false;

    int newTaskId = -1;
    QSqlQuery fq(db);
    if (fq.exec("SELECT id FROM tasks ORDER BY id DESC LIMIT 1") && fq.next())
        newTaskId = fq.value(0).toInt();

    if (newTaskId > 0) {
        QSqlQuery uq(db);
        uq.prepare("UPDATE tasks SET source = 'director', director_reason = ? WHERE id = ?");
        uq.addBindValue(reason);
        uq.addBindValue(newTaskId);
        uq.exec();
    }

    QSqlQuery lq(db);
    lq.prepare("INSERT INTO director_log (offered_at, reason, task_id, title, outcome) VALUES (?, ?, ?, ?, 'accepted')");
    lq.addBindValue(QDateTime::currentSecsSinceEpoch());
    lq.addBindValue(reason);
    lq.addBindValue(newTaskId > 0 ? QVariant(newTaskId) : QVariant(QMetaType(QMetaType::Int)));
    lq.addBindValue(title);
    lq.exec();

    refresh();
    setStatusMessage(tr("Accepted System Director quest: \"%1\"").arg(title));
    return true;
}

bool Backend::dismissDirectorOffer(int index) {
    if (index < 0 || index >= m_directorOffers.size())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const QVariantMap offer = m_directorOffers.at(index).toMap();
    const QString reason = offer.value("reason").toString();
    const QString title = offer.value("title").toString();

    QSqlQuery lq(db);
    lq.prepare("INSERT INTO director_log (offered_at, reason, title, outcome) VALUES (?, ?, ?, 'dismissed')");
    lq.addBindValue(QDateTime::currentSecsSinceEpoch());
    lq.addBindValue(reason);
    lq.addBindValue(title);
    if (!lq.exec())
        return false;

    refresh();
    setStatusMessage(tr("Dismissed System Director offer: \"%1\"").arg(title));
    return true;
}

bool Backend::startSelectedQuestSession() {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size())
        return false;
    const int taskId = m_tasks.at(m_selectedIndex).toMap().value("id").toInt();
    return startQuestSession(taskId);
}

bool Backend::startQuestSession(int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || taskId <= 0)
        return false;

    refreshDhyanaState();
    if (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId) {
        return togglePauseSession();
    }
    if (m_dhyanaSessionId > 0) {
        stopSession();
    }

    QSqlQuery tq(db);
    tq.prepare("SELECT title, estimated_minutes, COALESCE(tracked_secs, 0) FROM tasks WHERE id = ? AND status = 'active'");
    tq.addBindValue(taskId);
    if (!tq.exec() || !tq.next())
        return false;

    const QString title = tq.value(0).toString();
    const int estMins = std::max(1, tq.value(1).toInt());
    const int alreadyTrackedSecs = std::max(0, tq.value(2).toInt());
    const int targetSecs = std::max(60, (estMins * 60) - alreadyTrackedSecs);
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    QSqlQuery q(db);
    q.prepare("INSERT INTO dhyana_sessions (task_id, mode, target_secs, origin, started_at) "
              "VALUES (?, 'timed', ?, 'quest', ?)");
    q.addBindValue(taskId);
    q.addBindValue(targetSecs);
    q.addBindValue(now);
    if (!q.exec()) {
        setErrorMessage(tr("Could not start Dhyana session: %1").arg(q.lastError().text()));
        return false;
    }

    if (m_syncAudioWithDhyana) {
        if (m_cliampRunning && m_cliampState == "paused")
            sendCliampOperation(QStringLiteral("play"));
        if (!m_blanketPlaying && blanketActiveSoundCount() > 0)
            blanketTogglePlay();
    }

    refresh();
    setStatusMessage(tr("Dhyana started on \"%1\" (%2m target)").arg(title).arg((targetSecs + 30) / 60));
    return true;
}

bool Backend::startScreenSession(const QString &mode, int targetMinutes, int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    refreshDhyanaState();
    if (m_dhyanaSessionId > 0) {
        stopSession();
    }

    const QString cleanMode = (mode.toLower() == "timed" && targetMinutes > 0) ? QStringLiteral("timed") : QStringLiteral("endless");
    const int targetSecs = (cleanMode == "timed") ? targetMinutes * 60 : 0;
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    QSqlQuery q(db);
    q.prepare("INSERT INTO dhyana_sessions (task_id, mode, target_secs, origin, started_at) "
              "VALUES (?, ?, ?, 'screen', ?)");
    q.addBindValue(taskId > 0 ? QVariant(taskId) : QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(cleanMode);
    q.addBindValue(targetSecs > 0 ? QVariant(targetSecs) : QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(now);
    if (!q.exec()) {
        setErrorMessage(tr("Could not start Dhyana session: %1").arg(q.lastError().text()));
        return false;
    }

    if (m_syncAudioWithDhyana) {
        if (m_cliampRunning && m_cliampState == "paused")
            sendCliampOperation(QStringLiteral("play"));
        if (!m_blanketPlaying && blanketActiveSoundCount() > 0)
            blanketTogglePlay();
    }

    refresh();
    if (cleanMode == "timed") {
        setStatusMessage(tr("Dhyana started (%1m timed): %2").arg(targetMinutes).arg(m_dhyanaTaskTitle));
    } else {
        setStatusMessage(tr("Dhyana started (endless): %1").arg(m_dhyanaTaskTitle));
    }
    return true;
}

bool Backend::togglePauseSession() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    refreshDhyanaState();
    if (m_dhyanaSessionId <= 0)
        return false;

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QSqlQuery q(db);
    if (m_dhyanaPaused) {
        q.prepare("UPDATE dhyana_pauses SET resumed_at = ? WHERE session_id = ? AND resumed_at IS NULL");
        q.addBindValue(now);
        q.addBindValue(m_dhyanaSessionId);
        q.exec();
        if (m_syncAudioWithDhyana) {
            if (m_cliampRunning && m_cliampState == "paused")
                sendCliampOperation(QStringLiteral("play"));
            if (!m_blanketPlaying && blanketActiveSoundCount() > 0)
                blanketTogglePlay();
        }
        refresh();
        setStatusMessage(tr("Dhyana resumed: %1").arg(m_dhyanaTaskTitle));
    } else {
        q.prepare("INSERT INTO dhyana_pauses (session_id, paused_at) VALUES (?, ?)");
        q.addBindValue(m_dhyanaSessionId);
        q.addBindValue(now);
        q.exec();
        if (m_syncAudioWithDhyana) {
            if (m_cliampRunning && m_cliampState == "playing")
                sendCliampOperation(QStringLiteral("pause"));
            if (m_blanketPlaying)
                blanketTogglePlay();
        }
        refresh();
        setStatusMessage(tr("Dhyana paused: %1").arg(m_dhyanaTaskTitle));
    }
    return true;
}

bool Backend::stopSession(int assignTaskId, int overrideSecs) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    refreshDhyanaState();
    if (m_dhyanaSessionId <= 0)
        return false;

    const int sessionId = m_dhyanaSessionId;
    const QString prevTitle = m_dhyanaTaskTitle;
    const qint64 startedAt = m_dhyanaStartedAt;
    const int finalTaskId = (assignTaskId > 0) ? assignTaskId : m_dhyanaTaskId;
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    db.transaction();
    QSqlQuery pq(db);
    pq.prepare("UPDATE dhyana_pauses SET resumed_at = ? WHERE session_id = ? AND resumed_at IS NULL");
    pq.addBindValue(now);
    pq.addBindValue(sessionId);
    pq.exec();

    const int rawElapsed = computeSessionElapsedSecs(sessionId, startedAt, now);
    const int elapsed = (overrideSecs >= 0)
        ? overrideSecs
        : std::max(1, rawElapsed);
    if (overrideSecs >= 0) {
        QSqlQuery delPauses(db);
        delPauses.prepare("DELETE FROM dhyana_pauses WHERE session_id = ?");
        delPauses.addBindValue(sessionId);
        delPauses.exec();
    }
    const qint64 endedAt = (overrideSecs >= 0)
        ? (startedAt + overrideSecs)
        : (rawElapsed <= 0 ? (now + 1) : now);

    QSqlQuery sq(db);
    sq.prepare("UPDATE dhyana_sessions SET ended_at = ?, task_id = ? WHERE id = ?");
    sq.addBindValue(endedAt);
    sq.addBindValue(finalTaskId > 0 ? QVariant(finalTaskId) : QVariant(QMetaType(QMetaType::Int)));
    sq.addBindValue(sessionId);
    sq.exec();

    QString loggedTitle = prevTitle;
    if (finalTaskId > 0) {
        QSqlQuery titleQ(db);
        titleQ.prepare("SELECT title FROM tasks WHERE id = ?");
        titleQ.addBindValue(finalTaskId);
        if (titleQ.exec() && titleQ.next())
            loggedTitle = titleQ.value(0).toString();

        if (elapsed > 0) {
            QSqlQuery tq(db);
            tq.prepare("UPDATE tasks SET tracked_secs = COALESCE(tracked_secs, 0) + ? WHERE id = ?");
            tq.addBindValue(elapsed);
            tq.addBindValue(finalTaskId);
            tq.exec();
        }
    }
    db.commit();

    if (m_syncAudioWithDhyana) {
        if (m_cliampRunning && m_cliampState == "playing")
            sendCliampOperation(QStringLiteral("pause"));
        if (m_blanketPlaying)
            blanketTogglePlay();
    }

    refresh();
    if (elapsed >= 24 * 60) {
        QVariantMap ctx;
        ctx["title"] = loggedTitle;
        ctx["minutes"] = std::max(1, elapsed / 60);
        ctx["ghatis"] = std::max(1, elapsed / (24 * 60));
        recordChronicleEvent(QStringLiteral("dhyana_ghati"), ctx);
    }
    setStatusMessage(tr("Dhyana logged %1 on \"%2\"").arg(formatDurationClock(elapsed), loggedTitle));
    return true;
}

bool Backend::trimSession(int sessionId, int newMinutes) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || sessionId <= 0 || newMinutes <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("SELECT COALESCE(task_id, -1), started_at, COALESCE(ended_at, 0) FROM dhyana_sessions WHERE id = ? AND ended_at IS NOT NULL");
    q.addBindValue(sessionId);
    if (!q.exec() || !q.next())
        return false;

    const int taskId = q.value(0).toInt();
    const qint64 startedAt = q.value(1).toLongLong();
    const qint64 endedAt = q.value(2).toLongLong();
    const int oldSecs = computeSessionElapsedSecs(sessionId, startedAt, endedAt);
    const int newSecs = std::max(60, newMinutes * 60);
    const int deltaSecs = newSecs - oldSecs;

    db.transaction();
    QSqlQuery delPauses(db);
    delPauses.prepare("DELETE FROM dhyana_pauses WHERE session_id = ?");
    delPauses.addBindValue(sessionId);
    delPauses.exec();

    QSqlQuery uq(db);
    uq.prepare("UPDATE dhyana_sessions SET ended_at = ? WHERE id = ?");
    uq.addBindValue(startedAt + newSecs);
    uq.addBindValue(sessionId);
    uq.exec();

    if (taskId > 0 && deltaSecs != 0) {
        QSqlQuery tq(db);
        tq.prepare("UPDATE tasks SET tracked_secs = MAX(0, COALESCE(tracked_secs, 0) + ?) WHERE id = ?");
        tq.addBindValue(deltaSecs);
        tq.addBindValue(taskId);
        tq.exec();
    }
    db.commit();

    refresh();
    setStatusMessage(tr("Trimmed session #%1 to %2m").arg(sessionId).arg(newMinutes));
    return true;
}

static int computeMedianMinutesFromQuery(QSqlQuery &q, int *outSampleCount = nullptr) {
    QVector<int> minsList;
    if (q.exec()) {
        while (q.next()) {
            const int secs = q.value(0).toInt();
            if (secs > 0) {
                minsList.append(std::max(1, static_cast<int>(std::round(secs / 60.0))));
            }
        }
    }
    if (outSampleCount)
        *outSampleCount = minsList.size();
    if (minsList.size() < 3)
        return 0;

    std::sort(minsList.begin(), minsList.end());
    const int n = minsList.size();
    if (n % 2 == 1)
        return minsList.at(n / 2);
    return static_cast<int>(std::round((minsList.at(n / 2 - 1) + minsList.at(n / 2)) / 2.0));
}

int Backend::suggestedMinutesFor(int categoryId, const QString &difficulty) const {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || categoryId <= 0)
        return 0;

    const QString diff = difficulty.trimmed().toLower();
    if (!diff.isEmpty()) {
        QSqlQuery q1(db);
        q1.prepare("SELECT effective_secs FROM tasks "
                   "WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs > 0 "
                   "AND category_id = ? AND difficulty = ? "
                   "ORDER BY completed_at DESC, id DESC LIMIT 25");
        q1.addBindValue(categoryId);
        q1.addBindValue(diff);
        const int tier1 = computeMedianMinutesFromQuery(q1);
        if (tier1 > 0)
            return tier1;
    }

    QSqlQuery q2(db);
    q2.prepare("SELECT effective_secs FROM tasks "
               "WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs > 0 "
               "AND category_id = ? "
               "ORDER BY completed_at DESC, id DESC LIMIT 25");
    q2.addBindValue(categoryId);
    return computeMedianMinutesFromQuery(q2);
}

QString Backend::suggestionHintForInput(const QString &rawInput) const {
    if (!rawInput.contains('@'))
        return {};

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return {};

    const ParsedTask parsed = parseTaskString(rawInput);
    QString catName = QStringLiteral("Personal");
    QSqlQuery cq(db);
    cq.prepare("SELECT name FROM categories WHERE id = ?");
    cq.addBindValue(parsed.categoryId);
    if (cq.exec() && cq.next())
        catName = cq.value(0).toString();

    const bool hasDiff = rawInput.contains('!');
    if (hasDiff) {
        QSqlQuery q1(db);
        q1.prepare("SELECT effective_secs FROM tasks "
                   "WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs > 0 "
                   "AND category_id = ? AND difficulty = ? "
                   "ORDER BY completed_at DESC, id DESC LIMIT 25");
        q1.addBindValue(parsed.categoryId);
        q1.addBindValue(parsed.difficulty);
        int count = 0;
        const int med = computeMedianMinutesFromQuery(q1, &count);
        if (med > 0 && count >= 3) {
            return tr("%1 %2 usually takes you ~%3m (median of %4)")
                .arg(parsed.difficulty.toUpper(), catName)
                .arg(med)
                .arg(count);
        }
    }

    QSqlQuery q2(db);
    q2.prepare("SELECT effective_secs FROM tasks "
               "WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs > 0 "
               "AND category_id = ? "
               "ORDER BY completed_at DESC, id DESC LIMIT 25");
    q2.addBindValue(parsed.categoryId);
    int count2 = 0;
    const int med2 = computeMedianMinutesFromQuery(q2, &count2);
    if (med2 > 0 && count2 >= 3) {
        return tr("%1 quests usually take you ~%2m (median of %3)")
            .arg(catName)
            .arg(med2)
            .arg(count2);
    }
    return {};
}

QVariantMap Backend::statusJson() const {
    QVariantMap out;
    out["level"] = m_level;
    out["rank"] = m_rank;
    out["total_xp"] = m_totalXp;
    out["required_xp"] = m_requiredXp;
    out["percentage"] = m_xpPercentage;
    out["active_tasks"] = m_tasks.size();
    out["daily_done"] = m_dailyDoneCount;
    out["rhythm_days"] = m_rhythmDays;
    out["today_is_rest"] = m_todayIsRest;
    out["comeback_active"] = m_comebackActive;
    out["guna_state"] = m_gunaState;
    out["sattva_bonus"] = m_sattvaBonusActive;
    out["quest_arcs"] = m_questArcs.size();
    out["director_offers"] = m_directorOffers.size();
    out["dhyana_active"] = dhyanaActive();
    out["dhyana_paused"] = m_dhyanaPaused;
    out["dhyana_task_title"] = m_dhyanaTaskTitle;
    out["dhyana_time"] = dhyanaFormattedTime();
    out["calibration_accuracy_pct"] = m_calibrationAccuracyPct;
    out["calibration_sample_count"] = m_calibrationSampleCount;
    out["calibration_summary"] = m_calibrationSummary;
    out["capacity_hint"] = m_capacityHint;
    out["today_checked_in"] = m_todayCheckedIn;
    out["today_sleep_score"] = m_todaySleepScore;
    out["today_energy_score"] = m_todayEnergyScore;
    out["today_intention"] = m_todayIntention;
    out["cliamp_running"] = m_cliampRunning;
    out["cliamp_state"] = m_cliampState;
    out["cliamp_title"] = m_cliampTitle;
    out["blanket_playing"] = m_blanketPlaying;
    out["blanket_active_sounds"] = blanketActiveSoundCount();
    out["audio_summary"] = audioSummaryLabel();
    return out;
}

static QString gitHookFilePath(const QString &repoPath) {
    const QDir dir(repoPath.trimmed().isEmpty() ? QDir::currentPath() : repoPath.trimmed());
    const QString gitDir = dir.filePath(QStringLiteral(".git"));
    if (!QFileInfo::exists(gitDir))
        return {};
    return QDir(gitDir).filePath(QStringLiteral("hooks/post-commit"));
}

static const char *kHookStartMarker = "# --- BEGIN LEVELUP HOOK ---";
static const char *kHookEndMarker = "# --- END LEVELUP HOOK ---";

bool Backend::isGitHookInstalled(const QString &repoPath) {
    const QString hookPath = gitHookFilePath(repoPath);
    if (hookPath.isEmpty() || !QFile::exists(hookPath))
        return false;
    QFile f(hookPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    const QString contents = QString::fromUtf8(f.readAll());
    return contents.contains(QLatin1String(kHookStartMarker));
}

bool Backend::installGitHook(const QString &repoPath, QString *messageOut) {
    const QString hookPath = gitHookFilePath(repoPath);
    if (hookPath.isEmpty()) {
        if (messageOut)
            *messageOut = QStringLiteral("Not a git repository (no .git directory found)");
        return false;
    }

    QFileInfo info(hookPath);
    QDir hooksDir = info.dir();
    if (!hooksDir.exists() && !hooksDir.mkpath(QStringLiteral("."))) {
        if (messageOut)
            *messageOut = QStringLiteral("Could not create .git/hooks directory");
        return false;
    }

    QString existing;
    if (QFile::exists(hookPath)) {
        QFile rf(hookPath);
        if (rf.open(QIODevice::ReadOnly | QIODevice::Text))
            existing = QString::fromUtf8(rf.readAll());
    }

    if (existing.contains(QLatin1String(kHookStartMarker))) {
        if (messageOut)
            *messageOut = QString("LevelUp git post-commit hook already installed at %1").arg(hookPath);
        return true;
    }

    const QString block = QStringLiteral(
        "%1\n"
        "if command -v levelup >/dev/null 2>&1; then\n"
        "    COMMIT_MSG=\"$(git log -1 --pretty=%s 2>/dev/null)\"\n"
        "    if [ -n \"$COMMIT_MSG\" ]; then\n"
        "        levelup log \"Commit: $COMMIT_MSG @work !easy ~15m #git\" >/dev/null 2>&1 || true\n"
        "    fi\n"
        "fi\n"
        "%2\n")
        .arg(QLatin1String(kHookStartMarker), QLatin1String(kHookEndMarker));

    QString updated;
    if (existing.trimmed().isEmpty()) {
        updated = QStringLiteral("#!/usr/bin/env bash\n") + block;
    } else {
        updated = existing;
        if (!updated.endsWith('\n'))
            updated.append('\n');
        updated.append(block);
    }

    QFile wf(hookPath);
    if (!wf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (messageOut)
            *messageOut = QString("Could not write git hook: %1").arg(hookPath);
        return false;
    }
    wf.write(updated.toUtf8());
    wf.close();
    QFile::setPermissions(hookPath,
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
        QFileDevice::ReadGroup | QFileDevice::ExeGroup |
        QFileDevice::ReadOther | QFileDevice::ExeOther);

    if (messageOut)
        *messageOut = QString("Installed LevelUp git post-commit hook at %1").arg(hookPath);
    return true;
}

bool Backend::removeGitHook(const QString &repoPath, QString *messageOut) {
    const QString hookPath = gitHookFilePath(repoPath);
    if (hookPath.isEmpty() || !QFile::exists(hookPath)) {
        if (messageOut)
            *messageOut = QStringLiteral("No LevelUp git hook installed");
        return true;
    }

    QFile rf(hookPath);
    if (!rf.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    const QString existing = QString::fromUtf8(rf.readAll());
    rf.close();

    const int startIdx = existing.indexOf(QLatin1String(kHookStartMarker));
    if (startIdx < 0) {
        if (messageOut)
            *messageOut = QStringLiteral("No LevelUp git hook installed");
        return true;
    }

    const int endIdx = existing.indexOf(QLatin1String(kHookEndMarker), startIdx);
    QString updated;
    if (endIdx >= 0) {
        int afterEnd = endIdx + static_cast<int>(qstrlen(kHookEndMarker));
        if (afterEnd < existing.size() && existing.at(afterEnd) == '\n')
            ++afterEnd;
        updated = existing.left(startIdx) + existing.mid(afterEnd);
    } else {
        updated = existing.left(startIdx);
    }

    QString stripped = updated;
    stripped.remove(QRegularExpression("^#![^\\n]*\\n?"));
    if (stripped.trimmed().isEmpty()) {
        QFile::remove(hookPath);
    } else {
        QFile wf(hookPath);
        if (!wf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
            return false;
        wf.write(updated.toUtf8());
        wf.close();
    }

    if (messageOut)
        *messageOut = QString("Removed LevelUp git post-commit hook from %1").arg(hookPath);
    return true;
}

QVariantMap Backend::simulateReplay() const {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QVariantMap result;
    int eventsCount = 0;
    int recordedTotalXp = 0;
    int baselineTotalXp = 0;

    QSqlQuery q(db);
    if (q.exec("SELECT e.xp_amount, COALESCE(t.difficulty, 'med'), COALESCE(t.estimated_minutes, 30) "
               "FROM xp_events e LEFT JOIN tasks t ON e.task_id = t.id "
               "WHERE e.event_type = 'task_complete' ORDER BY e.id ASC")) {
        while (q.next()) {
            ++eventsCount;
            recordedTotalXp += q.value(0).toInt();
            baselineTotalXp += calculateTaskXp(q.value(1).toString(), q.value(2).toInt(), 0, Modifiers{});
        }
    }

    result["events_replayed"] = eventsCount;
    result["recorded_xp_sum"] = recordedTotalXp;
    result["baseline_xp_sum"] = baselineTotalXp;
    result["modifier_delta_xp"] = recordedTotalXp - baselineTotalXp;
    result["current_level"] = m_level;
    result["current_rank"] = m_rank;
    result["rhythm_days"] = m_rhythmDays;
    return result;
}

bool Backend::startRankTrial(int trialId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    int targetTrialId = trialId;
    QVariantMap targetTrial;
    for (const QVariant &tv : m_rankTrials) {
        const QVariantMap tm = tv.toMap();
        if (targetTrialId > 0) {
            if (tm.value("id").toInt() == targetTrialId) {
                targetTrial = tm;
                break;
            }
        } else if (tm.value("eligible").toBool()) {
            targetTrial = tm;
            targetTrialId = tm.value("id").toInt();
            break;
        }
    }

    if (targetTrial.isEmpty() || targetTrialId <= 0) {
        setStatusMessage(tr("No eligible Rank-Up Gate Trial ready to start"));
        return false;
    }

    const QString status = targetTrial.value("status").toString();
    if (status == "active" || status == "passed") {
        setStatusMessage(tr("Rank-Up Trial for Rank %1 is already %2").arg(targetTrial.value("toRank").toString(), status));
        return false;
    }
    if (!targetTrial.value("eligible").toBool()) {
        setStatusMessage(tr("Rank %1 Trial locked — requires %2")
            .arg(targetTrial.value("toRank").toString(), targetTrial.value("requirementSummary").toString()));
        return false;
    }

    const QString toRank = targetTrial.value("toRank").toString();
    const QString trialTitle = targetTrial.value("title").toString();
    const int xpReward = targetTrial.value("xpReward").toInt();
    const QString minAttr = targetTrial.value("minAttr").toString();

    db.transaction();
    QSqlQuery iq(db);
    iq.prepare("INSERT INTO quests (title, quest_type, status, xp_reward, source, focus_attribute) "
               "VALUES (?, 'main', 'active', ?, 'director', ?)");
    iq.addBindValue(trialTitle);
    iq.addBindValue(xpReward);
    iq.addBindValue(minAttr);
    if (!iq.exec()) {
        db.rollback();
        setErrorMessage(tr("Could not create trial quest arc: %1").arg(iq.lastError().text()));
        return false;
    }
    const int questId = iq.lastInsertId().toInt();

    QSqlQuery uq(db);
    uq.prepare("UPDATE trials SET quest_id = ?, status = 'active' WHERE id = ?");
    uq.addBindValue(questId);
    uq.addBindValue(targetTrialId);
    uq.exec();
    db.commit();

    // Seed multi-task Trial Quest Arc
    QStringList trialSpecs;
    if (toRank == "D") {
        trialSpecs << QStringLiteral("Trial D.1: Plan & execute a 25m focused block @personal !med ~25m")
                   << QStringLiteral("Trial D.2: Complete a core craft deliverable @work !med ~30m");
    } else if (toRank == "C") {
        trialSpecs << QStringLiteral("Trial C.1: Unbroken 45m deep study block @academics !hard ~45m")
                   << QStringLiteral("Trial C.2: Ship a high-leverage milestone @work !hard ~45m")
                   << QStringLiteral("Trial C.3: Mindful synthesis & system audit @self-growth !med ~20m");
    } else if (toRank == "B") {
        trialSpecs << QStringLiteral("Trial B.1: Deep architecture or craft mastery block @work !hard ~60m")
                   << QStringLiteral("Trial B.2: Deliberate skill refinement sprint @academics !hard ~45m")
                   << QStringLiteral("Trial B.3: Physical & mental resilience check @health !med ~30m");
    } else if (toRank == "A") {
        trialSpecs << QStringLiteral("Trial A.1: Sovereign synthesis & research milestone @academics !epic ~60m")
                   << QStringLiteral("Trial A.2: High-difficulty system execution @work !hard ~60m")
                   << QStringLiteral("Trial A.3: Strategic review & backlog purge @personal !med ~30m");
    } else {
        trialSpecs << QStringLiteral("Trial S.1: Monarch capstone execution @work !epic ~90m")
                   << QStringLiteral("Trial S.2: Peak conditioning & endurance session @health !hard ~45m")
                   << QStringLiteral("Trial S.3: Complete system mastery review @self-growth !hard ~45m");
    }

    for (const QString &spec : trialSpecs) {
        if (addTask(spec)) {
            QSqlQuery fq(db);
            if (fq.exec("SELECT id FROM tasks ORDER BY id DESC LIMIT 1") && fq.next()) {
                const int tid = fq.value(0).toInt();
                QSqlQuery lq(db);
                lq.prepare("UPDATE tasks SET quest_id = ?, source = 'director', director_reason = 'trial' WHERE id = ?");
                lq.addBindValue(questId);
                lq.addBindValue(tid);
                lq.exec();
            }
        }
    }

    refresh();
    setStatusMessage(tr("Started %1 (%2 tasks • +%3 XP on completion)").arg(trialTitle).arg(trialSpecs.size()).arg(xpReward));
    return true;
}

bool Backend::setSkillPerk(const QString &skillName, int atLevel, const QString &reward) {
    QString cleanSkill = skillName.trimmed().toLower();
    if (cleanSkill.startsWith('#'))
        cleanSkill = cleanSkill.mid(1).trimmed();
    const QString cleanReward = reward.trimmed();

    if (cleanSkill.isEmpty() || cleanReward.isEmpty())
        return false;
    if (atLevel != 10 && atLevel != 25 && atLevel != 50) {
        setStatusMessage(tr("Skill perks can only be set at milestone levels 10, 25, or 50"));
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    QSqlQuery sq(db);
    sq.prepare("INSERT OR IGNORE INTO skills (name, last_activity) VALUES (?, ?)");
    sq.addBindValue(cleanSkill);
    sq.addBindValue(nowSecs);
    sq.exec();

    sq.prepare("SELECT id, level FROM skills WHERE name = ?");
    sq.addBindValue(cleanSkill);
    if (!sq.exec() || !sq.next())
        return false;

    const int skillId = sq.value(0).toInt();
    const int currentLevel = sq.value(1).toInt();
    const bool alreadyUnlocked = (currentLevel >= atLevel);

    QSqlQuery pq(db);
    if (alreadyUnlocked) {
        pq.prepare("INSERT INTO skill_perks (skill_id, at_level, reward, unlocked_at) VALUES (?, ?, ?, CURRENT_TIMESTAMP) "
                   "ON CONFLICT(skill_id, at_level) DO UPDATE SET reward = excluded.reward, unlocked_at = COALESCE(skill_perks.unlocked_at, CURRENT_TIMESTAMP)");
    } else {
        pq.prepare("INSERT INTO skill_perks (skill_id, at_level, reward) VALUES (?, ?, ?) "
                   "ON CONFLICT(skill_id, at_level) DO UPDATE SET reward = excluded.reward");
    }
    pq.addBindValue(skillId);
    pq.addBindValue(atLevel);
    pq.addBindValue(cleanReward);
    if (!pq.exec()) {
        setErrorMessage(tr("Could not save skill perk: %1").arg(pq.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(alreadyUnlocked
        ? tr("Skill perk unlocked for #%1 Lv.%2: %3").arg(cleanSkill).arg(atLevel).arg(cleanReward)
        : tr("Set #%1 Lv.%2 perk: %3").arg(cleanSkill).arg(atLevel).arg(cleanReward));
    return true;
}

QString Backend::todayCheckinSummary() const {
    if (!m_todayCheckedIn)
        return tr("Check-in pending [G]");
    if (m_todayIntention.isEmpty())
        return tr("Sleep %1/5 · Energy %2/5").arg(m_todaySleepScore).arg(m_todayEnergyScore);
    return tr("Sleep %1/5 · Energy %2/5 · %3")
        .arg(m_todaySleepScore)
        .arg(m_todayEnergyScore)
        .arg(m_todayIntention);
}

bool Backend::submitMorningCheckin(int sleepScore, int energyScore, const QString &intention) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const int sleep = std::clamp(sleepScore, 1, 5);
    const int energy = std::clamp(energyScore, 1, 5);
    const QString cleanIntention = intention.trimmed();
    const QString todayStr = QDate::currentDate().toString(Qt::ISODate);
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();

    QSqlQuery q(db);
    q.prepare("INSERT OR REPLACE INTO daily_checkins (day, sleep_score, energy_score, intention, created_at) "
              "VALUES (?, ?, ?, ?, ?)");
    q.addBindValue(todayStr);
    q.addBindValue(sleep);
    q.addBindValue(energy);
    q.addBindValue(cleanIntention);
    q.addBindValue(nowSecs);
    if (!q.exec()) {
        setErrorMessage(tr("Could not save morning check-in: %1").arg(q.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(cleanIntention.isEmpty()
        ? tr("Morning check-in saved: Sleep %1/5 · Energy %2/5").arg(sleep).arg(energy)
        : tr("Morning check-in saved: Energy %1/5 — %2").arg(energy).arg(cleanIntention));
    return true;
}

bool Backend::submitWeeklyReflection(const QString &reflection) {
    const QString clean = reflection.trimmed();
    if (clean.isEmpty()) {
        setStatusMessage(tr("Write a short reflection before submitting"));
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const QDate today = QDate::currentDate();
    int isoYear = today.year();
    const int isoWeek = today.weekNumber(&isoYear);
    const QString weekKey = QString("%1-W%2").arg(isoYear).arg(isoWeek, 2, 10, QChar('0'));

    QSqlQuery cq(db);
    cq.prepare("SELECT id FROM reviews WHERE week = ? LIMIT 1");
    cq.addBindValue(weekKey);
    if (cq.exec() && cq.next()) {
        // Update reflection text if already submitted this week, without double-awarding XP
        QSqlQuery uq(db);
        uq.prepare("UPDATE reviews SET reflection = ? WHERE week = ?");
        uq.addBindValue(clean);
        uq.addBindValue(weekKey);
        uq.exec();
        refresh();
        setStatusMessage(tr("Updated weekly reflection for %1").arg(weekKey));
        return true;
    }

    const int xpReward = 25;
    QSqlQuery pq(db);
    if (!pq.exec("SELECT total_xp, level FROM player WHERE id = 1") || !pq.next())
        return false;

    int newXp = pq.value(0).toInt() + xpReward;
    int currentLvl = pq.value(1).toInt();
    int xpNeeded = calculateXpRequired(currentLvl);
    while (newXp >= xpNeeded) {
        newXp -= xpNeeded;
        currentLvl += 1;
        xpNeeded = calculateXpRequired(currentLvl);
    }

    db.transaction();
    QSqlQuery rq(db);
    rq.prepare("INSERT INTO reviews (week, summary_json, reflection) VALUES (?, ?, ?)");
    rq.addBindValue(weekKey);
    rq.addBindValue(QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(m_weeklyReview)).toJson(QJsonDocument::Compact)));
    rq.addBindValue(clean);
    if (!rq.exec()) {
        db.rollback();
        return false;
    }

    QSqlQuery aq(db);
    aq.prepare("INSERT INTO player_attributes (attribute_name, value) VALUES ('WISDOM', 1) "
               "ON CONFLICT(attribute_name) DO UPDATE SET value = value + 1");
    aq.exec();

    const QString newRank = effectiveRankForLevel(currentLvl);
    QSqlQuery uq(db);
    uq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
    uq.addBindValue(newXp);
    uq.addBindValue(currentLvl);
    uq.addBindValue(newRank);
    uq.exec();

    QJsonObject gainsObj;
    gainsObj["WISDOM"] = 1;
    QJsonObject modsObj;
    modsObj["weekly_review"] = true;
    modsObj["week"] = weekKey;

    QSqlQuery eq(db);
    eq.prepare("INSERT INTO xp_events (event_type, xp_amount, attribute_gains, modifiers_json) "
               "VALUES ('quest_complete', ?, ?, ?)");
    eq.addBindValue(xpReward);
    eq.addBindValue(QString::fromUtf8(QJsonDocument(gainsObj).toJson(QJsonDocument::Compact)));
    eq.addBindValue(QString::fromUtf8(QJsonDocument(modsObj).toJson(QJsonDocument::Compact)));
    eq.exec();

    db.commit();
    refresh();

    setStatusMessage(tr("Weekly reflection saved (%1) • +%2 XP & +1 WISDOM").arg(weekKey).arg(xpReward));
    return true;
}

QString Backend::exportMarkdownJournal(const QString &targetPath) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return {};

    QString outPath = targetPath.trimmed();
    if (outPath.isEmpty()) {
        const QFileInfo dbInfo(m_dbPath);
        outPath = dbInfo.dir().filePath(QStringLiteral("levelup-journal.md"));
    }

    QStringList lines;
    lines << QStringLiteral("# LevelUp Hunter Journal");
    lines << QString();
    lines << QString("- **Level**: %1 (**Rank %2**)").arg(m_level).arg(m_rank);
    lines << QString("- **EXP**: %1 / %2 (%3%)").arg(m_totalXp).arg(m_requiredXp).arg(m_xpPercentage);
    lines << QString("- **7-Day Rhythm**: %1/7 days (%2)").arg(m_rhythmDays).arg(m_gunaSummary);
    lines << QString("- **Estimate Calibration**: %1").arg(m_calibrationSummary);
    if (m_todayCheckedIn)
        lines << QString("- **Today's Check-in**: %1").arg(todayCheckinSummary());
    if (!m_capacityHint.isEmpty())
        lines << QString("- **Planning Note**: %1").arg(m_capacityHint);
    lines << QString();

    lines << QStringLiteral("## Attributes");
    lines << QString();
    lines << QStringLiteral("| Attribute | Value | Active Modifier |");
    lines << QStringLiteral("| :--- | :---: | :--- |");
    for (const QVariant &av : m_attributes) {
        const QVariantMap am = av.toMap();
        lines << QString("| **%1** | %2 | %3 |")
            .arg(am.value("name").toString())
            .arg(am.value("value").toInt())
            .arg(am.value("effect").toString());
    }
    lines << QString();

    lines << QStringLiteral("## Skills & Mastery Perks");
    lines << QString();
    if (m_skills.isEmpty()) {
        lines << QStringLiteral("_No skills tracked yet._");
    } else {
        for (const QVariant &sv : m_skills) {
            const QVariantMap sm = sv.toMap();
            const QString rustyTag = sm.value("isRusty").toBool() ? QStringLiteral(" `[RUSTY +10% XP]`") : QString();
            const QString perkSum = sm.value("perkSummary").toString();
            lines << QString("- **#%1** — Lv.%2 (%3 XP)%4%5")
                .arg(sm.value("name").toString())
                .arg(sm.value("level").toInt())
                .arg(sm.value("xp").toInt())
                .arg(rustyTag)
                .arg(perkSum.isEmpty() ? QString() : QString(" — _Perks: %1_").arg(perkSum));
        }
    }
    lines << QString();

    lines << QStringLiteral("## Rank-Up Gate Trials");
    lines << QString();
    for (const QVariant &tv : m_rankTrials) {
        const QVariantMap tm = tv.toMap();
        lines << QString("- **Rank %1 → %2**: %3 (`%4` • %5)")
            .arg(tm.value("fromRank").toString(),
                 tm.value("toRank").toString(),
                 tm.value("title").toString(),
                 tm.value("status").toString().toUpper(),
                 tm.value("requirementSummary").toString());
    }
    lines << QString();

    lines << QStringLiteral("## Active Quests");
    lines << QString();
    if (m_tasks.isEmpty()) {
        lines << QStringLiteral("_No active quests._");
    } else {
        for (const QVariant &qv : m_tasks) {
            const QVariantMap qm = qv.toMap();
            lines << QString("- [ ] **%1** (`%2` • %3 • ~%4m • +%5 XP) %6")
                .arg(qm.value("title").toString(),
                     qm.value("categoryName").toString(),
                     qm.value("difficulty").toString(),
                     QString::number(qm.value("estimatedMinutes").toInt()),
                     QString::number(qm.value("xpReward").toInt()),
                     qm.value("skills").toString()).trimmed();
        }
    }
    lines << QString();

    lines << QStringLiteral("## Completed Quests");
    lines << QString();
    QSqlQuery cq(db);
    if (cq.exec("SELECT t.title, c.name, upper(t.difficulty), t.estimated_minutes, "
                "COALESCE(t.effective_secs, t.estimated_minutes * 60), COALESCE(t.completed_at, '') "
                "FROM tasks t JOIN categories c ON t.category_id = c.id "
                "WHERE t.status = 'completed' ORDER BY t.completed_at DESC, t.id DESC LIMIT 50")) {
        bool anyCompleted = false;
        while (cq.next()) {
            anyCompleted = true;
            const int effMins = std::max(1, (cq.value(4).toInt() + 30) / 60);
            lines << QString("- [x] **%1** (`%2` • %3 • est %4m / eff %5m • %6)")
                .arg(cq.value(0).toString(),
                     cq.value(1).toString(),
                     cq.value(2).toString(),
                     QString::number(cq.value(3).toInt()),
                     QString::number(effMins),
                     cq.value(5).toString());
        }
        if (!anyCompleted)
            lines << QStringLiteral("_No completed quests yet._");
    }
    lines << QString();

    lines << QStringLiteral("## Weekly Reviews & Reflections");
    lines << QString();
    QSqlQuery rq(db);
    if (rq.exec("SELECT week, reflection, created_at FROM reviews ORDER BY week DESC")) {
        bool anyRev = false;
        while (rq.next()) {
            anyRev = true;
            lines << QString("- **%1** (%2): %3")
                .arg(rq.value(0).toString(), rq.value(2).toString(), rq.value(1).toString());
        }
        if (!anyRev)
            lines << QStringLiteral("_No weekly reflections recorded yet._");
    }
    lines << QString();

    QFileInfo outInfo(outPath);
    QDir().mkpath(outInfo.dir().absolutePath());
    QFile wf(outPath);
    if (!wf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        setErrorMessage(tr("Could not export journal to %1").arg(outPath));
        return {};
    }
    wf.write(lines.join('\n').toUtf8());
    wf.close();

    setStatusMessage(tr("Exported Markdown journal to %1").arg(outPath));
    return outPath;
}
