#include <QDate>
#include <QDir>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

class LevelUpTests : public QObject {
    Q_OBJECT

private slots:
    void qmlAutocompleteStages()
    {
        QTemporaryDir dir;
        QQuickStyle::setStyle("Material");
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
        QCOMPARE(ghost.toString(), QString(" ^today | ^tomorrow | ^fri | ^3d | #skill"));

        // 8. Partial deadline -> completes deadline
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !hard ~45m ^to")));
        QCOMPARE(ghost.toString(), QString("day  (^tomorrow)"));

        // 9. Deadline finished -> Skill syntax appears last
        QVERIFY(QMetaObject::invokeMethod(win, "computeGhostText", Q_RETURN_ARG(QVariant, ghost), Q_ARG(QVariant, "Study ML @work !hard ~45m ^today")));
        QCOMPARE(ghost.toString(), QString(" #skill"));
    }

    void parserHandlesSyntax()
    {
        const QDate refDate(2026, 11, 13); // Friday
        const ParsedTask parsed = Backend::parseTaskString("Study OS @academics !hard ~45m ^3d #os #cs", refDate);
        QCOMPARE(parsed.title, QString("Study OS"));
        QCOMPARE(parsed.categoryId, 1);
        QCOMPARE(parsed.difficulty, QString("hard"));
        QCOMPARE(parsed.estimatedMinutes, 45);
        QCOMPARE(parsed.deadline, QString("2026-11-16"));
        QCOMPARE(parsed.skills, QStringList({"os", "cs"}));
    }

    void modifiersAffectEngine()
    {
        QMap<QString, int> attrs;
        attrs["FOCUS"] = 30;
        attrs["STRENGTH"] = 20;
        attrs["DISCIPLINE"] = 10;
        attrs["MASTERY"] = 15;
        attrs["VITALITY"] = 10;

        const Modifiers mods = Backend::computeModifiers(attrs);
        QCOMPARE(mods.fatigueThreshold, 7); // 5 + 30/15
        QCOMPARE(mods.hardEpicBonusPct, 10.0); // 20 * 0.5%
        QCOMPARE(mods.onTimeBonusPct, 15); // 10 + 10/2
        QCOMPARE(mods.skillXpPerLevel, 85); // 100 - 15
        QCOMPARE(mods.comebackMultiplier, 1.35);

        const int baseHard = Backend::calculateTaskXp("hard", 30, 5, Modifiers{});
        const int buffedHard = Backend::calculateTaskXp("hard", 30, 5, mods);
        // At dailyCompletedCount=5, default threshold (5) applies fatigue penalty, whereas FOCUS=30 (threshold 7) does not, plus +10% STRENGTH
        QVERIFY(buffedHard > baseHard);
    }

    void rhythmAndRestDay()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));
        QCOMPARE(backend.rhythmDays(), 0);
        QVERIFY(!backend.todayIsRest());

        QVERIFY(backend.toggleRestDay());
        QVERIFY(backend.todayIsRest());
        QCOMPARE(backend.rhythmDays(), 1);

        QVERIFY(backend.toggleRestDay());
        QVERIFY(!backend.todayIsRest());
        QCOMPARE(backend.rhythmDays(), 0);
    }

    void addCompleteAndUndoQuest()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.rank(), QString("E"));
        QCOMPARE(backend.totalXp(), 0);
        QCOMPARE(backend.taskCount(), 0);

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

        QVERIFY(backend.undoLastEvent());
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.totalXp(), 0);
        QCOMPARE(backend.taskCount(), 1);
    }

    void deleteQuestRemovesIt()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));
        QVERIFY(backend.addTask("Clean desk @personal !easy ~15m"));
        QCOMPARE(backend.taskCount(), 1);
        QVERIFY(backend.deleteSelectedTask());
        QCOMPARE(backend.taskCount(), 0);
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
        write(dir.path() + "/en.json", R"({"%n quests": {"one": "%1 quest", "other": "%1 quests"}})");
        write(dir.path() + "/ru.json", R"({"%n quests": {"one": "%1 миссия", "few": "%1 миссии", "many": "%1 миссий", "other": "%1 миссии"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n quests", nullptr, 21), QString("%1 миссия"));
        QCOMPARE(translator.translate("Main", "%n quests", nullptr, 22), QString("%1 миссии"));
        QCOMPARE(translator.translate("Main", "%n quests", nullptr, 25), QString("%1 миссий"));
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
