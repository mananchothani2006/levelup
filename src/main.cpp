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
            obj["text"] = QString("LVL %1 [%2] %3% · %4/7d")
                              .arg(backend.level())
                              .arg(backend.rank())
                              .arg(backend.xpPercentage())
                              .arg(backend.rhythmDays());
            out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << QString("LEVEL %1 | RANK %2 | XP %3 / %4 (%5%) | RHYTHM %6/7%7\n")
                       .arg(backend.level())
                       .arg(backend.rank())
                       .arg(backend.totalXp())
                       .arg(backend.requiredXp())
                       .arg(backend.xpPercentage())
                       .arg(backend.rhythmDays())
                       .arg(backend.todayIsRest() ? " [REST]" : (backend.comebackActive() ? " [COMEBACK]" : ""));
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
                out << QString("#%1 | %2 | %3 | [%4] | %5m%6 | +%7 XP\n")
                           .arg(t.value("id").toInt())
                           .arg(t.value("title").toString())
                           .arg(t.value("categoryName").toString())
                           .arg(t.value("difficulty").toString())
                           .arg(t.value("estimatedMinutes").toInt())
                           .arg(due.isEmpty() ? "" : QString(" | %1").arg(due))
                           .arg(t.value("xpReward").toInt());
            }
        }
        return 0;
    }

    if (cmd == "add") {
        QStringList specParts;
        for (int i = 2; i < args.size(); ++i) {
            if (args.at(i) != "--json")
                specParts.append(args.at(i));
        }
        const QString spec = specParts.join(' ').trimmed();
        if (!backend.addTask(spec)) {
            err << "Failed to add task\n";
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

    err << "Unknown command: " << cmd << "\n";
    return 1;
}
} // namespace

int main(int argc, char *argv[]) {
    if (argc > 1) {
        const QString firstArg = QString::fromUtf8(argv[1]);
        if (firstArg != "open" && firstArg != "tui" && !firstArg.startsWith("-")) {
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

    QQuickStyle::setStyle("Material");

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
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
