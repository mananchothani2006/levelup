#include <QDate>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

class LevelUpTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle("Material");
    }

    void qmlAutocompleteStages()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("levelup.db"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        QObject *win = engine.rootObjects().first();
        QVariant ghost;

        // 1. Empty -> Quest title...
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "")));
        QCOMPARE(ghost.toString(), QString("Quest title..."));

        // 2. After typing quest title -> Category syntax appears first
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML")));
        QCOMPARE(ghost.toString(), QString(" @academics | @work | @health | @personal | @selfgrowth"));

        // 3. Partial category -> completes category
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @w")));
        QCOMPARE(ghost.toString(), QString("ork"));

        // 4. Category finished -> Difficulty syntax appears next
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work")));
        QCOMPARE(ghost.toString(), QString(" !easy | !med | !hard | !epic"));

        // 5. Partial difficulty -> completes difficulty
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !h")));
        QCOMPARE(ghost.toString(), QString("ard"));

        // 6. Difficulty finished -> Time syntax appears next
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !hard")));
        QCOMPARE(ghost.toString(), QString(" ~15m | ~30m | ~45m | ~1h | ~90m"));

        // 7. Time finished -> Deadline syntax appears next
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !hard ~45m")));
        QCOMPARE(ghost.toString(), QString(" ^today | ^tomorrow | ^fri | ^3d | #skill | &arc"));

        // 8. Partial deadline -> completes deadline
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !hard ~45m ^to")));
        QCOMPARE(ghost.toString(), QString("day  (^tomorrow)"));

        // 9. Deadline finished -> Skill & Arc syntax appears next
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !hard ~45m ^today")));
        QCOMPARE(ghost.toString(), QString(" #skill | &arc"));

        // 10. Skill finished -> Arc syntax appears last
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !hard ~45m ^today #ml")));
        QCOMPARE(ghost.toString(), QString(" &arc"));
    }

    void qmlTabCompletionAndCycling()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("levelup.db"));

        // Seed an existing skill #rust so #ru autocompletes to #rust
        QVERIFY(backend.addTask("Initial setup @work !easy ~15m #rust"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        QObject *win = engine.rootObjects().first();
        QObject *taskInput = win->findChild<QObject *>("taskInput");
        QVERIFY(taskInput != nullptr);

        // Type quest title and press Tab -> appends @academics, second Tab cycles to @work
        taskInput->setProperty("text", "Write paper");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @academics"));

        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work"));

        // Add space and press Tab -> appends !med, second Tab cycles to !hard
        taskInput->setProperty("text", "Write paper @work ");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work !med"));

        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work !hard"));

        // Add space and press Tab -> appends ~30m, second Tab cycles to ~45m
        taskInput->setProperty("text", "Write paper @work !hard ");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work !hard ~30m"));

        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work !hard ~45m"));

        // Add space and press Tab -> appends ^today, second Tab cycles to ^tomorrow
        taskInput->setProperty("text", "Write paper @work !hard ~45m ");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work !hard ~45m ^today"));

        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work !hard ~45m ^tomorrow"));

        // Type partial existing skill #ru and press Tab -> completes #rust
        taskInput->setProperty("text", "Write paper @work !hard ~45m ^tomorrow #ru");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @work !hard ~45m ^tomorrow #rust"));
    }

    void parserHandlesSyntaxAndEdgeCases()
    {
        const QDate refDate(2026, 11, 13); // Friday
        const ParsedTask parsed = Backend::parseTaskString("Study OS @academics !hard ~45m ^3d #os #cs #os", refDate);
        QCOMPARE(parsed.title, QString("Study OS"));
        QCOMPARE(parsed.categoryId, 1);
        QCOMPARE(parsed.difficulty, QString("hard"));
        QCOMPARE(parsed.estimatedMinutes, 45);
        QCOMPARE(parsed.deadline, QString("2026-11-16"));
        QCOMPARE(parsed.skills, QStringList({"os", "cs"})); // deduplicated

        // Hours syntax, weekday syntax, and self-growth category
        const ParsedTask parsed2 = Backend::parseTaskString("Meditate @self-growth !epic ~1.5h ^fri", refDate);
        QCOMPARE(parsed2.title, QString("Meditate"));
        QCOMPARE(parsed2.categoryId, 5);
        QCOMPARE(parsed2.difficulty, QString("epic"));
        QCOMPARE(parsed2.estimatedMinutes, 90);
        QCOMPARE(parsed2.deadline, QString("2026-11-20")); // Next Friday (+7 days)

        // Saturday from Friday is +1 day; Monday from Friday is +3 days; 2w is +14 days
        QCOMPARE(Backend::parseDeadlineToken("^sat", refDate), QString("2026-11-14"));
        QCOMPARE(Backend::parseDeadlineToken("^mon", refDate), QString("2026-11-16"));
        QCOMPARE(Backend::parseDeadlineToken("^2w", refDate), QString("2026-11-27"));
        QCOMPARE(Backend::parseDeadlineToken("^2026-12-01", refDate), QString("2026-12-01"));

        // Invalid deadlines return empty
        QVERIFY(Backend::parseDeadlineToken("^invalid", refDate).isEmpty());
        QVERIFY(Backend::parseDeadlineToken("^2026-02-30", refDate).isEmpty());

        // Only tags -> Untitled Task
        const ParsedTask untitled = Backend::parseTaskString("@health !easy ~10m", refDate);
        QCOMPARE(untitled.title, QString("Untitled Task"));
        QCOMPARE(untitled.categoryId, 3);
    }

    void deadlineFormattingLabels()
    {
        const QDate refDate(2026, 11, 13);
        QCOMPARE(Backend::formatDeadlineLabel("2026-11-13", refDate), QString("Today"));
        QCOMPARE(Backend::formatDeadlineLabel("2026-11-14", refDate), QString("Tomorrow"));
        QCOMPARE(Backend::formatDeadlineLabel("2026-11-16", refDate), QString("^3d"));
        QCOMPARE(Backend::formatDeadlineLabel("2026-11-10", refDate), QString("Late 3d"));
        QCOMPARE(Backend::formatDeadlineLabel("2026-12-05", refDate), QDate(2026, 12, 5).toString("MMM d"));
    }

    void urgencySortingOrder()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        QVERIFY(backend.addTask("No deadline easy @personal !easy ~15m"));
        QVERIFY(backend.addTask("Due in 3 days @work !med ~30m ^3d"));
        QVERIFY(backend.addTask("Due today @academics !hard ~45m ^today"));
        QVERIFY(backend.addTask("Due tomorrow @health !epic ~60m ^tomorrow"));
        QVERIFY(backend.addTask("No deadline epic @work !epic ~60m"));

        const QVariantList tasks = backend.tasks();
        QCOMPARE(tasks.size(), 5);
        QCOMPARE(tasks.at(0).toMap().value("title").toString(), QString("Due today"));
        QCOMPARE(tasks.at(1).toMap().value("title").toString(), QString("Due tomorrow"));
        QCOMPARE(tasks.at(2).toMap().value("title").toString(), QString("Due in 3 days"));
        QCOMPARE(tasks.at(3).toMap().value("title").toString(), QString("No deadline epic"));
        QCOMPARE(tasks.at(4).toMap().value("title").toString(), QString("No deadline easy"));
    }

    void modifiersAllEightAttributes()
    {
        QMap<QString, int> attrs;
        attrs["FOCUS"] = 30;
        attrs["INT"] = 50;
        attrs["STRENGTH"] = 20;
        attrs["DISCIPLINE"] = 10;
        attrs["VITALITY"] = 10;
        attrs["CREATIVITY"] = 20;
        attrs["MASTERY"] = 30;
        attrs["WISDOM"] = 20;

        const Modifiers mods = Backend::computeModifiers(attrs);
        QCOMPARE(mods.fatigueThreshold, 7);       // 5 + 30/15
        QCOMPARE(mods.maxDurationFactor, 3.0);    // 2.0 + min(1.0, 50*0.02)
        QCOMPARE(mods.hardEpicBonusPct, 10.0);    // 20 * 0.5%
        QCOMPARE(mods.onTimeBonusPct, 15);        // 10 + 10/2
        QCOMPARE(mods.earlyBonusPct, 25);         // 20 + 10/2
        QCOMPARE(mods.comebackMultiplier, 1.35);  // 1.25 + 10*0.01
        QCOMPARE(mods.noveltyBonusPct, 25);       // 15 + 20/2
        QCOMPARE(mods.skillXpPerLevel, 70);       // 100 - 30
        QCOMPARE(mods.wisdomBonusPct, 6.0);       // 20 * 0.3%

        // Verify INT raises duration cap on a 4-hour (240m) deep-work quest
        const int cappedDeepXp = Backend::calculateTaskXp("med", 240, 0, Modifiers{}); // capped at 2.0x -> 70
        Modifiers intOnly;
        intOnly.maxDurationFactor = 3.0;
        const int uncappedDeepXp = Backend::calculateTaskXp("med", 240, 0, intOnly);  // sqrt(8)=2.828x -> 98
        QCOMPARE(cappedDeepXp, 70);
        QVERIFY(uncappedDeepXp > cappedDeepXp);

        // Verify FOCUS shifts fatigue wall and STRENGTH buffs hard/epic
        const int baseHardAt5 = Backend::calculateTaskXp("hard", 30, 5, Modifiers{});
        const int buffedHardAt5 = Backend::calculateTaskXp("hard", 30, 5, mods);
        QVERIFY(buffedHardAt5 > baseHardAt5);

        // Verify effect labels are non-empty for all 8 attributes
        const QStringList attrNames = {"FOCUS", "INT", "STRENGTH", "DISCIPLINE", "VITALITY", "CREATIVITY", "MASTERY", "WISDOM"};
        for (const QString &name : attrNames) {
            QVERIFY(!Backend::attributeEffectLabel(name, mods).isEmpty());
        }
    }

    void deadlineBonusesEarlyOnTimeAndLateNonPunitive()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        // 1. Base quest with no deadline (med, 30m -> 35 XP)
        QVERIFY(backend.addTask("Normal quest @personal !med ~30m"));
        const int normalId = backend.tasks().at(backend.selectedIndex()).toMap().value("id").toInt();
        QCOMPARE(backend.tasks().at(backend.selectedIndex()).toMap().value("xpReward").toInt(), 35);
        QVERIFY(backend.completeTask(normalId));
        QCOMPARE(backend.totalXp(), 35);
        QVERIFY(backend.undoLastEvent());
        QVERIFY(backend.deleteTask(normalId));

        // 2. On-time quest (^today -> +10% of 35 = 39 XP)
        QVERIFY(backend.addTask("Today quest @personal !med ~30m ^today"));
        const int todayId = backend.tasks().at(backend.selectedIndex()).toMap().value("id").toInt();
        const int todayPreview = backend.tasks().at(backend.selectedIndex()).toMap().value("xpReward").toInt();
        QCOMPARE(todayPreview, 39);
        QVERIFY(backend.completeTask(todayId));
        QCOMPARE(backend.totalXp(), todayPreview);
        QVERIFY(backend.undoLastEvent());
        QVERIFY(backend.deleteTask(todayId));

        // 3. Early quest (^tomorrow -> +20% of 35 = 42 XP)
        QVERIFY(backend.addTask("Early quest @personal !med ~30m ^tomorrow"));
        const int earlyId = backend.tasks().at(backend.selectedIndex()).toMap().value("id").toInt();
        const int earlyPreview = backend.tasks().at(backend.selectedIndex()).toMap().value("xpReward").toInt();
        QCOMPARE(earlyPreview, 42);
        QVERIFY(backend.completeTask(earlyId));
        QCOMPARE(backend.totalXp(), earlyPreview);
        QVERIFY(backend.undoLastEvent());
        QVERIFY(backend.deleteTask(earlyId));

        // 4. Overdue quest (^2020-01-01 -> no penalty, full 35 XP)
        QVERIFY(backend.addTask("Late quest @personal !med ~30m ^2020-01-01"));
        const int lateId = backend.tasks().at(backend.selectedIndex()).toMap().value("id").toInt();
        const int latePreview = backend.tasks().at(backend.selectedIndex()).toMap().value("xpReward").toInt();
        QCOMPARE(latePreview, 35);
        QVERIFY(backend.completeTask(lateId));
        QCOMPARE(backend.totalXp(), 35);
    }

    void noveltyBonusAndMasterySkillLeveling()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // First quest with brand-new skill #CUDA gets +15% novelty bonus (35 * 1.15 = 40 XP)
        QVERIFY(backend.addTask("Write kernel 1 @work !med ~30m #cuda"));
        const int id1 = backend.tasks().first().toMap().value("id").toInt();
        QCOMPARE(backend.tasks().first().toMap().value("xpReward").toInt(), 40);
        QVERIFY(backend.completeTask(id1));
        QCOMPARE(backend.totalXp(), 40);

        // Second quest with #CUDA (now xp > 0) does NOT get novelty bonus
        QVERIFY(backend.addTask("Write kernel 2 @work !med ~30m #cuda"));
        QCOMPARE(backend.tasks().first().toMap().value("xpReward").toInt(), 35);
    }

    void rhythmRollingWindowRestDaysAndComeback()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        {
            Backend setup(dbFile);
        }

        // Seed an active day 4 days ago in day_state, leaving -2 and -1 idle
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "seed_comeback");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'active')");
            q.addBindValue(QDate::currentDate().addDays(-4).toString(Qt::ISODate));
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("seed_comeback");

        Backend backend(dbFile);
        QCOMPARE(backend.rhythmDays(), 1);
        QVERIFY(backend.comebackActive());

        // First 3 quests today get comeback multiplier (35 * 1.25 = 44 XP)
        for (int i = 0; i < 3; ++i) {
            QVERIFY(backend.comebackActive());
            QVERIFY(backend.addTask(QString("Comeback quest %1 @personal !med ~30m").arg(i)));
            const int tid = backend.tasks().first().toMap().value("id").toInt();
            QCOMPARE(backend.tasks().first().toMap().value("xpReward").toInt(), 44);
            QVERIFY(backend.completeTask(tid));
        }

        // After 3 completed quests today, comebackActive turns off
        QVERIFY(!backend.comebackActive());
        QCOMPARE(backend.rhythmDays(), 2); // 4 days ago + today
    }

    void v1DatabaseMigrationAndIdempotency()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("legacy_v1.db");

        // Create a v1 schema without modifiers_json or day_state
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "legacy_setup");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("CREATE TABLE xp_events ("
                           "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                           "  task_id INTEGER,"
                           "  quest_id INTEGER,"
                           "  event_type TEXT NOT NULL,"
                           "  xp_amount INTEGER NOT NULL,"
                           "  attribute_gains TEXT NOT NULL,"
                           "  timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                           ");"));
            QVERIFY(q.exec("INSERT INTO xp_events (event_type, xp_amount, attribute_gains) "
                           "VALUES ('task_complete', 35, '{\"INT\":2}');"));
            db.close();
        }
        QSqlDatabase::removeDatabase("legacy_setup");

        // First open runs migration cleanly
        {
            Backend b1(dbFile);
            QVERIFY(b1.errorMessage().isEmpty());
            const QVariantMap sim = b1.simulateReplay();
            QCOMPARE(sim.value("events_replayed").toInt(), 1);
            QCOMPARE(sim.value("recorded_xp_sum").toInt(), 35);
        }

        // Second open is idempotent
        {
            Backend b2(dbFile);
            QVERIFY(b2.errorMessage().isEmpty());
        }
    }

    void addCompleteAndExactUndoRollback()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.rank(), QString("E"));
        QCOMPARE(backend.totalXp(), 0);
        QCOMPARE(backend.taskCount(), 0);
        QCOMPARE(backend.rhythmDays(), 0);

        QVERIFY(backend.addTask("Build kernel module @work !epic ~60m ^tomorrow #linux"));
        QCOMPARE(backend.taskCount(), 1);
        QCOMPARE(backend.selectedIndex(), 0);
        QCOMPARE(backend.tasks().first().toMap().value("deadlineLabel").toString(), QString("Tomorrow"));

        QVERIFY(backend.completeSelectedTask());
        QCOMPARE(backend.taskCount(), 0);
        QVERIFY(backend.level() >= 2);
        QVERIFY(backend.skills().size() == 1);
        QCOMPARE(backend.rhythmDays(), 1);

        const QVariantMap sim = backend.simulateReplay();
        QCOMPARE(sim.value("events_replayed").toInt(), 1);
        QVERIFY(sim.value("recorded_xp_sum").toInt() > sim.value("baseline_xp_sum").toInt());

        // Undo rolls back level, XP, task status, skill XP, and today's rhythm day
        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.totalXp(), 0);
        QCOMPARE(backend.taskCount(), 1);
        QCOMPARE(backend.rhythmDays(), 0);
        QCOMPARE(backend.skills().first().toMap().value("xp").toInt(), 0);
    }

    void dhyanaSessionLifecycleAndPauseExclusion()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        QVERIFY(backend.addTask("Deep focus quest @academics !hard ~30m"));
        const int taskId = backend.tasks().first().toMap().value("id").toInt();

        // Start quest session
        QVERIFY(backend.startQuestSession(taskId));
        QVERIFY(backend.dhyanaActive());
        QVERIFY(!backend.dhyanaPaused());
        QCOMPARE(backend.dhyanaTaskId(), taskId);
        QCOMPARE(backend.dhyanaMode(), QString("timed"));
        QCOMPARE(backend.dhyanaTargetSecs(), 1800);

        // Pause and resume
        QVERIFY(backend.togglePauseSession());
        QVERIFY(backend.dhyanaPaused());
        QVERIFY(backend.togglePauseSession());
        QVERIFY(!backend.dhyanaPaused());

        // Backdate session start by 2400s and insert a 300s pause -> 2100s active (overtime on 1800s target!)
        const int sessionId = backend.dhyanaSessionId();
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "dhyana_backdate");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE dhyana_sessions SET started_at = ? WHERE id = ?");
            q.addBindValue(now - 2400);
            q.addBindValue(sessionId);
            QVERIFY(q.exec());

            q.prepare("INSERT INTO dhyana_pauses (session_id, paused_at, resumed_at) VALUES (?, ?, ?)");
            q.addBindValue(sessionId);
            q.addBindValue(now - 1000);
            q.addBindValue(now - 700); // 300s paused
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("dhyana_backdate");

        backend.refresh();
        QVERIFY(backend.dhyanaElapsedSecs() >= 2099 && backend.dhyanaElapsedSecs() <= 2102);
        QVERIFY(backend.dhyanaOvertime());
        QVERIFY(backend.dhyanaFormattedTime().startsWith("+05:"));

        // Stop session with explicit 1200s (20m) and verify task tracked_secs and recentSessions ledger
        QVERIFY(backend.stopSession(taskId, 1200));
        QVERIFY(!backend.dhyanaActive());
        QCOMPARE(backend.tasks().first().toMap().value("trackedSecs").toInt(), 1200);
        QCOMPARE(backend.tasks().first().toMap().value("trackedLabel").toString(), QString("20m"));
        QCOMPARE(backend.recentSessions().size(), 1);
        QCOMPARE(backend.recentSessions().first().toMap().value("activeSecs").toInt(), 1200);
    }

    void effectiveTimeFocusPromptAndXpScaling()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        // 1. Add a 20m quest; log 25m (1500s <= 1.5x of 1200s = 1800s) -> no focus prompt needed
        QVERIFY(backend.addTask("Write unit tests @work !med ~20m"));
        const int id1 = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(id1));
        QVERIFY(backend.stopSession(id1, 1500));
        QVERIFY(!backend.needsFocusPrompt(id1));

        // Log another 10m (total 2100s = 35m > 1800s) -> needsFocusPrompt is now true!
        QVERIFY(backend.startQuestSession(id1));
        QVERIFY(backend.stopSession(id1, 600));
        QVERIFY(backend.needsFocusPrompt(id1));
        QVERIFY(backend.deleteTask(id1));

        // 2. Compare XP scaling across Focus Rating choices on a 60m tracked quest:
        //    - Drifted (50% waste on 60m tracked -> 30m effective -> 35 XP)
        QVERIFY(backend.addTask("Drifted quest @personal !med ~30m"));
        const int driftedId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(driftedId));
        QVERIFY(backend.stopSession(driftedId, 3600)); // 60m tracked
        QVERIFY(backend.completeTaskWithFocus(driftedId, "waste_pct", 50.0));
        QCOMPARE(backend.totalXp(), 35); // 30m effective -> 35 XP
        QVERIFY(backend.undoLastEvent());
        QVERIFY(backend.deleteTask(driftedId));

        //    - Focused (0% waste on 60m tracked -> 60m effective -> floor(35 * sqrt(60/30)) = 49 XP)
        QVERIFY(backend.addTask("Focused quest @personal !med ~30m"));
        const int focusedId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(focusedId));
        QVERIFY(backend.stopSession(focusedId, 3600)); // 60m tracked
        QVERIFY(backend.completeTaskWithFocus(focusedId, "tracked", 0.0));
        QCOMPARE(backend.totalXp(), 49);
        QVERIFY(backend.undoLastEvent());
        QVERIFY(backend.deleteTask(focusedId));

        //    - Manual override (90m effective -> floor(35 * sqrt(90/30)) = 60 XP)
        QVERIFY(backend.addTask("Manual quest @personal !med ~30m"));
        const int manualId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.completeTaskWithFocus(manualId, "manual", 90.0));
        QCOMPARE(backend.totalXp(), 60);
    }

    void suggestedMinutesMedianAndFallbackChain()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("levelup.db"));

        // Fewer than 3 samples -> returns 0
        QCOMPARE(backend.suggestedMinutesFor(1, "hard"), 0);

        // Complete 3 @academics !hard quests with effective durations 40m, 50m, and 120m (outlier)
        const QList<int> durations = {40, 50, 120};
        for (int i = 0; i < durations.size(); ++i) {
            QVERIFY(backend.addTask(QString("Problem set %1 @academics !hard ~30m").arg(i + 1)));
            const int tid = backend.tasks().first().toMap().value("id").toInt();
            QVERIFY(backend.completeTaskWithFocus(tid, "manual", durations.at(i)));
        }

        // Tier 1: (category=1, difficulty='hard') median of {40, 50, 120} is 50 (resistant to 120m outlier!)
        QCOMPARE(backend.suggestedMinutesFor(1, "hard"), 50);

        // Tier 2 fallback: (category=1, difficulty='easy') has 0 samples, so it falls back to category=1 median (50)
        QCOMPARE(backend.suggestedMinutesFor(1, "easy"), 50);

        // Unrelated category (Work = 2) still has < 3 samples -> 0
        QCOMPARE(backend.suggestedMinutesFor(2, "hard"), 0);

        // Verify suggestionHintForInput surfaces the median and sample count
        const QString hint = backend.suggestionHintForInput("Study compilers @academics !hard");
        QVERIFY(hint.contains("~50m"));
        QVERIFY(hint.contains("median of 3"));

        // Verify QML ghost autocomplete and Tab completion use the suggested ~50m
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        QObject *win = engine.rootObjects().first();
        QVariant ghost;
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost),
                                          Q_ARG(QVariant, "Study compilers @academics !hard")));
        QCOMPARE(ghost.toString(), QString(" ~50m (suggested) | ~15m | ~30m | ~45m | ~1h"));

        QObject *taskInput = win->findChild<QObject *>("taskInput");
        QVERIFY(taskInput != nullptr);
        taskInput->setProperty("text", "Study compilers @academics !hard ");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Study compilers @academics !hard ~50m"));
    }

    void dhyanaCrashRecoveryAndUnassignedAssignAtStop()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        int sessionId = -1;
        int taskId = -1;

        {
            Backend b1(dbFile);
            QVERIFY(b1.addTask("Target quest for unassigned focus @work !med ~30m"));
            taskId = b1.tasks().first().toMap().value("id").toInt();
            QVERIFY(b1.startScreenSession("endless", 0, -1));
            QVERIFY(b1.dhyanaActive());
            QCOMPARE(b1.dhyanaTaskId(), -1);
            sessionId = b1.dhyanaSessionId();
        }

        // Backdate started_at by 1500s (25m) while Backend is closed
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "crash_recovery_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE dhyana_sessions SET started_at = ? WHERE id = ?");
            q.addBindValue(QDateTime::currentSecsSinceEpoch() - 1500);
            q.addBindValue(sessionId);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("crash_recovery_seed");

        // Reopen Backend -> automatically recovers active session from SQLite timestamps
        Backend b2(dbFile);
        QVERIFY(b2.dhyanaActive());
        QCOMPARE(b2.dhyanaSessionId(), sessionId);
        QCOMPARE(b2.dhyanaMode(), QString("endless"));
        QVERIFY(b2.dhyanaElapsedSecs() >= 1499);
        QVERIFY(b2.dhyanaFormattedTime().startsWith("25:"));

        // Assign the unassigned session to taskId at stop
        QVERIFY(b2.stopSession(taskId));
        QVERIFY(!b2.dhyanaActive());
        QVERIFY(b2.tasks().first().toMap().value("trackedSecs").toInt() >= 1499);
        QVERIFY(b2.statusMessage().contains("Target quest for unassigned focus"));
    }

    void dhyanaRemainingTargetAndQuestDeletionSafety()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        QVERIFY(backend.addTask("Multi-session quest @academics !med ~30m"));
        const int taskId = backend.tasks().first().toMap().value("id").toInt();

        // Session 1: log 20m (1200s) on a 30m (1800s) quest
        QVERIFY(backend.startQuestSession(taskId));
        QCOMPARE(backend.dhyanaTargetSecs(), 1800);
        QVERIFY(backend.stopSession(taskId, 1200));
        QCOMPARE(backend.tasks().first().toMap().value("trackedSecs").toInt(), 1200);

        // Session 2 on the same quest -> targetSecs should be the remaining 10m (600s)!
        QVERIFY(backend.startQuestSession(taskId));
        QCOMPARE(backend.dhyanaTargetSecs(), 600);

        // Deleting the quest while its timer is running must cleanly close the timer (not leave an orphan)
        QVERIFY(backend.deleteTask(taskId));
        QVERIFY(!backend.dhyanaActive());
        QCOMPARE(backend.taskCount(), 0);
    }

    void qmlFocusCheckModalAndOneKeyCompletion()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("levelup.db"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *win = engine.rootObjects().first();

        // 1. Quest within 1.5x estimate completes immediately in 1 step without opening focusPromptTaskId
        QVERIFY(backend.addTask("Fast quest @work !med ~20m"));
        const int fastId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(fastId));
        QVERIFY(backend.stopSession(fastId, 1200)); // 20m <= 30m (1.5x)
        QVERIFY(QMetaObject::invokeMethod(win, "requestCompleteSelected"));
        QCOMPARE(win->property("focusPromptTaskId").toInt(), -1);
        QCOMPARE(backend.taskCount(), 0);
        QVERIFY(backend.undoLastEvent());
        QVERIFY(backend.deleteTask(fastId));

        // 2. Quest exceeding 1.5x estimate opens the 1-Key Focus Check modal (focusPromptTaskId == slowId)
        QVERIFY(backend.addTask("Overtime quest @personal !med ~20m"));
        const int slowId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(slowId));
        QVERIFY(backend.stopSession(slowId, 2400)); // 40m > 30m (1.5x)
        QVERIFY(QMetaObject::invokeMethod(win, "requestCompleteSelected"));
        QCOMPARE(win->property("focusPromptTaskId").toInt(), slowId);
        QCOMPARE(backend.taskCount(), 1); // still active until user picks [1], [2], [3], or manual

        // Selecting [2] Mixed (25% waste on 40m -> 30m effective -> 35 XP)
        win->setProperty("focusPromptTaskId", -1);
        QVERIFY(backend.completeTaskWithFocus(slowId, "waste_pct", 25.0));
        QCOMPARE(backend.taskCount(), 0);
        QCOMPARE(backend.totalXp(), 35);
    }

    void undoClearsEffectiveTimeAndRecomputesSuggestions()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        for (int i = 0; i < 3; ++i) {
            QVERIFY(backend.addTask(QString("Backend task %1 @work !hard ~30m").arg(i + 1)));
            const int tid = backend.tasks().first().toMap().value("id").toInt();
            QVERIFY(backend.startQuestSession(tid));
            QVERIFY(backend.stopSession(tid, 3600)); // 60m tracked
            QVERIFY(backend.completeTask(tid));
        }

        // 3 completed samples -> suggestedMinutesFor(2, "hard") is 60m
        QCOMPARE(backend.suggestedMinutesFor(2, "hard"), 60);

        // Undo the 3rd quest -> effective_secs is cleared, sample count drops to 2 (< 3) -> returns 0
        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.suggestedMinutesFor(2, "hard"), 0);
        // Tracked time (3600s = 60m) is preserved on the reopened quest
        QCOMPARE(backend.tasks().first().toMap().value("trackedSecs").toInt(), 3600);
    }

    void phase1AAttributeCapsAndFatigueFloorCurve()
    {
        // 1. Extreme attribute values (1000 each) must respect every hard ceiling/floor
        QMap<QString, int> maxAttrs;
        maxAttrs["FOCUS"] = 1000;
        maxAttrs["INT"] = 1000;
        maxAttrs["STRENGTH"] = 1000;
        maxAttrs["DISCIPLINE"] = 1000;
        maxAttrs["VITALITY"] = 1000;
        maxAttrs["CREATIVITY"] = 1000;
        maxAttrs["MASTERY"] = 1000;
        maxAttrs["WISDOM"] = 1000;

        const Modifiers capped = Backend::computeModifiers(maxAttrs);
        QCOMPARE(capped.fatigueThreshold, 5 + (1000 / 15)); // 71
        QCOMPARE(capped.maxDurationFactor, 3.0);            // capped at 3.0
        QCOMPARE(capped.hardEpicBonusPct, 25.0);            // capped at 25%
        QCOMPARE(capped.onTimeBonusPct, 25);                // capped at 10 + 15 = 25%
        QCOMPARE(capped.earlyBonusPct, 40);                 // capped at 20 + 20 = 40%
        QCOMPARE(capped.comebackMultiplier, 1.50);          // capped at 1.25 + 0.25 = 1.50x
        QCOMPARE(capped.noveltyBonusPct, 30);               // capped at 15 + 15 = 30%
        QCOMPARE(capped.skillXpPerLevel, 60);               // floored at 60 XP/lv
        QCOMPARE(capped.wisdomBonusPct, 15.0);              // capped at 15%

        // 2. Fatigue curve across 15 quests in a single day with default threshold = 5:
        //    dailyCompletedCount = 0..4 -> 1.0x (100 XP on a 30m task with base 35 -> 35 XP)
        const Modifiers baseMods;
        for (int c = 0; c < 5; ++c) {
            QCOMPARE(Backend::calculateTaskXp("med", 30, c, baseMods), 35);
        }
        //    dailyCompletedCount = 5 -> 0.85x (29), 6 -> 0.70x (24), 7 -> 0.55x (19), 8 -> 0.40x (14), 9..15 -> 0.30x floor (10)
        QCOMPARE(Backend::calculateTaskXp("med", 30, 5, baseMods), 29);
        QCOMPARE(Backend::calculateTaskXp("med", 30, 6, baseMods), 24);
        QCOMPARE(Backend::calculateTaskXp("med", 30, 7, baseMods), 19);
        QCOMPARE(Backend::calculateTaskXp("med", 30, 8, baseMods), 14);
        for (int c = 9; c <= 15; ++c) {
            QCOMPARE(Backend::calculateTaskXp("med", 30, c, baseMods), 10);
        }

        // 3. Absolute minimum XP floor (5 XP) even on a 1m easy quest at 20x fatigue
        QCOMPARE(Backend::calculateTaskXp("easy", 1, 20, baseMods), 5);
    }

    void phase1AMultiplicativeBonusStackingAndPreviewParity()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        {
            Backend init(dbFile);
        }

        // Seed player attributes and a comeback gap (active 4 days ago, idle -2 and -1)
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "stack_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE player_attributes SET value = 20 WHERE attribute_name = 'STRENGTH'"));
            QVERIFY(q.exec("UPDATE player_attributes SET value = 10 WHERE attribute_name = 'DISCIPLINE'"));
            QVERIFY(q.exec("UPDATE player_attributes SET value = 10 WHERE attribute_name = 'VITALITY'"));
            QVERIFY(q.exec("UPDATE player_attributes SET value = 10 WHERE attribute_name = 'CREATIVITY'"));
            QVERIFY(q.exec("UPDATE player_attributes SET value = 10 WHERE attribute_name = 'WISDOM'"));
            QVERIFY(q.exec("UPDATE player_attributes SET value = 20 WHERE attribute_name = 'MASTERY'"));

            q.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'active')");
            q.addBindValue(QDate::currentDate().addDays(-4).toString(Qt::ISODate));
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("stack_seed");

        Backend backend(dbFile);
        QVERIFY(backend.comebackActive());

        // Add an Epic 60m quest due tomorrow with a brand-new skill #zig
        // Every bonus stacks:
        //   Base epic 60m: 150 * sqrt(60/30) = 212.132
        //   * STRENGTH (+10%) = 233.345
        //   * WISDOM (+3%)    = 240.345 -> floor = 240
        //   * Early (+25%)    = round(240 * 1.25) = 300
        //   * Comeback (1.35) = round(300 * 1.35) = 405
        //   * Novelty (+20%)  = round(405 * 1.20) = 486 XP!
        QVERIFY(backend.addTask("Ship compiler pass @academics !epic ~60m ^tomorrow #zig"));
        const int previewXp = backend.tasks().first().toMap().value("xpReward").toInt();
        QCOMPARE(previewXp, 486);

        // Complete quest -> verify multi-level-up (Lv1 needs 100, Lv2 needs 282 -> 486 - 382 = 104 XP at Lv3!)
        QVERIFY(backend.completeSelectedTask());
        QCOMPARE(backend.level(), 3);
        QCOMPARE(backend.totalXp(), 104);

        // Skill #zig gets 486 XP with MASTERY=20 -> skillXpPerLevel = 80 -> level = 1 + (486 / 80) = 7!
        QCOMPARE(backend.skills().size(), 1);
        QCOMPARE(backend.skills().first().toMap().value("xp").toInt(), 486);
        QCOMPARE(backend.skills().first().toMap().value("level").toInt(), 7);

        // Undo multi-level-up -> returns to Level 1, 0 XP, skill Lv1 (0 XP)
        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.totalXp(), 0);
        QCOMPARE(backend.skills().first().toMap().value("xp").toInt(), 0);
        QCOMPARE(backend.skills().first().toMap().value("level").toInt(), 1);
    }

    void phase1ASevenDayRhythmMixedHistoryAndRestToggle()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        {
            Backend init(dbFile);
        }

        const QDate today = QDate::currentDate();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "rhythm_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            // Outside 7-day window (-9d): should NOT count
            q.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'active')");
            q.addBindValue(today.addDays(-9).toString(Qt::ISODate));
            QVERIFY(q.exec());

            // Inside 7-day window: -6d active, -5d rest, -3d active
            q.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'active')");
            q.addBindValue(today.addDays(-6).toString(Qt::ISODate));
            QVERIFY(q.exec());

            q.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'rest')");
            q.addBindValue(today.addDays(-5).toString(Qt::ISODate));
            QVERIFY(q.exec());

            q.prepare("INSERT INTO day_state (day, kind) VALUES (?, 'active')");
            q.addBindValue(today.addDays(-3).toString(Qt::ISODate));
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("rhythm_seed");

        Backend backend(dbFile);
        QCOMPARE(backend.rhythmDays(), 3);
        QVERIFY(!backend.todayIsRest());
        QVERIFY(backend.comebackActive()); // -2d and -1d were idle, and prior history exists

        // Declare today a Rest Day -> rhythm becomes 4/7
        QVERIFY(backend.toggleRestDay());
        QVERIFY(backend.todayIsRest());
        QCOMPARE(backend.rhythmDays(), 4);

        // Clear Rest Day -> rhythm returns to 3/7
        QVERIFY(backend.toggleRestDay());
        QVERIFY(!backend.todayIsRest());
        QCOMPARE(backend.rhythmDays(), 3);
    }

    void phase1BMultiplePausesStopWhilePausedAndSubMinuteParity()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        QVERIFY(backend.addTask("Multi-pause quest @work !med ~30m"));
        const int taskId = backend.tasks().first().toMap().value("id").toInt();

        // 1. Start session, backdate 1500s, insert 2 closed pauses (100s + 150s) and 1 open pause (50s) = 300s paused
        QVERIFY(backend.startQuestSession(taskId));
        const int sessionId = backend.dhyanaSessionId();
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "multipause_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE dhyana_sessions SET started_at = ? WHERE id = ?");
            q.addBindValue(now - 1500);
            q.addBindValue(sessionId);
            QVERIFY(q.exec());

            // Pause 1: 100s
            q.prepare("INSERT INTO dhyana_pauses (session_id, paused_at, resumed_at) VALUES (?, ?, ?)");
            q.addBindValue(sessionId);
            q.addBindValue(now - 1200);
            q.addBindValue(now - 1100);
            QVERIFY(q.exec());

            // Pause 2: 150s
            q.prepare("INSERT INTO dhyana_pauses (session_id, paused_at, resumed_at) VALUES (?, ?, ?)");
            q.addBindValue(sessionId);
            q.addBindValue(now - 800);
            q.addBindValue(now - 650);
            QVERIFY(q.exec());

            // Pause 3 (still open when stopSession is called!): 50s
            q.prepare("INSERT INTO dhyana_pauses (session_id, paused_at) VALUES (?, ?)");
            q.addBindValue(sessionId);
            q.addBindValue(now - 50);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("multipause_seed");

        backend.refresh();
        QVERIFY(backend.dhyanaPaused());
        // Stop while paused -> should subtract all 300s of pauses from 1500s = 1200s
        QVERIFY(backend.stopSession());
        const int loggedSecs = backend.tasks().first().toMap().value("trackedSecs").toInt();
        QVERIFY(loggedSecs >= 1199 && loggedSecs <= 1202);
        QCOMPARE(backend.recentSessions().first().toMap().value("activeSecs").toInt(), loggedSecs);

        // 2. Sub-minute accidental timer (< 60s) on a new 30m quest must NOT tank XP from 35 to 14
        QVERIFY(backend.addTask("Sub-minute timer quest @personal !med ~30m"));
        const int subId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(subId));
        QVERIFY(backend.stopSession(subId, 15)); // 15s accidental timer
        const int previewXp = backend.tasks().first().toMap().value("xpReward").toInt();
        QCOMPARE(previewXp, 35);
        const int xpBefore = backend.totalXp();
        QVERIFY(backend.completeTask(subId));
        QCOMPARE(backend.totalXp() - xpBefore, 35);
    }

    void phase1BAutoStopOnQuestSwitchAndActiveCompletion()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        QVERIFY(backend.addTask("Quest A @academics !med ~30m"));
        const int idA = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.addTask("Quest B @work !med ~30m"));
        const int idB = backend.tasks().first().toMap().value("id").toInt();

        // Start Dhyana on Quest A and backdate by 900s (15m)
        QVERIFY(backend.startQuestSession(idA));
        const int sidA = backend.dhyanaSessionId();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "switch_seed_a");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE dhyana_sessions SET started_at = ? WHERE id = ?");
            q.addBindValue(QDateTime::currentSecsSinceEpoch() - 900);
            q.addBindValue(sidA);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("switch_seed_a");

        // Directly start Dhyana on Quest B without stopping Quest A first -> Quest A auto-stops and logs ~900s!
        QVERIFY(backend.startQuestSession(idB));
        QCOMPARE(backend.dhyanaTaskId(), idB);
        int trackedA = 0;
        for (const QVariant &v : backend.tasks()) {
            const QVariantMap m = v.toMap();
            if (m.value("id").toInt() == idA)
                trackedA = m.value("trackedSecs").toInt();
        }
        QVERIFY(trackedA >= 899 && trackedA <= 902);

        // Now backdate Quest B's active session by 3600s (60m) and call completeTask(idB) WHILE timer is still running!
        const int sidB = backend.dhyanaSessionId();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "switch_seed_b");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE dhyana_sessions SET started_at = ? WHERE id = ?");
            q.addBindValue(QDateTime::currentSecsSinceEpoch() - 3600);
            q.addBindValue(sidB);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("switch_seed_b");

        QVERIFY(backend.completeTask(idB));
        QVERIFY(!backend.dhyanaActive());
        // 60m effective on a med quest -> floor(35 * sqrt(60/30)) = 49 XP!
        QCOMPARE(backend.totalXp(), 49);
    }

    void phase1BSuggestedTimeEvenSamplesAnd25WindowEviction()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        // 1. Even number of samples (4 samples: 20m, 30m, 40m, 100m -> median of middle two (30+40)/2 = 35m)
        const QList<int> firstFour = {20, 30, 40, 100};
        for (int i = 0; i < firstFour.size(); ++i) {
            QVERIFY(backend.addTask(QString("Even sample %1 @health !med ~30m").arg(i + 1)));
            const int tid = backend.tasks().first().toMap().value("id").toInt();
            QVERIFY(backend.completeTaskWithFocus(tid, "manual", firstFour.at(i)));
        }
        QCOMPARE(backend.suggestedMinutesFor(3, "med"), 35);

        // 2. Complete 25 newer quests at 15m each -> the 25-sample rolling window evicts the older 20..100m samples
        for (int i = 0; i < 25; ++i) {
            QVERIFY(backend.addTask(QString("Recent sample %1 @health !med ~15m").arg(i + 1)));
            const int tid = backend.tasks().first().toMap().value("id").toInt();
            QVERIFY(backend.completeTaskWithFocus(tid, "manual", 15));
        }
        QCOMPARE(backend.suggestedMinutesFor(3, "med"), 15);
    }

    void cliEndToEndSubprocessSuite()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("cli_test.db");
        const QString binPath = QCoreApplication::applicationDirPath() + "/../levelup";
        QVERIFY2(QFile::exists(binPath), qPrintable("Missing binary at " + binPath));

        auto runCliCmd = [&](const QStringList &args, int *exitCodeOut = nullptr) -> QByteArray {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("LEVELUP_DB_PATH", dbFile);
            proc.setProcessEnvironment(env);
            proc.start(binPath, args);
            proc.waitForFinished(5000);
            if (exitCodeOut)
                *exitCodeOut = proc.exitCode();
            return proc.readAllStandardOutput().trimmed();
        };

        // 1. Add quest via CLI
        int code = -1;
        const QJsonObject addObj = QJsonDocument::fromJson(
            runCliCmd({"add", "CLI Quest @academics !hard ~40m ^tomorrow #cpp", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(addObj.value("ok").toBool());

        // 2. List quests via CLI JSON
        const QJsonArray listArr = QJsonDocument::fromJson(runCliCmd({"list", "--json"}, &code)).array();
        QCOMPARE(code, 0);
        QCOMPARE(listArr.size(), 1);
        const int taskId = listArr.first().toObject().value("id").toInt();
        QVERIFY(taskId > 0);

        // 3. Start, pause, check status, resume, and stop Dhyana via CLI
        const QJsonObject fStart = QJsonDocument::fromJson(
            runCliCmd({"focus", "start", QString::number(taskId), "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(fStart.value("active").toBool());
        QCOMPARE(fStart.value("task_id").toInt(), taskId);

        const QJsonObject fPause = QJsonDocument::fromJson(
            runCliCmd({"focus", "pause", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(fPause.value("paused").toBool());

        const QJsonObject statusObj = QJsonDocument::fromJson(
            runCliCmd({"status", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(statusObj.value("dhyana_active").toBool());
        QVERIFY(statusObj.value("dhyana_paused").toBool());
        QVERIFY(statusObj.value("text").toString().contains("⏸"));

        const QJsonObject fStop = QJsonDocument::fromJson(
            runCliCmd({"focus", "stop", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(!fStop.value("active").toBool());

        // 4. Toggle rest day, complete quest (`done`), run `sim`, and `undo` via CLI
        const QJsonObject restObj = QJsonDocument::fromJson(
            runCliCmd({"rest", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(restObj.value("today_is_rest").toBool());

        const QJsonObject doneObj = QJsonDocument::fromJson(
            runCliCmd({"done", QString::number(taskId), "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(doneObj.value("ok").toBool());

        const QJsonObject simObj = QJsonDocument::fromJson(
            runCliCmd({"sim", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QCOMPARE(simObj.value("events_replayed").toInt(), 1);
        QVERIFY(simObj.value("recorded_xp_sum").toInt() > simObj.value("baseline_xp_sum").toInt());

        const QJsonObject undoObj = QJsonDocument::fromJson(
            runCliCmd({"undo", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(undoObj.value("ok").toBool());

        // 5. Phase 2 CLI subcommands: log, quests, director, hook
        const QJsonObject logObj = QJsonDocument::fromJson(
            runCliCmd({"log", "Shipped CLI feature @work !med ~30m #cli &Release-v2", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(logObj.value("ok").toBool());

        const QJsonObject dirObj = QJsonDocument::fromJson(
            runCliCmd({"director", "list", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(!dirObj.value("guna_state").toString().isEmpty());
        QVERIFY(dirObj.value("offers").toArray().size() >= 1);

        const QJsonObject accObj = QJsonDocument::fromJson(
            runCliCmd({"director", "accept", "0", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(accObj.value("ok").toBool());

        QDir(dir.path()).mkpath("repo/.git/hooks");
        const QString repoPath = dir.filePath("repo");
        const QJsonObject hookInstallObj = QJsonDocument::fromJson(
            runCliCmd({"hook", "install", repoPath, "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(hookInstallObj.value("installed").toBool());

        const QJsonObject hookRemoveObj = QJsonDocument::fromJson(
            runCliCmd({"hook", "remove", repoPath, "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(!hookRemoveObj.value("installed").toBool());

        // 6. Invalid commands return non-zero exit code
        runCliCmd({"unknown_cmd"}, &code);
        QCOMPARE(code, 1);
        runCliCmd({"done"}, &code);
        QCOMPARE(code, 1);
    }

    void phase2MainQuestArcLifecycleLinkedEstimatesAndAutoCompletion()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        // 1. Parse &arc syntax
        const ParsedTask parsed = Backend::parseTaskString("Implement backprop @academics !hard ~45m ^tomorrow #ml &ML-Course");
        QCOMPARE(parsed.title, QString("Implement backprop"));
        QCOMPARE(parsed.questArc, QString("ML Course"));

        // 2. Add two tasks linked to the same Main Quest arc (&ML-Course)
        QVERIFY(backend.addTask("Linear Algebra Review @academics !med ~30m &ML-Course"));
        QVERIFY(backend.addTask("Implement Backprop @academics !hard ~60m &ML-Course"));
        QCOMPARE(backend.questArcs().size(), 1);

        QVariantMap arc = backend.questArcs().first().toMap();
        const int arcId = arc.value("id").toInt();
        QVERIFY(arcId > 0);
        QCOMPARE(arc.value("title").toString(), QString("ML Course"));
        QCOMPARE(arc.value("totalTasks").toInt(), 2);
        QCOMPARE(arc.value("completedTasks").toInt(), 0);
        QCOMPARE(arc.value("progressPct").toInt(), 0);
        QCOMPARE(arc.value("remainingMinutes").toInt(), 90);
        QVERIFY(backend.questStripSummary().contains("ML Course 0%"));

        // 3. Complete first task in the arc -> progress becomes 50% (1/2), remaining = 60m
        int firstTaskId = -1;
        int secondTaskId = -1;
        for (const QVariant &v : backend.tasks()) {
            const QVariantMap m = v.toMap();
            if (m.value("title").toString() == "Linear Algebra Review")
                firstTaskId = m.value("id").toInt();
            else if (m.value("title").toString() == "Implement Backprop")
                secondTaskId = m.value("id").toInt();
        }
        QVERIFY(firstTaskId > 0 && secondTaskId > 0);
        QVERIFY(backend.completeTask(firstTaskId));

        QCOMPARE(backend.questArcs().size(), 1);
        arc = backend.questArcs().first().toMap();
        QCOMPARE(arc.value("completedTasks").toInt(), 1);
        QCOMPARE(arc.value("totalTasks").toInt(), 2);
        QCOMPARE(arc.value("progressPct").toInt(), 50);
        QCOMPARE(arc.value("remainingMinutes").toInt(), 60);

        // 4. Complete second (final) task in the arc -> arc auto-completes and awards +100 XP bonus!
        QVERIFY(backend.completeTask(secondTaskId));
        QCOMPARE(backend.questArcs().size(), 0); // No active arcs left since ML Course is now completed!
        // Total XP earned: 35 (first task) + 106 (60m hard second task) + 100 (Main Quest arc bonus) = 241 XP
        // Level 1 requires 100 XP -> Level 2 with 141 XP!
        QCOMPARE(backend.level(), 2);
        QCOMPARE(backend.totalXp(), 141);

        // 5. Undo the arc completion event, then undo the second task -> arc is active again at 50%!
        QVERIFY(backend.undoLastEvent()); // undoes quest_complete (+100 XP)
        QCOMPARE(backend.questArcs().size(), 1);
        QCOMPARE(backend.level(), 2);
        QCOMPARE(backend.totalXp(), 41);

        QVERIFY(backend.undoLastEvent()); // undoes second task (+106 XP)
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.totalXp(), 35);
        QCOMPARE(backend.questArcs().first().toMap().value("progressPct").toInt(), 50);
    }

    void phase2SystemDirectorRulesAcceptDismissAndGunas()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // 1. Fresh database has rhythmDays == 0 -> Guna state is Tamas (Inertia), Director offers activation + attr_gap
        QCOMPARE(backend.gunaState(), QString("Tamas"));
        QVERIFY(backend.directorOffers().size() >= 2);
        QCOMPARE(backend.directorOffers().first().toMap().value("reason").toString(), QString("activation"));

        // 2. Dismiss top offer -> logged in director_log and removed from today's offers
        const QString dismissedTitle = backend.directorOffers().first().toMap().value("title").toString();
        QVERIFY(backend.dismissDirectorOffer(0));
        for (const QVariant &v : backend.directorOffers()) {
            QVERIFY(v.toMap().value("title").toString() != dismissedTitle);
        }

        // 3. Accept next offer (attr_gap) -> creates an active task with source == 'director'
        const QString acceptedTitle = backend.directorOffers().first().toMap().value("title").toString();
        QVERIFY(backend.acceptDirectorOffer(0));
        int directorTaskId = -1;
        for (const QVariant &v : backend.tasks()) {
            const QVariantMap m = v.toMap();
            if (m.value("title").toString() == acceptedTitle) {
                directorTaskId = m.value("id").toInt();
                QCOMPARE(m.value("source").toString(), QString("director"));
                break;
            }
        }
        QVERIFY(directorTaskId > 0);
        QVERIFY(backend.completeTask(directorTaskId));

        // 4. Test Sattva (+5% clarity bonus) when rhythm >= 3 with at least 1 rest day
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "phase2_guna_test");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            const QDate today = QDate::currentDate();
            q.prepare("INSERT OR REPLACE INTO day_state (day, kind) VALUES (?, 'active')");
            q.addBindValue(today.addDays(-1).toString(Qt::ISODate));
            QVERIFY(q.exec());
            q.prepare("INSERT OR REPLACE INTO day_state (day, kind) VALUES (?, 'rest')");
            q.addBindValue(today.addDays(-2).toString(Qt::ISODate));
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("phase2_guna_test");
        backend.refresh();

        // Today (active) + yesterday (active) + 2 days ago (rest) = 3 rhythm days with 1 rest day -> Sattva +5%!
        QCOMPARE(backend.rhythmDays(), 3);
        QCOMPARE(backend.gunaState(), QString("Sattva"));
        QVERIFY(backend.gunaSummary().contains("+5%"));

        // Verify a 30m med task (35 base XP) previews and awards round(35 * 1.05) = 37 XP under Sattva!
        QVERIFY(backend.addTask("Sattva Clarity Task @personal !med ~30m"));
        const QVariantMap sattvaTask = backend.tasks().first().toMap();
        QCOMPARE(sattvaTask.value("xpReward").toInt(), 37);
        const int xpBefore = backend.totalXp();
        QVERIFY(backend.completeTask(sattvaTask.value("id").toInt()));
        QCOMPARE(backend.totalXp() - xpBefore, 37);

        // 5. Complete tasks up to fatigueThreshold (5) -> Guna transitions to Rajas (Overdrive)!
        for (int i = 0; i < 3; ++i) {
            QVERIFY(backend.addTask(QString("Extra Task %1 @work !easy ~15m").arg(i)));
            QVERIFY(backend.completeSelectedTask());
        }
        QCOMPARE(backend.dailyDoneCount(), 5);
        QCOMPARE(backend.gunaState(), QString("Rajas"));
    }

    void phase2PartialCreditTrimSessionLogAndGitHooks()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        // 1. Add a 60m hard quest, log 30m of Dhyana, and bank partial credit
        QVERIFY(backend.addTask("Deep Architecture Refactor @work !hard ~60m"));
        const int taskId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(taskId));
        QVERIFY(backend.stopSession(taskId, 1800)); // 30m tracked
        QCOMPARE(backend.totalXp(), 0); // Not banked yet

        // Bank partial XP for the 30m logged so far -> 30m !hard = 75 XP
        const QVariantMap beforeBank = backend.tasks().first().toMap();
        QCOMPARE(beforeBank.value("unbankedPartialXp").toInt(), 75);
        QVERIFY(backend.claimPartialCredit(taskId));
        QCOMPARE(backend.totalXp(), 75);

        // Calling claimPartialCredit again without new tracked time returns false
        QVERIFY(!backend.claimPartialCredit(taskId));

        // Log another 30m (total 60m tracked on the 60m hard quest -> full value = floor(75 * sqrt(2)) = 106 XP)
        // Preview XP should show only the remaining unbanked 106 - 75 = 31 XP!
        QVERIFY(backend.startQuestSession(taskId));
        QVERIFY(backend.stopSession(taskId, 1800));
        const QVariantMap afterSecondSession = backend.tasks().first().toMap();
        QCOMPARE(afterSecondSession.value("xpReward").toInt(), 31);

        // Complete the quest -> awards only the remaining 31 XP so total XP is 75 + 31 = 106 (1 level up -> Level 2, 6 XP)!
        QVERIFY(backend.completeTask(taskId));
        QCOMPARE(backend.level(), 2);
        QCOMPARE(backend.totalXp(), 6);

        // 2. Test trimSession on the most recent Dhyana session
        QVERIFY(!backend.recentSessions().isEmpty());
        const int lastSid = backend.recentSessions().first().toMap().value("id").toInt();
        QCOMPARE(backend.recentSessions().first().toMap().value("activeSecs").toInt(), 1800);
        QVERIFY(backend.trimSession(lastSid, 20)); // trim from 30m to 20m (1200s)
        QCOMPARE(backend.recentSessions().first().toMap().value("activeSecs").toInt(), 1200);

        // 3. Test logCompletedTask
        QVERIFY(backend.logCompletedTask("Quick Bugfix @work !easy ~15m #git"));
        QCOMPARE(backend.dailyDoneCount(), 2);

        // 4. Test opt-in Git Hook install/status/remove (preserving existing hook content)
        const QString repoDir = dir.filePath("sample_repo");
        QDir().mkpath(repoDir + "/.git/hooks");
        const QString hookFile = repoDir + "/.git/hooks/post-commit";
        write(hookFile, "#!/usr/bin/env bash\necho 'existing hook'\n");

        QVERIFY(!Backend::isGitHookInstalled(repoDir));
        QString hookMsg;
        QVERIFY(Backend::installGitHook(repoDir, &hookMsg));
        QVERIFY(Backend::isGitHookInstalled(repoDir));

        QFile hf(hookFile);
        QVERIFY(hf.open(QIODevice::ReadOnly));
        const QString hookContent = QString::fromUtf8(hf.readAll());
        hf.close();
        QVERIFY(hookContent.contains("echo 'existing hook'"));
        QVERIFY(hookContent.contains("levelup log"));

        QVERIFY(Backend::removeGitHook(repoDir, &hookMsg));
        QVERIFY(!Backend::isGitHookInstalled(repoDir));
        QVERIFY(QFile::exists(hookFile)); // preserved because 'echo existing hook' was present!
    }

    void deleteQuestAndSelectionNavigation()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));
        QVERIFY(backend.addTask("Quest 1 @personal !easy ~15m"));
        QVERIFY(backend.addTask("Quest 2 @personal !med ~30m"));
        QVERIFY(backend.addTask("Quest 3 @personal !hard ~45m"));
        QCOMPARE(backend.taskCount(), 3);
        QCOMPARE(backend.selectedIndex(), 0);

        backend.selectNext();
        QCOMPARE(backend.selectedIndex(), 1);
        backend.selectPrevious();
        QCOMPARE(backend.selectedIndex(), 0);
        backend.selectPrevious(); // wraps to end
        QCOMPARE(backend.selectedIndex(), 2);

        QVERIFY(backend.deleteSelectedTask());
        QCOMPARE(backend.taskCount(), 2);
        QCOMPARE(backend.selectedIndex(), 0);
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto writeFile = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(writeFile(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeFile(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(writeFile(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n quests": {"one": "%n quest", "other": "%n quests"}})");
        write(dir.path() + "/ru.json", R"({"%n quests": {"one": "%n миссия", "few": "%n миссии", "many": "%n миссий", "other": "%n миссии"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n quests", nullptr, 21), QString("%n миссия"));
        QCOMPARE(translator.translate("Main", "%n quests", nullptr, 22), QString("%n миссии"));
        QCOMPARE(translator.translate("Main", "%n quests", nullptr, 25), QString("%n миссий"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(LevelUpTests)
#include "levelup_tests.moc"
