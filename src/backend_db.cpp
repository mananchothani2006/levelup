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
                "  ended_at INTEGER,"
                "  is_log INTEGER NOT NULL DEFAULT 0"
                ");")) {
        setErrorMessage(tr("Migration error on dhyana_sessions: %1").arg(q.lastError().text()));
        return false;
    }

    // Stage 1: Ensure is_log exists on older dhyana_sessions tables
    QSet<QString> sessionColumns;
    if (q.exec("PRAGMA table_info(dhyana_sessions)")) {
        while (q.next()) {
            sessionColumns.insert(q.value(1).toString());
        }
    }
    if (!sessionColumns.isEmpty() && !sessionColumns.contains("is_log")) {
        if (!q.exec("ALTER TABLE dhyana_sessions ADD COLUMN is_log INTEGER NOT NULL DEFAULT 0")) {
            setErrorMessage(tr("Migration error on dhyana_sessions.is_log: %1").arg(q.lastError().text()));
            return false;
        }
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

    // Phase 3: Add skills.last_activity column
    QSet<QString> skillColumns;
    if (q.exec("PRAGMA table_info(skills)")) {
        while (q.next()) {
            skillColumns.insert(q.value(1).toString());
        }
    }
    if (!skillColumns.isEmpty() && !skillColumns.contains("last_activity")) {
        if (!q.exec("ALTER TABLE skills ADD COLUMN last_activity INTEGER")) {
            setErrorMessage(tr("Migration error on skills.last_activity: %1").arg(q.lastError().text()));
            return false;
        }
    }

    // Phase 3: Rank-up trials table
    if (!q.exec("CREATE TABLE IF NOT EXISTS trials ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  from_rank TEXT NOT NULL,"
                "  to_rank TEXT NOT NULL,"
                "  min_level INTEGER NOT NULL DEFAULT 11,"
                "  min_attr TEXT NOT NULL DEFAULT 'DISCIPLINE',"
                "  min_attr_val INTEGER NOT NULL DEFAULT 5,"
                "  quest_id INTEGER REFERENCES quests(id) ON DELETE SET NULL,"
                "  status TEXT CHECK(status IN ('pending','active','passed')) NOT NULL DEFAULT 'pending',"
                "  completed_at TIMESTAMP,"
                "  UNIQUE(from_rank, to_rank)"
                ");")) {
        setErrorMessage(tr("Migration error on trials: %1").arg(q.lastError().text()));
        return false;
    }

    // Phase 3: Skill mastery perks table
    if (!q.exec("CREATE TABLE IF NOT EXISTS skill_perks ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  skill_id INTEGER NOT NULL REFERENCES skills(id) ON DELETE CASCADE,"
                "  at_level INTEGER NOT NULL,"
                "  reward TEXT NOT NULL,"
                "  unlocked_at TIMESTAMP,"
                "  UNIQUE(skill_id, at_level)"
                ");")) {
        setErrorMessage(tr("Migration error on skill_perks: %1").arg(q.lastError().text()));
        return false;
    }

    // Phase 3: Weekly reviews table
    if (!q.exec("CREATE TABLE IF NOT EXISTS reviews ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  week TEXT UNIQUE NOT NULL,"
                "  summary_json TEXT,"
                "  reflection TEXT,"
                "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on reviews: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS app_settings ("
                "  key TEXT PRIMARY KEY,"
                "  value TEXT"
                ");")) {
        setErrorMessage(tr("Migration error on app_settings: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS chronicle_entries ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  event_type TEXT NOT NULL,"
                "  template_id TEXT NOT NULL,"
                "  line TEXT NOT NULL,"
                "  parva TEXT NOT NULL,"
                "  adhyaya_title TEXT DEFAULT '',"
                "  guna TEXT DEFAULT '',"
                "  created_date TEXT NOT NULL,"
                "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on chronicle_entries: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS daily_checkins ("
                "  day TEXT PRIMARY KEY,"
                "  sleep_score INTEGER NOT NULL CHECK(sleep_score BETWEEN 1 AND 5),"
                "  energy_score INTEGER NOT NULL CHECK(energy_score BETWEEN 1 AND 5),"
                "  intention TEXT DEFAULT '',"
                "  created_at INTEGER NOT NULL"
                ");")) {
        setErrorMessage(tr("Migration error on daily_checkins: %1").arg(q.lastError().text()));
        return false;
    }

    // Stage 1: Gate progress (3h/day cap, live vs offline log) & Unlocks
    if (!q.exec("CREATE TABLE IF NOT EXISTS gate_progress ("
                "  day TEXT PRIMARY KEY,"
                "  live_secs INTEGER NOT NULL DEFAULT 0,"
                "  log_secs INTEGER NOT NULL DEFAULT 0"
                ");")) {
        setErrorMessage(tr("Migration error on gate_progress: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS unlocks ("
                "  key TEXT PRIMARY KEY,"
                "  unlocked_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
                "  source TEXT NOT NULL DEFAULT 'gate'"
                ");")) {
        setErrorMessage(tr("Migration error on unlocks: %1").arg(q.lastError().text()));
        return false;
    }

    // Stage 2: Drishti (views), Shakha (shakhas), Dinacharya (routines)
    if (!q.exec("CREATE TABLE IF NOT EXISTS views ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  name TEXT NOT NULL,"
                "  query TEXT NOT NULL,"
                "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on views: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS shakhas ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  name TEXT UNIQUE NOT NULL,"
                "  category_id INTEGER NOT NULL REFERENCES categories(id),"
                "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on shakhas: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS routines ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  title TEXT NOT NULL,"
                "  schedule_type TEXT CHECK(schedule_type IN ('daily','weekdays')) NOT NULL DEFAULT 'daily',"
                "  category_id INTEGER NOT NULL REFERENCES categories(id),"
                "  shakha_id INTEGER REFERENCES shakhas(id) ON DELETE SET NULL,"
                "  difficulty TEXT CHECK(difficulty IN ('easy','med','hard','epic')) NOT NULL DEFAULT 'med',"
                "  estimated_minutes INTEGER NOT NULL DEFAULT 25,"
                "  last_spawned_day TEXT DEFAULT '',"
                "  active INTEGER NOT NULL DEFAULT 1,"
                "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on routines: %1").arg(q.lastError().text()));
        return false;
    }

    QSet<QString> stage2TaskColumns;
    if (q.exec("PRAGMA table_info(tasks)")) {
        while (q.next())
            stage2TaskColumns.insert(q.value(1).toString());
    }
    if (!stage2TaskColumns.isEmpty()) {
        if (!stage2TaskColumns.contains("shakha_id"))
            q.exec("ALTER TABLE tasks ADD COLUMN shakha_id INTEGER REFERENCES shakhas(id) ON DELETE SET NULL");
        if (!stage2TaskColumns.contains("routine_id"))
            q.exec("ALTER TABLE tasks ADD COLUMN routine_id INTEGER REFERENCES routines(id) ON DELETE SET NULL");
        if (!stage2TaskColumns.contains("routine_day"))
            q.exec("ALTER TABLE tasks ADD COLUMN routine_day TEXT DEFAULT ''");
    }

    // Stage 3: Discoveries, Mudras, Pustakas
    if (!q.exec("CREATE TABLE IF NOT EXISTS discoveries ("
                "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "  kind TEXT NOT NULL,"
                "  text TEXT NOT NULL,"
                "  session_count INTEGER NOT NULL DEFAULT 0,"
                "  created_date TEXT NOT NULL,"
                "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on discoveries: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS mudras ("
                "  id TEXT PRIMARY KEY,"
                "  title TEXT NOT NULL,"
                "  description TEXT NOT NULL,"
                "  hidden INTEGER NOT NULL DEFAULT 0,"
                "  earned_at TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on mudras: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS pustakas ("
                "  volume INTEGER PRIMARY KEY,"
                "  title TEXT NOT NULL,"
                "  opened_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
                "  sealed_at TIMESTAMP,"
                "  total_hours REAL NOT NULL DEFAULT 0"
                ");")) {
        setErrorMessage(tr("Migration error on pustakas: %1").arg(q.lastError().text()));
        return false;
    }

    // Playbook (Sutra): user-authored entries and pin/mute state
    if (!q.exec("CREATE TABLE IF NOT EXISTS playbook_entries ("
                "  id TEXT PRIMARY KEY,"
                "  kind TEXT CHECK(kind IN ('actionable','idea')) NOT NULL DEFAULT 'actionable',"
                "  title TEXT NOT NULL,"
                "  body TEXT NOT NULL,"
                "  source TEXT DEFAULT 'Personal',"
                "  gunas TEXT DEFAULT 'any',"
                "  tags TEXT DEFAULT '',"
                "  quick_action_type TEXT DEFAULT '',"
                "  quick_action_minutes INTEGER NOT NULL DEFAULT 0,"
                "  quick_action_template TEXT DEFAULT '',"
                "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
                ");")) {
        setErrorMessage(tr("Migration error on playbook_entries: %1").arg(q.lastError().text()));
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS playbook_state ("
                "  entry_id TEXT PRIMARY KEY,"
                "  pinned INTEGER NOT NULL DEFAULT 0,"
                "  muted INTEGER NOT NULL DEFAULT 0,"
                "  last_shown_date TEXT DEFAULT ''"
                ");")) {
        setErrorMessage(tr("Migration error on playbook_state: %1").arg(q.lastError().text()));
        return false;
    }

    if (q.exec("SELECT key, value FROM app_settings;")) {
        while (q.next()) {
            const QString key = q.value(0).toString();
            const QString val = q.value(1).toString();
            if (key == "theme_preset" && !val.isEmpty())
                m_themePreset = val;
            else if (key == "accent_follows_omarchy")
                m_accentFollowsOmarchy = (val != "0" && val != "false");
            else if (key == "lore_level" && (val == "full" || val == "light"))
                m_loreLevel = val;
            else if (key == "walkthrough_completed")
                m_walkthroughCompleted = (val == "1" || val == "true");
            else if (key == "reduce_motion")
                m_reduceMotion = (val == "1" || val == "true");
            else if (key == "completion_sound")
                m_completionSoundEnabled = (val == "1" || val == "true");
            else if (key == "notifications_enabled")
                m_notificationsEnabled = (val != "0" && val != "false");
            else if (key == "sandbox_mode")
                m_sandboxMode = (val == "1" || val == "true");
            else if (key == "mouna_enabled")
                m_mounaEnabled = (val == "1" || val == "true");
        }
    }

    // Backfill gate_progress from existing dhyana_sessions and load unlocks
    rebuildGateProgress();
    loadUnlocks();

    q.exec("PRAGMA user_version = 7;");
    return true;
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

QString Backend::effectiveRankForLevel(int level) const {
    Q_UNUSED(level);
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return QStringLiteral("E");

    QSet<QString> passedGates;
    QSqlQuery q(db);
    if (q.exec("SELECT from_rank || '->' || to_rank FROM trials WHERE status = 'passed'")) {
        while (q.next()) {
            passedGates.insert(q.value(0).toString());
        }
    }

    // Stage 1: Rank is derived from passed hours-based Dvara gates, independent of XP level.
    QString r = QStringLiteral("E");
    if (passedGates.contains("E->D")) {
        r = QStringLiteral("D");
        if (passedGates.contains("D->C")) {
            r = QStringLiteral("C");
            if (passedGates.contains("C->B")) {
                r = QStringLiteral("B");
                if (passedGates.contains("B->A")) {
                    r = QStringLiteral("A");
                    if (passedGates.contains("A->S")) {
                        r = QStringLiteral("S");
                    }
                }
            }
        }
    }
    return r;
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
            if (cat == "academics" || cat == "academic" || cat == "hetu") result.categoryId = 1;
            else if (cat == "work" || cat == "shilpa") result.categoryId = 2;
            else if (cat == "health" || cat == "chikitsa") result.categoryId = 3;
            else if (cat == "personal" || cat == "vyavahara") result.categoryId = 4;
            else if (cat == "self-growth" || cat == "selfgrowth" || cat == "growth" || cat == "adhyatma") result.categoryId = 5;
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
