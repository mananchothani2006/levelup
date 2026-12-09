// levelup — Solo Leveling RPG task and attribute progression tracker for Omarchy.

#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTextStream>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {
int runCli(const QStringList &args) {
    const QString cmd = args.at(1);
    const bool jsonMode = args.contains("--json");
    Backend backend;

    QTextStream out(stdout);
    QTextStream err(stderr);

    if (cmd == "status") {
        if (jsonMode) {
            QJsonObject obj = QJsonObject::fromVariantMap(backend.statusJson());
            QString text = QStringLiteral("⚔");
            QString cssClass = QStringLiteral("idle");
            if (backend.dhyanaActive()) {
                text = QString("%1 %2")
                           .arg(backend.dhyanaPaused() ? QStringLiteral("⏸") : QStringLiteral("●"))
                           .arg(backend.dhyanaFormattedTime());
                cssClass = backend.dhyanaPaused() ? QStringLiteral("paused") : QStringLiteral("active");
            } else if (backend.gunaState() == QLatin1String("Rajas")) {
                cssClass = QStringLiteral("rajas");
            }

            QStringList tipLines;
            tipLines << QString("LVL %1 [%2] · %3% · %4/7d · %5")
                            .arg(backend.level())
                            .arg(backend.rank())
                            .arg(backend.xpPercentage())
                            .arg(backend.rhythmDays())
                            .arg(backend.gunaState());
            if (backend.todayCheckedIn() && !backend.todayIntention().isEmpty())
                tipLines << QString("Focus: %1").arg(backend.todayIntention());
            if (backend.dhyanaActive())
                tipLines << QString("Dhyana: %1 (%2)").arg(backend.dhyanaTaskTitle(), backend.dhyanaFormattedTime());
            if (!backend.audioSummaryLabel().isEmpty())
                tipLines << QString("Audio: %1").arg(backend.audioSummaryLabel());

            obj["text"] = text;
            obj["tooltip"] = tipLines.join('\n');
            obj["class"] = cssClass;
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            QString dhyanaStr;
            if (backend.dhyanaActive()) {
                dhyanaStr = QString(" | DHYANA %1 %2 (%3)")
                                .arg(backend.dhyanaPaused() ? "PAUSED" : "ACTIVE")
                                .arg(backend.dhyanaFormattedTime())
                                .arg(backend.dhyanaTaskTitle());
            }
            out << QString("LEVEL %1 | RANK %2 | XP %3 / %4 (%5%) | RHYTHM %6/7%7%8\n")
                       .arg(backend.level())
                       .arg(backend.rank())
                       .arg(backend.totalXp())
                       .arg(backend.requiredXp())
                       .arg(backend.xpPercentage())
                       .arg(backend.rhythmDays())
                       .arg(backend.todayIsRest() ? " [REST]" : (backend.comebackActive() ? " [COMEBACK]" : ""))
                       .arg(dhyanaStr);
        }
        return 0;
    }

    if (cmd == "list") {
        const QVariantList tasks = backend.tasks();
        if (jsonMode) {
            out << QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(tasks)).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            for (const QVariant &v : tasks) {
                const QVariantMap t = v.toMap();
                const QString due = t.value("deadlineLabel").toString();
                const QString tracked = t.value("trackedLabel").toString();
                out << QString("#%1 | %2 | %3 | [%4] | %5m%6%7 | +%8 XP\n")
                           .arg(t.value("id").toInt())
                           .arg(t.value("title").toString())
                           .arg(t.value("categoryName").toString())
                           .arg(t.value("difficulty").toString())
                           .arg(t.value("estimatedMinutes").toInt())
                           .arg(tracked.isEmpty() ? "" : QString(" (%1 tracked)").arg(tracked))
                           .arg(due.isEmpty() ? "" : QString(" | %1").arg(due))
                           .arg(t.value("xpReward").toInt());
            }
        }
        return 0;
    }

    if (cmd == "focus" || cmd == "dhyana") {
        QString sub = "status";
        int argInt = -1;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) == "--json")
                continue;
            if (sub == "status") {
                sub = args.at(i).toLower();
            } else if (argInt < 0) {
                bool ok = false;
                const int parsed = args.at(i).toInt(&ok);
                if (ok) argInt = parsed;
            }
        }

        bool ok = true;
        if (sub == "start") {
            if (argInt > 0)
                ok = backend.startQuestSession(argInt);
            else
                ok = backend.startScreenSession("endless", 0, -1);
        } else if (sub == "timed") {
            ok = backend.startScreenSession("timed", argInt > 0 ? argInt : 25, -1);
        } else if (sub == "pause" || sub == "resume") {
            ok = backend.togglePauseSession();
        } else if (sub == "stop") {
            ok = backend.stopSession(argInt);
        } else if (sub != "status") {
            bool isTaskId = false;
            const int directId = sub.toInt(&isTaskId);
            if (isTaskId && directId > 0)
                ok = backend.startQuestSession(directId);
            else
                ok = false;
        }

        if (!ok) {
            err << "Dhyana command failed\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["active"] = backend.dhyanaActive();
            obj["paused"] = backend.dhyanaPaused();
            obj["task_id"] = backend.dhyanaTaskId();
            obj["task_title"] = backend.dhyanaTaskTitle();
            obj["time"] = backend.dhyanaFormattedTime();
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            if (!backend.statusMessage().isEmpty()) {
                out << backend.statusMessage() << "\n";
            } else if (backend.dhyanaActive()) {
                out << QString("DHYANA %1: %2 (%3)\n")
                           .arg(backend.dhyanaPaused() ? "PAUSED" : "ACTIVE")
                           .arg(backend.dhyanaFormattedTime())
                           .arg(backend.dhyanaTaskTitle());
            } else {
                out << "Dhyana is idle\n";
            }
        }
        return 0;
    }

    if (cmd == "add" || cmd == "log") {
        QStringList specParts;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) != "--json")
                specParts.append(args.at(i));
        }
        const QString spec = specParts.join(' ').trimmed();
        const bool ok = (cmd == "log") ? backend.logCompletedTask(spec) : backend.addTask(spec);
        if (!ok) {
            err << (cmd == "log" ? "Failed to log completed task\n" : "Failed to add task\n");
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << backend.statusMessage() << "\n";
        }
        return 0;
    }

    if (cmd == "hook") {
        QString sub = "status";
        QString repoPath;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) == "--json")
                continue;
            const QString tok = args.at(i).trimmed();
            if (tok == "install" || tok == "remove" || tok == "status") {
                sub = tok;
            } else if (repoPath.isEmpty()) {
                repoPath = tok;
            }
        }
        QString msg;
        bool ok = true;
        if (sub == "install") {
            ok = Backend::installGitHook(repoPath, &msg);
        } else if (sub == "remove") {
            ok = Backend::removeGitHook(repoPath, &msg);
        } else {
            const bool installed = Backend::isGitHookInstalled(repoPath);
            msg = installed ? QStringLiteral("LevelUp git hook is installed") : QStringLiteral("LevelUp git hook is not installed");
        }
        if (!ok) {
            err << msg << "\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["installed"] = Backend::isGitHookInstalled(repoPath);
            obj["message"] = msg;
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << msg << "\n";
        }
        return 0;
    }

    if (cmd == "quests") {
        QString sub = "list";
        QStringList rest;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) == "--json")
                continue;
            const QString tok = args.at(i).trimmed();
            if (rest.isEmpty() && (tok.toLower() == "list" || tok.toLower() == "add" || tok.toLower() == "delete")) {
                sub = tok.toLower();
            } else {
                rest.append(tok);
            }
        }
        if (sub == "add") {
            const QString title = rest.value(0);
            const QString qType = rest.value(1, QStringLiteral("main")).toLower();
            const int reward = (qType == "side") ? 50 : 100;
            const int arcId = backend.addQuestArc(title, qType, reward);
            if (arcId <= 0) {
                err << "Could not create quest arc\n";
                return 1;
            }
            if (jsonMode) {
                QJsonObject obj;
                obj["ok"] = true;
                obj["id"] = arcId;
                obj["message"] = backend.statusMessage();
                out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
            } else {
                out << backend.statusMessage() << "\n";
            }
            return 0;
        }
        if (sub == "delete") {
            bool okId = false;
            const int arcId = rest.value(0).toInt(&okId);
            if (!okId || !backend.deleteQuestArc(arcId)) {
                err << "Could not delete quest arc #" << arcId << "\n";
                return 1;
            }
            if (jsonMode) {
                QJsonObject obj;
                obj["ok"] = true;
                obj["message"] = backend.statusMessage();
                out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
            } else {
                out << backend.statusMessage() << "\n";
            }
            return 0;
        }
        const QVariantList arcs = backend.questArcs();
        if (jsonMode) {
            QJsonObject obj;
            obj["quest_arcs"] = QJsonArray::fromVariantList(arcs);
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else if (arcs.isEmpty()) {
            out << "No active Main Quest arcs (tag quests with &arc)\n";
        } else {
            for (const QVariant &v : arcs) {
                const QVariantMap a = v.toMap();
                out << QString("#%1 | [%2] %3 | %4/%5 (%6%) | ~%7m left | +%8 XP bonus\n")
                           .arg(a.value("id").toInt())
                           .arg(a.value("questType").toString())
                           .arg(a.value("title").toString())
                           .arg(a.value("completedTasks").toInt())
                           .arg(a.value("totalTasks").toInt())
                           .arg(a.value("progressPct").toInt())
                           .arg(a.value("remainingMinutes").toInt())
                           .arg(a.value("xpReward").toInt());
            }
        }
        return 0;
    }

    if (cmd == "director") {
        QString sub = "list";
        int idx = 0;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) == "--json")
                continue;
            const QString tok = args.at(i).toLower();
            if (tok == "list" || tok == "accept" || tok == "dismiss") {
                sub = tok;
            } else {
                bool ok = false;
                const int parsed = tok.toInt(&ok);
                if (ok && parsed >= 0)
                    idx = parsed;
            }
        }
        if (sub == "accept" || sub == "dismiss") {
            const bool ok = (sub == "accept") ? backend.acceptDirectorOffer(idx) : backend.dismissDirectorOffer(idx);
            if (!ok) {
                err << "No Director offer at index " << idx << "\n";
                return 1;
            }
            if (jsonMode) {
                QJsonObject obj;
                obj["ok"] = true;
                obj["message"] = backend.statusMessage();
                out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
            } else {
                out << backend.statusMessage() << "\n";
            }
            return 0;
        }
        const QVariantList offers = backend.directorOffers();
        if (jsonMode) {
            QJsonObject obj;
            obj["guna_state"] = backend.gunaState();
            obj["guna_summary"] = backend.gunaSummary();
            obj["offers"] = QJsonArray::fromVariantList(offers);
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << "GUNA: " << backend.gunaSummary() << "\n";
            for (int i = 0; i < offers.size(); ++i) {
                const QVariantMap o = offers.at(i).toMap();
                out << QString("[%1] (%2) %3 — %4 [%5 %6m]\n")
                           .arg(i)
                           .arg(o.value("reason").toString())
                           .arg(o.value("title").toString())
                           .arg(o.value("reasonLabel").toString())
                           .arg(o.value("difficulty").toString())
                           .arg(o.value("estimatedMinutes").toInt());
            }
        }
        return 0;
    }

    if (cmd == "bank") {
        int id = -1;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) != "--json") {
                bool ok = false;
                id = args.at(i).toInt(&ok);
                if (ok) break;
            }
        }
        if (id <= 0 || !backend.claimPartialCredit(id)) {
            err << "Could not bank partial XP for task #" << id << "\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << backend.statusMessage() << "\n";
        }
        return 0;
    }

    if (cmd == "complete" || cmd == "done" || cmd == "delete") {
        int id = -1;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) != "--json") {
                bool ok = false;
                id = args.at(i).toInt(&ok);
                if (ok) break;
            }
        }
        if (id <= 0) {
            err << "Task ID required\n";
            return 1;
        }
        const bool ok = (cmd == "delete") ? backend.deleteTask(id) : backend.completeTask(id);
        if (!ok) {
            err << "Operation failed for task #" << id << "\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << backend.statusMessage() << "\n";
        }
        return 0;
    }

    if (cmd == "undo") {
        if (!backend.undoLastEvent()) {
            err << backend.statusMessage() << "\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << backend.statusMessage() << "\n";
        }
        return 0;
    }

    if (cmd == "rest") {
        if (!backend.toggleRestDay()) {
            err << "Failed to toggle rest day\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["today_is_rest"] = backend.todayIsRest();
            obj["rhythm_days"] = backend.rhythmDays();
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << backend.statusMessage() << "\n";
        }
        return 0;
    }

    if (cmd == "sim") {
        const QVariantMap sim = backend.simulateReplay();
        if (jsonMode) {
            out << QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(sim)).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << QString("SIMULATION REPLAY (%1 events) | Baseline XP: %2 | With Modifiers: %3 (%4%5 XP)\n")
                       .arg(sim.value("events_replayed").toInt())
                       .arg(sim.value("baseline_xp_sum").toInt())
                       .arg(sim.value("recorded_xp_sum").toInt())
                       .arg(sim.value("modifier_delta_xp").toInt() >= 0 ? "+" : "")
                       .arg(sim.value("modifier_delta_xp").toInt());
        }
        return 0;
    }

    if (cmd == "review") {
        QStringList textParts;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) != "--json")
                textParts.append(args.at(i));
        }
        const QString reflection = textParts.join(' ').trimmed();
        if (!reflection.isEmpty()) {
            if (!backend.submitWeeklyReflection(reflection)) {
                err << "Could not save weekly reflection\n";
                return 1;
            }
        }
        const QVariantMap rev = backend.weeklyReview();
        if (jsonMode) {
            QJsonObject obj = QJsonObject::fromVariantMap(rev);
            obj["ok"] = true;
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << "WEEKLY REVIEW: " << rev.value("summaryText").toString() << "\n";
            out << "CALIBRATION:   " << rev.value("calibrationSummary").toString() << "\n";
            const QVariantList bars = rev.value("attrBars").toList();
            for (const QVariant &bv : bars) {
                const QVariantMap bm = bv.toMap();
                out << QString("  %1 %2 %3\n")
                           .arg(bm.value("name").toString(), -10)
                           .arg(bm.value("bar").toString())
                           .arg(bm.value("value").toInt());
            }
            if (rev.value("reflectionSubmitted").toBool()) {
                out << "REFLECTION:    " << rev.value("reflectionText").toString() << "\n";
            } else {
                out << "REFLECTION:    (not submitted yet — run `levelup review \"...\"` for +25 XP & +1 WISDOM)\n";
            }
        }
        return 0;
    }

    if (cmd == "trial" || cmd == "trials") {
        QString sub = "list";
        int trialId = -1;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) == "--json")
                continue;
            const QString tok = args.at(i).toLower();
            if (tok == "list" || tok == "start") {
                sub = tok;
            } else {
                bool ok = false;
                const int parsed = tok.toInt(&ok);
                if (ok) trialId = parsed;
            }
        }
        if (sub == "start") {
            if (!backend.startRankTrial(trialId)) {
                err << backend.statusMessage() << "\n";
                return 1;
            }
            if (jsonMode) {
                QJsonObject obj;
                obj["ok"] = true;
                obj["message"] = backend.statusMessage();
                obj["trials"] = QJsonArray::fromVariantList(backend.rankTrials());
                out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
            } else {
                out << backend.statusMessage() << "\n";
            }
            return 0;
        }
        const QVariantList trials = backend.rankTrials();
        if (jsonMode) {
            QJsonObject obj;
            obj["rank"] = backend.rank();
            obj["level"] = backend.level();
            obj["trials"] = QJsonArray::fromVariantList(trials);
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            for (const QVariant &tv : trials) {
                const QVariantMap tm = tv.toMap();
                out << QString("#%1 | Rank %2 -> %3 | [%4] %5 | %6 | +%7 XP\n")
                           .arg(tm.value("id").toInt())
                           .arg(tm.value("fromRank").toString())
                           .arg(tm.value("toRank").toString())
                           .arg(tm.value("status").toString().toUpper())
                           .arg(tm.value("title").toString())
                           .arg(tm.value("requirementSummary").toString())
                           .arg(tm.value("xpReward").toInt());
            }
        }
        return 0;
    }

    if (cmd == "perk" || cmd == "perks") {
        QStringList cleanArgs;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) != "--json")
                cleanArgs.append(args.at(i));
        }
        if (cleanArgs.isEmpty() || cleanArgs.first().toLower() == "list") {
            const QVariantList perks = backend.skillPerks();
            if (jsonMode) {
                QJsonObject obj;
                obj["perks"] = QJsonArray::fromVariantList(perks);
                out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
            } else if (perks.isEmpty()) {
                out << "No skill perks configured (run `levelup perk <skill> <10|25|50> <reward>`)\n";
            } else {
                for (const QVariant &pv : perks) {
                    const QVariantMap pm = pv.toMap();
                    out << QString("#%1 Lv.%2 [%3]: %4\n")
                               .arg(pm.value("skill").toString())
                               .arg(pm.value("atLevel").toInt())
                               .arg(pm.value("unlocked").toBool() ? "UNLOCKED" : "LOCKED")
                               .arg(pm.value("reward").toString());
                }
            }
            return 0;
        }
        if (cleanArgs.size() < 3) {
            err << "Usage: levelup perk <skill> <10|25|50> <reward>\n";
            return 1;
        }
        const QString skillName = cleanArgs.at(0);
        bool okLvl = false;
        const int atLevel = cleanArgs.at(1).toInt(&okLvl);
        const QString reward = cleanArgs.mid(2).join(' ');
        if (!okLvl || !backend.setSkillPerk(skillName, atLevel, reward)) {
            err << backend.statusMessage() << "\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["message"] = backend.statusMessage();
            obj["perks"] = QJsonArray::fromVariantList(backend.skillPerks());
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << backend.statusMessage() << "\n";
        }
        return 0;
    }

    if (cmd == "audio") {
        const QString sub = args.value(2).toLower();
        bool ok = false;
        if (sub == "toggle" || sub == "play" || sub == "pause")
            ok = backend.cliampTogglePlay();
        else if (sub == "next")
            ok = backend.cliampNext();
        else if (sub == "prev")
            ok = backend.cliampPrev();
        else if (sub == "blanket")
            ok = backend.blanketTogglePlay();
        if (!ok) {
            err << "Audio command failed\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["audio_summary"] = backend.audioSummaryLabel();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        }
        return 0;
    }

    if (cmd == "checkin") {
        QList<int> nums;
        QStringList intentionParts;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) == "--json")
                continue;
            bool okNum = false;
            const int val = args.at(i).toInt(&okNum);
            if (okNum && nums.size() < 2) {
                nums.append(val);
            } else {
                intentionParts.append(args.at(i));
            }
        }
        if (nums.size() == 2) {
            if (!backend.submitMorningCheckin(nums.at(0), nums.at(1), intentionParts.join(' '))) {
                err << "Failed to save morning check-in\n";
                return 1;
            }
        } else if (!nums.isEmpty()) {
            err << "Usage: levelup checkin [<sleep 1-5> <energy 1-5> [intention...]] [--json]\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["checked_in"] = backend.todayCheckedIn();
            obj["sleep_score"] = backend.todaySleepScore();
            obj["energy_score"] = backend.todayEnergyScore();
            obj["intention"] = backend.todayIntention();
            obj["summary"] = backend.todayCheckinSummary();
            obj["guna_state"] = backend.gunaState();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << (backend.todayCheckedIn() ? backend.todayCheckinSummary() : QStringLiteral("No morning check-in logged today")) << "\n";
        }
        return 0;
    }

    if (cmd == "export") {
        QString targetPath;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) != "--json" && targetPath.isEmpty())
                targetPath = args.at(i);
        }
        const QString exported = backend.exportMarkdownJournal(targetPath);
        if (exported.isEmpty()) {
            err << "Failed to export Markdown journal\n";
            return 1;
        }
        if (jsonMode) {
            QJsonObject obj;
            obj["ok"] = true;
            obj["path"] = exported;
            obj["message"] = backend.statusMessage();
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << backend.statusMessage() << "\n";
        }
        return 0;
    }

    if (cmd == "view" || cmd == "views" || cmd == "drishti") {
        const QString sub = (args.size() > 2 && !args.at(2).startsWith("--")) ? args.at(2).toLower() : QStringLiteral("list");
        if (sub == "add") {
            QStringList pos;
            for (int i = 3; i < args.size(); ++i) {
                if (args.at(i) != "--json")
                    pos.append(args.at(i));
            }
            if (pos.size() < 2) {
                err << "Usage: levelup view add <name> <query>\n";
                return 1;
            }
            const QString name = pos.at(0);
            const QString query = pos.mid(1).join(' ');
            if (!backend.addView(name, query)) {
                err << (backend.errorMessage().isEmpty() ? QStringLiteral("Could not create view") : backend.errorMessage()) << "\n";
                return 1;
            }
            if (jsonMode) {
                QJsonObject obj;
                obj["ok"] = true;
                obj["name"] = name;
                obj["query"] = query;
                out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
            } else {
                out << backend.statusMessage() << "\n";
            }
            return 0;
        }
        if (sub == "remove" || sub == "rm" || sub == "delete") {
            const int vid = (args.size() > 3) ? args.at(3).toInt() : -1;
            if (vid <= 0 || !backend.deleteView(vid)) {
                err << "Could not remove view #" << vid << "\n";
                return 1;
            }
            out << "Removed view #" << vid << "\n";
            return 0;
        }
        const QVariantList views = backend.views();
        if (jsonMode) {
            QJsonObject obj;
            obj["limit"] = backend.drishtiSlotLimit();
            obj["views"] = QJsonArray::fromVariantList(views);
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else if (views.isEmpty()) {
            out << "No saved Drishti views (slots: 0/" << backend.drishtiSlotLimit() << ")\n";
        } else {
            out << "Drishti views (" << views.size() << "/" << backend.drishtiSlotLimit() << "):\n";
            for (const QVariant &v : views) {
                const QVariantMap vm = v.toMap();
                out << QString("  #%1  %2  [%3]\n").arg(vm.value("id").toInt()).arg(vm.value("name").toString(), vm.value("query").toString());
            }
        }
        return 0;
    }

    if (cmd == "playbook" || cmd == "sutra") {
        const QString sub = (args.size() > 2 && !args.at(2).startsWith("--")) ? args.at(2).toLower() : QStringLiteral("list");
        if (sub == "add") {
            QString kind = QStringLiteral("actionable");
            QString source;
            QString guna = QStringLiteral("any");
            QStringList pos;
            for (int i = 3; i < args.size(); ++i) {
                const QString a = args.at(i);
                if (a == "--json") continue;
                if (a == "--idea") { kind = QStringLiteral("idea"); continue; }
                if (a == "--actionable") { kind = QStringLiteral("actionable"); continue; }
                if (a == "--kind" && i + 1 < args.size()) { kind = args.at(++i); continue; }
                if (a == "--source" && i + 1 < args.size()) { source = args.at(++i); continue; }
                if (a == "--guna" && i + 1 < args.size()) { guna = args.at(++i); continue; }
                pos.append(a);
            }
            if (pos.size() < 2) {
                err << "Usage: levelup playbook add [--actionable|--idea] [--source <src>] [--guna <guna>] <title> <body> [--json]\n";
                return 1;
            }
            const QString title = pos.at(0);
            const QString body = pos.mid(1).join(' ');
            if (!backend.addPlaybookEntry(kind, title, body, source, guna)) {
                err << (backend.errorMessage().isEmpty() ? QStringLiteral("Could not add playbook entry") : backend.errorMessage()) << "\n";
                return 1;
            }
            if (jsonMode) {
                QJsonObject obj;
                obj["ok"] = true;
                obj["message"] = backend.statusMessage();
                out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
            } else {
                out << backend.statusMessage() << "\n";
            }
            return 0;
        }

        bool randomOnly = (sub == "random");
        QString filterKind;
        QString filterGuna;
        for (int i = 2; i < args.size(); ++i) {
            const QString a = args.at(i);
            if (a == "--random") randomOnly = true;
            else if (a == "--actionable") filterKind = QStringLiteral("actionable");
            else if (a == "--idea") filterKind = QStringLiteral("idea");
            else if (a == "--tamas") filterGuna = QStringLiteral("Tamas");
            else if (a == "--rajas") filterGuna = QStringLiteral("Rajas");
            else if (a == "--sattva") filterGuna = QStringLiteral("Sattva");
        }

        if (randomOnly) {
            const QVariantMap tip = backend.randomPlaybookTip(filterKind, filterGuna);
            if (jsonMode) {
                out << QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(tip)).toJson(QJsonDocument::Compact)) << "\n";
            } else if (tip.isEmpty()) {
                out << "No matching playbook tips.\n";
            } else {
                out << "[" << tip.value("kind").toString().toUpper() << "] "
                    << tip.value("title").toString() << " (" << tip.value("source").toString() << ")\n"
                    << tip.value("body").toString() << "\n";
            }
            return 0;
        }

        QVariantList filtered;
        for (const QVariant &v : backend.playbookEntries()) {
            const QVariantMap em = v.toMap();
            if (em.value("muted").toBool()) continue;
            if (!filterKind.isEmpty() && em.value("kind").toString() != filterKind) continue;
            if (!filterGuna.isEmpty()) {
                const QStringList gunas = em.value("gunas").toStringList();
                if (!gunas.contains(filterGuna, Qt::CaseInsensitive) && !gunas.contains("any", Qt::CaseInsensitive))
                    continue;
            }
            filtered.append(em);
        }

        if (jsonMode) {
            QJsonObject obj;
            obj["guna_state"] = backend.gunaState();
            obj["tamas_tip"] = QJsonObject::fromVariantMap(backend.tamasTip());
            obj["entries"] = QJsonArray::fromVariantList(filtered);
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << "Playbook (" << filtered.size() << " entries):\n";
            for (const QVariant &v : filtered) {
                const QVariantMap em = v.toMap();
                out << QString("  [%1] %2 — %3 (%4)\n")
                    .arg(em.value("kind").toString().toUpper(),
                         em.value("title").toString(),
                         em.value("body").toString(),
                         em.value("source").toString());
            }
        }
        return 0;
    }

    err << "Unknown command: " << cmd << "\n";
    return 1;
}
} // namespace

int main(int argc, char *argv[]) {
    bool widgetMode = false;
    bool captureMode = false;
    if (argc > 1) {
        const QString firstArg = QString::fromUtf8(argv[1]);
        if (firstArg == "--widget" || firstArg == "widget" || firstArg == "--popover" || firstArg == "popover") {
            widgetMode = true;
        } else if (firstArg == "--capture" || firstArg == "capture") {
            captureMode = true;
        } else if (firstArg != "open" && firstArg != "tui" && !firstArg.startsWith("-")) {
            qputenv("QT_QPA_PLATFORM", "offscreen");
            QGuiApplication app(argc, argv);
            return runCli(app.arguments());
        }
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("levelup");
    app.setApplicationVersion("0.1.0");

    // Matches the window to levelup.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("levelup");
    app.setWindowIcon(QIcon::fromTheme("levelup"));

    QQuickStyle::setStyle("Basic");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    const QString qmlEntry = captureMode
        ? QStringLiteral("qrc:/Capture.qml")
        : (widgetMode ? QStringLiteral("qrc:/Widget.qml") : QStringLiteral("qrc:/Main.qml"));
    engine.load(QUrl(qmlEntry));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
