#include <QDate>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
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
        qputenv("LEVELUP_AUDIO_TEST_MODE", "1");
        qputenv("LEVELUP_SKIP_WALKTHROUGH", "1");
        QQuickStyle::setStyle("Basic");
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

        // 2. In default Full lore mode, typing quest title suggests Vidyapith schools first
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML")));
        QCOMPARE(ghost.toString(), QString(" @hetu | @shilpa | @chikitsa | @vyavahara | @adhyatma"));

        // Switching to Light mode suggests plain category names
        backend.setLoreLevel("light");
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML")));
        QCOMPARE(ghost.toString(), QString(" @academics | @work | @health | @personal | @selfgrowth"));

        // 3. Partial category -> completes category (works for both @w and @sh in either mode)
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

        // Type quest title and press Tab -> appends @hetu, second Tab cycles to @shilpa in Full mode
        taskInput->setProperty("text", "Write paper");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @hetu"));

        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(), QString("Write paper @shilpa"));

        // Switch to Light mode and verify @academics -> @work cycling
        backend.setLoreLevel("light");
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

        // 5. Phase 2 CLI subcommands: log, quests, director, bank, hook
        const QJsonObject logObj = QJsonDocument::fromJson(
            runCliCmd({"log", "Shipped CLI feature @work !med ~30m #cli &Release-v2", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(logObj.value("ok").toBool());

        const QJsonObject questAddObj = QJsonDocument::fromJson(
            runCliCmd({"quests", "add", "Backend Mastery", "main", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(questAddObj.value("ok").toBool());
        const int cliArcId = questAddObj.value("id").toInt();
        QVERIFY(cliArcId > 0);

        const QJsonObject questsListObj = QJsonDocument::fromJson(
            runCliCmd({"quests", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        // Note: &Release-v2 auto-completed (+100 XP) when its sole task was logged via `levelup log`, leaving "Backend Mastery" active!
        QCOMPARE(questsListObj.value("quest_arcs").toArray().size(), 1);

        const QJsonObject questDelObj = QJsonDocument::fromJson(
            runCliCmd({"quests", "delete", QString::number(cliArcId), "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(questDelObj.value("ok").toBool());

        const QJsonObject dirObj = QJsonDocument::fromJson(
            runCliCmd({"director", "list", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(!dirObj.value("guna_state").toString().isEmpty());
        QVERIFY(dirObj.value("offers").toArray().size() >= 1);

        const QJsonObject disObj = QJsonDocument::fromJson(
            runCliCmd({"director", "dismiss", "0", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(disObj.value("ok").toBool());

        const QJsonObject accObj = QJsonDocument::fromJson(
            runCliCmd({"director", "accept", "0", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(accObj.value("ok").toBool());

        // Bank partial credit via CLI on taskId (which has tracked time from step 3, or after logging time)
        // First try banking when tracked time < 60s -> returns exit code 1
        runCliCmd({"bank", QString::number(taskId), "--json"}, &code);
        QCOMPARE(code, 1);

        QDir(dir.path()).mkpath("repo/.git/hooks");
        const QString repoPath = dir.filePath("repo");
        const QJsonObject hookInstallObj = QJsonDocument::fromJson(
            runCliCmd({"hook", "install", repoPath, "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(hookInstallObj.value("installed").toBool());

        const QJsonObject hookStatusObj = QJsonDocument::fromJson(
            runCliCmd({"hook", "status", repoPath, "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(hookStatusObj.value("installed").toBool());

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

    void phase2SideQuestQuietExpiryAndArcEdgeCases()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // 1. Input boundary checks (Black-box): empty/whitespace title rejected, invalid questType defaults to "MAIN", negative xpReward clamps to 0
        QCOMPARE(backend.addQuestArc("   ", "main", 100), -1);
        const int customArcId = backend.addQuestArc("Custom Arc", "unknown_type", -50);
        QVERIFY(customArcId > 0);
        QCOMPARE(backend.questArcs().first().toMap().value("questType").toString(), QString("MAIN"));
        QCOMPARE(backend.questArcs().first().toMap().value("xpReward").toInt(), 0);

        // Case-insensitive duplicate arc returns the existing active arc ID instead of duplicating
        QCOMPARE(backend.addQuestArc("custom arc", "main", 100), customArcId);
        QCOMPARE(backend.questArcs().size(), 1);

        // 2. Create a Side Quest with default 24h expiration and another Side Quest that has already expired
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const int futureSideId = backend.addQuestArc("Opportunistic Read", "side", 50);
        QVERIFY(futureSideId > 0);

        bool foundFutureSide = false;
        for (const QVariant &v : backend.questArcs()) {
            const QVariantMap m = v.toMap();
            if (m.value("id").toInt() == futureSideId) {
                foundFutureSide = true;
                QCOMPARE(m.value("questType").toString(), QString("SIDE"));
                QVERIFY(m.value("expiresAt").toLongLong() >= now + 86000);
            }
        }
        QVERIFY(foundFutureSide);

        // Create an active task and link it to a Side Quest whose expires_at is in the past
        QVERIFY(backend.addTask("Linked Side Task @personal !easy ~15m"));
        const int linkedTaskId = backend.tasks().first().toMap().value("id").toInt();
        const int expiredSideId = backend.addQuestArc("Expired Sprint", "side", 50, now + 3600);
        QVERIFY(expiredSideId > 0);
        QVERIFY(backend.assignTaskToQuestArc(linkedTaskId, expiredSideId));
        QCOMPARE(backend.tasks().first().toMap().value("questId").toInt(), expiredSideId);

        // Backdate expires_at in SQLite (White-box) and refresh -> verify quiet expiration with zero penalty!
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "side_expiry_test");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE quests SET expires_at = ? WHERE id = ?");
            q.addBindValue(now - 60);
            q.addBindValue(expiredSideId);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("side_expiry_test");

        backend.refresh();

        // Expired side quest is no longer in active questArcs, linked task is unlinked and unharmed, totalXp == 0
        for (const QVariant &v : backend.questArcs()) {
            QVERIFY(v.toMap().value("id").toInt() != expiredSideId);
        }
        QCOMPARE(backend.tasks().first().toMap().value("questId").toInt(), -1);
        QCOMPARE(backend.totalXp(), 0);

        // White-box verification: director_log recorded outcome = 'expired' for "Expired Sprint"
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "side_expiry_verify");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("SELECT outcome FROM director_log WHERE title = ?");
            q.addBindValue(QString("Expired Sprint"));
            QVERIFY(q.exec() && q.next());
            QCOMPARE(q.value(0).toString(), QString("expired"));
            db.close();
        }
        QSqlDatabase::removeDatabase("side_expiry_verify");

        // Re-creating a quest arc with the same title ("Expired Sprint") after expiry succeeds with a new ID
        const int recreatedId = backend.addQuestArc("Expired Sprint", "main", 100);
        QVERIFY(recreatedId > expiredSideId);

        // 3. Test assignTaskToQuestArc and deleteQuestArc edge cases
        QVERIFY(!backend.assignTaskToQuestArc(-1, recreatedId));
        QVERIFY(!backend.assignTaskToQuestArc(99999, recreatedId));
        QVERIFY(backend.assignTaskToQuestArc(linkedTaskId, recreatedId));
        QCOMPARE(backend.tasks().first().toMap().value("questTitle").toString(), QString("Expired Sprint"));

        // Unassigning via questId = 0 clears quest_id
        QVERIFY(backend.assignTaskToQuestArc(linkedTaskId, 0));
        QCOMPARE(backend.tasks().first().toMap().value("questId").toInt(), -1);

        // Re-assign and then delete the arc -> task survives with questId == -1
        QVERIFY(backend.assignTaskToQuestArc(linkedTaskId, recreatedId));
        QVERIFY(!backend.deleteQuestArc(-1));
        QVERIFY(!backend.deleteQuestArc(99999));
        QVERIFY(backend.deleteQuestArc(recreatedId));
        QCOMPARE(backend.tasks().size(), 1);
        QCOMPARE(backend.tasks().first().toMap().value("questId").toInt(), -1);
    }

    void phase2DhyanaBreakdownAndTrimEdgeCases()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        QVERIFY(backend.addTask("Quest Alpha @academics !hard ~60m"));
        const int alphaId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.addTask("Quest Beta @work !med ~30m"));
        int betaId = -1;
        for (const QVariant &v : backend.tasks()) {
            const QVariantMap m = v.toMap();
            if (m.value("title").toString() == "Quest Beta")
                betaId = m.value("id").toInt();
        }
        QVERIFY(betaId > 0);

        // 1. Log two Dhyana sessions on Quest Alpha (15m = 900s and 25m = 1500s -> total 40m = 2400s)
        QVERIFY(backend.startQuestSession(alphaId));
        QVERIFY(backend.stopSession(alphaId, 900));
        QVERIFY(backend.startQuestSession(alphaId));
        QVERIFY(backend.stopSession(alphaId, 1500));

        // Log one Dhyana session on Quest Beta (30m = 1800s) and one unassigned screen session (10m = 600s)
        QVERIFY(backend.startQuestSession(betaId));
        QVERIFY(backend.stopSession(betaId, 1800));
        QVERIFY(backend.startScreenSession("endless", 0, -1));
        QVERIFY(backend.stopSession(-1, 600));

        // 2. Verify questTimeBreakdown aggregates per-quest sessions accurately
        QCOMPARE(backend.questTimeBreakdown().size(), 2);
        QVariantMap alphaRow;
        QVariantMap betaRow;
        for (const QVariant &v : backend.questTimeBreakdown()) {
            const QVariantMap m = v.toMap();
            if (m.value("taskId").toInt() == alphaId)
                alphaRow = m;
            else if (m.value("taskId").toInt() == betaId)
                betaRow = m;
        }
        QCOMPARE(alphaRow.value("sessionCount").toInt(), 2);
        QCOMPARE(alphaRow.value("trackedSecs").toInt(), 2400);
        QCOMPARE(alphaRow.value("trackedMinutes").toInt(), 40);
        QCOMPARE(alphaRow.value("status").toString(), QString("active"));

        QCOMPARE(betaRow.value("sessionCount").toInt(), 1);
        QCOMPARE(betaRow.value("trackedSecs").toInt(), 1800);
        QCOMPARE(betaRow.value("trackedMinutes").toInt(), 30);

        // 3. Complete Quest Alpha with "waste_pct" focus (35% waste) -> verify breakdown reflects completed status & effectiveSecs
        QVERIFY(backend.completeTaskWithFocus(alphaId, "waste_pct", 35.0));
        for (const QVariant &v : backend.questTimeBreakdown()) {
            const QVariantMap m = v.toMap();
            if (m.value("taskId").toInt() == alphaId)
                alphaRow = m;
        }
        QCOMPARE(alphaRow.value("status").toString(), QString("completed"));
        QCOMPARE(alphaRow.value("wastePct").toInt(), 35);
        QCOMPARE(alphaRow.value("effectiveSecs").toInt(), 1560); // round(2400 * 0.65)

        // 4. Test trimSession boundary cases:
        //    - Invalid session IDs return false
        QVERIFY(!backend.trimSession(-1, 10));
        QVERIFY(!backend.trimSession(99999, 10));

        //    - Find Quest Beta's session ID and the unassigned session ID
        int betaSid = -1;
        int unassignedSid = -1;
        for (const QVariant &v : backend.recentSessions()) {
            const QVariantMap m = v.toMap();
            if (m.value("taskId").toInt() == betaId)
                betaSid = m.value("id").toInt();
            else if (m.value("taskId").toInt() == -1)
                unassignedSid = m.value("id").toInt();
        }
        QVERIFY(betaSid > 0 && unassignedSid > 0);

        //    - Trimming Beta's session with <= 0 minutes returns false; trimming to 1 minute sets trackedSecs to 60s
        QVERIFY(!backend.trimSession(betaSid, -5));
        QVERIFY(!backend.trimSession(betaSid, 0));
        QVERIFY(backend.trimSession(betaSid, 1));
        for (const QVariant &v : backend.questTimeBreakdown()) {
            const QVariantMap m = v.toMap();
            if (m.value("taskId").toInt() == betaId)
                betaRow = m;
        }
        QCOMPARE(betaRow.value("trackedSecs").toInt(), 60);

        //    - Expanding Beta's session to 45 minutes (2700s) updates Beta's trackedSecs to 2700s
        QVERIFY(backend.trimSession(betaSid, 45));
        for (const QVariant &v : backend.questTimeBreakdown()) {
            const QVariantMap m = v.toMap();
            if (m.value("taskId").toInt() == betaId)
                betaRow = m;
        }
        QCOMPARE(betaRow.value("trackedSecs").toInt(), 2700);

        //    - Trimming an unassigned session works cleanly without affecting Quest Beta's trackedSecs
        QVERIFY(backend.trimSession(unassignedSid, 15));
        for (const QVariant &v : backend.questTimeBreakdown()) {
            const QVariantMap m = v.toMap();
            if (m.value("taskId").toInt() == betaId)
                betaRow = m;
        }
        QCOMPARE(betaRow.value("trackedSecs").toInt(), 2700);
    }

    void phase2DirectorAllReasonsAndGunaTransitions()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // 1. Out-of-bounds accept/dismiss indices return false (Black-box)
        QVERIFY(!backend.acceptDirectorOffer(-1));
        QVERIFY(!backend.acceptDirectorOffer(99));
        QVERIFY(!backend.dismissDirectorOffer(-1));
        QVERIFY(!backend.dismissDirectorOffer(99));

        // 2. Test "comeback" reason: when user had prior day_state activity (> 2 days ago) and prev 2 days were idle
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "director_matrix_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("INSERT OR REPLACE INTO day_state (day, kind) VALUES (?, 'active')");
            q.addBindValue(QDate::currentDate().addDays(-4).toString(Qt::ISODate));
            QVERIFY(q.exec());

            // Insert a skill (#rust) with 0 active tasks so it triggers "stalled_skill"
            q.prepare("INSERT INTO skills (name, xp, level) VALUES ('rust', 50, 1)");
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("director_matrix_seed");

        // Also add a task due tomorrow with 0 tracked_secs to trigger the "deadline" Director rule
        QVERIFY(backend.addTask("Submit Compiler Paper @academics !hard ~60m ^tomorrow"));

        // Verify Director generates at most 3 offers, and includes comeback, attr_gap, and stalled_skill / deadline
        QVERIFY(backend.directorOffers().size() <= 3);
        QCOMPARE(backend.directorOffers().first().toMap().value("reason").toString(), QString("comeback"));

        // Dismiss "comeback" and "attr_gap" so "stalled_skill" and "deadline" surface into the top 3 window
        QVERIFY(backend.dismissDirectorOffer(0));
        bool sawStalledSkill = false;
        bool sawDeadline = false;
        for (const QVariant &v : backend.directorOffers()) {
            const QString r = v.toMap().value("reason").toString();
            if (r == "stalled_skill")
                sawStalledSkill = true;
            if (r == "deadline")
                sawDeadline = true;
        }
        QVERIFY(sawStalledSkill);
        QVERIFY(sawDeadline);

        // 3. Test Rajas transition via 6 active days + 0 rest days in 7-day window (even when dailyDoneCount < fatigueThreshold)
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "director_rajas_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            const QDate today = QDate::currentDate();
            for (int d = 0; d < 6; ++d) {
                q.prepare("INSERT OR REPLACE INTO day_state (day, kind) VALUES (?, 'active')");
                q.addBindValue(today.addDays(-d).toString(Qt::ISODate));
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("director_rajas_seed");
        backend.refresh();

        QCOMPARE(backend.gunaState(), QString("Rajas"));
        bool sawRecovery = false;
        for (const QVariant &v : backend.directorOffers()) {
            if (v.toMap().value("reason").toString() == "recovery")
                sawRecovery = true;
        }
        QVERIFY(sawRecovery);
    }

    void phase2PartialCreditMultiStageAndUndo()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));

        // 1. Reject invalid task IDs and tasks with < 60s tracked time
        QVERIFY(!backend.claimPartialCredit(-1));
        QVERIFY(!backend.claimPartialCredit(99999));

        QVERIFY(backend.addTask("Distributed Consensus Engine @work !epic ~60m"));
        const int taskId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(taskId));
        QVERIFY(backend.stopSession(taskId, 45)); // Only 45s (< 60s minimum)
        QVERIFY(!backend.claimPartialCredit(taskId));

        // 2. Stage 1: Add 855s -> total 900s (15m). For !epic (150 XP), floor(150 * sqrt(15/30)) = 106 XP
        QVERIFY(backend.startQuestSession(taskId));
        QVERIFY(backend.stopSession(taskId, 855));
        QCOMPARE(backend.tasks().first().toMap().value("unbankedPartialXp").toInt(), 106);
        QVERIFY(backend.claimPartialCredit(taskId));
        QCOMPARE(backend.level(), 2);
        QCOMPARE(backend.totalXp(), 6); // 106 XP total -> Level 2, 6 XP

        // 3. Stage 2: Log another 900s -> total 1800s (30m). Full 30m !epic XP = 150 XP; unbanked delta = 150 - 106 = 44 XP
        QVERIFY(backend.startQuestSession(taskId));
        QVERIFY(backend.stopSession(taskId, 900));
        QCOMPARE(backend.tasks().first().toMap().value("unbankedPartialXp").toInt(), 44);
        QVERIFY(backend.claimPartialCredit(taskId));
        QCOMPARE(backend.level(), 2);
        QCOMPARE(backend.totalXp(), 50); // 150 XP total -> Level 2, 50 XP

        // 4. Stage 3: Complete with "adrift" focus (65% waste on 1800s -> 630s effective, whose raw XP < 150 already banked)
        //    Completion floors remaining XP at 5 XP and never subtracts already-banked XP!
        QVERIFY(backend.completeTaskWithFocus(taskId, "adrift", 0));
        QCOMPARE(backend.level(), 2);
        QCOMPARE(backend.totalXp(), 55); // 150 + 5 minimum completion floor = 155 XP

        // Cannot bank partial credit on a completed task
        QVERIFY(!backend.claimPartialCredit(taskId));

        // 5. Stage 4: Multi-step undo across task_complete and both partial_credit events!
        QVERIFY(backend.undoLastEvent()); // Undoes task_complete (-5 XP), task becomes active again with partialXpAwarded = 150
        QCOMPARE(backend.totalXp(), 50);
        QCOMPARE(backend.tasks().size(), 1);
        QCOMPARE(backend.tasks().first().toMap().value("partialXpAwarded").toInt(), 150);

        QVERIFY(backend.undoLastEvent()); // Undoes 2nd partial_credit (-44 XP) -> partialXpAwarded = 106
        QCOMPARE(backend.totalXp(), 6);
        QCOMPARE(backend.tasks().first().toMap().value("partialXpAwarded").toInt(), 106);

        QVERIFY(backend.undoLastEvent()); // Undoes 1st partial_credit (-106 XP) -> Level 1, 0 XP, partialXpAwarded = 0
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.totalXp(), 0);
        QCOMPARE(backend.tasks().first().toMap().value("partialXpAwarded").toInt(), 0);
    }

    void phase2QmlOverlaysShortcutsAndBindings()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("levelup.db"));

        // Seed an active Main Quest arc (&System-Design) and a task with a logged Dhyana session
        QVERIFY(backend.addQuestArc("System Design", "main", 100) > 0);
        QVERIFY(backend.addTask("Write Raft Lab @academics !hard ~60m &System-Design"));
        const int tid = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(tid));
        QVERIFY(backend.stopSession(tid, 1800));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        QObject *win = engine.rootObjects().first();
        QObject *taskInput = win->findChild<QObject *>("taskInput");
        QVERIFY(taskInput != nullptr);

        // 1. Verify QML overlay visibility properties toggle cleanly & enforce single overlay at a time
        QCOMPARE(win->property("questsVisible").toBool(), false);
        QCOMPARE(win->property("anyOverlayOpen").toBool(), false);
        win->setProperty("questsVisible", true);
        QCOMPARE(win->property("questsVisible").toBool(), true);
        QCOMPARE(win->property("anyOverlayOpen").toBool(), true);

        // Opening dhyana closes quests automatically
        win->setProperty("dhyanaVisible", true);
        QCOMPARE(win->property("dhyanaVisible").toBool(), true);
        QCOMPARE(win->property("questsVisible").toBool(), false);

        // Opening review closes dhyana automatically
        win->setProperty("reviewVisible", true);
        QCOMPARE(win->property("reviewVisible").toBool(), true);
        QCOMPARE(win->property("dhyanaVisible").toBool(), false);

        QVERIFY(QMetaObject::invokeMethod(win, "closeAllOverlays"));
        QCOMPARE(win->property("anyOverlayOpen").toBool(), false);
        QCOMPARE(win->property("reviewVisible").toBool(), false);

        // 2. Verify &arc ghost text and Tab-completion against backend.questArcs
        QVariant ghost;
        QVERIFY(QMetaObject::invokeMethod(
            win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost),
            Q_ARG(QVariant, "Implement Paxos @academics !hard ~45m ^today #dist &Sys")));
        QCOMPARE(ghost.toString(), QString("tem-Design"));

        taskInput->setProperty("text", "Implement Paxos @academics !hard ~45m ^today #dist &Sys");
        QVERIFY(QMetaObject::invokeMethod(win, "applyTabCompletion"));
        QCOMPARE(taskInput->property("text").toString(),
                 QString("Implement Paxos @academics !hard ~45m ^today #dist &System-Design"));

        // 3. Verify half-screen Hyprland tiling resize (width = 840 and width = 760) never overflows horizontally
        QQuickItem *rightPanel = win->findChild<QQuickItem *>("rightMainPanel");
        QQuickItem *directorStrip = win->findChild<QQuickItem *>("directorStrip");
        QVERIFY(rightPanel != nullptr && directorStrip != nullptr);

        win->setProperty("width", 840);
        QTest::qWait(20);
        QVERIFY(rightPanel->x() + rightPanel->width() <= 840.0);
        QCOMPARE(directorStrip->width(), rightPanel->width());

        win->setProperty("width", 760);
        QTest::qWait(20);
        QVERIFY(rightPanel->x() + rightPanel->width() <= 760.0);
        QCOMPARE(directorStrip->width(), rightPanel->width());
    }

    void phase3CalibrationAccuracyBonusAndAdaptiveDirector()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // 1. Before 3 timed samples, calibration is still in learning mode (< 3 timed quests)
        QCOMPARE(backend.calibrationSampleCount(), 0);
        QVERIFY(backend.calibrationSummary().contains("Calibrating (0/3"));

        // Complete 3 timed quests with exact 40m estimates and 40m effective time (100% accuracy, avg 40m)
        for (int i = 0; i < 3; ++i) {
            QVERIFY(backend.addTask(QString("Calibrated Deep Block %1 @academics !med ~40m").arg(i + 1)));
            const int tid = backend.tasks().first().toMap().value("id").toInt();
            QVERIFY(backend.completeTaskWithFocus(tid, "manual", 40));
        }

        QCOMPARE(backend.calibrationSampleCount(), 3);
        QCOMPARE(backend.calibrationAccuracyPct(), 100);
        QVERIFY(backend.calibrationSummary().contains("100% estimate accuracy"));

        // 2. With 100% accuracy (>= 80%) and 40m avg session (>= 35m), System Director scales attr_gap offer to !hard ~35m
        bool foundHardAttrOffer = false;
        for (const QVariant &ov : backend.directorOffers()) {
            const QVariantMap om = ov.toMap();
            if (om.value("reason").toString() == "attr_gap") {
                foundHardAttrOffer = true;
                QCOMPARE(om.value("difficulty").toString(), QString("HARD"));
                QCOMPARE(om.value("estimatedMinutes").toInt(), 35);
            }
        }
        QVERIFY(foundHardAttrOffer);

        // 3. 4th timed quest within ±20% of estimate (30m est, 30m tracked) earns +5% Calibration Accuracy bonus!
        // Note: Completing the 3 quests above gave +3 FOCUS (from @academics), so 4th quest has no fatigue.
        // Base 30m med = 35 XP; with +5% calibration bonus -> round(35 * 1.05) = 37 XP!
        QVERIFY(backend.addTask("Spot-On Estimate Quest @personal !med ~30m"));
        const int spotOnId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.startQuestSession(spotOnId));
        QVERIFY(backend.stopSession(spotOnId, 1800)); // 30m tracked -> within ±20% of 30m
        QCOMPARE(backend.tasks().first().toMap().value("xpReward").toInt(), 37);

        const int lvlBefore = backend.level();
        const int xpBefore = backend.totalXp();
        QVERIFY(backend.completeTask(spotOnId));
        const int gainedSpotOn = (backend.level() == lvlBefore)
            ? (backend.totalXp() - xpBefore)
            : (backend.totalXp() + Backend::calculateXpRequired(lvlBefore) - xpBefore);
        QCOMPARE(gainedSpotOn, 37);

        // 4. Timed quest outside ±20% (30m est, 60m manual -> 100% error) does NOT get the +5% calibration bonus
        QVERIFY(backend.addTask("Wildly Off Estimate @personal !med ~30m"));
        const int offId = backend.tasks().first().toMap().value("id").toInt();
        const int lvlBefore2 = backend.level();
        const int xpBefore2 = backend.totalXp();
        QVERIFY(backend.completeTaskWithFocus(offId, "manual", 60));
        // 60m on med = 49 XP (no +5% calibration bonus)
        const int gainedOff = (backend.level() == lvlBefore2)
            ? (backend.totalXp() - xpBefore2)
            : (backend.totalXp() + Backend::calculateXpRequired(lvlBefore2) - xpBefore2);
        QCOMPARE(gainedOff, 49);

        // 5. When average focused duration is short (<= 18m) or accuracy < 60%, Director adapts down to !easy ~15m
        for (int i = 0; i < 6; ++i) {
            QVERIFY(backend.addTask(QString("Short Misjudged Block %1 @work !med ~60m").arg(i + 1)));
            const int tid = backend.tasks().first().toMap().value("id").toInt();
            QVERIFY(backend.completeTaskWithFocus(tid, "manual", 10));
        }
        QVERIFY(backend.calibrationAccuracyPct() < 60);
        bool foundEasyAttrOffer = false;
        for (const QVariant &ov : backend.directorOffers()) {
            const QVariantMap om = ov.toMap();
            if (om.value("reason").toString() == "attr_gap") {
                foundEasyAttrOffer = true;
                QCOMPARE(om.value("difficulty").toString(), QString("EASY"));
                QCOMPARE(om.value("estimatedMinutes").toInt(), 15);
            }
        }
        QVERIFY(foundEasyAttrOffer);
    }

    void phase3RankUpGateTrialsEligibilityLifecycleAndUndo()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // 1. Verify all 5 Rank-Up Gate Trials (E->D, D->C, C->B, B->A, A->S) are seeded
        QCOMPARE(backend.rankTrials().size(), 5);
        QVERIFY(!backend.startRankTrial()); // Not eligible with 0 hours

        // 2. White-box: seed 25 hours of live Dhyana across 9 days (<=3h/day), but no Adhyaya started yet
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "trial_gate_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int d = 0; d < 9; ++d) {
                const int secs = (d < 8) ? (3 * 3600) : (1 * 3600); // 8*3 + 1 = 25h
                const qint64 endTs = nowTs - qint64(d) * 86400;
                const qint64 startTs = endTs - secs;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', ?, 'screen', ?, ?, 0)");
                q.addBindValue(secs);
                q.addBindValue(startTs);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("trial_gate_seed");
        backend.refresh();

        // Even with 25h, E->D is locked because no Adhyaya has been started yet
        QCOMPARE(backend.rank(), QString("E"));
        QCOMPARE(backend.rankTrials().first().toMap().value("status").toString(), QString("locked"));
        QVERIFY(!backend.startRankTrial());

        // 3. Start an Adhyaya -> E->D Trial becomes "ready" (eligible == true) and appears in questStripSummary
        QVERIFY(backend.addQuestArc(QStringLiteral("First Adhyaya"), QStringLiteral("main"), 50) > 0);

        const QVariantMap trialD = backend.rankTrials().first().toMap();
        QCOMPARE(trialD.value("toRank").toString(), QString("D"));
        QCOMPARE(trialD.value("status").toString(), QString("ready"));
        QVERIFY(trialD.value("eligible").toBool());
        QVERIFY(backend.questStripSummary().contains("Trial Ready: Rank D"));

        // 4. Start Rank D Trial -> creates Main Quest arc with 2 trial tasks and sets status to "active"
        QVERIFY(backend.startRankTrial(trialD.value("id").toInt()));
        QCOMPARE(backend.rankTrials().first().toMap().value("status").toString(), QString("active"));
        QVERIFY(!backend.startRankTrial(trialD.value("id").toInt())); // Cannot start twice while active
        QCOMPARE(backend.taskCount(), 2);

        // Complete both trial tasks -> arc auto-completes, Trial status becomes "passed", and Rank advances to "D"!
        const int t1 = backend.tasks().at(0).toMap().value("id").toInt();
        const int t2 = backend.tasks().at(1).toMap().value("id").toInt();
        QVERIFY(backend.completeTask(t1));
        QCOMPARE(backend.rank(), QString("E")); // Still 1 task left in trial
        QVERIFY(backend.completeTask(t2));
        QCOMPARE(backend.rankTrials().first().toMap().value("status").toString(), QString("passed"));
        QCOMPARE(backend.rank(), QString("D"));

        // 5. Undo the trial arc completion event -> Trial reverts to "active" and Rank reverts to "E"!
        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.rankTrials().first().toMap().value("status").toString(), QString("active"));
        QCOMPARE(backend.rank(), QString("E"));
    }

    void phase3SkillMasteryPerksAndRustySkillRefreshBonus()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // 1. Black-box input validation on setSkillPerk (only levels 10, 25, 50 allowed; non-empty skill and reward)
        QVERIFY(!backend.setSkillPerk("", 10, "Mechanical keycaps"));
        QVERIFY(!backend.setSkillPerk("#cpp", 10, "   "));
        QVERIFY(!backend.setSkillPerk("#cpp", 15, "Invalid milestone level"));
        QVERIFY(backend.setSkillPerk("#cpp", 10, "Buy custom keycaps"));

        QCOMPARE(backend.skillPerks().size(), 1);
        QCOMPARE(backend.skillPerks().first().toMap().value("skill").toString(), QString("cpp"));
        QCOMPARE(backend.skillPerks().first().toMap().value("atLevel").toInt(), 10);
        QCOMPARE(backend.skillPerks().first().toMap().value("unlocked").toBool(), false);
        QVERIFY(backend.skills().first().toMap().value("perkSummary").toString().contains("Lv.10: Buy custom keycaps"));

        // 2. White-box: set #cpp XP to 880 (Lv.9) and last_activity to 35 days ago (Rusty!)
        const qint64 thirtyFiveDaysAgo = QDateTime::currentSecsSinceEpoch() - (35LL * 86400LL);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "rusty_perk_seed");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE skills SET xp = 880, level = 9, last_activity = ? WHERE name = 'cpp'");
            q.addBindValue(thirtyFiveDaysAgo);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("rusty_perk_seed");
        backend.refresh();

        QCOMPARE(backend.skills().first().toMap().value("isRusty").toBool(), true);

        // 3. Add a 30m med quest tagged #cpp -> gets +10% Rusty Refresh bonus (round(35 * 1.10) = 39 XP)
        QVERIFY(backend.addTask("Refactor template engine @work !med ~30m #cpp"));
        const QVariantMap rustyQuest = backend.tasks().first().toMap();
        QCOMPARE(rustyQuest.value("xpReward").toInt(), 39);

        // Completing the quest awards 39 XP, pushes #cpp from 880 -> 919 XP (Lv.10!), unlocks the Lv.10 perk, and clears isRusty!
        QVERIFY(backend.completeTask(rustyQuest.value("id").toInt()));
        QCOMPARE(backend.totalXp(), 39);
        QCOMPARE(backend.skills().first().toMap().value("level").toInt(), 10);
        QCOMPARE(backend.skills().first().toMap().value("isRusty").toBool(), false);
        QCOMPARE(backend.skillPerks().first().toMap().value("unlocked").toBool(), true);
        QVERIFY(backend.statusMessage().contains("Perk Unlocked"));

        // 4. Undo the quest completion -> #cpp reverts to Lv.9 (880 XP), perk re-locks, and isRusty is restored to true!
        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.skills().first().toMap().value("level").toInt(), 9);
        QCOMPARE(backend.skills().first().toMap().value("isRusty").toBool(), true);
        QCOMPARE(backend.skillPerks().first().toMap().value("unlocked").toBool(), false);
    }

    void phase3WeeklyReviewReflectionWisdomAndCapacityHint()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("levelup.db");
        Backend backend(dbFile);

        // 1. Daily Capacity Hint triggers when planned active quests exceed typical daily focus (default 240m = 4.0h)
        QVERIFY(backend.capacityHint().isEmpty());
        QVERIFY(backend.addTask("Deep Sprint 1 @work !hard ~120m ^today"));
        QVERIFY(backend.addTask("Deep Sprint 2 @academics !hard ~120m ^today"));
        QVERIFY(backend.addTask("Deep Sprint 3 @personal !med ~60m ^today"));
        QVERIFY(!backend.capacityHint().isEmpty());
        QVERIFY(backend.capacityHint().contains("300m"));

        // 2. Complete one quest and verify Weekly Review stats and 8 attribute distribution bars
        const int firstId = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.completeTask(firstId));

        QVariantMap rev = backend.weeklyReview();
        QCOMPARE(rev.value("completedQuests").toInt(), 1);
        QCOMPARE(rev.value("attrBars").toList().size(), 8);
        QCOMPARE(rev.value("reflectionSubmitted").toBool(), false);

        // 3. Submit Weekly Reflection -> rejects empty string, awards +25 XP and +1 WISDOM on first submission
        QVERIFY(!backend.submitWeeklyReflection("   "));
        const int xpBefore = backend.totalXp();
        int wisBefore = 0;
        for (const QVariant &av : backend.attributes()) {
            if (av.toMap().value("name").toString() == "WISDOM")
                wisBefore = av.toMap().value("value").toInt();
        }

        QVERIFY(backend.submitWeeklyReflection("Stayed consistent with Dhyana blocks and avoided afternoon drift."));
        QCOMPARE(backend.totalXp(), xpBefore + 25);
        int wisAfter = 0;
        for (const QVariant &av : backend.attributes()) {
            if (av.toMap().value("name").toString() == "WISDOM")
                wisAfter = av.toMap().value("value").toInt();
        }
        QCOMPARE(wisAfter, wisBefore + 1);
        QCOMPARE(backend.weeklyReview().value("reflectionSubmitted").toBool(), true);

        // Updating reflection in the same ISO week updates text without double-awarding XP or WISDOM
        QVERIFY(backend.submitWeeklyReflection("Updated note: keep morning sessions at 45m."));
        QCOMPARE(backend.totalXp(), xpBefore + 25);
        QCOMPARE(backend.weeklyReview().value("reflectionText").toString(),
                 QString("Updated note: keep morning sessions at 45m."));

        // 4. Undoing the weekly review event removes the review row and reverts +25 XP and +1 WISDOM
        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.totalXp(), xpBefore);
        QCOMPARE(backend.weeklyReview().value("reflectionSubmitted").toBool(), false);
    }

    void phase3MarkdownExportCliAndQmlReviewOverlay()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("phase3_cli.db");
        const QString exportFile = dir.filePath("journal.md");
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

        int code = -1;
        // 1. Set a skill perk via CLI (`levelup perk rust 10 "New mechanical keyboard" --json`)
        const QJsonObject perkObj = QJsonDocument::fromJson(
            runCliCmd({"perk", "rust", "10", "New mechanical keyboard", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(perkObj.value("ok").toBool());
        QCOMPARE(perkObj.value("perks").toArray().size(), 1);

        // 2. Submit a weekly reflection via CLI (`levelup review "Great week of deep work" --json`)
        const QJsonObject revObj = QJsonDocument::fromJson(
            runCliCmd({"review", "Great week of deep work", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(revObj.value("ok").toBool());
        QVERIFY(revObj.value("reflectionSubmitted").toBool());

        // 3. List Rank-Up Gate Trials via CLI (`levelup trial list --json`)
        const QJsonObject trialObj = QJsonDocument::fromJson(
            runCliCmd({"trial", "list", "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QCOMPARE(trialObj.value("trials").toArray().size(), 5);

        // 4. Export Markdown journal via CLI (`levelup export <path> --json`) and verify Markdown contents
        const QJsonObject expObj = QJsonDocument::fromJson(
            runCliCmd({"export", exportFile, "--json"}, &code)).object();
        QCOMPARE(code, 0);
        QVERIFY(expObj.value("ok").toBool());
        QVERIFY(QFile::exists(exportFile));

        QFile md(exportFile);
        QVERIFY(md.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString mdText = QString::fromUtf8(md.readAll());
        md.close();
        QVERIFY(mdText.contains("# LevelUp Hunter Journal"));
        QVERIFY(mdText.contains("## Attributes"));
        QVERIFY(mdText.contains("## Skills & Mastery Perks"));
        QVERIFY(mdText.contains("New mechanical keyboard"));
        QVERIFY(mdText.contains("## Rank-Up Gate Trials"));
        QVERIFY(mdText.contains("Great week of deep work"));

        // 5. Load Main.qml and verify the Phase 3 `reviewVisible` overlay and `reviewOverlay` object
        Backend backend(dbFile);
        Theme theme(dir.path());
        Translator translator(dir.path() + "/language", dir.path());

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());

        QObject *win = engine.rootObjects().first();
        QQuickItem *reviewOverlay = win->findChild<QQuickItem *>("reviewOverlay");
        QVERIFY(reviewOverlay != nullptr);
        QCOMPARE(win->property("reviewVisible").toBool(), false);
        win->setProperty("reviewVisible", true);
        QCOMPARE(win->property("reviewVisible").toBool(), true);
        QCOMPARE(reviewOverlay->isVisible(), true);
        win->setProperty("reviewVisible", false);
        QCOMPARE(reviewOverlay->isVisible(), false);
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

    void themeReadsFullPaletteAndClampsContrast()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write(
            "background = \"#1e1e2e\"\n"
            "dark_background = \"#171723\"\n"
            "darker_background = \"#0f0f17\"\n"
            "selection = \"#353543\"\n"
            "foreground = \"#cdd6f4\"\n"
            "dark_foreground = \"#9aa1b7\"\n"
            "bright_foreground = \"#dae0f7\"\n"
            "red = \"#f38ba8\"\n"
            "yellow = \"#f9e2af\"\n"
            "green = \"#a6e3a1\"\n"
            "blue = \"#89b4fa\"\n"
            "accent = \"#89b4fa\"\n"
            "mode = \"light\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.background(), QString("#1e1e2e"));
        QCOMPARE(theme.darkBackground(), QString("#171723"));
        QCOMPARE(theme.darkerBackground(), QString("#0f0f17"));
        QCOMPARE(theme.selection(), QString("#353543"));
        QCOMPARE(theme.foreground(), QString("#cdd6f4"));
        QCOMPARE(theme.darkForeground(), QString("#9aa1b7"));
        QCOMPARE(theme.brightForeground(), QString("#dae0f7"));
        QCOMPARE(theme.red(), QString("#f38ba8"));
        QCOMPARE(theme.yellow(), QString("#f9e2af"));
        QCOMPARE(theme.green(), QString("#a6e3a1"));
        QCOMPARE(theme.blue(), QString("#89b4fa"));
        QCOMPARE(theme.mode(), QString("light"));

        const QString clamped = theme.ensureContrast("#303040", "#171723", 4.5);
        QVERIFY(theme.contrastRatio(clamped, "#171723") >= 4.49);
        QCOMPARE(theme.mixColors("#000000", "#ffffff", 0.5), QString("#808080"));
    }

    void backendPersistsThemePresetSettings()
    {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        {
            Backend backend(dbPath);
            QCOMPARE(backend.themePreset(), QString("omarchy"));
            QCOMPARE(backend.accentFollowsOmarchy(), true);
            backend.setThemePreset("diya");
            backend.setAccentFollowsOmarchy(false);
            QCOMPARE(backend.themePreset(), QString("diya"));
            QCOMPARE(backend.accentFollowsOmarchy(), false);
        }
        {
            Backend reloaded(dbPath);
            QCOMPARE(reloaded.themePreset(), QString("diya"));
            QCOMPARE(reloaded.accentFollowsOmarchy(), false);
            reloaded.setThemePreset("invalid_preset");
            QCOMPARE(reloaded.themePreset(), QString("diya"));
            QCOMPARE(reloaded.loreLevel(), QString("full"));
            reloaded.setLoreLevel("light");
            QCOMPARE(reloaded.loreLevel(), QString("light"));
        }
        {
            Backend reloaded2(dbPath);
            QCOMPARE(reloaded2.loreLevel(), QString("light"));
        }
        QCOMPARE(Backend::parseTaskString("Test @hetu").categoryId, 1);
        QCOMPARE(Backend::parseTaskString("Test @shilpa").categoryId, 2);
        QCOMPARE(Backend::parseTaskString("Test @chikitsa").categoryId, 3);
        QCOMPARE(Backend::parseTaskString("Test @vyavahara").categoryId, 4);
        QCOMPARE(Backend::parseTaskString("Test @adhyatma").categoryId, 5);
    }

    void margdarshakWalkthroughFlowAndPersistence()
    {
        qunsetenv("LEVELUP_SKIP_WALKTHROUGH");
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("walkthrough.db");
        Translator translator(dir.path() + "/language");
        Theme theme(dir.path());
        Backend backend(dbPath);
        QCOMPARE(backend.walkthroughCompleted(), false);

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        QObject *win = engine.rootObjects().first();
        QCOMPARE(win->property("walkthroughVisible").toBool(), true);
        QCOMPARE(win->property("walkthroughStep").toInt(), 0);

        for (int s = 0; s < 7; ++s) {
            QVERIFY(QMetaObject::invokeMethod(win, "advanceWalkthrough"));
            QCOMPARE(win->property("walkthroughStep").toInt(), s + 1);
            QCOMPARE(win->property("walkthroughVisible").toBool(), true);
        }

        // Advancing from final step completes walkthrough and persists it
        QVERIFY(QMetaObject::invokeMethod(win, "advanceWalkthrough"));
        QCOMPARE(win->property("walkthroughVisible").toBool(), false);
        QCOMPARE(backend.walkthroughCompleted(), true);

        // Replay from Help
        QVERIFY(QMetaObject::invokeMethod(win, "startWalkthrough"));
        QCOMPARE(win->property("walkthroughVisible").toBool(), true);
        QCOMPARE(win->property("walkthroughStep").toInt(), 0);
        QVERIFY(QMetaObject::invokeMethod(win, "finishWalkthrough"));
        QCOMPARE(win->property("walkthroughVisible").toBool(), false);

        Backend reloaded(dbPath);
        QCOMPARE(reloaded.walkthroughCompleted(), true);
        qputenv("LEVELUP_SKIP_WALKTHROUGH", "1");
    }

    void phase6ItihasaChronicleCadenceAndCooldown()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("chronicle.db"));
        QCOMPARE(backend.chronicleEntries().size(), 0);

        // 1. Completing a quest records an Itihasa chronicle entry
        QVERIFY(backend.addTask("Write chronicle engine @work !med ~30m"));
        const int tid = backend.tasks().first().toMap().value("id").toInt();
        QVERIFY(backend.completeTask(tid));
        QCOMPARE(backend.chronicleEntries().size(), 1);
        const QString firstLine = backend.chronicleEntries().first().toMap().value("line").toString();
        QVERIFY(!firstLine.isEmpty());

        // 2. Quiet cadence: second event on the same day does NOT add another entry
        QVERIFY(backend.toggleRestDay());
        QCOMPARE(backend.chronicleEntries().size(), 1);

        // 3. Across 8 consecutive future days, 1 entry/day is recorded and no template repeats within 14 days
        QSet<QString> seenTemplates;
        seenTemplates.insert(backend.chronicleEntries().first().toMap().value("templateId").toString());
        const QDate base = QDate::currentDate();
        for (int d = 1; d <= 8; ++d) {
            QVariantMap ctx;
            ctx["title"] = QString("Day %1 Practice").arg(d);
            ctx["xp"] = 35;
            ctx["dateOverride"] = base.addDays(d).toString(Qt::ISODate);
            QVERIFY(backend.recordChronicleEvent("quest_completed", ctx));
            const QString tpl = backend.chronicleEntries().first().toMap().value("templateId").toString();
            QVERIFY2(!seenTemplates.contains(tpl), qPrintable("Repeated template within 14 days: " + tpl));
            seenTemplates.insert(tpl);
        }
        QCOMPARE(backend.chronicleEntries().size(), 9);
    }

    void phase7MomentsFilterAndDeleteSkill()
    {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("phase7.db");
        {
            Backend backend(dbPath);
            QCOMPARE(backend.reduceMotion(), false);
            QCOMPARE(backend.completionSoundEnabled(), false);
            backend.setReduceMotion(true);
            backend.setCompletionSoundEnabled(true);
        }
        {
            Backend backend(dbPath);
            QCOMPARE(backend.reduceMotion(), true);
            QCOMPARE(backend.completionSoundEnabled(), true);

            QVERIFY(backend.addQuestArc("ML Course", "main", 100) > 0);
            QVERIFY(backend.addTask("Read paper @hetu !easy ~20m #ml &ML-Course"));
            QVERIFY(backend.addTask("Build UI @shilpa !hard ~60m #qml"));
            QCOMPARE(backend.skills().size(), 2);

            const int mlId = backend.skills().first().toMap().value("id").toInt();
            QVERIFY(backend.deleteSkill(mlId));
            QCOMPARE(backend.skills().size(), 1);

            Translator translator(dir.path() + "/language");
            Theme theme(dir.path());
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("translator", &translator);
            engine.rootContext()->setContextProperty("theme", &theme);
            engine.rootContext()->setContextProperty("backend", &backend);
            engine.load(QUrl("qrc:/Main.qml"));
            QVERIFY(!engine.rootObjects().isEmpty());

            QObject *win = engine.rootObjects().first();
            QCOMPARE(win->property("filteredTasks").toList().size(), 2);

            win->setProperty("questFilterTimeMode", 1); // <= 24m
            QCOMPARE(win->property("filteredTasks").toList().size(), 1);

            win->setProperty("questFilterTimeMode", 0);
            win->setProperty("questFilterCategory", QString("Work"));
            QCOMPARE(win->property("filteredTasks").toList().size(), 1);

            win->setProperty("questFilterCategory", QString(""));
            win->setProperty("questFilterArcOnly", true);
            QCOMPARE(win->property("filteredTasks").toList().size(), 1);

            win->setProperty("questFilterArcOnly", false);
            win->setProperty("questFilterText", QString("qml"));
            QCOMPARE(win->property("filteredTasks").toList().size(), 1);

            // Verify completed unassigned session can be assigned to a quest
            QVERIFY(backend.startScreenSession("timed", 24, -1));
            QVERIFY(backend.stopSession(-1, 24 * 60));
            const int sid = backend.recentSessions().first().toMap().value("id").toInt();
            const int targetTid = backend.tasks().first().toMap().value("id").toInt();
            QCOMPARE(backend.recentSessions().first().toMap().value("taskId").toInt(), -1);
            QVERIFY(backend.assignSession(sid, targetTid));
            QCOMPARE(backend.recentSessions().first().toMap().value("taskId").toInt(), targetTid);

            // Verify logPastSession logs offline work directly to a quest
            QVERIFY(backend.logPastSession(50, targetTid));
            QCOMPARE(backend.recentSessions().first().toMap().value("taskId").toInt(), targetTid);
            QCOMPARE(backend.recentSessions().first().toMap().value("activeMinutes").toInt(), 50);
        }
    }

    void phase1TokensPresetsAndControls()
    {
        QQuickStyle::setStyle("Basic");
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write(
            "background = \"#eff1f5\"\n"
            "dark_background = \"#e6e9ef\"\n"
            "darker_background = \"#dce0e8\"\n"
            "selection = \"#ccd0da\"\n"
            "foreground = \"#4c4f69\"\n"
            "dark_foreground = \"#303040\"\n"
            "bright_foreground = \"#1e1e2e\"\n"
            "red = \"#d20f39\"\n"
            "yellow = \"#df8e1d\"\n"
            "green = \"#40a02b\"\n"
            "blue = \"#1e66f5\"\n"
            "accent = \"#1e66f5\"\n"
            "mode = \"light\"\n");
        colors.close();

        Theme theme(dir.path());
        Backend backend(dir.filePath("tokens_test.db"));
        Translator translator;

        QQmlEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);

        QQmlComponent probeComp(&engine);
        probeComp.setData(R"qml(
            import QtQuick
            import "qrc:/components"
            Item {
                property color canvasColor: Tokens.canvas
                property color surfaceColor: Tokens.surface
                property color raisedColor: Tokens.raised
                property color accentColor: Tokens.accent
                property color mutedColor: Tokens.textMuted
                property color dangerColor: Tokens.danger
                property int radiusVal: Tokens.r
                LuButton { id: btnDefault; text: "Default" }
                LuButton { id: btnPrimary; text: "Primary"; primary: true }
                LuGhostButton { id: btnGhost; text: "Ghost" }
                LuChip { id: chip; text: "Chip" }
                LuField { id: field; placeholderText: "Type" }
                LuSlider { id: slider }
                LuProgressBar { id: bar; value: 0.5 }
                property int defaultBtnH: btnDefault.implicitHeight
                property int primaryBtnH: btnPrimary.implicitHeight
                property int ghostBtnH: btnGhost.implicitHeight
                property int chipH: chip.implicitHeight
                property int fieldH: field.implicitHeight
            }
        )qml", QUrl("qrc:/"));

        QVERIFY2(probeComp.isReady(), qPrintable(probeComp.errorString()));
        std::unique_ptr<QObject> probe(probeComp.create());
        QVERIFY(probe != nullptr);

        // Light Omarchy theme stays dark using Nila surfaces, while keeping clamped light-theme accent
        QCOMPARE(probe->property("canvasColor").value<QColor>(), QColor("#0b0d14"));
        QCOMPARE(probe->property("surfaceColor").value<QColor>(), QColor("#12151f"));
        QCOMPARE(probe->property("raisedColor").value<QColor>(), QColor("#1a1e2b"));
        QVERIFY(theme.contrastRatio(probe->property("accentColor").value<QColor>().name(), "#12151f") >= 3.0);
        QVERIFY(theme.contrastRatio(probe->property("mutedColor").value<QColor>().name(), "#12151f") >= 4.49);
        QVERIFY(theme.contrastRatio(probe->property("dangerColor").value<QColor>().name(), "#12151f") >= 4.49);

        // Named preset + accentFollowsOmarchy toggle
        backend.setThemePreset("diya");
        backend.setAccentFollowsOmarchy(false);
        QCOMPARE(probe->property("canvasColor").value<QColor>(), QColor("#0f0c09"));
        QCOMPARE(probe->property("surfaceColor").value<QColor>(), QColor("#171310"));
        QCOMPARE(probe->property("accentColor").value<QColor>(), QColor("#e3a84f"));

        backend.setThemePreset("kajal");
        QCOMPARE(probe->property("surfaceColor").value<QColor>(), QColor("#111112"));
        QCOMPARE(probe->property("accentColor").value<QColor>(), QColor("#e8e4da"));

        backend.setThemePreset("hari");
        QCOMPARE(probe->property("surfaceColor").value<QColor>(), QColor("#101714"));
        QCOMPARE(probe->property("accentColor").value<QColor>(), QColor("#86cba3"));

        // Verify custom control dimensions
        QCOMPARE(probe->property("defaultBtnH").toInt(), 28);
        QCOMPARE(probe->property("primaryBtnH").toInt(), 32);
        QCOMPARE(probe->property("ghostBtnH").toInt(), 28);
        QCOMPARE(probe->property("chipH").toInt(), 20);
        QCOMPARE(probe->property("fieldH").toInt(), 32);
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

    void audioSanctumCliampIpcPlaylistsAndDhyanaSync()
    {
        QTemporaryDir dir;
        const QString cliampDir = dir.filePath("cliamp");
        QDir().mkpath(cliampDir + "/playlists");
        qputenv("LEVELUP_CLIAMP_CONFIG_DIR", cliampDir.toUtf8());
        qputenv("LEVELUP_AUDIO_TEST_MODE", "1");

        // 1. Seed history.toml (Recently Played) and a custom playlist FocusFlow.toml
        write(cliampDir + "/history.toml",
              "[[entry]]\n"
              "path = \"spotify:track:18YHbIhrleUkKKj2DvEp79\"\n"
              "title = \"Zara Sa\"\n"
              "artist = \"Pritam, KK\"\n"
              "album = \"Jannat\"\n"
              "duration_secs = 303\n\n"
              "[[entry]]\n"
              "path = \"https://stream.example.org/lofi.ogg\"\n"
              "title = \"Midnight Lofi FM\"\n"
              "artist = \"Dhyana Radio\"\n"
              "duration_secs = 0\n");

        write(cliampDir + "/playlists/FocusFlow.toml",
              "[[track]]\n"
              "path = \"/music/deep_work.flac\"\n"
              "title = \"Deep Work Synth\"\n"
              "artist = \"Synth Master\"\n"
              "duration_secs = 240\n");

        // 2. Start a mock cliamp Unix socket server on a dedicated background thread at cliampDir/cliamp.sock
        const QString sockPath = cliampDir + "/cliamp.sock";
        QLocalServer::removeServer(sockPath);

        QString mockState = QStringLiteral("paused");
        QString mockTitle = QStringLiteral("Zara Sa");
        QString mockArtist = QStringLiteral("Pritam, KK");
        QString mockPath = QStringLiteral("spotify:track:18YHbIhrleUkKKj2DvEp79");
        QString mockPlaylist = QStringLiteral("local:Recently Played");
        int mockVol = 0;
        int mockPosition = 84;
        bool mockShuffle = false;
        QString mockRepeat = QStringLiteral("Off");
        int lastPlayedIndex = -1;
        QString lastLoadedProviderPlaylist;
        QStringList recordedOps;
        QString pendingJobOp;
        QJsonObject pendingJobParams;

        QThread serverThread;
        QObject serverWorker;
        serverWorker.moveToThread(&serverThread);
        QLocalServer *server = nullptr;
        auto cleanupThread = qScopeGuard([&]() {
            serverThread.quit();
            serverThread.wait();
        });

        QObject::connect(&serverThread, &QThread::started, &serverWorker, [&]() {
            server = new QLocalServer(&serverWorker);
            server->listen(sockPath);
            QObject::connect(server, &QLocalServer::newConnection, server, [&]() {
                while (QLocalSocket *client = server->nextPendingConnection()) {
                    QObject::connect(client, &QLocalSocket::readyRead, client, [&, client]() {
                        const QByteArray raw = client->readAll().trimmed();
                        const QJsonObject req = QJsonDocument::fromJson(raw).object();
                        const QString method = req.value("method").toString();
                        if (method == "operation.submit") {
                            const QString op = req.value("operation").toString();
                            const QJsonObject params = req.value("params").toObject();
                            recordedOps.append(op);
                            if (op == "provider.playlists" || op == "provider.tracks" || op == "provider.load") {
                                pendingJobOp = op;
                                pendingJobParams = params;
                                if (op == "provider.load") {
                                    lastLoadedProviderPlaylist = params.value("playlist").toString();
                                    lastPlayedIndex = params.value("index").toInt(0);
                                    mockPlaylist = params.value("provider").toString() + QStringLiteral(":") + lastLoadedProviderPlaylist;
                                    mockState = QStringLiteral("playing");
                                    mockTitle = QString("Bollywood Song #%1").arg(lastPlayedIndex + 1);
                                    mockPath = QString("spotify:track:bolly_%1").arg(lastPlayedIndex + 1);
                                }
                                QJsonObject jobObj;
                                jobObj["id"] = QStringLiteral("job-mock-1");
                                jobObj["state"] = QStringLiteral("queued");
                                QJsonObject resp;
                                resp["version"] = 2;
                                resp["id"] = QStringLiteral("cliamp");
                                resp["ok"] = true;
                                resp["job"] = jobObj;
                                client->write(QJsonDocument(resp).toJson(QJsonDocument::Compact) + '\n');
                                client->flush();
                                return;
                            }
                            if (op == "toggle") {
                                mockState = (mockState == "playing") ? QStringLiteral("paused") : QStringLiteral("playing");
                            } else if (op == "play") {
                                mockState = QStringLiteral("playing");
                            } else if (op == "pause") {
                                mockState = QStringLiteral("paused");
                            } else if (op == "stop") {
                                mockState = QStringLiteral("stopped");
                            } else if (op == "next") {
                                mockTitle = QStringLiteral("Midnight Lofi FM");
                                mockPath = QStringLiteral("https://stream.example.org/lofi.ogg");
                            } else if (op == "prev") {
                                mockTitle = QStringLiteral("Zara Sa");
                                mockPath = QStringLiteral("spotify:track:18YHbIhrleUkKKj2DvEp79");
                            } else if (op == "volume") {
                                mockVol = params.value("value").toInt();
                            } else if (op == "seek") {
                                mockPosition = qBound(0, mockPosition + params.value("value").toInt(), 303);
                            } else if (op == "seek.absolute") {
                                mockPosition = qBound(0, params.value("value").toInt(), 303);
                            } else if (op == "shuffle") {
                                mockShuffle = !mockShuffle;
                            } else if (op == "repeat") {
                                const QString r = params.value("name").toString();
                                mockRepeat = r.left(1).toUpper() + r.mid(1).toLower();
                            } else if (op == "load") {
                                mockPlaylist = QStringLiteral("local:") + params.value("playlist").toString();
                            } else if (op == "queue") {
                                mockPath = params.value("path").toString();
                            } else if (op == "queue.play") {
                                lastPlayedIndex = params.value("index").toInt(-1);
                                mockState = QStringLiteral("playing");
                                mockTitle = QString("Bollywood Song #%1").arg(lastPlayedIndex + 1);
                                mockPath = QString("spotify:track:bolly_%1").arg(lastPlayedIndex + 1);
                            }
                            client->write("{\"ok\":true}\n");
                            client->flush();
                        } else if (method == "job.get") {
                            QJsonObject resultObj;
                            resultObj["ok"] = true;
                            if (pendingJobOp == "provider.playlists") {
                                QJsonArray pls;
                                QJsonObject p1;
                                p1["id"] = QStringLiteral("collection:tracks");
                                p1["name"] = QStringLiteral("Your Music");
                                p1["section"] = QStringLiteral("Playlists");
                                p1["track_count"] = 645;
                                pls.append(p1);

                                QJsonObject p2;
                                p2["id"] = QStringLiteral("spotify:playlist:manan_bollywood");
                                p2["name"] = QStringLiteral("Manan bollywood");
                                p2["section"] = QStringLiteral("Playlists");
                                p2["track_count"] = 650;
                                pls.append(p2);

                                resultObj["provider"] = pendingJobParams.value("provider").toString("spotify");
                                resultObj["playlists"] = pls;
                                resultObj["total"] = 2;
                            } else if (pendingJobOp == "provider.tracks") {
                                const int offset = pendingJobParams.value("offset").toInt(0);
                                const int total = 650; // Simulate a 650-song Spotify playlist across 4 pages of 200
                                const int count = qMax(0, qMin(200, total - offset));
                                QJsonArray tracksArr;
                                for (int i = 0; i < count; ++i) {
                                    const int num = offset + i + 1;
                                    QJsonObject t;
                                    t["path"] = QString("spotify:track:bolly_%1").arg(num);
                                    t["title"] = QString("Bollywood Song #%1").arg(num);
                                    t["artist"] = QStringLiteral("Arijit Singh, Pritam");
                                    t["album"] = QStringLiteral("Bollywood Hits");
                                    t["duration_secs"] = 215;
                                    tracksArr.append(t);
                                }
                                resultObj["provider"] = pendingJobParams.value("provider").toString("spotify");
                                resultObj["playlist"] = pendingJobParams.value("playlist").toString();
                                resultObj["tracks"] = tracksArr;
                                resultObj["total"] = total;
                            } else if (pendingJobOp == "provider.load") {
                                resultObj["loaded"] = 650;
                            }

                            QJsonObject jobObj;
                            jobObj["id"] = req.value("job_id").toString();
                            jobObj["state"] = QStringLiteral("succeeded");
                            jobObj["result"] = resultObj;

                            QJsonObject resp;
                            resp["version"] = 2;
                            resp["id"] = QStringLiteral("cliamp");
                            resp["ok"] = true;
                            resp["job"] = jobObj;
                            client->write(QJsonDocument(resp).toJson(QJsonDocument::Compact) + '\n');
                            client->flush();
                        } else if (method == "state.get") {
                            QJsonObject track;
                            track["title"] = mockTitle;
                            track["artist"] = mockArtist;
                            track["album"] = QStringLiteral("Jannat");
                            track["path"] = mockPath;
                            track["duration_secs"] = 303;

                            QJsonObject snap;
                            snap["state"] = mockState;
                            snap["track"] = track;
                            snap["playlist"] = mockPlaylist;
                            snap["index"] = 0;
                            snap["total"] = 2;
                            snap["position"] = mockPosition;
                            snap["volume"] = mockVol;
                            snap["shuffle"] = mockShuffle;
                            snap["repeat"] = mockRepeat;

                            QJsonObject resp;
                            resp["version"] = 2;
                            resp["id"] = QStringLiteral("cliamp");
                            resp["ok"] = true;
                            resp["snapshot"] = snap;
                            client->write(QJsonDocument(resp).toJson(QJsonDocument::Compact) + '\n');
                            client->flush();
                        }
                    });
                }
            });
        }, Qt::DirectConnection);

        serverThread.start();
        QTRY_VERIFY(QFileInfo::exists(sockPath));

        Backend backend(dir.filePath("levelup.db"));

        // Wait for initial async Spotify provider.playlists job to complete
        QTRY_COMPARE(backend.cliampPlaylists().size(), 5); // 2 Spotify (Your Music, Manan bollywood) + 3 Local (Recently Played, Favorites, FocusFlow)

        // Verify local playlist tracks ("Recently Played" is selected initially)
        QCOMPARE(backend.cliampTracks().size(), 2);
        QCOMPARE(backend.cliampTracks().at(0).toMap().value("title").toString(), QString("Zara Sa"));
        QCOMPARE(backend.cliampTracks().at(0).toMap().value("source").toString(), QString("SPOTIFY"));
        QCOMPARE(backend.cliampTracks().at(0).toMap().value("durationLabel").toString(), QString("05:03"));
        QCOMPARE(backend.cliampTracks().at(1).toMap().value("source").toString(), QString("STREAM"));

        // Switch playlist selection to local FocusFlow
        backend.setSelectedCliampPlaylist("FocusFlow");
        QCOMPARE(backend.cliampTracks().size(), 1);
        QCOMPARE(backend.cliampTracks().at(0).toMap().value("title").toString(), QString("Deep Work Synth"));
        QCOMPARE(backend.cliampTracks().at(0).toMap().value("source").toString(), QString("LOCAL"));

        // Now click the 650-song Spotify playlist "Manan bollywood" -> verify multi-page pagination (200+200+200+50 = 650 songs!)
        backend.selectCliampPlaylist("spotify:playlist:manan_bollywood", "Manan bollywood", "spotify", false);
        QTRY_COMPARE(backend.cliampTotalTrackCount(), 650);
        QCOMPARE(backend.cliampTracks().size(), 650);
        QCOMPARE(backend.cliampTracks().first().toMap().value("title").toString(), QString("Bollywood Song #1"));
        QCOMPARE(backend.cliampTracks().last().toMap().value("title").toString(), QString("Bollywood Song #650"));
        QCOMPARE(backend.cliampTracks().last().toMap().value("rawIndex").toInt(), 649);

        // Test playlist & song search filtering while preserving rawIndex
        backend.setCliampPlaylistFilter("bollywood");
        QCOMPARE(backend.cliampPlaylists().size(), 1);
        QCOMPARE(backend.cliampPlaylists().first().toMap().value("name").toString(), QString("Manan bollywood"));
        backend.setCliampPlaylistFilter("");
        QCOMPARE(backend.cliampPlaylists().size(), 5);

        backend.setCliampTrackFilter("Song #649");
        QCOMPARE(backend.cliampTracks().size(), 1);
        const QVariantMap filteredSong = backend.cliampTracks().first().toMap();
        QCOMPARE(filteredSong.value("title").toString(), QString("Bollywood Song #649"));
        QCOMPARE(filteredSong.value("rawIndex").toInt(), 648);

        // Clicking song #649 (rawIndex 648) in a not-yet-loaded Spotify playlist triggers provider.load at index 648!
        QVERIFY(backend.cliampPlayPlaylistTrack(
            filteredSong.value("rawIndex").toInt(),
            filteredSong.value("path").toString(),
            filteredSong.value("title").toString(),
            filteredSong.value("artist").toString()
        ));
        QTRY_COMPARE(backend.cliampLoading(), false);
        QCOMPARE(lastLoadedProviderPlaylist, QString("spotify:playlist:manan_bollywood"));
        QCOMPARE(lastPlayedIndex, 648);
        QCOMPARE(backend.cliampTitle(), QString("Bollywood Song #649"));

        // Clear track filter -> all 650 songs visible again; clicking song #520 (rawIndex 519) now uses fast queue.play!
        backend.setCliampTrackFilter("");
        QCOMPARE(backend.cliampTracks().size(), 650);
        QVERIFY(backend.cliampPlayPlaylistTrack(519, "spotify:track:bolly_520", "Bollywood Song #520", "Arijit Singh"));
        QCOMPARE(lastPlayedIndex, 519);
        QCOMPARE(backend.cliampTitle(), QString("Bollywood Song #520"));

        // Test transport & audio controls over Unix socket
        QVERIFY(backend.cliampRunning());
        QCOMPARE(backend.cliampState(), QString("playing"));
        QVERIFY(backend.cliampTogglePlay());
        QCOMPARE(backend.cliampState(), QString("paused"));
        QVERIFY(backend.cliampTogglePlay());
        QCOMPARE(backend.cliampState(), QString("playing"));
        QVERIFY(backend.cliampNext());
        QCOMPARE(backend.cliampTitle(), QString("Midnight Lofi FM"));
        QVERIFY(backend.cliampPrev());
        QCOMPARE(backend.cliampTitle(), QString("Zara Sa"));

        // Volume clamping [-30, +6]
        QVERIFY(backend.cliampSetVolume(-45));
        QCOMPARE(backend.cliampVolumeDb(), -30);
        QVERIFY(backend.cliampSetVolume(15));
        QCOMPARE(backend.cliampVolumeDb(), 6);

        // Relative & absolute seeking (keyboard ±5s/±15s and click/drag on progress bar)
        QCOMPARE(backend.cliampPositionSecs(), 84);
        QVERIFY(backend.cliampSeekRelative(10));
        QCOMPARE(backend.cliampPositionSecs(), 94);
        QVERIFY(backend.cliampSeekRelative(-15));
        QCOMPARE(backend.cliampPositionSecs(), 79);
        QVERIFY(backend.cliampSeekAbsolute(210));
        QCOMPARE(backend.cliampPositionSecs(), 210);
        QVERIFY(backend.cliampSeekAbsolute(999)); // clamps to duration 303
        QCOMPARE(backend.cliampPositionSecs(), 303);

        // Shuffle & Repeat cycle
        QVERIFY(backend.cliampToggleShuffle());
        QVERIFY(backend.cliampShuffle());
        QVERIFY(backend.cliampCycleRepeat());
        QCOMPARE(backend.cliampRepeat(), QString("All"));
        QVERIFY(backend.cliampCycleRepeat());
        QCOMPARE(backend.cliampRepeat(), QString("One"));
        QVERIFY(backend.cliampCycleRepeat());
        QCOMPARE(backend.cliampRepeat(), QString("Off"));

        // Load playlist & queue track
        QVERIFY(backend.cliampLoadPlaylist("FocusFlow"));
        QCOMPARE(backend.cliampPlaylist(), QString("local:FocusFlow"));
        QVERIFY(backend.cliampPlayTrack("spotify:track:custom123", "Custom Track", "Custom Artist"));
        QCOMPARE(backend.cliampTitle(), QString("Custom Track"));

        // Test Dhyana Timer <-> Dual Audio Sync (Cliamp + Blanket)
        backend.setSyncAudioWithDhyana(true);
        QVERIFY(backend.syncAudioWithDhyana());
        QVERIFY(backend.blanketApplyPreset("rainy-study"));
        QVERIFY(backend.blanketPlaying());

        // Start a Dhyana session -> pause it -> both Cliamp and Blanket pause automatically!
        QVERIFY(backend.startScreenSession("timed", 25, -1));
        QVERIFY(backend.togglePauseSession());
        QVERIFY(backend.dhyanaPaused());
        QCOMPARE(backend.cliampState(), QString("paused"));
        QVERIFY(!backend.blanketPlaying());

        // Resume Dhyana session -> both Cliamp and Blanket resume playing automatically!
        QVERIFY(backend.togglePauseSession());
        QVERIFY(!backend.dhyanaPaused());
        QCOMPARE(backend.cliampState(), QString("playing"));
        QVERIFY(backend.blanketPlaying());

        // Stop Dhyana session -> both Cliamp and Blanket pause automatically!
        QVERIFY(backend.stopSession(-1, 600));
        QCOMPARE(backend.cliampState(), QString("paused"));
        QVERIFY(!backend.blanketPlaying());

        serverThread.quit();
        serverThread.wait();
    }

    void audioSanctumBlanketMixerPresetsAndQmlUi()
    {
        QTemporaryDir dir;
        qputenv("LEVELUP_CLIAMP_CONFIG_DIR", dir.filePath("cliamp_empty").toUtf8());
        qputenv("LEVELUP_AUDIO_TEST_MODE", "1");

        Backend backend(dir.filePath("levelup.db"));
        Theme theme(dir.path());
        Translator translator(dir.path() + "/language", dir.path());

        // 1. Verify all 14 Blanket ambient sounds are registered across 4 categories
        QCOMPARE(backend.blanketSounds().size(), 14);
        QCOMPARE(backend.blanketPresets().size(), 5);
        QCOMPARE(backend.blanketActiveSoundCount(), 0);
        QVERIFY(!backend.blanketPlaying());

        // 2. Test pressing Play when 0 sounds active -> auto-loads gentle Rain + Coffee Shop
        QVERIFY(backend.blanketTogglePlay());
        QVERIFY(backend.blanketPlaying());
        QCOMPARE(backend.blanketActiveSoundCount(), 2);

        // 3. Test presets & invalid preset handling
        QVERIFY(!backend.blanketApplyPreset("nonexistent-preset"));
        QVERIFY(backend.blanketApplyPreset("rainy-study"));
        QCOMPARE(backend.blanketActivePreset(), QString("rainy-study"));
        QCOMPARE(backend.blanketActiveSoundCount(), 3); // rain, storm, fireplace

        // 4. Test per-sound volume clamping, mute/restore toggle, and reset
        QVERIFY(!backend.blanketSetSoundVolume("invalid-sound", 50));
        QVERIFY(backend.blanketSetSoundVolume("rain", 140)); // clamps to 100
        int rainVol = -1;
        for (const QVariant &v : backend.blanketSounds()) {
            const QVariantMap m = v.toMap();
            if (m.value("id").toString() == "rain")
                rainVol = m.value("volume").toInt();
        }
        QCOMPARE(rainVol, 100);

        // Toggle rain off (0%) and back on (restores 100%)
        QVERIFY(backend.blanketToggleSound("rain"));
        QCOMPARE(backend.blanketActiveSoundCount(), 2);
        QVERIFY(backend.blanketToggleSound("rain"));
        QCOMPARE(backend.blanketActiveSoundCount(), 3);

        // Master volume clamping
        QVERIFY(backend.blanketSetMasterVolume(120));
        QCOMPARE(backend.blanketMasterVolume(), 100);
        QVERIFY(backend.blanketSetMasterVolume(65));
        QCOMPARE(backend.blanketMasterVolume(), 65);
        QVERIFY(backend.audioSummaryLabel().contains("3 ambient"));

        QVERIFY(backend.blanketResetAll());
        QCOMPARE(backend.blanketActiveSoundCount(), 0);
        QVERIFY(!backend.blanketPlaying());

        // Active sounds float to the top; deselecting returns them to their canonical position
        QCOMPARE(backend.blanketSounds().last().toMap().value("id").toString(), QString("white-noise"));
        QVERIFY(backend.blanketSetSoundVolume("white-noise", 40));
        QCOMPARE(backend.blanketSounds().first().toMap().value("id").toString(), QString("white-noise"));
        QVERIFY(backend.blanketToggleSound("white-noise"));
        QCOMPARE(backend.blanketSounds().last().toMap().value("id").toString(), QString("white-noise"));

        // 5. Load Main.qml and exercise Dhyana Audio Sanctum tabs & app switcher in both desktop and half-screen sizes
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(win != nullptr);

        win->setProperty("dhyanaVisible", true);
        QCOMPARE(win->property("dhyanaVisible").toBool(), true);
        QTest::qWait(20);

        win->setProperty("nadaVisible", true);
        QCOMPARE(win->property("nadaVisible").toBool(), true);
        QCOMPARE(win->property("dhyanaVisible").toBool(), false);
        backend.setActiveAudioApp("cliamp");
        QCOMPARE(backend.activeAudioApp(), QString("cliamp"));
        QTest::qWait(20);

        backend.setActiveAudioApp("blanket");
        QCOMPARE(backend.activeAudioApp(), QString("blanket"));
        QVERIFY(backend.blanketApplyPreset("forest-stream"));
        QTest::qWait(20);

        // Resize to half-screen Hyprland dimensions (760x500) and verify Nada stays inside window bounds
        win->setWidth(760);
        win->setHeight(500);
        QTest::qWait(20);
        QCOMPARE(win->width(), 760);
        QCOMPARE(win->height(), 500);
    }

    void morningCheckinUpdatesGunasAndCapacity()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(dir.filePath("checkin.db"));

        QVERIFY(!backend.todayCheckedIn());
        QCOMPARE(backend.todaySleepScore(), 0);
        QCOMPARE(backend.todayEnergyScore(), 0);

        // Low energy check-in should nudge Tamas and lower energy-adjusted capacity
        QVERIFY(backend.addTask("Deep refactor @work !hard ~180m"));
        QVERIFY(backend.submitMorningCheckin(2, 1, "Ship morning check-in"));
        QVERIFY(backend.todayCheckedIn());
        QCOMPARE(backend.todaySleepScore(), 2);
        QCOMPARE(backend.todayEnergyScore(), 1);
        QCOMPARE(backend.todayIntention(), QString("Ship morning check-in"));
        QCOMPARE(backend.gunaState(), QString("Tamas"));
        QVERIFY(backend.capacityHint().contains("energy-adjusted"));

        // Updating check-in to high sleep/energy updates values cleanly
        QVERIFY(backend.submitMorningCheckin(5, 5, "Full focus"));
        QCOMPARE(backend.todaySleepScore(), 5);
        QCOMPARE(backend.todayEnergyScore(), 5);
        QCOMPARE(backend.todayIntention(), QString("Full focus"));
        QVERIFY(backend.statusJson().value("today_checked_in").toBool());
    }

    void widgetPopoverLoadsCleanly()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(dir.filePath("widget.db"));
        Theme theme;
        Translator translator;
        QVERIFY(backend.addTask("Review PR @work !easy ~15m"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Widget.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
    }

    void captureWindowLoadsCleanly()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(dir.filePath("capture.db"));
        Theme theme;
        Translator translator;

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Capture.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
    }

    // ==================== Stage 1 Tests (15 cases) ====================

    void stage1LevelIndependentFromRank()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_level_rank.db");
        Backend backend(dbFile);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_lr");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE player SET level = 50 WHERE id = 1"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_lr");
        backend.refresh();
        QCOMPARE(backend.level(), 50);
        QCOMPARE(backend.rank(), QString("E"));
    }

    void stage1GateProgressThreeHoursDailyCap()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_3hcap.db");
        Backend backend(dbFile);
        const qint64 noonToday = QDateTime(QDate::currentDate(), QTime(12, 0)).toSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_3h");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                      "VALUES ('timed', 18000, 'screen', ?, ?, 0)");
            q.addBindValue(noonToday - 18000);
            q.addBindValue(noonToday);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_3h");
        backend.refresh();
        QCOMPARE(backend.gateLiveHours(), 3.0);
    }

    void stage1GateProgressBackfillFromExistingSessions()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_backfill.db");
        {
            Backend initBackend(dbFile);
            const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_bf");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("DELETE FROM gate_progress"));
            q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                      "VALUES ('timed', 7200, 'screen', ?, ?, 0)");
            q.addBindValue(nowTs - 7200);
            q.addBindValue(nowTs);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_bf");

        Backend reopened(dbFile);
        QCOMPARE(reopened.gateLiveHours(), 2.0);
    }

    void stage1GateProgressOfflineLog25PercentCap()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_logcap.db");
        Backend backend(dbFile);
        QVERIFY(backend.addQuestArc(QStringLiteral("Log Cap Arc"), QStringLiteral("main"), 50) > 0);

        // Seed 20h of offline log across 10 days (2h/day) + 18h of live across 6 days (3h/day).
        // For E->D (25h), max log counted is 25% of 25h = 6.25h. 18 + 6.25 = 24.25h < 25h -> still locked!
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_lc");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int d = 0; d < 10; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 7200, 'screen', ?, ?, 1)");
                q.addBindValue(endTs - 7200);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            for (int d = 10; d < 16; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_lc");
        backend.refresh();

        QCOMPARE(backend.gateLogHours(), 20.0);
        QCOMPARE(backend.gateLiveHours(), 18.0);
        const QVariantMap trialD = backend.rankTrials().at(0).toMap();
        QVERIFY(!trialD.value("eligible").toBool());
        QCOMPARE(trialD.value("countedHours").toDouble(), 24.3); // 24.25 rounded to 1 decimal
    }

    void stage1GateEDRequires25HoursAndStartedAdhyaya()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_ed.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_ed_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int d = 0; d < 9; ++d) {
                const int secs = (d < 8) ? 10800 : 3600;
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', ?, 'screen', ?, ?, 0)");
                q.addBindValue(secs);
                q.addBindValue(endTs - secs);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_ed_conn");
        backend.refresh();
        QVERIFY(!backend.rankTrials().at(0).toMap().value("eligible").toBool());

        QVERIFY(backend.addQuestArc(QStringLiteral("Started Adhyaya"), QStringLiteral("main"), 50) > 0);
        QVERIFY(backend.rankTrials().at(0).toMap().value("eligible").toBool());
    }

    void stage1GateDCRequires75HoursAndFocus15()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_dc.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_dc_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-10 days') WHERE to_rank = 'D'"));
            for (int d = 0; d < 25; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            QVERIFY(q.exec("UPDATE player_attributes SET value = 14 WHERE attribute_name = 'FOCUS'"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_dc_conn");
        backend.refresh();
        QCOMPARE(backend.rank(), QString("D"));
        QVERIFY(!backend.rankTrials().at(1).toMap().value("eligible").toBool());

        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_dc_conn2");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE player_attributes SET value = 15 WHERE attribute_name = 'FOCUS'"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_dc_conn2");
        backend.refresh();
        QVERIFY(backend.rankTrials().at(1).toMap().value("eligible").toBool());
    }

    void stage1GateCBRequires150HoursAndClosedAdhyaya()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_cb.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_cb_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-10 days') WHERE to_rank IN ('D','C')"));
            for (int d = 0; d < 50; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_cb_conn");
        backend.refresh();
        QCOMPARE(backend.rank(), QString("C"));
        QVERIFY(!backend.rankTrials().at(2).toMap().value("eligible").toBool());

        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_cb_conn2");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("INSERT INTO quests (title, quest_type, status) VALUES ('Closed 1', 'main', 'completed')"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_cb_conn2");
        backend.refresh();
        QVERIFY(backend.rankTrials().at(2).toMap().value("eligible").toBool());
    }

    void stage1GateBARequires300HoursAndClosedAdhyaya10Karya()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_ba.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_ba_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-10 days') WHERE to_rank IN ('D','C','B')"));
            for (int d = 0; d < 100; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            QVERIFY(q.exec("INSERT INTO quests (title, quest_type, status) VALUES ('Arc 9', 'main', 'completed')"));
            const int qid = q.lastInsertId().toInt();
            for (int i = 0; i < 9; ++i) {
                q.prepare("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes, status, quest_id) VALUES (?, 1, 'med', 25, 'completed', ?)");
                q.addBindValue(QString("Karya %1").arg(i));
                q.addBindValue(qid);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_ba_conn");
        backend.refresh();
        QCOMPARE(backend.rank(), QString("B"));
        QVERIFY(!backend.rankTrials().at(3).toMap().value("eligible").toBool());

        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_ba_conn2");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes, status, quest_id) VALUES ('Karya 10', 1, 'med', 25, 'completed', (SELECT id FROM quests WHERE title='Arc 9'))"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_ba_conn2");
        backend.refresh();
        QVERIFY(backend.rankTrials().at(3).toMap().value("eligible").toBool());
    }

    void stage1GateASRequires500HoursTwoAdhyayasAndKalaL10()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_as.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_as_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-10 days') WHERE to_rank IN ('D','C','B','A')"));
            for (int d = 0; d < 167; ++d) { // 167 * 3 = 501h
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            QVERIFY(q.exec("INSERT INTO quests (title, quest_type, status) VALUES ('Closed A', 'main', 'completed')"));
            QVERIFY(q.exec("INSERT INTO quests (title, quest_type, status) VALUES ('Closed B', 'main', 'completed')"));
            QVERIFY(q.exec("INSERT INTO skills (name, level) VALUES ('Rust', 9)"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_as_conn");
        backend.refresh();
        QCOMPARE(backend.rank(), QString("A"));
        QVERIFY(!backend.rankTrials().at(4).toMap().value("eligible").toBool());

        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_as_conn2");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE skills SET level = 10 WHERE name = 'Rust'"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_as_conn2");
        backend.refresh();
        QVERIFY(backend.rankTrials().at(4).toMap().value("eligible").toBool());
    }

    void stage1SevenDayCooldownBetweenGates()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_cd.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_cd_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-2 days') WHERE to_rank = 'D'"));
            QVERIFY(q.exec("UPDATE player_attributes SET value = 15 WHERE attribute_name = 'FOCUS'"));
            for (int d = 0; d < 25; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_cd_conn");
        backend.refresh();

        const QVariantMap lockedC = backend.rankTrials().at(1).toMap();
        QVERIFY(!lockedC.value("eligible").toBool());
        QVERIFY(lockedC.value("cooldownDaysRemaining").toInt() >= 4);

        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_cd_conn2");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET completed_at = datetime('now', '-8 days') WHERE to_rank = 'D'"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_cd_conn2");
        backend.refresh();
        QVERIFY(backend.rankTrials().at(1).toMap().value("eligible").toBool());
    }

    void stage1GateUnlocksAndFreeDefaults()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_unlocks.db");
        Backend backend(dbFile);

        // Always free
        QVERIFY(backend.hasUnlock("pigment.nila"));
        QVERIFY(backend.hasUnlock("pigment.omarchy"));
        QVERIFY(!backend.hasUnlock("pigment.kajal"));
        QVERIFY(!backend.hasUnlock("drishti.2"));
        QVERIFY(!backend.hasUnlock("record.gate"));
        QVERIFY(!backend.hasUnlock("pustaka"));

        // Seed 25h + Adhyaya and complete E->D trial
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_ul_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int d = 0; d < 9; ++d) {
                const int secs = (d < 8) ? 10800 : 3600;
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', ?, 'screen', ?, ?, 0)");
                q.addBindValue(secs);
                q.addBindValue(endTs - secs);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_ul_conn");
        QVERIFY(backend.addQuestArc(QStringLiteral("Adhyaya D"), QStringLiteral("main"), 50) > 0);
        QVERIFY(backend.startRankTrial());
        const int t1 = backend.tasks().at(0).toMap().value("id").toInt();
        const int t2 = backend.tasks().at(1).toMap().value("id").toInt();
        QVERIFY(backend.completeTask(t1));
        QVERIFY(backend.completeTask(t2));

        QVERIFY(backend.hasUnlock("drishti.2"));
        QVERIFY(backend.hasUnlock("shakha.3"));
        QVERIFY(backend.hasUnlock("pigment.kajal"));
        QVERIFY(backend.hasUnlock("record.gate"));
        QVERIFY(!backend.hasUnlock("pigment.hari"));
    }

    void stage1SandboxOpensToolsAndPigmentsOnly()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s1_sandbox.db"));

        QVERIFY(!backend.sandboxMode());
        backend.setSandboxMode(true);
        QVERIFY(backend.sandboxMode());

        // Tools and pigments are open
        QVERIFY(backend.hasUnlock("pigment.kajal"));
        QVERIFY(backend.hasUnlock("pigment.hari"));
        QVERIFY(backend.hasUnlock("pigment.diya"));
        QVERIFY(backend.hasUnlock("drishti.12"));
        QVERIFY(backend.hasUnlock("surface.editor"));
        QVERIFY(backend.hasUnlock("mouna"));

        // Records and Pustaka remain sealed
        QVERIFY(!backend.hasUnlock("record.gate"));
        QVERIFY(!backend.hasUnlock("record.kala"));
        QVERIFY(!backend.hasUnlock("record.adhyaya"));
        QVERIFY(!backend.hasUnlock("record.year"));
        QVERIFY(!backend.hasUnlock("pustaka"));
    }

    void stage1SandboxWritesItihasaLineOnceOnEnable()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s1_sb_log.db"));

        // Even if another chronicle event happened today, enabling Sandbox still records 1 Itihasa line
        QVERIFY(backend.addTask("Daily task @work !easy ~10m"));
        const int tid = backend.tasks().at(0).toMap().value("id").toInt();
        QVERIFY(backend.completeTask(tid));
        const int beforeCount = backend.chronicleEntries().size();

        backend.setSandboxMode(true);
        QCOMPARE(backend.chronicleEntries().size(), beforeCount + 1);
        QCOMPARE(backend.chronicleEntries().first().toMap().value("eventType").toString(), QString("sandbox_enabled"));

        backend.setSandboxMode(false);
        QCOMPARE(backend.chronicleEntries().size(), beforeCount + 1);
    }

    void stage1GateCeremonySignalAndUndoRollback()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s1_ceremony.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s1_cer_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int d = 0; d < 9; ++d) {
                const int secs = (d < 8) ? 10800 : 3600;
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', ?, 'screen', ?, ?, 0)");
                q.addBindValue(secs);
                q.addBindValue(endTs - secs);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s1_cer_conn");
        QVERIFY(backend.addQuestArc(QStringLiteral("Ceremony Arc"), QStringLiteral("main"), 50) > 0);
        QVERIFY(backend.startRankTrial());

        QSignalSpy spy(&backend, &Backend::gateCeremonyTriggered);
        const int t1 = backend.tasks().at(0).toMap().value("id").toInt();
        const int t2 = backend.tasks().at(1).toMap().value("id").toInt();
        QVERIFY(backend.completeTask(t1));
        QCOMPARE(spy.count(), 0);
        QVERIFY(backend.completeTask(t2));
        QCOMPARE(spy.count(), 1);
        const QList<QVariant> args = spy.takeFirst();
        QCOMPARE(args.at(0).toString(), QString("D"));
        QCOMPARE(args.at(1).toString(), QString("kajal"));
        QVERIFY(backend.hasUnlock("pigment.kajal"));

        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.rank(), QString("E"));
        QVERIFY(!backend.hasUnlock("pigment.kajal"));
    }

    void stage1MainQmlLoadsWithUnlocksAndSandbox()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(dir.filePath("s1_main.db"));
        Theme theme;
        Translator translator;

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
    }

    // ==================== Stage 2 Tests (12 cases) ====================

    void stage2DrishtiSlotLimitsAndSavedViewsCrud()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s2_drishti.db"));
        QCOMPARE(backend.drishtiSlotLimit(), 0);
        QVERIFY(!backend.addView("Work", "@work"));

        backend.setSandboxMode(true);
        QCOMPARE(backend.drishtiSlotLimit(), 12);
        QVERIFY(backend.addView("Work ML", "@work #ml ^week"));
        QCOMPARE(backend.views().size(), 1);

        const int vid = backend.views().at(0).toMap().value("id").toInt();
        backend.applyView(vid);
        QCOMPARE(backend.activeViewName(), QString("Work ML"));
        QCOMPARE(backend.activeViewQuery(), QString("@work #ml ^week"));

        backend.clearActiveView();
        QCOMPARE(backend.activeViewQuery(), QString(""));
        QVERIFY(backend.deleteView(vid));
        QCOMPARE(backend.views().size(), 0);
    }

    void stage2DrishtiQueryMatching()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s2_match.db"));
        backend.setSandboxMode(true);
        QVERIFY(backend.addShakha("guitar", 4));
        QVERIFY(backend.addTask("Train transformer @work #ml !hard ^tomorrow"));
        QVERIFY(backend.addTask("Practice arpeggios @guitar #music !easy ^today"));

        QCOMPARE(backend.tasks().size(), 2);
        const QVariantMap mlTask = (backend.tasks().at(0).toMap().value("title").toString().contains("transformer"))
            ? backend.tasks().at(0).toMap()
            : backend.tasks().at(1).toMap();
        const QVariantMap guitarTask = (backend.tasks().at(0).toMap().value("title").toString().contains("arpeggios"))
            ? backend.tasks().at(0).toMap()
            : backend.tasks().at(1).toMap();

        QVERIFY(backend.taskMatchesViewQuery(mlTask, "@work #ml ^week !hard"));
        QVERIFY(!backend.taskMatchesViewQuery(guitarTask, "@work #ml ^week"));
        QVERIFY(backend.taskMatchesViewQuery(guitarTask, "@guitar ^today"));
    }

    void stage2CliViewCommand()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s2_cli.db");
        {
            Backend b(dbFile);
            b.setSandboxMode(true);
        }
        const QString bin = QCoreApplication::applicationDirPath() + "/../levelup";
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("LEVELUP_DB_PATH", dbFile);

        QProcess proc;
        proc.setProcessEnvironment(env);
        proc.start(bin, {"view", "add", "FocusWork", "@work #ml"});
        QVERIFY(proc.waitForFinished(5000));
        QCOMPARE(proc.exitCode(), 0);

        QProcess listProc;
        listProc.setProcessEnvironment(env);
        listProc.start(bin, {"view", "list", "--json"});
        QVERIFY(listProc.waitForFinished(5000));
        QCOMPARE(listProc.exitCode(), 0);
        const QJsonObject obj = QJsonDocument::fromJson(listProc.readAllStandardOutput()).object();
        QCOMPARE(obj.value("views").toArray().size(), 1);
        QCOMPARE(obj.value("views").toArray().at(0).toObject().value("name").toString(), QString("FocusWork"));
    }

    void stage2ShakhaCreationParserAndSlotLimits()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s2_shakha.db"));
        QCOMPARE(backend.shakhaSlotLimit(), 0);
        QVERIFY(!backend.addShakha("guitar", 4));

        backend.setSandboxMode(true);
        QCOMPARE(backend.shakhaSlotLimit(), 8);
        QVERIFY(backend.addShakha("guitar", 5)); // Self-Growth (category 5)
        QVERIFY(backend.addTask("Learn scales @guitar !med ~25m"));

        QCOMPARE(backend.tasks().size(), 1);
        const QVariantMap t = backend.tasks().at(0).toMap();
        QCOMPARE(t.value("categoryName").toString(), QString("Self-Growth"));
        QCOMPARE(t.value("shakhaName").toString(), QString("guitar"));
    }

    void stage2ShakhaReparentDoesNotRewriteHistory()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s2_reparent.db");
        Backend backend(dbFile);
        backend.setSandboxMode(true);
        QVERIFY(backend.addShakha("guitar", 4)); // Personal
        QVERIFY(backend.addTask("Old session @guitar !easy ~20m"));
        const int oldTaskId = backend.tasks().at(0).toMap().value("id").toInt();
        QVERIFY(backend.completeTask(oldTaskId));

        const int sid = backend.shakhas().at(0).toMap().value("id").toInt();
        QVERIFY(backend.reparentShakha(sid, 5)); // Reparent to Self-Growth

        // Historical completed task must retain category_id = 4 (Personal)
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s2_rep_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("SELECT category_id FROM tasks WHERE id = ?");
            q.addBindValue(oldTaskId);
            QVERIFY(q.exec() && q.next());
            QCOMPARE(q.value(0).toInt(), 4);
            db.close();
        }
        QSqlDatabase::removeDatabase("s2_rep_conn");

        // New tasks inherit Self-Growth (5)
        QVERIFY(backend.addTask("New session @guitar !easy ~20m"));
        QCOMPARE(backend.tasks().at(0).toMap().value("categoryName").toString(), QString("Self-Growth"));
    }

    void stage2ParserKeepsPlainAndLoreAliasesInBothModes()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s2_lore_parse.db"));
        for (const QString &mode : {QStringLiteral("full"), QStringLiteral("light")}) {
            backend.setLoreLevel(mode);
            QCOMPARE(Backend::parseTaskString("Study @hetu").categoryId, 1);
            QCOMPARE(Backend::parseTaskString("Study @academics").categoryId, 1);
            QCOMPARE(Backend::parseTaskString("Ship @shilpa").categoryId, 2);
            QCOMPARE(Backend::parseTaskString("Ship @work").categoryId, 2);
            QCOMPARE(Backend::parseTaskString("Run @chikitsa").categoryId, 3);
            QCOMPARE(Backend::parseTaskString("Run @health").categoryId, 3);
        }
    }

    void stage2DinacharyaDailyAndWeekdaysSpawning()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s2_routine.db"));
        backend.setSandboxMode(true);

        // Monday (weekday) -> both daily and weekdays spawn
        const QDate monday(2026, 11, 16);
        QVERIFY(backend.addRoutine("Morning stretch", "daily", 3, -1, "easy", 15));
        QVERIFY(backend.addRoutine("Deep work sprint", "weekdays", 2, -1, "med", 30));
        // Clear auto-spawned today tasks so we can test explicit dates cleanly
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s2_rt_conn");
            db.setDatabaseName(dir.filePath("s2_routine.db"));
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("DELETE FROM tasks WHERE routine_id IS NOT NULL"));
            QVERIFY(q.exec("UPDATE routines SET last_spawned_day = ''"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s2_rt_conn");

        QVERIFY(backend.syncRoutinesForDay(monday));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s2_rt_chk1");
            db.setDatabaseName(dir.filePath("s2_routine.db"));
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("SELECT COUNT(*) FROM tasks WHERE routine_id IS NOT NULL AND routine_day = '2026-11-16'") && q.next());
            QCOMPARE(q.value(0).toInt(), 2);
            db.close();
        }
        QSqlDatabase::removeDatabase("s2_rt_chk1");

        // Saturday (weekend) -> only 'daily' spawns, 'weekdays' does not
        const QDate saturday(2026, 11, 21);
        QVERIFY(backend.syncRoutinesForDay(saturday));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s2_rt_chk2");
            db.setDatabaseName(dir.filePath("s2_routine.db"));
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("SELECT COUNT(*) FROM tasks WHERE routine_id IS NOT NULL AND routine_day = '2026-11-21'") && q.next());
            QCOMPARE(q.value(0).toInt(), 1);
            db.close();
        }
        QSqlDatabase::removeDatabase("s2_rt_chk2");
    }

    void stage2DinacharyaQuietLapseWithoutPenalty()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s2_lapse.db");
        Backend backend(dbFile);
        backend.setSandboxMode(true);
        QVERIFY(backend.addRoutine("Daily reading", "daily", 1, -1, "easy", 20));
        const int xpBefore = backend.totalXp();

        // Simulate yesterday's uncompleted routine instance
        const QDate yesterday = QDate::currentDate().addDays(-1);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s2_lp_conn");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("UPDATE tasks SET routine_day = ? WHERE routine_id IS NOT NULL");
            q.addBindValue(yesterday.toString(Qt::ISODate));
            QVERIFY(q.exec());
            QVERIFY(q.exec("UPDATE routines SET last_spawned_day = ''"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s2_lp_conn");

        backend.refresh();
        // Yesterday's uncompleted instance quietly lapsed (removed), today's spawned cleanly, 0 XP lost
        QCOMPARE(backend.tasks().size(), 1);
        QCOMPARE(backend.totalXp(), xpBefore);
    }

    void stage2DinacharyaCompletionEarnsNormalXp()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s2_rxp.db"));
        backend.setSandboxMode(true);
        QVERIFY(backend.addRoutine("Daily kata", "daily", 2, -1, "med", 30));
        QCOMPARE(backend.tasks().size(), 1);
        const int tid = backend.tasks().at(0).toMap().value("id").toInt();
        const int xpBefore = backend.totalXp();
        QVERIFY(backend.completeTask(tid));
        QVERIFY(backend.totalXp() > xpBefore);
    }

    void stage2ConfiguringCustomizationEarnsZeroXp()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s2_0xp.db"));
        backend.setSandboxMode(true);
        const int xpBefore = backend.totalXp();
        const int lvlBefore = backend.level();

        QVERIFY(backend.addView("V1", "@work"));
        QVERIFY(backend.addShakha("guitar", 4));
        QVERIFY(backend.addRoutine("Daily stretch", "daily", 3));

        QCOMPARE(backend.totalXp(), xpBefore);
        QCOMPARE(backend.level(), lvlBefore);
    }

    void stage2LoreStringsAndGlossaryContainNewTerms()
    {
        QFile f(QStringLiteral(":/lore/default.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        const QJsonObject terms = root.value("terms").toObject();
        QCOMPARE(terms.value("views").toObject().value("full").toString(), QString("Drishti"));
        QCOMPARE(terms.value("views").toObject().value("light").toString(), QString("Views"));
        QCOMPARE(terms.value("branches").toObject().value("full").toString(), QString("Shakha"));
        QCOMPARE(terms.value("branches").toObject().value("light").toString(), QString("Branches"));
        QCOMPARE(terms.value("routines").toObject().value("full").toString(), QString("Dinacharya"));
        QCOMPARE(terms.value("routines").toObject().value("light").toString(), QString("Routines"));
        QCOMPARE(terms.value("seals").toObject().value("full").toString(), QString("Mudra"));
        QCOMPARE(terms.value("seals").toObject().value("light").toString(), QString("Seals"));
        QCOMPARE(terms.value("book").toObject().value("full").toString(), QString("Pustaka"));
        QCOMPARE(terms.value("book").toObject().value("light").toString(), QString("Book"));
        QCOMPARE(terms.value("quiet_mode").toObject().value("full").toString(), QString("Mouna"));
        QCOMPARE(terms.value("quiet_mode").toObject().value("light").toString(), QString("Quiet mode"));
    }

    void stage2MainQmlLoadsCleanlyWithDrishtiAndCustomization()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(dir.filePath("s2_main.db"));
        backend.setSandboxMode(true);
        QVERIFY(backend.addView("Work", "@work"));
        Theme theme;
        Translator translator;

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
    }

    // ==================== Stage 3 Tests (10 cases) ====================

    void stage3DiscoveriesRequire10SessionsAndWeeklyCadence()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s3_disc.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();

        // 9 sessions -> no discovery
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s3_d9");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int i = 0; i < 9; ++i) {
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 1500, 'screen', ?, ?, 0)");
                q.addBindValue(nowTs - (i + 1) * 3600);
                q.addBindValue(nowTs - (i + 1) * 3600 + 1500);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s3_d9");
        backend.refresh();
        QCOMPARE(backend.discoveries().size(), 0);

        // 10th session -> discovery generated, mentions "10 sessions", weekly cadence blocks immediate 2nd
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s3_d10");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                      "VALUES ('timed', 1500, 'screen', ?, ?, 0)");
            q.addBindValue(nowTs - 40000);
            q.addBindValue(nowTs - 40000 + 1500);
            QVERIFY(q.exec());
            db.close();
        }
        QSqlDatabase::removeDatabase("s3_d10");
        backend.refresh();
        QCOMPARE(backend.discoveries().size(), 1);
        QVERIFY(backend.latestDiscovery().value("text").toString().contains("10 sessions"));
        QVERIFY(!backend.evaluateDiscoveries(false));
        QCOMPARE(backend.discoveries().size(), 1);
    }

    void stage3DiscoveriesUnlockKindsByRank()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s3_dkind.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s3_dk");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int i = 0; i < 10; ++i) {
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 1500, 'screen', ?, ?, 0)");
                q.addBindValue(nowTs - (i + 1) * 3600);
                q.addBindValue(nowTs - (i + 1) * 3600 + 1500);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s3_dk");
        backend.refresh();
        const QString kindE = backend.latestDiscovery().value("kind").toString();
        QVERIFY(kindE == "busiest_weekday" || kindE == "longest_session");
    }

    void stage3MudrasCountAndOneThirdHidden()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s3_mudra.db"));
        QCOMPARE(backend.mudras().size(), 20);
        int hiddenCount = 0;
        for (const QVariant &mv : backend.mudras()) {
            const QVariantMap mm = mv.toMap();
            if (mm.value("hidden").toBool()) {
                hiddenCount++;
                if (!mm.value("earned").toBool())
                    QCOMPARE(mm.value("title").toString(), QString("Hidden Mudra"));
            }
        }
        QCOMPARE(hiddenCount, 7);
    }

    void stage3MudrasCraftAndFirstsUnlock()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s3_m_unlock.db"));
        backend.setSandboxMode(true);
        QVERIFY(backend.addView("W", "@work"));
        backend.toggleRestDay();
        QVERIFY(backend.addTask("Deep session @work !med ~50m"));
        const int tid = backend.tasks().at(0).toMap().value("id").toInt();
        QVERIFY(backend.logPastSession(50, tid)); // 50m -> qualifies for both ghati (24m) and muhurta (48m)

        QSet<QString> earnedIds;
        for (const QVariant &mv : backend.mudras()) {
            const QVariantMap mm = mv.toMap();
            if (mm.value("earned").toBool())
                earnedIds.insert(mm.value("id").toString());
        }
        QVERIFY(earnedIds.contains("first_drishti"));
        QVERIFY(earnedIds.contains("first_khali"));
        QVERIFY(earnedIds.contains("first_ghati"));
        QVERIFY(earnedIds.contains("first_muhurta"));
    }

    void stage3PustakaHiddenUntilRankSAndNotSandbox()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s3_p_hide.db"));
        backend.setSandboxMode(true);
        QVERIFY(!backend.pustakaUnlocked());
        QCOMPARE(backend.pustakas().size(), 0);
        QVERIFY(backend.exportPustakaMarkdown(1, dir.filePath("nope.md")).isEmpty());
    }

    void stage3PustakaOpensAtSAndSealsEvery100Hours()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s3_p_vol.db");
        Backend backend(dbFile);
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();

        // Pass all gates up to S and seed 501h (167 days * 3h/day)
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s3_pv1");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-10 days')"));
            QVERIFY(q.exec("INSERT OR IGNORE INTO unlocks (key, source) VALUES ('pustaka', 'gate')"));
            for (int d = 0; d < 167; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s3_pv1");
        backend.refresh();

        QVERIFY(backend.pustakaUnlocked());
        QCOMPARE(backend.pustakas().size(), 1);
        QCOMPARE(backend.pustakas().at(0).toMap().value("title").toString(), QString("Pustaka I"));
        QVERIFY(!backend.pustakas().at(0).toMap().value("sealed").toBool());

        // Add 34 more days * 3h = +102h -> total 603h -> Pustaka I seals, Pustaka II opens!
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s3_pv2");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (int d = 167; d < 201; ++d) {
                const qint64 endTs = nowTs - qint64(d) * 86400;
                q.prepare("INSERT INTO dhyana_sessions (mode, target_secs, origin, started_at, ended_at, is_log) "
                          "VALUES ('timed', 10800, 'screen', ?, ?, 0)");
                q.addBindValue(endTs - 10800);
                q.addBindValue(endTs);
                QVERIFY(q.exec());
            }
            db.close();
        }
        QSqlDatabase::removeDatabase("s3_pv2");
        backend.refresh();

        QCOMPARE(backend.pustakas().size(), 2);
        QVERIFY(backend.pustakas().at(0).toMap().value("sealed").toBool());
        QCOMPARE(backend.pustakas().at(1).toMap().value("title").toString(), QString("Pustaka II"));
        QVERIFY(!backend.pustakas().at(1).toMap().value("sealed").toBool());
    }

    void stage3PustakaMarkdownExportContent()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s3_p_exp.db");
        Backend backend(dbFile);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s3_pe");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-10 days')"));
            QVERIFY(q.exec("INSERT OR IGNORE INTO unlocks (key, source) VALUES ('pustaka', 'gate')"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s3_pe");
        backend.refresh();

        const QString outPath = dir.filePath("pustaka_1.md");
        QCOMPARE(backend.exportPustakaMarkdown(1, outPath), outPath);
        QFile f(outPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(f.readAll());
        QVERIFY(content.contains("# Pustaka I"));
        QVERIFY(content.contains("self-reported effective time"));
        QVERIFY(content.contains("## Gate Records"));
        QVERIFY(content.contains("## Earned Mudras"));
    }

    void stage3MounaSilencesMargdarshak()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s3_mouna.db"));
        backend.setMounaEnabled(true);
        QVERIFY(!backend.mounaEnabled()); // Locked before S / Sandbox

        backend.setSandboxMode(true);
        backend.setMounaEnabled(true);
        QVERIFY(backend.mounaEnabled());
        QCOMPARE(backend.directorOffers().size(), 0);
        QVERIFY(!backend.evaluateDiscoveries(true));
    }

    void stage3TeachExportAndImportAdhyayaTemplate()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("s3_teach.db"));
        backend.setSandboxMode(true);
        const int qid = backend.addQuestArc("Systems Mastery", "main", 200);
        QVERIFY(qid > 0);
        QVERIFY(backend.addTask("Read DDIA @academics !hard ~45m"));
        QVERIFY(backend.assignTaskToQuestArc(backend.tasks().at(0).toMap().value("id").toInt(), qid));

        const QString tmplPath = dir.filePath("systems.json");
        QCOMPARE(backend.exportAdhyayaTemplate(qid, tmplPath), tmplPath);
        QVERIFY(QFile::exists(tmplPath));

        // Verify teach_shared Mudra earned
        bool teachMudra = false;
        for (const QVariant &mv : backend.mudras()) {
            const QVariantMap mm = mv.toMap();
            if (mm.value("id").toString() == "teach_shared" && mm.value("earned").toBool())
                teachMudra = true;
        }
        QVERIFY(teachMudra);

        // Import into a fresh backend
        QTemporaryDir dir2;
        Backend backend2(dir2.filePath("s3_teach_in.db"));
        QVERIFY(backend2.importAdhyayaTemplate(tmplPath));
        QCOMPARE(backend2.questArcs().size(), 1);
        QCOMPARE(backend2.tasks().size(), 1);
    }

    void stage3MainQmlLoadsCleanlyWithMudrasAndPustaka()
    {
        QTemporaryDir dir;
        const QString dbFile = dir.filePath("s3_main.db");
        Backend backend(dbFile);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "s3_mq");
            db.setDatabaseName(dbFile);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE trials SET status = 'passed', completed_at = datetime('now', '-10 days')"));
            QVERIFY(q.exec("INSERT OR IGNORE INTO unlocks (key, source) VALUES ('pustaka', 'gate')"));
            db.close();
        }
        QSqlDatabase::removeDatabase("s3_mq");
        backend.refresh();

        Theme theme;
        Translator translator;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
    }

    void playbookLoadsSeedDeckAndSeparatesKinds()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("pb_seed.db"));

        const QVariantList entries = backend.playbookEntries();
        QVERIFY(entries.size() >= 20);

        int actionableCount = 0;
        int ideaCount = 0;
        for (const QVariant &v : entries) {
            const QString k = v.toMap().value("kind").toString();
            if (k == "actionable") actionableCount++;
            else if (k == "idea") ideaCount++;
        }
        QVERIFY(actionableCount >= 10);
        QVERIFY(ideaCount >= 10);

        // Fresh DB starts in Tamas (rhythmDays < 2) and mounaEnabled == false -> tamasTip populated
        QCOMPARE(backend.gunaState(), QStringLiteral("Tamas"));
        QVERIFY(!backend.tamasTip().isEmpty());
        QVERIFY(!backend.tamasTip().value("id").toString().isEmpty());
    }

    void playbookRespectsMounaAndShufflesTamasTip()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("pb_mouna.db"));
        QCOMPARE(backend.gunaState(), QStringLiteral("Tamas"));

        const QString firstId = backend.tamasTip().value("id").toString();
        QVERIFY(!firstId.isEmpty());

        backend.shuffleTamasTip();
        const QString secondId = backend.tamasTip().value("id").toString();
        QVERIFY(!secondId.isEmpty());
        QVERIFY(secondId != firstId);

        // Enabling Mouna (unlocked via Sandbox) silences Tamas nudges
        backend.setSandboxMode(true);
        backend.setMounaEnabled(true);
        QVERIFY(backend.tamasTip().isEmpty());

        // Disabling Mouna restores Tamas nudge
        backend.setMounaEnabled(false);
        QVERIFY(!backend.tamasTip().isEmpty());
    }

    void playbookAddPinMuteDeleteAndQuickAction()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("pb_crud.db"));

        QVERIFY(backend.addPlaybookEntry(
            "actionable",
            "Write 10-line C++ Repro",
            "Isolate the bug in a minimal 10-line file before guessing.",
            "Personal",
            "Tamas",
            "debugging",
            10,
            ""));

        QString customId;
        for (const QVariant &v : backend.playbookEntries()) {
            const QVariantMap em = v.toMap();
            if (em.value("title").toString() == "Write 10-line C++ Repro") {
                customId = em.value("id").toString();
                QCOMPARE(em.value("custom").toBool(), true);
                QCOMPARE(em.value("quickActionType").toString(), QStringLiteral("dhyana"));
                QCOMPARE(em.value("quickActionMinutes").toInt(), 10);
                break;
            }
        }
        QVERIFY(customId.startsWith("user_"));

        // Pin sorts it to the top
        QVERIFY(backend.togglePinPlaybookEntry(customId));
        QCOMPARE(backend.playbookEntries().first().toMap().value("id").toString(), customId);

        // Quick action starts a 10m timed Dhyana session
        QVERIFY(backend.applyPlaybookQuickAction(customId));
        QVERIFY(backend.dhyanaActive());
        QCOMPARE(backend.dhyanaTargetSecs(), 600);
        backend.stopSession();

        // Built-in entries cannot be deleted, only muted
        QVERIFY(!backend.deletePlaybookEntry("act_two_minute"));
        QVERIFY(backend.toggleMutePlaybookEntry("act_two_minute"));
        for (int i = 0; i < 20; ++i) {
            const QVariantMap tip = backend.randomPlaybookTip("actionable", "Tamas");
            QVERIFY(tip.value("id").toString() != "act_two_minute");
        }

        // Custom entry can be deleted
        QVERIFY(backend.deletePlaybookEntry(customId));
        bool stillPresent = false;
        for (const QVariant &v : backend.playbookEntries()) {
            if (v.toMap().value("id").toString() == customId)
                stillPresent = true;
        }
        QVERIFY(!stillPresent);
    }

    void playbookMainQmlLoadsCleanly()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("pb_qml.db"));
        QCOMPARE(backend.gunaState(), QStringLiteral("Tamas"));
        QVERIFY(!backend.tamasTip().isEmpty());

        Theme theme;
        Translator translator;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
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
