#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

class LevelUpTests : public QObject {
    Q_OBJECT

private slots:
    void parserHandlesSyntax()
    {
        const ParsedTask parsed = Backend::parseTaskString("Study OS @academics !hard ~45m #os #cs");
        QCOMPARE(parsed.title, QString("Study OS"));
        QCOMPARE(parsed.categoryId, 1);
        QCOMPARE(parsed.difficulty, QString("hard"));
        QCOMPARE(parsed.estimatedMinutes, 45);
        QCOMPARE(parsed.skills, QStringList({"os", "cs"}));
    }

    void addCompleteAndUndoQuest()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("levelup.db"));
        QCOMPARE(backend.level(), 1);
        QCOMPARE(backend.rank(), QString("E"));
        QCOMPARE(backend.totalXp(), 0);
        QCOMPARE(backend.taskCount(), 0);

        QVERIFY(backend.addTask("Build kernel module @work !epic ~60m #linux"));
        QCOMPARE(backend.taskCount(), 1);
        QCOMPARE(backend.selectedIndex(), 0);

        QVERIFY(backend.completeSelectedTask());
        QCOMPARE(backend.taskCount(), 0);
        QVERIFY(backend.level() >= 2);
        QVERIFY(backend.skills().size() == 1);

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
