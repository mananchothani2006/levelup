#include "backend.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTime>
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

bool Backend::initDatabase() {
    QFileInfo info(m_dbPath);
    QDir dir = info.dir();
    if (!dir.exists() && !dir.mkpath(".")) {
        setErrorMessage(tr("Could not create database directory: %1").arg(dir.absolutePath()));
        return false;
    }

    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
    db.setDatabaseName(m_dbPath);
    if (!db.open()) {
        setErrorMessage(tr("Could not open LevelUp database: %1").arg(db.lastError().text()));
        return false;
    }

    const QStringList statements = {
        "PRAGMA foreign_keys = ON;",
        "CREATE TABLE IF NOT EXISTS player ("
        "  id INTEGER PRIMARY KEY CHECK (id = 1),"
        "  level INTEGER NOT NULL DEFAULT 1,"
        "  rank TEXT NOT NULL DEFAULT 'E',"
        "  total_xp INTEGER NOT NULL DEFAULT 0,"
        "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "  updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
        ");",
        "CREATE TABLE IF NOT EXISTS player_attributes ("
        "  attribute_name TEXT PRIMARY KEY,"
        "  value INTEGER NOT NULL DEFAULT 0"
        ");",
        "CREATE TABLE IF NOT EXISTS categories ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name TEXT UNIQUE NOT NULL,"
        "  primary_attribute TEXT NOT NULL,"
        "  secondary_attribute TEXT NOT NULL"
        ");",
        "CREATE TABLE IF NOT EXISTS skills ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name TEXT UNIQUE NOT NULL,"
        "  level INTEGER NOT NULL DEFAULT 1,"
        "  xp INTEGER NOT NULL DEFAULT 0"
        ");",
        "CREATE TABLE IF NOT EXISTS tasks ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  title TEXT NOT NULL,"
        "  description TEXT,"
        "  category_id INTEGER NOT NULL,"
        "  difficulty TEXT CHECK (difficulty IN ('easy', 'med', 'hard', 'epic')) NOT NULL DEFAULT 'med',"
        "  estimated_minutes INTEGER NOT NULL DEFAULT 30,"
        "  priority INTEGER DEFAULT 1,"
        "  deadline TIMESTAMP,"
        "  status TEXT CHECK (status IN ('active', 'completed')) NOT NULL DEFAULT 'active',"
        "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "  completed_at TIMESTAMP,"
        "  FOREIGN KEY (category_id) REFERENCES categories (id)"
        ");",
        "CREATE TABLE IF NOT EXISTS task_skills ("
        "  task_id INTEGER NOT NULL,"
        "  skill_id INTEGER NOT NULL,"
        "  PRIMARY KEY (task_id, skill_id),"
        "  FOREIGN KEY (task_id) REFERENCES tasks (id) ON DELETE CASCADE,"
        "  FOREIGN KEY (skill_id) REFERENCES skills (id) ON DELETE CASCADE"
        ");",
        "CREATE TABLE IF NOT EXISTS quests ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  title TEXT NOT NULL,"
        "  description TEXT,"
        "  quest_type TEXT CHECK (quest_type IN ('daily', 'side', 'main')) NOT NULL DEFAULT 'side',"
        "  status TEXT CHECK (status IN ('active', 'completed', 'failed')) NOT NULL DEFAULT 'active',"
        "  xp_reward INTEGER NOT NULL DEFAULT 0,"
        "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "  completed_at TIMESTAMP"
        ");",
        "CREATE TABLE IF NOT EXISTS xp_events ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  task_id INTEGER,"
        "  quest_id INTEGER,"
        "  event_type TEXT CHECK (event_type IN ('task_complete', 'quest_complete', 'undo')) NOT NULL,"
        "  xp_amount INTEGER NOT NULL,"
        "  attribute_gains TEXT NOT NULL,"
        "  timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "  FOREIGN KEY (task_id) REFERENCES tasks (id) ON DELETE SET NULL,"
        "  FOREIGN KEY (quest_id) REFERENCES quests (id) ON DELETE SET NULL"
        ");",
        "INSERT OR IGNORE INTO categories (id, name, primary_attribute, secondary_attribute) VALUES "
        "(1, 'Academics', 'INT', 'FOCUS'),"
        "(2, 'Work', 'MASTERY', 'CREATIVITY'),"
        "(3, 'Health', 'VITALITY', 'STRENGTH'),"
        "(4, 'Personal', 'DISCIPLINE', 'CREATIVITY'),"
        "(5, 'Self-Growth', 'WISDOM', 'FOCUS');",
        "INSERT OR IGNORE INTO player (id, level, rank, total_xp) VALUES (1, 1, 'E', 0);",
        "INSERT OR IGNORE INTO player_attributes (attribute_name, value) VALUES "
        "('INT', 0), ('MASTERY', 0), ('VITALITY', 0), ('DISCIPLINE', 0), ('WISDOM', 0), ('CREATIVITY', 0), ('FOCUS', 0), ('STRENGTH', 0);"
    };

    QSqlQuery query(db);
    for (const QString &stmt : statements) {
        if (!query.exec(stmt)) {
            setErrorMessage(tr("Database schema error: %1").arg(query.lastError().text()));
            return false;
        }
    }
    return runMigrations();
}

bool Backend::runMigrations() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery q(db);

    // Check if xp_events already has modifiers_json
    bool hasModifiersJson = false;
    if (q.exec("PRAGMA table_info(xp_events)")) {
        while (q.next()) {
            if (q.value(1).toString() == "modifiers_json") {
                hasModifiersJson = true;
                break;
            }
        }
    }
    if (!hasModifiersJson) {
        if (!q.exec("ALTER TABLE xp_events ADD COLUMN modifiers_json TEXT")) {
            setErrorMessage(tr("Migration error on xp_events: %1").arg(q.lastError().text()));
            return false;
        }
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS day_state ("
                "  day TEXT PRIMARY KEY,"
                "  kind TEXT CHECK(kind IN ('active','rest','idle')) NOT NULL,"
                "  note TEXT"
                ");")) {
        setErrorMessage(tr("Migration error on day_state: %1").arg(q.lastError().text()));
        return false;
    }

    // Phase 1B: Dhyana columns on tasks
    QSet<QString> taskColumns;
    if (q.exec("PRAGMA table_info(tasks)")) {
        while (q.next()) {
            taskColumns.insert(q.value(1).toString());
        }
    }
    const QList<QPair<QString, QString>> newTaskCols = {
        {"tracked_secs", "INTEGER DEFAULT 0"},
        {"effective_secs", "INTEGER"},
        {"waste_pct", "REAL"},
        {"effective_source", "TEXT"},
        {"quest_id", "INTEGER REFERENCES quests(id) ON DELETE SET NULL"},
        {"source", "TEXT DEFAULT 'user'"},
        {"director_reason", "TEXT"},
        {"partial_xp_awarded", "INTEGER DEFAULT 0"}
    };
    for (const auto &col : newTaskCols) {
        if (!taskColumns.contains(col.first)) {
            if (!q.exec(QString("ALTER TABLE tasks ADD COLUMN %1 %2").arg(col.first, col.second))) {
                setErrorMessage(tr("Migration error on tasks.%1: %2").arg(col.first, q.lastError().text()));
                return false;
            }
        }
    }

    // Phase 2: columns on quests
    QSet<QString> questColumns;
    if (q.exec("PRAGMA table_info(quests)")) {
        while (q.next()) {
            questColumns.insert(q.value(1).toString());
        }
    }
    const QList<QPair<QString, QString>> newQuestCols = {
        {"source", "TEXT DEFAULT 'user'"},
        {"focus_attribute", "TEXT"},
        {"expires_at", "INTEGER"},
        {"offered_at", "INTEGER"},
        {"dismissed_at", "INTEGER"}
    };
    for (const auto &col : newQuestCols) {
        if (!questColumns.contains(col.first)) {
            if (!q.exec(QString("ALTER TABLE quests ADD COLUMN %1 %2").arg(col.first, col.second))) {
                setErrorMessage(tr("Migration error on quests.%1: %2").arg(col.first, q.lastError().text()));
                return false;
            }
        }
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS dhyana_sessions ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  task_id INTEGER REFERENCES tasks(id) ON DELETE SET NULL,"
                "  mode TEXT CHECK(mode IN ('timed','endless')) NOT NULL DEFAULT 'endless',"
                "  target_secs INTEGER,"
                "  origin TEXT CHECK(origin IN ('quest','screen')) NOT NULL DEFAULT 'quest',"
                "  started_at INTEGER NOT NULL,"
                "  ended_at INTEGER"
                ");")) {
        setErrorMessage(tr("Migration error on dhyana_sessions: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS dhyana_pauses ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  session_id INTEGER NOT NULL REFERENCES dhyana_sessions(id) ON DELETE CASCADE,"
                "  paused_at INTEGER NOT NULL,"
                "  resumed_at INTEGER"
                ");")) {
        setErrorMessage(tr("Migration error on dhyana_pauses: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS director_log ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  offered_at INTEGER NOT NULL,"
                "  reason TEXT NOT NULL,"
                "  quest_id INTEGER REFERENCES quests(id) ON DELETE SET NULL,"
                "  task_id INTEGER REFERENCES tasks(id) ON DELETE SET NULL,"
                "  title TEXT,"
                "  outcome TEXT CHECK(outcome IN ('offered','accepted','dismissed','expired','completed')) NOT NULL DEFAULT 'offered'"
                ");")) {
        setErrorMessage(tr("Migration error on director_log: %1").arg(q.lastError().text()));
        return false;
    }

    q.exec("PRAGMA user_version = 4;");
    return true;
}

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
        }
    } else {
        m_dhyanaSessionId = -1;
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

Modifiers Backend::computeModifiers(const QMap<QString, int> &attrs) {
    Modifiers m;
    const int focus = attrs.value("FOCUS", 0);
    const int intel = attrs.value("INT", 0);
    const int strength = attrs.value("STRENGTH", 0);
    const int discipline = attrs.value("DISCIPLINE", 0);
    const int vitality = attrs.value("VITALITY", 0);
    const int creativity = attrs.value("CREATIVITY", 0);
    const int mastery = attrs.value("MASTERY", 0);
    const int wisdom = attrs.value("WISDOM", 0);

    m.fatigueThreshold = 5 + (focus / 15);
    m.maxDurationFactor = 2.0 + std::min(1.0, intel * 0.02);
    m.hardEpicBonusPct = std::min(25.0, strength * 0.5);
    m.onTimeBonusPct = 10 + std::min(15, discipline / 2);
    m.earlyBonusPct = 20 + std::min(20, discipline / 2);
    m.comebackMultiplier = 1.25 + std::min(0.25, vitality * 0.01);
    m.noveltyBonusPct = 15 + std::min(15, creativity / 2);
    m.skillXpPerLevel = std::max(60, 100 - mastery);
    m.wisdomBonusPct = std::min(15.0, wisdom * 0.3);
    return m;
}

QString Backend::attributeEffectLabel(const QString &attrName, const Modifiers &mods) {
    if (attrName == "FOCUS")
        return QString("Fatigue after %1/d").arg(mods.fatigueThreshold);
    if (attrName == "INT")
        return QString("Deep cap ×%1").arg(QString::number(mods.maxDurationFactor, 'f', 2));
    if (attrName == "STRENGTH")
        return QString("+%1% hard/epic").arg(QString::number(mods.hardEpicBonusPct, 'f', 1));
    if (attrName == "DISCIPLINE")
        return QString("+%1% on-time").arg(mods.onTimeBonusPct);
    if (attrName == "VITALITY")
        return QString("×%1 comeback").arg(QString::number(mods.comebackMultiplier, 'f', 2));
    if (attrName == "CREATIVITY")
        return QString("+%1% new skill").arg(mods.noveltyBonusPct);
    if (attrName == "MASTERY")
        return QString("%1 XP/skill lv").arg(mods.skillXpPerLevel);
    if (attrName == "WISDOM")
        return QString("+%1% insight").arg(QString::number(mods.wisdomBonusPct, 'f', 1));
    return {};
}

int Backend::calculateXpRequired(int level) {
    return static_cast<int>(100.0 * std::pow(std::max(1, level), 1.5));
}

QString Backend::rankForLevel(int level) {
    if (level <= 10) return "E";
    if (level <= 25) return "D";
    if (level <= 40) return "C";
    if (level <= 60) return "B";
    if (level <= 85) return "A";
    return "S";
}

int Backend::calculateTaskXp(const QString &difficulty, int estimatedMinutes, int dailyCompletedCount, const Modifiers &mods) {
    const QString diff = difficulty.toLower();
    int base = 35;
    if (diff == "easy") base = 15;
    else if (diff == "med" || diff == "medium") base = 35;
    else if (diff == "hard") base = 75;
    else if (diff == "epic") base = 150;

    const double rawTimeFactor = std::sqrt(std::max(estimatedMinutes, 5) / 30.0);
    const double timeFactor = std::min(mods.maxDurationFactor, rawTimeFactor);
    double scaledXp = base * timeFactor;

    if (diff == "hard" || diff == "epic") {
        scaledXp *= (1.0 + mods.hardEpicBonusPct / 100.0);
    }
    if (mods.wisdomBonusPct > 0.0) {
        scaledXp *= (1.0 + mods.wisdomBonusPct / 100.0);
    }

    double fatigueMultiplier = 1.0;
    if (dailyCompletedCount >= mods.fatigueThreshold) {
        fatigueMultiplier = std::max(0.3, 1.0 - ((dailyCompletedCount - (mods.fatigueThreshold - 1)) * 0.15));
    }

    const int finalXp = static_cast<int>(scaledXp * fatigueMultiplier);
    return std::max(finalXp, 5);
}

QMap<QString, int> Backend::calculateAttributeGains(const QString &categoryName, const QString &difficulty, int estimatedMinutes) {
    QString primary = "DISCIPLINE";
    QString secondary = "FOCUS";
    if (categoryName == "Academics") { primary = "INT"; secondary = "FOCUS"; }
    else if (categoryName == "Work") { primary = "MASTERY"; secondary = "CREATIVITY"; }
    else if (categoryName == "Health") { primary = "VITALITY"; secondary = "STRENGTH"; }
    else if (categoryName == "Personal") { primary = "DISCIPLINE"; secondary = "CREATIVITY"; }
    else if (categoryName == "Self-Growth") { primary = "WISDOM"; secondary = "FOCUS"; }

    const QString diff = difficulty.toLower();
    int weight = 2;
    if (diff == "easy") weight = 1;
    else if (diff == "med" || diff == "medium") weight = 2;
    else if (diff == "hard") weight = 4;
    else if (diff == "epic") weight = 8;

    const int timeBonus = std::max(1, estimatedMinutes / 30);
    const int primaryGain = weight * timeBonus;
    const int secondaryGain = std::max(1, primaryGain / 2);

    QMap<QString, int> gains;
    gains.insert(primary, primaryGain);
    gains.insert(secondary, secondaryGain);
    return gains;
}

QString Backend::parseDeadlineToken(const QString &token, const QDate &referenceDate) {
    const QString raw = token.startsWith('^') ? token.mid(1).trimmed().toLower() : token.trimmed().toLower();
    if (raw.isEmpty())
        return {};

    if (raw == "today" || raw == "tod")
        return referenceDate.toString(Qt::ISODate);
    if (raw == "tomorrow" || raw == "tmrw" || raw == "tom")
        return referenceDate.addDays(1).toString(Qt::ISODate);

    static const QMap<QString, int> weekdays = {
        {"mon", 1}, {"monday", 1},
        {"tue", 2}, {"tues", 2}, {"tuesday", 2},
        {"wed", 3}, {"wednesday", 3},
        {"thu", 4}, {"thur", 4}, {"thurs", 4}, {"thursday", 4},
        {"fri", 5}, {"friday", 5},
        {"sat", 6}, {"saturday", 6},
        {"sun", 7}, {"sunday", 7}
    };
    if (weekdays.contains(raw)) {
        const int targetDow = weekdays.value(raw);
        int daysAhead = (targetDow - referenceDate.dayOfWeek() + 7) % 7;
        if (daysAhead == 0)
            daysAhead = 7;
        return referenceDate.addDays(daysAhead).toString(Qt::ISODate);
    }

    static const QRegularExpression relDaysRe("^(\\d+)d$");
    const auto dMatch = relDaysRe.match(raw);
    if (dMatch.hasMatch()) {
        return referenceDate.addDays(dMatch.captured(1).toInt()).toString(Qt::ISODate);
    }

    static const QRegularExpression relWeeksRe("^(\\d+)w$");
    const auto wMatch = relWeeksRe.match(raw);
    if (wMatch.hasMatch()) {
        return referenceDate.addDays(wMatch.captured(1).toInt() * 7).toString(Qt::ISODate);
    }

    const QDate explicitDate = QDate::fromString(raw, Qt::ISODate);
    if (explicitDate.isValid())
        return explicitDate.toString(Qt::ISODate);

    return {};
}

QString Backend::formatDeadlineLabel(const QString &deadlineIso, const QDate &referenceDate) {
    if (deadlineIso.isEmpty())
        return {};
    const QDate due = QDate::fromString(deadlineIso.left(10), Qt::ISODate);
    if (!due.isValid())
        return {};
    const qint64 diff = referenceDate.daysTo(due);
    if (diff == 0)
        return QStringLiteral("Today");
    if (diff == 1)
        return QStringLiteral("Tomorrow");
    if (diff > 1 && diff <= 14)
        return QString("^%1d").arg(diff);
    if (diff < 0)
        return QString("Late %1d").arg(-diff);
    return due.toString("MMM d");
}

ParsedTask Backend::parseTaskString(const QString &rawInput, const QDate &referenceDate) {
    ParsedTask result;
    const QStringList tokens = rawInput.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    QStringList titleWords;

    for (const QString &token : tokens) {
        if (token.startsWith('@') && token.size() > 1) {
            const QString cat = token.mid(1).toLower();
            if (cat == "academics" || cat == "academic") result.categoryId = 1;
            else if (cat == "work") result.categoryId = 2;
            else if (cat == "health") result.categoryId = 3;
            else if (cat == "personal") result.categoryId = 4;
            else if (cat == "self-growth" || cat == "selfgrowth" || cat == "growth") result.categoryId = 5;
            else result.categoryId = 4;
        } else if (token.startsWith('!') && token.size() > 1) {
            const QString diff = token.mid(1).toLower();
            if (diff == "easy") result.difficulty = "easy";
            else if (diff == "med" || diff == "medium") result.difficulty = "med";
            else if (diff == "hard") result.difficulty = "hard";
            else if (diff == "epic") result.difficulty = "epic";
        } else if (token.startsWith('~') && token.size() > 1) {
            const QString timeStr = token.mid(1).toLower();
            bool ok = false;
            if (timeStr.endsWith('h')) {
                const double hours = timeStr.left(timeStr.size() - 1).toDouble(&ok);
                if (ok && hours > 0)
                    result.estimatedMinutes = std::max(1, static_cast<int>(hours * 60.0));
            } else if (timeStr.endsWith('m')) {
                const int mins = timeStr.left(timeStr.size() - 1).toInt(&ok);
                if (ok && mins > 0)
                    result.estimatedMinutes = mins;
            } else {
                const int mins = timeStr.toInt(&ok);
                if (ok && mins > 0)
                    result.estimatedMinutes = mins;
            }
        } else if (token.startsWith('^') && token.size() > 1) {
            const QString parsedDue = parseDeadlineToken(token, referenceDate);
            if (!parsedDue.isEmpty())
                result.deadline = parsedDue;
        } else if (token.startsWith('#') && token.size() > 1) {
            const QString skill = token.mid(1).trimmed().toLower();
            if (!skill.isEmpty() && !result.skills.contains(skill))
                result.skills.append(skill);
        } else if (token.startsWith('&') && token.size() > 1) {
            QString arc = token.mid(1).trimmed();
            arc.replace('-', ' ').replace('_', ' ');
            arc = arc.simplified();
            if (!arc.isEmpty())
                result.questArc = arc;
        } else {
            titleWords.append(token);
        }
    }

    result.title = titleWords.isEmpty() ? QString("Untitled Task") : titleWords.join(' ');
    return result;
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
    if (q.exec("SELECT DISTINCT date(completed_at) FROM tasks WHERE status = 'completed' AND completed_at IS NOT NULL")) {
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
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at) = date('now')")) {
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

    // Phase 2: Gunas state (Tamas, Rajas, Sattva)
    m_sattvaBonusActive = false;
    if (completedToday >= mods.fatigueThreshold || (activeDaysInWindow >= 6 && restDaysInWindow == 0)) {
        m_gunaState = QStringLiteral("Rajas");
        m_gunaSummary = tr("Rajas (Overdrive) • Take a Rest Day [Shift+R] or 1 deep block");
    } else if (m_rhythmDays < 2 || m_comebackActive) {
        m_gunaState = QStringLiteral("Tamas");
        m_gunaSummary = tr("Tamas (Inertia) • Start with a 15m !easy activation quest");
    } else {
        m_gunaState = QStringLiteral("Sattva");
        m_sattvaBonusActive = (m_rhythmDays >= 3 && restDaysInWindow >= 1);
        m_gunaSummary = m_sattvaBonusActive
            ? tr("Sattva (Balanced Flow • +5% Clarity XP)")
            : tr("Sattva (Balanced Flow)");
    }

    // Fetch active tasks sorted by urgency (deadline first, then difficulty/priority, then newest)
    m_tasks.clear();
    if (q.exec("SELECT t.id, t.title, c.name, t.difficulty, t.estimated_minutes, COALESCE(t.deadline, ''), "
               "COALESCE(t.tracked_secs, 0), COALESCE(t.quest_id, -1), COALESCE(q.title, ''), "
               "COALESCE(t.source, 'user'), COALESCE(t.director_reason, ''), COALESCE(t.partial_xp_awarded, 0) "
               "FROM tasks t JOIN categories c ON t.category_id = c.id "
               "LEFT JOIN quests q ON t.quest_id = q.id "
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
            const bool isTiming = (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId);
            const int totalTrackedSecs = storedTrackedSecs + (isTiming ? m_dhyanaElapsedSecs : 0);

            QStringList taskSkills;
            bool hasNovelSkill = false;
            QSqlQuery sq(db);
            sq.prepare("SELECT s.name, s.xp FROM skills s JOIN task_skills ts ON s.id = ts.skill_id WHERE ts.task_id = ? ORDER BY s.name");
            sq.addBindValue(taskId);
            if (sq.exec()) {
                while (sq.next()) {
                    taskSkills.append("#" + sq.value(0).toString());
                    if (sq.value(1).toInt() == 0)
                        hasNovelSkill = true;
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
            if (m_sattvaBonusActive) {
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
            item["directorReason"] = directorReason;
            item["partialXpAwarded"] = partialXpAwarded;
            item["unbankedPartialXp"] = unbankedPartialXp;
            m_tasks.append(item);
        }
    }

    m_skills.clear();
    if (q.exec("SELECT name, level, xp FROM skills ORDER BY xp DESC, name ASC")) {
        while (q.next()) {
            QVariantMap item;
            item["name"] = q.value(0).toString();
            item["level"] = q.value(1).toInt();
            item["xp"] = q.value(2).toInt();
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
        QString("%1 %2 !med ~20m ^today").arg(attrTitle, attrCat),
        lowestAttr,
        QStringLiteral("MED"),
        20);

    // 3. Stalled skill reminder (skill with 0 active tasks)
    QSqlQuery ssq(db);
    if (ssq.exec("SELECT s.name, s.level FROM skills s "
                 "WHERE NOT EXISTS (SELECT 1 FROM task_skills ts JOIN tasks t ON ts.task_id = t.id "
                 "                  WHERE ts.skill_id = s.id AND t.status = 'active') "
                 "ORDER BY s.xp ASC, s.id ASC LIMIT 1") && ssq.next()) {
        const QString skillName = ssq.value(0).toString();
        const int skillLevel = ssq.value(1).toInt();
        const QString skillTitle = QString("Sharpen #%1 fundamentals").arg(skillName);
        const QString skillSpec = QString("Sharpen %1 fundamentals @work !med ~25m ^today #%1").arg(skillName);
        maybeAddOffer(
            QStringLiteral("stalled_skill"),
            tr("Skill #%1 (Lv.%2) has no active quests").arg(skillName).arg(skillLevel),
            skillTitle,
            skillSpec,
            QStringLiteral("MASTERY"),
            QStringLiteral("MED"),
            25);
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

bool Backend::addTask(const QString &rawSpec) {
    if (rawSpec.trimmed().isEmpty())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const ParsedTask parsed = parseTaskString(rawSpec);
    int priority = 1;
    if (parsed.difficulty == "epic") priority = 4;
    else if (parsed.difficulty == "hard") priority = 3;
    else if (parsed.difficulty == "med") priority = 2;

    const int questId = parsed.questArc.isEmpty() ? -1 : ensureQuestArcByName(parsed.questArc);

    QSqlQuery q(db);
    q.prepare("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes, priority, deadline, quest_id) "
              "VALUES (?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(parsed.title);
    q.addBindValue(parsed.categoryId);
    q.addBindValue(parsed.difficulty);
    q.addBindValue(parsed.estimatedMinutes);
    q.addBindValue(priority);
    q.addBindValue(parsed.deadline.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(parsed.deadline));
    q.addBindValue(questId > 0 ? QVariant(questId) : QVariant(QMetaType(QMetaType::Int)));
    if (!q.exec()) {
        setErrorMessage(tr("Could not add task: %1").arg(q.lastError().text()));
        return false;
    }

    const int taskId = q.lastInsertId().toInt();
    for (const QString &skill : parsed.skills) {
        QSqlQuery sq(db);
        sq.prepare("INSERT OR IGNORE INTO skills (name) VALUES (?)");
        sq.addBindValue(skill);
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
        refresh();
        setStatusMessage(tr("Dhyana resumed: %1").arg(m_dhyanaTaskTitle));
    } else {
        q.prepare("INSERT INTO dhyana_pauses (session_id, paused_at) VALUES (?, ?)");
        q.addBindValue(m_dhyanaSessionId);
        q.addBindValue(now);
        q.exec();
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

    refresh();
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
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at) = date('now')")) {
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
    const QString newRank = rankForLevel(currentLvl);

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
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at) = date('now')")) {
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

    // Novelty bonus if task has a brand-new skill with 0 XP
    bool hasNovelSkill = false;
    QSqlQuery nsq(db);
    nsq.prepare("SELECT s.xp FROM skills s JOIN task_skills ts ON s.id = ts.skill_id WHERE ts.task_id = ?");
    nsq.addBindValue(taskId);
    if (nsq.exec()) {
        while (nsq.next()) {
            if (nsq.value(0).toInt() == 0) {
                hasNovelSkill = true;
                break;
            }
        }
    }
    if (hasNovelSkill) {
        xpGained = static_cast<int>(std::round(xpGained * (1.0 + mods.noveltyBonusPct / 100.0)));
        appliedMods["novelty_bonus_pct"] = mods.noveltyBonusPct;
    }

    // Sattva clarity bonus (+5%) when in balanced flow with at least 1 rest day
    if (m_sattvaBonusActive) {
        xpGained = static_cast<int>(std::round(xpGained * 1.05));
        appliedMods["sattva_bonus_pct"] = 5;
        bonusTag += tr(" • Sattva +5%");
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

    QString newRank = rankForLevel(currentLvl);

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

    // Award XP to linked skills using MASTERY-scaled skillXpPerLevel
    const int fullSkillXp = xpGained + partialXpAwarded;
    QSqlQuery sq(db);
    sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
    sq.addBindValue(taskId);
    if (sq.exec()) {
        while (sq.next()) {
            const int skillId = sq.value(0).toInt();
            QSqlQuery suq(db);
            suq.prepare("UPDATE skills SET xp = xp + ?, level = 1 + ((xp + ?) / ?) WHERE id = ?");
            suq.addBindValue(fullSkillXp);
            suq.addBindValue(fullSkillXp);
            suq.addBindValue(mods.skillXpPerLevel);
            suq.addBindValue(skillId);
            suq.exec();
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

                if (arcReward > 0) {
                    newXp += arcReward;
                    while (newXp >= xpNeeded) {
                        newXp -= xpNeeded;
                        currentLvl += 1;
                        leveledUp = true;
                        xpNeeded = calculateXpRequired(currentLvl);
                    }
                    newRank = rankForLevel(currentLvl);

                    QSqlQuery puq(db);
                    puq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
                    puq.addBindValue(newXp);
                    puq.addBindValue(currentLvl);
                    puq.addBindValue(newRank);
                    puq.exec();

                    QSqlQuery qeq(db);
                    qeq.prepare("INSERT INTO xp_events (quest_id, event_type, xp_amount, attribute_gains, modifiers_json) "
                                "VALUES (?, 'quest_complete', ?, '{}', '{\"arc_complete\":true}')");
                    qeq.addBindValue(questId);
                    qeq.addBindValue(arcReward);
                    qeq.exec();
                }
                bonusTag += tr(" • Arc \"%1\" Complete (+%2 XP)!").arg(arcTitle).arg(arcReward);
            }
        }
    }

    db.commit();
    refresh();

    if (trackedSecs > 0) {
        bonusTag += tr(" • %1m eff").arg(rewardMinutes);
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
    const QString newRank = rankForLevel(currentLvl);

    db.transaction();
    QSqlQuery uq(db);
    uq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
    uq.addBindValue(currentXp);
    uq.addBindValue(currentLvl);
    uq.addBindValue(newRank);
    uq.exec();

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
    if (eventType == "quest_complete" && !questIdVar.isNull()) {
        QSqlQuery qq(db);
        qq.prepare("UPDATE quests SET status = 'active', completed_at = NULL WHERE id = ?");
        qq.addBindValue(questIdVar.toInt());
        qq.exec();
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
            dtq.prepare("SELECT date(completed_at), COALESCE(quest_id, -1), COALESCE(partial_xp_awarded, 0) FROM tasks WHERE id = ?");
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
            }

            const int skillRevert = xpAmount + priorPartial;
            QSqlQuery sq(db);
            sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
            sq.addBindValue(taskId);
            if (sq.exec()) {
                while (sq.next()) {
                    const int skillId = sq.value(0).toInt();
                    QSqlQuery suq(db);
                    suq.prepare("UPDATE skills SET xp = MAX(0, xp - ?), level = 1 + (MAX(0, xp - ?) / ?) WHERE id = ?");
                    suq.addBindValue(skillRevert);
                    suq.addBindValue(skillRevert);
                    suq.addBindValue(mods.skillXpPerLevel);
                    suq.addBindValue(skillId);
                    suq.exec();
                }
            }
        }
    }

    QSqlQuery dq(db);
    dq.prepare("DELETE FROM xp_events WHERE id = ?");
    dq.addBindValue(eventId);
    dq.exec();

    // If no completed tasks remain on undoneTaskDate, remove that date's 'active' day_state entry
    QSqlQuery cq(db);
    cq.prepare("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at) = ?");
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
