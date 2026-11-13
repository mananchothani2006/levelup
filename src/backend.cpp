#include "backend.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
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
    return true;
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

int Backend::calculateTaskXp(const QString &difficulty, int estimatedMinutes, int dailyCompletedCount) {
    const QString diff = difficulty.toLower();
    int base = 35;
    if (diff == "easy") base = 15;
    else if (diff == "med" || diff == "medium") base = 35;
    else if (diff == "hard") base = 75;
    else if (diff == "epic") base = 150;

    const double timeFactor = std::sqrt(std::max(estimatedMinutes, 5) / 30.0);
    const double scaledXp = base * timeFactor;

    double fatigueMultiplier = 1.0;
    if (dailyCompletedCount >= 5) {
        fatigueMultiplier = std::max(0.3, 1.0 - ((dailyCompletedCount - 4) * 0.15));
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

ParsedTask Backend::parseTaskString(const QString &rawInput) {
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
        } else if (token.startsWith('#') && token.size() > 1) {
            const QString skill = token.mid(1).trimmed().toLower();
            if (!skill.isEmpty() && !result.skills.contains(skill))
                result.skills.append(skill);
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

    QSqlQuery q(db);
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
    m_attributes.clear();
    for (const QString &name : attrOrder) {
        if (attrMap.contains(name)) {
            QVariantMap item;
            item["name"] = name;
            item["value"] = attrMap.value(name);
            m_attributes.append(item);
        }
    }

    m_tasks.clear();
    if (q.exec("SELECT t.id, t.title, c.name, t.difficulty, t.estimated_minutes "
               "FROM tasks t JOIN categories c ON t.category_id = c.id "
               "WHERE t.status = 'active' ORDER BY t.priority DESC, t.id DESC")) {
        while (q.next()) {
            const int taskId = q.value(0).toInt();
            const QString title = q.value(1).toString();
            const QString categoryName = q.value(2).toString();
            const QString difficulty = q.value(3).toString();
            const int mins = q.value(4).toInt();

            QStringList taskSkills;
            QSqlQuery sq(db);
            sq.prepare("SELECT s.name FROM skills s JOIN task_skills ts ON s.id = ts.skill_id WHERE ts.task_id = ? ORDER BY s.name");
            sq.addBindValue(taskId);
            if (sq.exec()) {
                while (sq.next())
                    taskSkills.append("#" + sq.value(0).toString());
            }

            QVariantMap item;
            item["id"] = taskId;
            item["title"] = title;
            item["categoryName"] = categoryName;
            item["difficulty"] = difficulty.toUpper();
            item["estimatedMinutes"] = mins;
            item["xpReward"] = calculateTaskXp(difficulty, mins);
            item["skills"] = taskSkills.join(' ');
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

    if (m_tasks.isEmpty()) {
        m_selectedIndex = -1;
    } else if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size()) {
        m_selectedIndex = 0;
    }

    emit stateChanged();
    emit selectedIndexChanged();
}

bool Backend::addTask(const QString &rawSpec) {
    if (rawSpec.trimmed().isEmpty())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const ParsedTask parsed = parseTaskString(rawSpec);

    QSqlQuery q(db);
    q.prepare("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes) VALUES (?, ?, ?, ?)");
    q.addBindValue(parsed.title);
    q.addBindValue(parsed.categoryId);
    q.addBindValue(parsed.difficulty);
    q.addBindValue(parsed.estimatedMinutes);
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

    m_selectedIndex = 0;
    refresh();
    setStatusMessage(tr("Added quest #%1: %2").arg(taskId).arg(parsed.title));
    return true;
}

bool Backend::completeSelectedTask() {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_tasks.size())
        return false;
    const int taskId = m_tasks.at(m_selectedIndex).toMap().value("id").toInt();
    return completeTask(taskId);
}

bool Backend::completeTask(int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    q.prepare("SELECT t.title, t.difficulty, t.estimated_minutes, t.status, c.name "
              "FROM tasks t JOIN categories c ON t.category_id = c.id WHERE t.id = ?");
    q.addBindValue(taskId);
    if (!q.exec() || !q.next())
        return false;

    const QString title = q.value(0).toString();
    const QString difficulty = q.value(1).toString();
    const int estimatedMinutes = q.value(2).toInt();
    const QString status = q.value(3).toString();
    const QString categoryName = q.value(4).toString();
    if (status == "completed")
        return false;

    int dailyCompleted = 0;
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at) = date('now')")) {
        if (q.next())
            dailyCompleted = q.value(0).toInt();
    }

    const int xpGained = calculateTaskXp(difficulty, estimatedMinutes, dailyCompleted);
    const QMap<QString, int> attrGains = calculateAttributeGains(categoryName, difficulty, estimatedMinutes);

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

    const QString newRank = rankForLevel(currentLvl);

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

    // Award XP to linked skills
    QSqlQuery sq(db);
    sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
    sq.addBindValue(taskId);
    if (sq.exec()) {
        while (sq.next()) {
            const int skillId = sq.value(0).toInt();
            QSqlQuery suq(db);
            suq.prepare("UPDATE skills SET xp = xp + ?, level = 1 + ((xp + ?) / 100) WHERE id = ?");
            suq.addBindValue(xpGained);
            suq.addBindValue(xpGained);
            suq.addBindValue(skillId);
            suq.exec();
        }
    }

    QSqlQuery tq(db);
    tq.prepare("UPDATE tasks SET status = 'completed', completed_at = CURRENT_TIMESTAMP WHERE id = ?");
    tq.addBindValue(taskId);
    tq.exec();

    QJsonObject gainsObj;
    for (auto it = attrGains.begin(); it != attrGains.end(); ++it) {
        gainsObj.insert(it.key(), it.value());
    }
    QSqlQuery eq(db);
    eq.prepare("INSERT INTO xp_events (task_id, event_type, xp_amount, attribute_gains) VALUES (?, 'task_complete', ?, ?)");
    eq.addBindValue(taskId);
    eq.addBindValue(xpGained);
    eq.addBindValue(QString::fromUtf8(QJsonDocument(gainsObj).toJson(QJsonDocument::Compact)));
    eq.exec();

    db.commit();
    refresh();

    if (leveledUp) {
        setStatusMessage(tr("LEVEL UP! Reached Level %1 (Rank %2) • +%3 XP").arg(currentLvl).arg(newRank).arg(xpGained));
    } else {
        setStatusMessage(tr("Completed \"%1\" • +%2 XP").arg(title).arg(xpGained));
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
    if (!q.exec("SELECT id, task_id, event_type, xp_amount, attribute_gains FROM xp_events ORDER BY id DESC LIMIT 1") || !q.next()) {
        setStatusMessage(tr("Nothing to undo"));
        return false;
    }

    const int eventId = q.value(0).toInt();
    const QVariant taskIdVar = q.value(1);
    const QString eventType = q.value(2).toString();
    const int xpAmount = q.value(3).toInt();
    const QJsonObject gainsObj = QJsonDocument::fromJson(q.value(4).toString().toUtf8()).object();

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

    if (!taskIdVar.isNull()) {
        const int taskId = taskIdVar.toInt();
        QSqlQuery tq(db);
        tq.prepare("UPDATE tasks SET status = 'active', completed_at = NULL WHERE id = ?");
        tq.addBindValue(taskId);
        tq.exec();

        QSqlQuery sq(db);
        sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
        sq.addBindValue(taskId);
        if (sq.exec()) {
            while (sq.next()) {
                const int skillId = sq.value(0).toInt();
                QSqlQuery suq(db);
                suq.prepare("UPDATE skills SET xp = MAX(0, xp - ?), level = 1 + (MAX(0, xp - ?) / 100) WHERE id = ?");
                suq.addBindValue(xpAmount);
                suq.addBindValue(xpAmount);
                suq.addBindValue(skillId);
                suq.exec();
            }
        }
    }

    QSqlQuery dq(db);
    dq.prepare("DELETE FROM xp_events WHERE id = ?");
    dq.addBindValue(eventId);
    dq.exec();

    db.commit();
    refresh();
    setStatusMessage(tr("Undid event #%1 (-%2 XP)").arg(eventId).arg(xpAmount));
    return true;
}

QVariantMap Backend::statusJson() const {
    QVariantMap out;
    out["level"] = m_level;
    out["rank"] = m_rank;
    out["total_xp"] = m_totalXp;
    out["required_xp"] = m_requiredXp;
    out["percentage"] = m_xpPercentage;
    out["active_tasks"] = m_tasks.size();
    return out;
}
