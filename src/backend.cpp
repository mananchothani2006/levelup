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
    initAudioSanctum();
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
    if (q.exec("SELECT DISTINCT date(completed_at, 'localtime') FROM tasks WHERE status = 'completed' AND completed_at IS NOT NULL")) {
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
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = date('now', 'localtime')")) {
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

    // Morning Check-in state for today
    m_todayCheckedIn = false;
    m_todaySleepScore = 0;
    m_todayEnergyScore = 0;
    m_todayIntention.clear();
    {
        QSqlQuery ckQ(db);
        ckQ.prepare("SELECT sleep_score, energy_score, COALESCE(intention, '') FROM daily_checkins WHERE day = ?");
        ckQ.addBindValue(today.toString(Qt::ISODate));
        if (ckQ.exec() && ckQ.next()) {
            m_todayCheckedIn = true;
            m_todaySleepScore = ckQ.value(0).toInt();
            m_todayEnergyScore = ckQ.value(1).toInt();
            m_todayIntention = ckQ.value(2).toString().trimmed();
        }
    }

    // Phase 2: Gunas state (Tamas, Rajas, Sattva)
    const bool lowBatteryToday = m_todayCheckedIn && (m_todayEnergyScore <= 2 || m_todaySleepScore <= 2);
    const int effectiveFatigueThreshold = lowBatteryToday
        ? std::max(2, mods.fatigueThreshold - 2)
        : mods.fatigueThreshold;
    m_sattvaBonusActive = false;
    if (completedToday >= effectiveFatigueThreshold || (activeDaysInWindow >= 6 && restDaysInWindow == 0)) {
        m_gunaState = QStringLiteral("Rajas");
        m_gunaSummary = lowBatteryToday
            ? tr("Rajas (Low-Energy Overdrive) • Take a Rest Day [Shift+R] or stop after this block")
            : tr("Rajas (Overdrive) • Take a Rest Day [Shift+R] or 1 deep block");
    } else if (m_rhythmDays < 2 || m_comebackActive || (lowBatteryToday && completedToday == 0)) {
        m_gunaState = QStringLiteral("Tamas");
        m_gunaSummary = lowBatteryToday
            ? tr("Tamas (Low Battery %1/5) • Start with a 15m !easy activation quest").arg(m_todayEnergyScore)
            : tr("Tamas (Inertia) • Start with a 15m !easy activation quest");
    } else {
        m_gunaState = QStringLiteral("Sattva");
        m_sattvaBonusActive = (m_rhythmDays >= 3 && restDaysInWindow >= 1);
        m_gunaSummary = m_sattvaBonusActive
            ? tr("Sattva (Balanced Flow • +5% Clarity XP)")
            : tr("Sattva (Balanced Flow)");
    }

    // Stage 1: Rebuild gate_progress and reload unlocks before refreshing trials
    rebuildGateProgress();
    loadUnlocks();

    // Phase 3: Compute Calibration, Rank-Up Trials, and Skill Perks before populating m_tasks and m_skills
    refreshPhase3State(attrMap, mods);

    // Stage 2: Load views, shakhas, routines & sync daily/weekday routines
    m_views.clear();
    if (q.exec("SELECT id, name, query FROM views ORDER BY id ASC")) {
        while (q.next()) {
            QVariantMap vm;
            vm["id"] = q.value(0).toInt();
            vm["name"] = q.value(1).toString();
            vm["query"] = q.value(2).toString();
            m_views.append(vm);
        }
    }

    m_shakhas.clear();
    if (q.exec("SELECT s.id, s.name, s.category_id, c.name FROM shakhas s JOIN categories c ON s.category_id = c.id ORDER BY s.name ASC")) {
        while (q.next()) {
            QVariantMap sm;
            sm["id"] = q.value(0).toInt();
            sm["name"] = q.value(1).toString();
            sm["categoryId"] = q.value(2).toInt();
            sm["categoryName"] = q.value(3).toString();
            m_shakhas.append(sm);
        }
    }

    syncRoutinesForDay(today);

    m_routines.clear();
    if (q.exec("SELECT r.id, r.title, r.schedule_type, r.category_id, c.name, COALESCE(r.shakha_id, -1), COALESCE(s.name, ''), "
               "r.difficulty, r.estimated_minutes, COALESCE(r.last_spawned_day, '') "
               "FROM routines r JOIN categories c ON r.category_id = c.id "
               "LEFT JOIN shakhas s ON r.shakha_id = s.id "
               "WHERE r.active = 1 ORDER BY r.id ASC")) {
        while (q.next()) {
            QVariantMap rm;
            rm["id"] = q.value(0).toInt();
            rm["title"] = q.value(1).toString();
            rm["scheduleType"] = q.value(2).toString();
            rm["categoryId"] = q.value(3).toInt();
            rm["categoryName"] = q.value(4).toString();
            rm["shakhaId"] = q.value(5).toInt();
            rm["shakhaName"] = q.value(6).toString();
            rm["difficulty"] = q.value(7).toString();
            rm["estimatedMinutes"] = q.value(8).toInt();
            rm["lastSpawnedDay"] = q.value(9).toString();
            m_routines.append(rm);
        }
    }

    // Stage 3: Mudras, Discoveries, Pustakas
    evaluateMudras();
    evaluateDiscoveries(false);
    syncPustakas();
    if (m_mounaEnabled) {
        m_directorOffers.clear();
    }

    // Fetch active tasks sorted by urgency (deadline first, then difficulty/priority, then newest)
    m_tasks.clear();
    int plannedTodayMins = 0;
    int plannedAllMins = 0;
    const QString todayIsoStr = today.toString(Qt::ISODate);
    if (q.exec("SELECT t.id, t.title, c.name, t.difficulty, t.estimated_minutes, COALESCE(t.deadline, ''), "
               "COALESCE(t.tracked_secs, 0), COALESCE(t.quest_id, -1), COALESCE(q.title, ''), "
               "COALESCE(t.source, 'user'), COALESCE(t.director_reason, ''), COALESCE(t.partial_xp_awarded, 0), "
               "COALESCE(t.shakha_id, -1), COALESCE(sk.name, ''), COALESCE(t.routine_id, -1) "
               "FROM tasks t JOIN categories c ON t.category_id = c.id "
               "LEFT JOIN quests q ON t.quest_id = q.id "
               "LEFT JOIN shakhas sk ON t.shakha_id = sk.id "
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
            const int shakhaId = q.value(12).toInt();
            const QString shakhaName = q.value(13).toString();
            const int routineId = q.value(14).toInt();
            const bool isTiming = (m_dhyanaSessionId > 0 && m_dhyanaTaskId == taskId);
            const int totalTrackedSecs = storedTrackedSecs + (isTiming ? m_dhyanaElapsedSecs : 0);

            plannedAllMins += mins;
            if (deadlineIso.left(10) == todayIsoStr)
                plannedTodayMins += mins;

            QStringList taskSkills;
            bool hasNovelSkill = false;
            bool hasRustySkill = false;
            QSqlQuery sq(db);
            sq.prepare("SELECT s.name, s.xp, COALESCE(s.last_activity, 0) FROM skills s JOIN task_skills ts ON s.id = ts.skill_id WHERE ts.task_id = ? ORDER BY s.name");
            sq.addBindValue(taskId);
            if (sq.exec()) {
                while (sq.next()) {
                    taskSkills.append("#" + sq.value(0).toString());
                    if (sq.value(1).toInt() == 0)
                        hasNovelSkill = true;
                    const qint64 lastAct = sq.value(2).toLongLong();
                    if (lastAct > 0 && (nowSecs - lastAct) >= 30LL * 86400LL)
                        hasRustySkill = true;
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
            if (hasRustySkill) {
                previewXp = static_cast<int>(std::round(previewXp * 1.10));
            }
            if (m_sattvaBonusActive) {
                previewXp = static_cast<int>(std::round(previewXp * 1.05));
            }
            if (m_calibrationSampleCount >= 3 && totalTrackedSecs >= 60) {
                const double ratio = static_cast<double>(effectivePreviewMins) / std::max(1, mins);
                if (ratio >= 0.80 && ratio <= 1.20)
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
            item["shakhaId"] = shakhaId;
            item["shakhaName"] = shakhaName;
            item["routineId"] = routineId;
            item["directorReason"] = directorReason;
            item["partialXpAwarded"] = partialXpAwarded;
            item["unbankedPartialXp"] = unbankedPartialXp;
            m_tasks.append(item);
        }
    }

    // Phase 3: Compute Daily Capacity Hint
    {
        const int targetPlannedMins = (plannedTodayMins > 0) ? plannedTodayMins : plannedAllMins;
        int typicalDailyMins = 240; // 4.0h default baseline
        QSqlQuery capQ(db);
        capQ.prepare("SELECT COUNT(DISTINCT date(started_at, 'unixepoch')), COALESCE(SUM(MAX(0, ended_at - started_at)), 0) "
                     "FROM dhyana_sessions WHERE ended_at IS NOT NULL AND started_at >= ?");
        capQ.addBindValue(nowSecs - 14LL * 86400LL);
        if (capQ.exec() && capQ.next()) {
            const int focusDays = capQ.value(0).toInt();
            const qint64 totalFocusSecs = capQ.value(1).toLongLong();
            if (focusDays >= 2 && totalFocusSecs >= 1800) {
                typicalDailyMins = std::max(30, static_cast<int>(std::round((totalFocusSecs / 60.0) / focusDays)));
            }
        }
        if (m_todayCheckedIn) {
            double energyScale = 1.0;
            if (m_todayEnergyScore <= 2 || (m_todaySleepScore <= 2 && m_todayEnergyScore <= 3))
                energyScale = 0.70;
            else if (m_todayEnergyScore >= 4 && m_todaySleepScore >= 4)
                energyScale = 1.15;
            typicalDailyMins = std::max(30, static_cast<int>(std::round(typicalDailyMins * energyScale)));
        }
        if (targetPlannedMins > typicalDailyMins) {
            m_capacityHint = m_todayCheckedIn
                ? tr("Capacity: Planned quests total %1h (%2m) — today's energy-adjusted focus is ~%3h (%4m)")
                    .arg(QString::number(targetPlannedMins / 60.0, 'f', 1))
                    .arg(targetPlannedMins)
                    .arg(QString::number(typicalDailyMins / 60.0, 'f', 1))
                    .arg(typicalDailyMins)
                : tr("Capacity: Planned quests total %1h (%2m) — typical daily focus is ~%3h (%4m)")
                    .arg(QString::number(targetPlannedMins / 60.0, 'f', 1))
                    .arg(targetPlannedMins)
                    .arg(QString::number(typicalDailyMins / 60.0, 'f', 1))
                    .arg(typicalDailyMins);
        } else {
            m_capacityHint.clear();
        }
    }

    m_skills.clear();
    if (q.exec("SELECT id, name, level, xp, COALESCE(last_activity, 0) FROM skills ORDER BY xp DESC, name ASC")) {
        while (q.next()) {
            const int sId = q.value(0).toInt();
            const QString sName = q.value(1).toString();
            const int sLevel = q.value(2).toInt();
            const int sXp = q.value(3).toInt();
            const qint64 sLastAct = q.value(4).toLongLong();
            const bool isRusty = (sLastAct > 0 && (nowSecs - sLastAct) >= 30LL * 86400LL);

            QVariantList perksForSkill;
            QStringList perkStrings;
            for (const QVariant &pv : m_skillPerks) {
                const QVariantMap pm = pv.toMap();
                if (pm.value("skill").toString() == sName) {
                    perksForSkill.append(pm);
                    perkStrings.append(QString("Lv.%1: %2%3")
                        .arg(pm.value("atLevel").toInt())
                        .arg(pm.value("reward").toString())
                        .arg(pm.value("unlocked").toBool() ? QStringLiteral(" ✓") : QString()));
                }
            }

            QVariantMap item;
            item["id"] = sId;
            item["name"] = sName;
            item["level"] = sLevel;
            item["xp"] = sXp;
            item["lastActivity"] = sLastAct;
            item["isRusty"] = isRusty;
            item["perks"] = perksForSkill;
            item["perkSummary"] = perkStrings.join(QStringLiteral(" • "));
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

void Backend::refreshPhase3State(const QMap<QString, int> &attrMap, const Modifiers &mods) {
    Q_UNUSED(mods);
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    struct GateSpec {
        const char *fromRank;
        const char *toRank;
        int requiredHours;
        const char *minAttr;
        int minAttrVal;
        const char *title;
        int xpReward;
        const char *unlocksPreview;
    };
    static const GateSpec kGates[] = {
        {"E", "D", 25, "DISCIPLINE", 0, "Trial of Rank D: Shishya", 150,
         "Drishti (2), Shakha (3), Pigment Kajal, 1-page Gate Record"},
        {"D", "C", 75, "FOCUS", 15, "Trial of Rank C: Sadhaka", 300,
         "Dinacharya (3), Drishti (4), Deep Samiksha, Pigment Hari, Kala Pages (L10+)"},
        {"C", "B", 150, "MASTERY", 0, "Trial of Rank B: Nipuna", 500,
         "Weekly Counsel, Drishti (6), Shakha (8), Dinacharya (8), Pigment Diya, Adhyaya Summaries"},
        {"B", "A", 300, "INT", 0, "Trial of Rank A: Acharya", 800,
         "Teach (Adhyaya export), Custom Accent & Surface Editor, Year Page"},
        {"A", "S", 500, "STRENGTH", 0, "Trial of Rank S: Siddha", 1200,
         "Drishti (12), Mouna (Quiet Mode), Pustaka Revealed"},
    };

    for (const GateSpec &g : kGates) {
        QSqlQuery cq(db);
        cq.prepare("SELECT id FROM trials WHERE from_rank = ? AND to_rank = ? LIMIT 1");
        cq.addBindValue(QLatin1String(g.fromRank));
        cq.addBindValue(QLatin1String(g.toRank));
        if (!cq.exec() || !cq.next()) {
            QSqlQuery iq(db);
            iq.prepare("INSERT INTO trials (from_rank, to_rank, min_level, min_attr, min_attr_val, status) "
                       "VALUES (?, ?, ?, ?, ?, 'pending')");
            iq.addBindValue(QLatin1String(g.fromRank));
            iq.addBindValue(QLatin1String(g.toRank));
            iq.addBindValue(g.requiredHours);
            iq.addBindValue(QLatin1String(g.minAttr));
            iq.addBindValue(g.minAttrVal);
            iq.exec();
        }
    }

    // Sync any active trial whose linked quest arc has been completed
    QSqlQuery syncQ(db);
    if (syncQ.exec("SELECT t.id, t.quest_id, q.status, t.to_rank FROM trials t "
                   "JOIN quests q ON t.quest_id = q.id WHERE t.status = 'active'")) {
        while (syncQ.next()) {
            const int tid = syncQ.value(0).toInt();
            const QString qStatus = syncQ.value(2).toString();
            const QString syncedToRank = syncQ.value(3).toString();
            if (qStatus == "completed") {
                QSqlQuery uq(db);
                uq.prepare("UPDATE trials SET status = 'passed', completed_at = CURRENT_TIMESTAMP WHERE id = ?");
                uq.addBindValue(tid);
                uq.exec();
                unlockGateRewards(syncedToRank);
            }
        }
    }

    const QString effRank = effectiveRankForLevel(m_level);
    if (effRank != m_rank) {
        m_rank = effRank;
        QSqlQuery ruq(db);
        ruq.prepare("UPDATE player SET rank = ? WHERE id = 1");
        ruq.addBindValue(m_rank);
        ruq.exec();
    }

    // Gather extra gate prerequisites from quests and skills
    int totalAdhyayas = 0;
    int closedAdhyayas = 0;
    int closedAdhyayas10Plus = 0;
    int kalaL10Plus = 0;
    {
        QSqlQuery aq(db);
        if (aq.exec("SELECT q.status, (SELECT COUNT(*) FROM tasks t WHERE t.quest_id = q.id AND t.status = 'completed') "
                    "FROM quests q")) {
            while (aq.next()) {
                totalAdhyayas++;
                if (aq.value(0).toString() == "completed") {
                    closedAdhyayas++;
                    if (aq.value(1).toInt() >= 10)
                        closedAdhyayas10Plus++;
                }
            }
        }
        QSqlQuery sq(db);
        if (sq.exec("SELECT COUNT(*) FROM skills WHERE level >= 10") && sq.next())
            kalaL10Plus = sq.value(0).toInt();
    }

    // 7-day cooldown between gates
    int cooldownDaysRemaining = 0;
    {
        QSqlQuery cdQ(db);
        if (cdQ.exec("SELECT MAX(completed_at) FROM trials WHERE status = 'passed' AND completed_at IS NOT NULL") && cdQ.next()) {
            const QString lastStr = cdQ.value(0).toString();
            if (!lastStr.isEmpty()) {
                QDateTime lastDt = QDateTime::fromString(lastStr, Qt::ISODate);
                if (!lastDt.isValid())
                    lastDt = QDateTime::fromString(lastStr, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
                if (lastDt.isValid()) {
                    lastDt.setTimeZone(QTimeZone::utc());
                    const qint64 secsElapsed = lastDt.secsTo(QDateTime::currentDateTimeUtc());
                    const qint64 cooldownSecs = 7LL * 86400LL;
                    if (secsElapsed < cooldownSecs) {
                        cooldownDaysRemaining = static_cast<int>((cooldownSecs - secsElapsed + 86399) / 86400);
                    }
                }
            }
        }
    }

    m_rankTrials.clear();
    QSqlQuery tq(db);
    if (tq.exec("SELECT id, from_rank, to_rank, min_level, min_attr, min_attr_val, COALESCE(quest_id, -1), status, COALESCE(completed_at, '') "
                "FROM trials ORDER BY id ASC")) {
        while (tq.next()) {
            const int id = tq.value(0).toInt();
            const QString fromRank = tq.value(1).toString();
            const QString toRank = tq.value(2).toString();
            const int dbMinAttrVal = tq.value(5).toInt();
            const int questId = tq.value(6).toInt();
            const QString dbStatus = tq.value(7).toString();
            const QString completedAt = tq.value(8).toString();

            QString trialTitle = QString("Trial of Rank %1").arg(toRank);
            int xpReward = 150;
            int requiredHours = 25;
            QString minAttr = tq.value(4).toString();
            int minAttrVal = dbMinAttrVal;
            QString unlocksPreview;
            for (const GateSpec &g : kGates) {
                if (fromRank == QLatin1String(g.fromRank) && toRank == QLatin1String(g.toRank)) {
                    trialTitle = QString::fromUtf8(g.title);
                    xpReward = g.xpReward;
                    requiredHours = g.requiredHours;
                    minAttr = QLatin1String(g.minAttr);
                    minAttrVal = g.minAttrVal;
                    unlocksPreview = QString::fromUtf8(g.unlocksPreview);
                    break;
                }
            }

            const int requiredSecs = requiredHours * 3600;
            const int countedSecs = countedGateSecsForRequired(requiredSecs);
            const double countedHours = std::round((countedSecs / 3600.0) * 10.0) / 10.0;
            const double liveHours = std::round((m_gateLiveSecs / 3600.0) * 10.0) / 10.0;
            const double logHoursCounted = std::round((std::min(m_gateLogSecs, requiredSecs / 4) / 3600.0) * 10.0) / 10.0;
            const bool hoursMet = countedSecs >= requiredSecs;

            QVariantList checklist;
            auto addCheck = [&checklist](const QString &label, bool met) {
                QVariantMap c;
                c["label"] = label;
                c["met"] = met;
                checklist.append(c);
            };
            addCheck(tr("%1h / %2h counted Dhyana (max 3h/day, log ≤25%)")
                         .arg(countedHours, 0, 'f', 1)
                         .arg(requiredHours),
                     hoursMet);

            bool extraMet = true;
            QString extraSummary;
            const int attrCurrent = attrMap.value(minAttr, 0);
            if (toRank == "D") {
                const bool hasArc = totalAdhyayas >= 1;
                extraMet = hasArc;
                addCheck(tr("Start at least 1 Adhyaya (%1/1)").arg(std::min(1, totalAdhyayas)), hasArc);
                extraSummary = tr("1 Adhyaya started");
            } else if (toRank == "C") {
                const bool focusMet = attrCurrent >= minAttrVal;
                extraMet = focusMet;
                addCheck(tr("FOCUS %1/%2").arg(attrCurrent).arg(minAttrVal), focusMet);
                extraSummary = tr("FOCUS %1/%2").arg(attrCurrent).arg(minAttrVal);
            } else if (toRank == "B") {
                const bool closedMet = closedAdhyayas >= 1;
                extraMet = closedMet;
                addCheck(tr("Close 1 Adhyaya (%1/1)").arg(std::min(1, closedAdhyayas)), closedMet);
                extraSummary = tr("1 closed Adhyaya (%1/1)").arg(std::min(1, closedAdhyayas));
            } else if (toRank == "A") {
                const bool closed10Met = closedAdhyayas10Plus >= 1;
                extraMet = closed10Met;
                addCheck(tr("Close 1 Adhyaya with 10+ Karya (%1/1)").arg(std::min(1, closedAdhyayas10Plus)), closed10Met);
                extraSummary = tr("1 closed Adhyaya w/ 10+ Karya");
            } else if (toRank == "S") {
                const bool twoClosed = closedAdhyayas >= 2;
                const bool kalaMet = kalaL10Plus >= 1;
                extraMet = twoClosed && kalaMet;
                addCheck(tr("Close 2 Adhyayas (%1/2)").arg(std::min(2, closedAdhyayas)), twoClosed);
                addCheck(tr("Reach Lv.10+ in 1 Kala (%1/1)").arg(std::min(1, kalaL10Plus)), kalaMet);
                extraSummary = tr("2 closed Adhyayas + 1 Kala L10+");
            }

            if (cooldownDaysRemaining > 0 && dbStatus == "pending" && m_rank == fromRank) {
                addCheck(tr("7-day gate cooldown (%1d remaining)").arg(cooldownDaysRemaining), false);
            }

            const bool eligible = (dbStatus == "pending") && (m_rank == fromRank) && hoursMet && extraMet && (cooldownDaysRemaining == 0);

            QString uiStatus = dbStatus;
            if (dbStatus == "pending") {
                uiStatus = eligible ? QStringLiteral("ready") : QStringLiteral("locked");
            }

            QVariantMap tm;
            tm["id"] = id;
            tm["fromRank"] = fromRank;
            tm["toRank"] = toRank;
            tm["title"] = trialTitle;
            tm["xpReward"] = xpReward;
            tm["minLevel"] = requiredHours;
            tm["requiredHours"] = requiredHours;
            tm["countedHours"] = countedHours;
            tm["liveHours"] = liveHours;
            tm["logHoursCounted"] = logHoursCounted;
            tm["cooldownDaysRemaining"] = cooldownDaysRemaining;
            tm["checklist"] = checklist;
            tm["unlocksPreview"] = unlocksPreview;
            tm["minAttr"] = minAttr;
            tm["minAttrVal"] = minAttrVal;
            tm["attrCurrent"] = attrCurrent;
            tm["questId"] = questId;
            tm["status"] = uiStatus;
            tm["eligible"] = eligible;
            tm["completedAt"] = completedAt;
            tm["requirementSummary"] = tr("%1h / %2h • %3")
                .arg(countedHours, 0, 'f', 1)
                .arg(requiredHours)
                .arg(extraSummary);
            m_rankTrials.append(tm);
        }
    }

    // Compute Calibration Accuracy across last 25 completed timed/measured quests
    m_calibrationSampleCount = 0;
    m_calibrationAccuracyPct = 0;
    m_avgFocusedMins = 25;
    QSqlQuery calQ(db);
    if (calQ.exec("SELECT estimated_minutes, effective_secs FROM tasks "
                  "WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs >= 60 "
                  "AND (COALESCE(tracked_secs, 0) >= 60 OR effective_source IN ('manual', 'waste_pct')) "
                  "ORDER BY completed_at DESC, id DESC LIMIT 25")) {
        double sumAcc = 0.0;
        double sumEffMins = 0.0;
        int count = 0;
        while (calQ.next()) {
            const int estMins = std::max(1, calQ.value(0).toInt());
            const double effMins = std::max(1.0, calQ.value(1).toInt() / 60.0);
            const double relErr = std::abs(effMins - estMins) / static_cast<double>(estMins);
            const double acc = std::clamp(1.0 - relErr, 0.0, 1.0) * 100.0;
            sumAcc += acc;
            sumEffMins += effMins;
            ++count;
        }
        m_calibrationSampleCount = count;
        if (count > 0) {
            m_calibrationAccuracyPct = static_cast<int>(std::round(sumAcc / count));
            m_avgFocusedMins = std::max(10, static_cast<int>(std::round(sumEffMins / count)));
        }
    }
    if (m_calibrationSampleCount < 3) {
        m_calibrationSummary = tr("Calibrating (%1/3 timed quests)").arg(m_calibrationSampleCount);
    } else {
        m_calibrationSummary = tr("%1% estimate accuracy (%2 quests • avg ~%3m)")
            .arg(m_calibrationAccuracyPct)
            .arg(m_calibrationSampleCount)
            .arg(m_avgFocusedMins);
    }

    // Auto-unlock eligible Skill Perks when skill.level >= skill_perks.at_level
    QSqlQuery unlockQ(db);
    unlockQ.exec("UPDATE skill_perks SET unlocked_at = CURRENT_TIMESTAMP "
                 "WHERE unlocked_at IS NULL AND EXISTS ("
                 "  SELECT 1 FROM skills s WHERE s.id = skill_perks.skill_id AND s.level >= skill_perks.at_level"
                 ")");

    m_skillPerks.clear();
    QSqlQuery spq(db);
    if (spq.exec("SELECT sp.id, sp.skill_id, s.name, s.level, sp.at_level, sp.reward, COALESCE(sp.unlocked_at, '') "
                 "FROM skill_perks sp JOIN skills s ON sp.skill_id = s.id "
                 "ORDER BY s.name ASC, sp.at_level ASC")) {
        while (spq.next()) {
            const QString unlockedAt = spq.value(6).toString();
            QVariantMap pm;
            pm["id"] = spq.value(0).toInt();
            pm["skillId"] = spq.value(1).toInt();
            pm["skill"] = spq.value(2).toString();
            pm["skillName"] = spq.value(2).toString();
            pm["skillLevel"] = spq.value(3).toInt();
            pm["atLevel"] = spq.value(4).toInt();
            pm["reward"] = spq.value(5).toString();
            pm["unlocked"] = !unlockedAt.isEmpty();
            pm["unlockedAt"] = unlockedAt;
            m_skillPerks.append(pm);
        }
    }

    // Weekly Review & Reflection (ISO Week)
    const QDate today = QDate::currentDate();
    int isoYear = today.year();
    const int isoWeek = today.weekNumber(&isoYear);
    const QString weekKey = QString("%1-W%2").arg(isoYear).arg(isoWeek, 2, 10, QChar('0'));

    int completed7d = 0;
    int effSecs7d = 0;
    double avgWaste7d = 0.0;
    QSqlQuery wq(db);
    if (wq.exec("SELECT COUNT(*), COALESCE(SUM(COALESCE(effective_secs, estimated_minutes * 60)), 0), "
                "COALESCE(AVG(COALESCE(waste_pct, 0.0)), 0.0) "
                "FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') >= date('now', 'localtime', '-6 days')") && wq.next()) {
        completed7d = wq.value(0).toInt();
        effSecs7d = wq.value(1).toInt();
        avgWaste7d = wq.value(2).toDouble();
    }

    int xpGained7d = 0;
    if (wq.exec("SELECT COALESCE(SUM(xp_amount), 0) FROM xp_events "
                "WHERE date(timestamp, 'localtime') >= date('now', 'localtime', '-6 days') AND event_type != 'undo'") && wq.next()) {
        xpGained7d = wq.value(0).toInt();
    }

    const QStringList attrOrder = {"INT", "MASTERY", "VITALITY", "DISCIPLINE", "WISDOM", "CREATIVITY", "FOCUS", "STRENGTH"};
    int maxAttrVal = 1;
    for (const QString &a : attrOrder) {
        maxAttrVal = std::max(maxAttrVal, attrMap.value(a, 0));
    }
    QVariantList attrBars;
    for (const QString &a : attrOrder) {
        const int v = attrMap.value(a, 0);
        const int filled = std::clamp(static_cast<int>(std::round((v * 10.0) / maxAttrVal)), 0, 10);
        const QString bar = QString(filled, QChar(0x2588)) + QString(10 - filled, QChar(0x2591));
        QVariantMap ab;
        ab["name"] = a;
        ab["value"] = v;
        ab["bar"] = bar;
        attrBars.append(ab);
    }

    bool reflectionSubmitted = false;
    QString reflectionText;
    QSqlQuery rq(db);
    rq.prepare("SELECT reflection FROM reviews WHERE week = ? LIMIT 1");
    rq.addBindValue(weekKey);
    if (rq.exec() && rq.next()) {
        reflectionSubmitted = true;
        reflectionText = rq.value(0).toString();
    }

    const int effMins7d = (effSecs7d + 30) / 60;
    m_weeklyReview.clear();
    m_weeklyReview["week"] = weekKey;
    m_weeklyReview["completedQuests"] = completed7d;
    m_weeklyReview["totalEffectiveMinutes"] = effMins7d;
    m_weeklyReview["xpGained7d"] = xpGained7d;
    m_weeklyReview["avgWastePct"] = std::round(avgWaste7d * 10.0) / 10.0;
    m_weeklyReview["focusEfficiencyPct"] = std::clamp(static_cast<int>(std::round(100.0 - avgWaste7d)), 0, 100);
    m_weeklyReview["rhythmDays"] = m_rhythmDays;
    m_weeklyReview["gunaState"] = m_gunaState;
    m_weeklyReview["calibrationAccuracyPct"] = m_calibrationAccuracyPct;
    m_weeklyReview["calibrationSampleCount"] = m_calibrationSampleCount;
    m_weeklyReview["calibrationSummary"] = m_calibrationSummary;
    m_weeklyReview["reflectionSubmitted"] = reflectionSubmitted;
    m_weeklyReview["reflectionText"] = reflectionText;
    m_weeklyReview["attrBars"] = attrBars;
    m_weeklyReview["summaryText"] = tr("%1 • %2 quests (%3m focused) • +%4 XP • Rhythm %5/7 (%6)")
        .arg(weekKey)
        .arg(completed7d)
        .arg(effMins7d)
        .arg(xpGained7d)
        .arg(m_rhythmDays)
        .arg(m_gunaState);

    loadChronicleEntries();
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

bool Backend::addTask(const QString &rawSpec) {
    if (rawSpec.trimmed().isEmpty())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    ParsedTask parsed = parseTaskString(rawSpec);
    int shakhaId = -1;
    // Stage 2: Check @branch tokens against custom Shakhas (preserving built-in school & lore aliases)
    {
        static const QSet<QString> kBuiltInCats{
            "academics", "academic", "hetu",
            "work", "shilpa",
            "health", "chikitsa",
            "personal", "vyavahara",
            "self-growth", "selfgrowth", "growth", "adhyatma"
        };
        const QStringList tokens = rawSpec.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        for (const QString &tok : tokens) {
            if (tok.startsWith('@') && tok.size() > 1) {
                const QString tag = tok.mid(1).toLower();
                if (!kBuiltInCats.contains(tag)) {
                    QSqlQuery skQ(db);
                    skQ.prepare("SELECT id, category_id FROM shakhas WHERE LOWER(name) = ? LIMIT 1");
                    skQ.addBindValue(tag);
                    if (skQ.exec() && skQ.next()) {
                        shakhaId = skQ.value(0).toInt();
                        parsed.categoryId = skQ.value(1).toInt();
                    }
                }
            }
        }
    }
    int priority = 1;
    if (parsed.difficulty == "epic") priority = 4;
    else if (parsed.difficulty == "hard") priority = 3;
    else if (parsed.difficulty == "med") priority = 2;

    const int questId = parsed.questArc.isEmpty() ? -1 : ensureQuestArcByName(parsed.questArc);

    QSqlQuery q(db);
    q.prepare("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes, priority, deadline, quest_id, shakha_id) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(parsed.title);
    q.addBindValue(parsed.categoryId);
    q.addBindValue(parsed.difficulty);
    q.addBindValue(parsed.estimatedMinutes);
    q.addBindValue(priority);
    q.addBindValue(parsed.deadline.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(parsed.deadline));
    q.addBindValue(questId > 0 ? QVariant(questId) : QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(shakhaId > 0 ? QVariant(shakhaId) : QVariant(QMetaType(QMetaType::Int)));
    if (!q.exec()) {
        setErrorMessage(tr("Could not add task: %1").arg(q.lastError().text()));
        return false;
    }

    const int taskId = q.lastInsertId().toInt();
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    for (const QString &skill : parsed.skills) {
        QSqlQuery sq(db);
        sq.prepare("INSERT OR IGNORE INTO skills (name, last_activity) VALUES (?, ?)");
        sq.addBindValue(skill);
        sq.addBindValue(nowSecs);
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
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = date('now', 'localtime')")) {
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
    const QString newRank = effectiveRankForLevel(currentLvl);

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
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = date('now', 'localtime')")) {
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

    // Novelty bonus if task has a brand-new skill with 0 XP, or Rusty Refresh bonus (+10%) if skill untouched >= 30d
    bool hasNovelSkill = false;
    bool hasRustySkill = false;
    QJsonObject prevSkillLastActivity;
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    QSqlQuery nsq(db);
    nsq.prepare("SELECT s.id, s.xp, COALESCE(s.last_activity, 0) FROM skills s JOIN task_skills ts ON s.id = ts.skill_id WHERE ts.task_id = ?");
    nsq.addBindValue(taskId);
    if (nsq.exec()) {
        while (nsq.next()) {
            const int sid = nsq.value(0).toInt();
            const int sxp = nsq.value(1).toInt();
            const qint64 lastAct = nsq.value(2).toLongLong();
            prevSkillLastActivity.insert(QString::number(sid), lastAct);
            if (sxp == 0) {
                hasNovelSkill = true;
            }
            if (lastAct > 0 && (nowSecs - lastAct) >= 30LL * 86400LL) {
                hasRustySkill = true;
            }
        }
    }
    if (!prevSkillLastActivity.isEmpty()) {
        appliedMods["prev_skill_last_activity"] = prevSkillLastActivity;
    }
    if (hasNovelSkill) {
        xpGained = static_cast<int>(std::round(xpGained * (1.0 + mods.noveltyBonusPct / 100.0)));
        appliedMods["novelty_bonus_pct"] = mods.noveltyBonusPct;
    }
    if (hasRustySkill) {
        xpGained = static_cast<int>(std::round(xpGained * 1.10));
        appliedMods["rusty_skill_bonus_pct"] = 10;
        bonusTag += tr(" • Rusty Refresh +10%");
    }

    // Sattva clarity bonus (+5%) when in balanced flow with at least 1 rest day
    if (m_sattvaBonusActive) {
        xpGained = static_cast<int>(std::round(xpGained * 1.05));
        appliedMods["sattva_bonus_pct"] = 5;
        bonusTag += tr(" • Sattva +5%");
    }

    // Phase 3: Calibration Accuracy bonus (+5%) when estimate is within ±20% of effective time (active once >= 3 calibrated quests)
    int priorCalibratedCount = 0;
    QSqlQuery calCountQ(db);
    if (calCountQ.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND effective_secs IS NOT NULL AND effective_secs >= 60 "
                       "AND (COALESCE(tracked_secs, 0) >= 60 OR effective_source IN ('manual', 'waste_pct'))") && calCountQ.next()) {
        priorCalibratedCount = calCountQ.value(0).toInt();
    }
    const bool hasTimedMeasurement = (trackedSecs >= 60 || sourceMode == "manual" || sourceMode == "waste_pct");
    if (priorCalibratedCount >= 3 && hasTimedMeasurement && estimatedMinutes > 0) {
        const double ratio = static_cast<double>(rewardMinutes) / std::max(1, estimatedMinutes);
        if (ratio >= 0.80 && ratio <= 1.20) {
            xpGained = static_cast<int>(std::round(xpGained * 1.05));
            appliedMods["calibration_bonus_pct"] = 5;
            bonusTag += tr(" • Calibrated +5%");
        }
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

    QString newRank = effectiveRankForLevel(currentLvl);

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

    // Award XP to linked skills using MASTERY-scaled skillXpPerLevel and update last_activity
    const int fullSkillXp = xpGained + partialXpAwarded;
    QSqlQuery sq(db);
    sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
    sq.addBindValue(taskId);
    if (sq.exec()) {
        while (sq.next()) {
            const int skillId = sq.value(0).toInt();
            QSqlQuery suq(db);
            suq.prepare("UPDATE skills SET xp = xp + ?, level = 1 + ((xp + ?) / ?), last_activity = ? WHERE id = ?");
            suq.addBindValue(fullSkillXp);
            suq.addBindValue(fullSkillXp);
            suq.addBindValue(mods.skillXpPerLevel);
            suq.addBindValue(nowSecs);
            suq.addBindValue(skillId);
            suq.exec();

            // Check if any skill perks unlocked on this skill level-up
            QSqlQuery pkq(db);
            pkq.prepare("SELECT sp.id, sp.reward, s.name, sp.at_level FROM skill_perks sp "
                        "JOIN skills s ON s.id = sp.skill_id "
                        "WHERE sp.skill_id = ? AND sp.unlocked_at IS NULL AND s.level >= sp.at_level");
            pkq.addBindValue(skillId);
            if (pkq.exec()) {
                while (pkq.next()) {
                    const int perkId = pkq.value(0).toInt();
                    const QString perkReward = pkq.value(1).toString();
                    const QString sName = pkq.value(2).toString();
                    const int atLvl = pkq.value(3).toInt();
                    QSqlQuery upk(db);
                    upk.prepare("UPDATE skill_perks SET unlocked_at = CURRENT_TIMESTAMP WHERE id = ?");
                    upk.addBindValue(perkId);
                    upk.exec();
                    bonusTag += tr(" • Perk Unlocked (#%1 Lv.%2: %3)!").arg(sName).arg(atLvl).arg(perkReward);
                }
            }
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

                // Phase 3: Check if this completed arc is linked to an active Rank-Up Gate Trial
                int passedTrialId = -1;
                QString trialToRank;
                QSqlQuery trQ(db);
                trQ.prepare("SELECT id, to_rank FROM trials WHERE quest_id = ? AND status != 'passed' LIMIT 1");
                trQ.addBindValue(questId);
                if (trQ.exec() && trQ.next()) {
                    passedTrialId = trQ.value(0).toInt();
                    trialToRank = trQ.value(1).toString();
                    QSqlQuery passQ(db);
                    passQ.prepare("UPDATE trials SET status = 'passed', completed_at = CURRENT_TIMESTAMP WHERE id = ?");
                    passQ.addBindValue(passedTrialId);
                    passQ.exec();
                    unlockGateRewards(trialToRank);
                }

                if (arcReward > 0 || passedTrialId > 0) {
                    newXp += arcReward;
                    while (newXp >= xpNeeded) {
                        newXp -= xpNeeded;
                        currentLvl += 1;
                        leveledUp = true;
                        xpNeeded = calculateXpRequired(currentLvl);
                    }
                    newRank = effectiveRankForLevel(currentLvl);

                    QSqlQuery puq(db);
                    puq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
                    puq.addBindValue(newXp);
                    puq.addBindValue(currentLvl);
                    puq.addBindValue(newRank);
                    puq.exec();

                    QJsonObject arcModsObj;
                    arcModsObj["arc_complete"] = true;
                    if (passedTrialId > 0) {
                        arcModsObj["trial_passed_id"] = passedTrialId;
                        arcModsObj["trial_to_rank"] = trialToRank;
                    }

                    QSqlQuery qeq(db);
                    qeq.prepare("INSERT INTO xp_events (quest_id, event_type, xp_amount, attribute_gains, modifiers_json) "
                                "VALUES (?, 'quest_complete', ?, '{}', ?)");
                    qeq.addBindValue(questId);
                    qeq.addBindValue(arcReward);
                    qeq.addBindValue(QString::fromUtf8(QJsonDocument(arcModsObj).toJson(QJsonDocument::Compact)));
                    qeq.exec();
                }
                if (passedTrialId > 0) {
                    bonusTag += tr(" • RANK TRIAL PASSED (Rank %1 Unlocked, +%2 XP)!").arg(trialToRank).arg(arcReward);
                } else {
                    bonusTag += tr(" • Arc \"%1\" Complete (+%2 XP)!").arg(arcTitle).arg(arcReward);
                }
            }
        }
    }

    db.commit();
    refresh();

    // Record at most one quiet Itihasa chronicle line for today's most notable event
    bool rankedUp = false;
    {
        QVariantMap ctx;
        ctx["title"] = title;
        ctx["xp"] = xpGained;
        if (bonusTag.contains(QStringLiteral("RANK TRIAL PASSED"))) {
            rankedUp = true;
            ctx["force"] = true;
            recordChronicleEvent(QStringLiteral("dvara_opened"), ctx);
            QString pigmentId;
            if (m_rank == "D") pigmentId = QStringLiteral("kajal");
            else if (m_rank == "C") pigmentId = QStringLiteral("hari");
            else if (m_rank == "B") pigmentId = QStringLiteral("diya");
            emit gateCeremonyTriggered(m_rank, pigmentId);
        } else if (questId > 0 && bonusTag.contains(QStringLiteral("Arc \""))) {
            QSqlQuery aq(db);
            aq.prepare("SELECT title, (SELECT COUNT(*) FROM tasks WHERE quest_id = ? AND status = 'completed'), "
                       "(SELECT COALESCE(SUM(tracked_secs), 0) FROM tasks WHERE quest_id = ?) FROM quests WHERE id = ?");
            aq.addBindValue(questId);
            aq.addBindValue(questId);
            aq.addBindValue(questId);
            if (aq.exec() && aq.next()) {
                ctx["arc"] = aq.value(0).toString();
                ctx["arc_quests"] = aq.value(1).toInt();
                ctx["arc_hours"] = QString::number(std::max(1, (aq.value(2).toInt() + 1800) / 3600));
            }
            recordChronicleEvent(QStringLiteral("arc_closed"), ctx);
        } else if (m_comebackActive) {
            ctx["gap_days"] = 3;
            recordChronicleEvent(QStringLiteral("comeback"), ctx);
        } else if (m_rhythmDays >= 7) {
            recordChronicleEvent(QStringLiteral("laya_milestone"), ctx);
        } else {
            recordChronicleEvent(QStringLiteral("quest_completed"), ctx);
        }
    }

    if (trackedSecs > 0) {
        bonusTag += tr(" • %1m eff").arg(rewardMinutes);
    }

    emit questCompletedMoment(xpGained, rankedUp);
    if (m_completionSoundEnabled && qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        static QMediaPlayer *s_pluckPlayer = nullptr;
        static QAudioOutput *s_pluckOut = nullptr;
        if (!s_pluckPlayer) {
            s_pluckPlayer = new QMediaPlayer(QCoreApplication::instance());
            s_pluckOut = new QAudioOutput(QCoreApplication::instance());
            s_pluckOut->setVolume(0.35);
            s_pluckPlayer->setAudioOutput(s_pluckOut);
            s_pluckPlayer->setSource(QUrl(QStringLiteral("qrc:/audio/tanpura_pluck.wav")));
        }
        s_pluckPlayer->setPosition(0);
        s_pluckPlayer->play();
    }

    if (rankedUp) {
        sendDesktopNotification(
            tr("Rank Up! Rank %1").arg(newRank),
            tr("Reached Level %1 (Rank %2) • +%3 XP").arg(currentLvl).arg(newRank).arg(xpGained));
    } else if (leveledUp) {
        sendDesktopNotification(
            tr("Level Up! Level %1").arg(currentLvl),
            tr("Reached Level %1 (Rank %2) • +%3 XP").arg(currentLvl).arg(newRank).arg(xpGained),
            QStringLiteral("low"));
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
        recordChronicleEvent(QStringLiteral("khali_kept"), {});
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

    db.transaction();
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
    if (modsObj.value("weekly_review").toBool(false)) {
        const QString wk = modsObj.value("week").toString();
        if (!wk.isEmpty()) {
            QSqlQuery delRev(db);
            delRev.prepare("DELETE FROM reviews WHERE week = ?");
            delRev.addBindValue(wk);
            delRev.exec();
        }
    } else if (eventType == "quest_complete" && !questIdVar.isNull()) {
        QSqlQuery qq(db);
        qq.prepare("UPDATE quests SET status = 'active', completed_at = NULL WHERE id = ?");
        qq.addBindValue(questIdVar.toInt());
        qq.exec();
        if (modsObj.contains("trial_passed_id")) {
            QSqlQuery trRevert(db);
            trRevert.prepare("UPDATE trials SET status = 'active', completed_at = NULL WHERE id = ?");
            trRevert.addBindValue(modsObj.value("trial_passed_id").toInt());
            trRevert.exec();
            const QString revertedToRank = modsObj.value("trial_to_rank").toString();
            static const QMap<QString, QStringList> kGateUnlockKeys{
                {"D", {"drishti.2", "shakha.3", "pigment.kajal", "record.gate"}},
                {"C", {"dinacharya.3", "drishti.4", "samiksha.deep", "pigment.hari", "record.kala"}},
                {"B", {"counsel.weekly", "drishti.6", "shakha.8", "dinacharya.8", "pigment.diya", "record.adhyaya"}},
                {"A", {"teach.export", "surface.editor", "record.year"}},
                {"S", {"drishti.12", "mouna", "pustaka"}},
            };
            for (const QString &uk : kGateUnlockKeys.value(revertedToRank)) {
                QSqlQuery delUnlock(db);
                delUnlock.prepare("DELETE FROM unlocks WHERE key = ? AND source = 'gate'");
                delUnlock.addBindValue(uk);
                delUnlock.exec();
            }
            loadUnlocks();
        }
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
            dtq.prepare("SELECT date(completed_at, 'localtime'), COALESCE(quest_id, -1), COALESCE(partial_xp_awarded, 0) FROM tasks WHERE id = ?");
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

                QSqlQuery trRevert(db);
                trRevert.prepare("UPDATE trials SET status = 'active', completed_at = NULL WHERE quest_id = ? AND status = 'passed'");
                trRevert.addBindValue(taskQuestId);
                trRevert.exec();
            }

            const QJsonObject prevLastActObj = modsObj.value("prev_skill_last_activity").toObject();
            const int skillRevert = xpAmount + priorPartial;
            QSqlQuery sq(db);
            sq.prepare("SELECT skill_id FROM task_skills WHERE task_id = ?");
            sq.addBindValue(taskId);
            if (sq.exec()) {
                while (sq.next()) {
                    const int skillId = sq.value(0).toInt();
                    const QString sidKey = QString::number(skillId);
                    if (prevLastActObj.contains(sidKey)) {
                        const qint64 prevAct = prevLastActObj.value(sidKey).toVariant().toLongLong();
                        QSqlQuery suq(db);
                        suq.prepare("UPDATE skills SET xp = MAX(0, xp - ?), level = 1 + (MAX(0, xp - ?) / ?), last_activity = ? WHERE id = ?");
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(mods.skillXpPerLevel);
                        suq.addBindValue(prevAct > 0 ? QVariant(prevAct) : QVariant(QMetaType(QMetaType::LongLong)));
                        suq.addBindValue(skillId);
                        suq.exec();
                    } else {
                        QSqlQuery suq(db);
                        suq.prepare("UPDATE skills SET xp = MAX(0, xp - ?), level = 1 + (MAX(0, xp - ?) / ?) WHERE id = ?");
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(skillRevert);
                        suq.addBindValue(mods.skillXpPerLevel);
                        suq.addBindValue(skillId);
                        suq.exec();
                    }
                    // Revert any skill perks that are now above the skill's reverted level
                    QSqlQuery rpk(db);
                    rpk.prepare("UPDATE skill_perks SET unlocked_at = NULL WHERE skill_id = ? AND at_level > (SELECT level FROM skills WHERE id = ?)");
                    rpk.addBindValue(skillId);
                    rpk.addBindValue(skillId);
                    rpk.exec();
                }
            }
        }
    }

    const QString newRank = effectiveRankForLevel(currentLvl);
    QSqlQuery uq(db);
    uq.prepare("UPDATE player SET total_xp = ?, level = ?, rank = ?, updated_at = CURRENT_TIMESTAMP WHERE id = 1");
    uq.addBindValue(currentXp);
    uq.addBindValue(currentLvl);
    uq.addBindValue(newRank);
    uq.exec();

    QSqlQuery dq(db);
    dq.prepare("DELETE FROM xp_events WHERE id = ?");
    dq.addBindValue(eventId);
    dq.exec();

    // If no completed tasks remain on undoneTaskDate, remove that date's 'active' day_state entry
    QSqlQuery cq(db);
    cq.prepare("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND date(completed_at, 'localtime') = ?");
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

// ============================================================================
// Dhyana Audio Sanctum: Dual Cliamp + Blanket Integration
// ============================================================================

struct BlanketSoundDef {
    const char *id;
    const char *title;
    const char *category;
    const char *icon;
};

static const BlanketSoundDef kBlanketSoundDefs[] = {
    {"rain",         "Rain",         "Nature",    "rain"},
    {"storm",        "Storm",        "Nature",    "storm"},
    {"wind",         "Wind",         "Nature",    "wind"},
    {"waves",        "Waves",        "Nature",    "waves"},
    {"stream",       "Stream",       "Nature",    "stream"},
    {"birds",        "Birds",        "Nature",    "birds"},
    {"summer-night", "Summer Night", "Nature",    "summer-night"},
    {"train",        "Train",        "Travel",    "train"},
    {"boat",         "Boat",         "Travel",    "boat"},
    {"city",         "City",         "Travel",    "city"},
    {"coffee-shop",  "Coffee Shop",  "Interiors", "coffee-shop"},
    {"fireplace",    "Fireplace",    "Interiors", "fireplace"},
    {"pink-noise",   "Pink Noise",   "Noise",     "pink-noise"},
    {"white-noise",  "White Noise",  "Noise",     "white-noise"}
};

QString Backend::cliampConfigDir() const {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_CLIAMP_CONFIG_DIR"))
        return qEnvironmentVariable("LEVELUP_CLIAMP_CONFIG_DIR");
    return QDir::homePath() + QStringLiteral("/.config/cliamp");
}

QString Backend::cliampSocketPath() const {
    return QDir(cliampConfigDir()).filePath(QStringLiteral("cliamp.sock"));
}

void Backend::initAudioSanctum() {
    m_cliampInstalled = !QStandardPaths::findExecutable(QStringLiteral("cliamp")).isEmpty()
        || QFileInfo::exists(QStringLiteral("/usr/bin/cliamp"));
    m_blanketInstalled = !QStandardPaths::findExecutable(QStringLiteral("blanket")).isEmpty()
        || QFileInfo::exists(QStringLiteral("/usr/bin/blanket"))
        || QFileInfo::exists(QStringLiteral("/usr/share/blanket/blanket.gresource"));

    for (const auto &def : kBlanketSoundDefs) {
        const QString id = QString::fromLatin1(def.id);
        m_blanketVolumes.insert(id, 0);
        m_blanketPrevVolumes.insert(id, 50);
    }

    m_blanketPresets.clear();
    auto addPreset = [this](const QString &id, const QString &title, const QString &subtitle) {
        QVariantMap p;
        p["id"] = id;
        p["title"] = title;
        p["subtitle"] = subtitle;
        m_blanketPresets.append(p);
    };
    addPreset(QStringLiteral("rainy-study"),  tr("Rainy Study"),  tr("Rain 55% · Storm 25% · Fireplace 35%"));
    addPreset(QStringLiteral("coffee-rain"),  tr("Coffee & Rain"), tr("Coffee Shop 45% · Rain 40%"));
    addPreset(QStringLiteral("forest-stream"),tr("Forest Stream"), tr("Stream 55% · Birds 35% · Wind 25%"));
    addPreset(QStringLiteral("night-train"),  tr("Night Train"),   tr("Train 50% · Rain 35% · Summer Night 25%"));
    addPreset(QStringLiteral("deep-noise"),   tr("Deep Noise"),    tr("Pink Noise 45% · Waves 30%"));

    loadBlanketStateFromGSettings();
    rebuildBlanketSoundModels();

    m_cliampJobTimer.setInterval(80);
    connect(&m_cliampJobTimer, &QTimer::timeout, this, &Backend::pollCliampPendingJob);

    m_cliampProvider = QStringLiteral("local");
    reloadCliampPlaylistsAndTracks();

    pollCliampSocketState();
    if (m_cliampRunning) {
        m_cliampProvider = QStringLiteral("spotify");
        refreshCliampProviderPlaylists();
    }

    m_audioPollTimer.setInterval(1500);
    connect(&m_audioPollTimer, &QTimer::timeout, this, &Backend::pollCliampSocketState);
    if (qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        m_audioPollTimer.start();
    }
}

void Backend::setActiveAudioApp(const QString &app) {
    const QString clean = (app.trimmed().toLower() == "blanket") ? QStringLiteral("blanket") : QStringLiteral("cliamp");
    if (m_activeAudioApp == clean)
        return;
    m_activeAudioApp = clean;
    emit audioChanged();
}

void Backend::setSyncAudioWithDhyana(bool sync) {
    if (m_syncAudioWithDhyana == sync)
        return;
    m_syncAudioWithDhyana = sync;
    emit audioChanged();
    setStatusMessage(sync
        ? tr("Audio Sanctum linked to Dhyana focus timer")
        : tr("Audio Sanctum unlinked from Dhyana focus timer"));
}

QString Backend::audioSummaryLabel() const {
    QStringList parts;
    if (m_cliampRunning && (m_cliampState == "playing" || m_cliampState == "paused")) {
        const QString icon = (m_cliampState == "playing") ? QStringLiteral("♫ ") : QStringLiteral("⏸ ");
        const QString track = m_cliampTitle.isEmpty() ? tr("Cliamp") : m_cliampTitle;
        parts.append(icon + track);
    }
    const int activeBlanket = blanketActiveSoundCount();
    if (m_blanketPlaying && activeBlanket > 0) {
        parts.append(tr("🌧 %1 ambient").arg(activeBlanket));
    }
    return parts.join(QStringLiteral("  ·  "));
}

QString Backend::cliampFormattedProgress() const {
    return QString("%1 / %2")
        .arg(formatDurationClock(std::max(0, m_cliampPositionSecs)),
             formatDurationClock(std::max(0, m_cliampDurationSecs)));
}

int Backend::blanketActiveSoundCount() const {
    int count = 0;
    for (auto it = m_blanketVolumes.constBegin(); it != m_blanketVolumes.constEnd(); ++it) {
        if (it.value() > 0)
            count += 1;
    }
    return count;
}

void Backend::setCliampProvider(const QString &provider) {
    QString clean = provider.trimmed().toLower();
    if (clean != "spotify" && clean != "cliamp" && clean != "local")
        clean = QStringLiteral("spotify");
    if (m_cliampProvider == clean && !m_allCliampPlaylists.isEmpty())
        return;

    m_cliampProvider = clean;
    m_cliampPlaylistFilter.clear();
    m_cliampTrackFilter.clear();
    if (clean == "local") {
        m_cliampLoading = false;
        m_cliampLoadingStatus.clear();
        reloadCliampPlaylistsAndTracks();
        emit audioChanged();
        return;
    }

    if (m_cachedProviderPlaylists.contains(clean) && !m_cachedProviderPlaylists.value(clean).isEmpty()) {
        m_allCliampPlaylists = m_cachedProviderPlaylists.value(clean);
        applyCliampFilters();
        emit audioChanged();
        if (!m_allCliampPlaylists.isEmpty()) {
            const QVariantMap firstPl = m_allCliampPlaylists.first().toMap();
            selectCliampPlaylist(firstPl.value("id").toString(), firstPl.value("name").toString(), clean, false);
        }
        return;
    }

    refreshCliampProviderPlaylists();
}

void Backend::setCliampPlaylistFilter(const QString &filter) {
    if (m_cliampPlaylistFilter == filter)
        return;
    m_cliampPlaylistFilter = filter;
    applyCliampFilters();
    emit audioChanged();
}

void Backend::setCliampTrackFilter(const QString &filter) {
    if (m_cliampTrackFilter == filter)
        return;
    m_cliampTrackFilter = filter;
    applyCliampFilters();
    emit audioChanged();
}

void Backend::setSelectedCliampPlaylist(const QString &playlistName) {
    const QString clean = playlistName.trimmed();
    if (clean.isEmpty())
        return;
    // Look up matching playlist ID if present in m_allCliampPlaylists
    for (const QVariant &v : m_allCliampPlaylists) {
        const QVariantMap m = v.toMap();
        if (m.value("name").toString().compare(clean, Qt::CaseInsensitive) == 0
            || m.value("id").toString().compare(clean, Qt::CaseInsensitive) == 0) {
            selectCliampPlaylist(m.value("id").toString(), m.value("name").toString(), m.value("provider").toString(), false);
            return;
        }
    }
    m_selectedCliampPlaylist = clean;
    m_selectedCliampPlaylistId = clean;
    reloadCliampPlaylistsAndTracks();
    emit audioChanged();
}

static QVariantMap buildTrackItemMap(int rawIndex,
                                     const QString &title,
                                     const QString &artist,
                                     const QString &album,
                                     const QString &path,
                                     int durationSecs,
                                     const QString &activePath) {
    QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty()) {
        if (path.startsWith(QStringLiteral("spotify:track:"))) {
            cleanTitle = QString("Spotify Track (%1)").arg(path.mid(14, 8));
        } else {
            const QString base = QFileInfo(path).completeBaseName();
            cleanTitle = base.isEmpty() ? path : base;
        }
    }

    QString source = QStringLiteral("LOCAL");
    if (path.startsWith(QStringLiteral("spotify:"))) {
        source = QStringLiteral("SPOTIFY");
    } else if (path.startsWith(QStringLiteral("http://")) || path.startsWith(QStringLiteral("https://"))) {
        source = QStringLiteral("STREAM");
    } else if (path.startsWith(QStringLiteral("yt:")) || path.contains(QStringLiteral("youtube.com"))) {
        source = QStringLiteral("YOUTUBE");
    }

    QVariantMap item;
    item["rawIndex"] = rawIndex;
    item["index"] = rawIndex + 1;
    item["title"] = cleanTitle;
    item["artist"] = artist.trimmed().isEmpty() ? QStringLiteral("Unknown Artist") : artist.trimmed();
    item["album"] = album.trimmed();
    item["path"] = path;
    item["durationSecs"] = durationSecs;
    item["durationLabel"] = durationSecs > 0 ? Backend::formatDurationClock(durationSecs) : QStringLiteral("--:--");
    item["source"] = source;
    item["isPlaying"] = (!activePath.isEmpty() && path == activePath);
    return item;
}

static QVariantList parseCliampTomlEntries(const QString &filePath, const QString &activePath) {
    QVariantList out;
    QFile f(filePath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return out;

    const QString content = QString::fromUtf8(f.readAll());
    f.close();

    static const QRegularExpression kBlockSplit(QStringLiteral(R"(\[\[(?:entry|track)\]\])"));
    static const QRegularExpression kKvRegex(QStringLiteral(R"(^\s*([A-Za-z0-9_]+)\s*=\s*(.+?)\s*$)"));

    const QStringList blocks = content.split(kBlockSplit, Qt::SkipEmptyParts);
    int rawIdx = 0;
    for (const QString &block : blocks) {
        if (!block.contains('='))
            continue;
        QString path;
        QString title;
        QString artist;
        QString album;
        int durationSecs = 0;

        const QStringList lines = block.split('\n');
        for (const QString &line : lines) {
            const QRegularExpressionMatch m = kKvRegex.match(line);
            if (!m.hasMatch())
                continue;
            const QString key = m.captured(1).trimmed();
            QString val = m.captured(2).trimmed();
            if (val.startsWith('"') && val.endsWith('"') && val.size() >= 2) {
                val = val.mid(1, val.size() - 2);
                val.replace(QStringLiteral("\\\""), QStringLiteral("\""));
            }
            if (key == "path" || key == "url" || key == "uri") {
                path = val;
            } else if (key == "title" || key == "name") {
                title = val;
            } else if (key == "artist") {
                artist = val;
            } else if (key == "album") {
                album = val;
            } else if (key == "duration_secs" || key == "duration") {
                durationSecs = val.toInt();
            }
        }

        if (path.isEmpty() && title.isEmpty())
            continue;

        out.append(buildTrackItemMap(rawIdx, title, artist, album, path, durationSecs, activePath));
        rawIdx += 1;
    }
    return out;
}

void Backend::applyCliampFilters() {
    const QString plFilter = m_cliampPlaylistFilter.trimmed();
    QVariantList filteredPlaylists;
    for (const QVariant &v : m_allCliampPlaylists) {
        QVariantMap m = v.toMap();
        const QString id = m.value("id").toString();
        const QString name = m.value("name").toString();
        const QString section = m.value("section").toString();
        m["isSelected"] = (id.compare(m_selectedCliampPlaylistId, Qt::CaseInsensitive) == 0
                           || name.compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0);
        if (!plFilter.isEmpty()
            && !name.contains(plFilter, Qt::CaseInsensitive)
            && !section.contains(plFilter, Qt::CaseInsensitive)) {
            continue;
        }
        filteredPlaylists.append(m);
    }
    m_cliampPlaylists = filteredPlaylists;

    const QString trFilter = m_cliampTrackFilter.trimmed();
    QVariantList filteredTracks;
    for (const QVariant &v : m_allCliampTracks) {
        QVariantMap m = v.toMap();
        const QString path = m.value("path").toString();
        m["isPlaying"] = (!m_cliampPath.isEmpty() && path == m_cliampPath);
        if (!trFilter.isEmpty()) {
            const QString title = m.value("title").toString();
            const QString artist = m.value("artist").toString();
            const QString album = m.value("album").toString();
            if (!title.contains(trFilter, Qt::CaseInsensitive)
                && !artist.contains(trFilter, Qt::CaseInsensitive)
                && !album.contains(trFilter, Qt::CaseInsensitive)) {
                continue;
            }
        }
        filteredTracks.append(m);
    }
    m_cliampTracks = filteredTracks;
}

void Backend::reloadCliampPlaylistsAndTracks() {
    if (m_cliampProvider != "local" && !m_allCliampPlaylists.isEmpty()) {
        applyCliampFilters();
        return;
    }

    const QDir cfgDir(cliampConfigDir());
    const QString historyFile = cfgDir.filePath(QStringLiteral("history.toml"));
    const QVariantList recentTracks = parseCliampTomlEntries(historyFile, m_cliampPath);

    QVariantList playlists;
    auto appendPlaylist = [&](const QString &name, int count, const QString &section) {
        QVariantMap pl;
        pl["id"] = name;
        pl["name"] = name;
        pl["provider"] = QStringLiteral("local");
        pl["section"] = section;
        pl["trackCount"] = count;
        pl["isSelected"] = (name.compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0);
        playlists.append(pl);
    };

    appendPlaylist(QStringLiteral("Recently Played"), recentTracks.size(), QStringLiteral("History"));

    const QString favFile = cfgDir.filePath(QStringLiteral("playlists/Favorites.toml"));
    const QVariantList favTracks = parseCliampTomlEntries(favFile, m_cliampPath);
    appendPlaylist(QStringLiteral("Favorites"), favTracks.size(), QStringLiteral("Saved"));

    QDir plDir(cfgDir.filePath(QStringLiteral("playlists")));
    if (plDir.exists()) {
        const QFileInfoList files = plDir.entryInfoList(QStringList() << QStringLiteral("*.toml"), QDir::Files, QDir::Name);
        for (const QFileInfo &fi : files) {
            const QString base = fi.completeBaseName();
            if (base.compare(QStringLiteral("Favorites"), Qt::CaseInsensitive) == 0
                || base.compare(QStringLiteral("Recently Played"), Qt::CaseInsensitive) == 0) {
                continue;
            }
            const QVariantList customTracks = parseCliampTomlEntries(fi.absoluteFilePath(), m_cliampPath);
            appendPlaylist(base, customTracks.size(), QStringLiteral("Local TOML"));
        }
    }

    m_allCliampPlaylists = playlists;
    m_cachedProviderPlaylists[QStringLiteral("local")] = playlists;

    if (m_selectedCliampPlaylist.isEmpty() || m_cliampProvider == "local") {
        bool found = false;
        for (const QVariant &v : playlists) {
            if (v.toMap().value("name").toString().compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            m_selectedCliampPlaylist = QStringLiteral("Recently Played");
            m_selectedCliampPlaylistId = QStringLiteral("Recently Played");
        }
    }

    if (m_selectedCliampPlaylist.compare(QStringLiteral("Recently Played"), Qt::CaseInsensitive) == 0) {
        m_allCliampTracks = recentTracks;
    } else {
        const QString plPath = cfgDir.filePath(QString("playlists/%1.toml").arg(m_selectedCliampPlaylist));
        m_allCliampTracks = parseCliampTomlEntries(plPath, m_cliampPath);
    }
    applyCliampFilters();
}

QJsonObject Backend::sendCliampRpcRaw(const QJsonObject &requestObj, int timeoutMs) const {
    const QString sockPath = cliampSocketPath();
    if (!QFileInfo::exists(sockPath))
        return {};

    QLocalSocket sock;
    sock.connectToServer(sockPath);
    if (!sock.waitForConnected(150))
        return {};

    const QByteArray payload = QJsonDocument(requestObj).toJson(QJsonDocument::Compact) + '\n';
    sock.write(payload);
    sock.flush();

    QByteArray resp;
    while (!resp.contains('\n')) {
        if (!sock.waitForReadyRead(timeoutMs))
            break;
        resp.append(sock.readAll());
    }
    sock.disconnectFromServer();

    const int nl = resp.indexOf('\n');
    if (nl >= 0)
        resp = resp.left(nl);
    const QJsonDocument doc = QJsonDocument::fromJson(resp.trimmed());
    return doc.isObject() ? doc.object() : QJsonObject();
}

bool Backend::submitCliampAsyncJob(const QString &operation, const QVariantMap &params, const QString &jobType) {
    if (!QFileInfo::exists(cliampSocketPath())) {
        if (!startCliampDaemon(m_cliampProvider == "local" ? QStringLiteral("spotify") : m_cliampProvider))
            return false;
    }

    QJsonObject req;
    req[QStringLiteral("version")] = 2;
    req[QStringLiteral("id")] = QStringLiteral("cliamp");
    req[QStringLiteral("method")] = QStringLiteral("operation.submit");
    req[QStringLiteral("operation")] = operation;
    req[QStringLiteral("params")] = QJsonObject::fromVariantMap(params);

    const QJsonObject resp = sendCliampRpcRaw(req, 400);
    if (resp.isEmpty())
        return false;

    const QJsonObject jobObj = resp.value(QStringLiteral("job")).toObject();
    if (jobObj.isEmpty())
        return resp.value(QStringLiteral("ok")).toBool(false);

    QString state = jobObj.value(QStringLiteral("state")).toString();
    if (state.isEmpty())
        state = jobObj.value(QStringLiteral("status")).toString();
    m_pendingCliampJobType = jobType;
    if (state == "succeeded" || state == "failed" || state == "cancelled") {
        m_pendingCliampJobId.clear();
        m_cliampJobTimer.stop();
        handleCliampJobResult(jobObj);
        return (state == "succeeded");
    }

    m_pendingCliampJobId = jobObj.value(QStringLiteral("id")).toString();
    m_cliampJobTimer.start();
    return true;
}

void Backend::pollCliampPendingJob() {
    if (m_pendingCliampJobId.isEmpty()) {
        m_cliampJobTimer.stop();
        return;
    }

    QJsonObject req;
    req[QStringLiteral("version")] = 2;
    req[QStringLiteral("id")] = QStringLiteral("cliamp");
    req[QStringLiteral("method")] = QStringLiteral("job.get");
    req[QStringLiteral("job_id")] = m_pendingCliampJobId;

    const QJsonObject resp = sendCliampRpcRaw(req, 350);
    if (resp.isEmpty())
        return;

    const QJsonObject jobObj = resp.value(QStringLiteral("job")).toObject();
    QString state = jobObj.value(QStringLiteral("state")).toString();
    if (state.isEmpty())
        state = jobObj.value(QStringLiteral("status")).toString();
    if (state == "queued" || state == "running" || state == "pending")
        return;

    m_pendingCliampJobId.clear();
    m_cliampJobTimer.stop();
    handleCliampJobResult(jobObj);
}

void Backend::handleCliampJobResult(const QJsonObject &jobObj) {
    QString state = jobObj.value(QStringLiteral("state")).toString();
    if (state.isEmpty())
        state = jobObj.value(QStringLiteral("status")).toString();
    const QJsonObject res = jobObj.value(QStringLiteral("result")).toObject();
    const QString jobType = m_pendingCliampJobType;

    if (state != "succeeded" || !res.value(QStringLiteral("ok")).toBool(true)) {
        m_cliampLoading = false;
        const QString errMsg = jobObj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
        m_cliampLoadingStatus = errMsg.isEmpty() ? tr("Provider request failed") : errMsg;
        emit audioChanged();
        return;
    }

    if (jobType == "playlists") {
        const QJsonArray arr = res.value(QStringLiteral("playlists")).toArray();
        QVariantList list;
        for (const QJsonValue &val : arr) {
            const QJsonObject po = val.toObject();
            const QString id = po.value(QStringLiteral("id")).toString();
            const QString name = po.value(QStringLiteral("name")).toString(id);
            const QString prov = po.value(QStringLiteral("provider")).toString(m_pendingJobProvider);
            const QString section = po.value(QStringLiteral("section")).toString();
            const int count = po.value(QStringLiteral("track_count")).toInt(0);
            if (id.isEmpty())
                continue;
            QVariantMap item;
            item["id"] = id;
            item["name"] = name;
            item["provider"] = prov;
            item["section"] = section;
            item["trackCount"] = count;
            item["isSelected"] = false;
            list.append(item);
        }

        // Also include local playlists (Recently Played, Favorites, custom TOML) when in Spotify view
        if (m_pendingJobProvider == "spotify") {
            const QVariantList localPlaylists = m_cachedProviderPlaylists.value(QStringLiteral("local"));
            for (const QVariant &lv : localPlaylists) {
                list.append(lv);
            }
        }

        m_allCliampPlaylists = list;
        m_cachedProviderPlaylists[m_pendingJobProvider] = list;
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("%1 playlists loaded").arg(list.size());
        applyCliampFilters();
        emit audioChanged();

        bool currentExists = false;
        for (const QVariant &v : list) {
            const QVariantMap m = v.toMap();
            if (m.value("id").toString().compare(m_selectedCliampPlaylistId, Qt::CaseInsensitive) == 0
                || m.value("name").toString().compare(m_selectedCliampPlaylist, Qt::CaseInsensitive) == 0) {
                currentExists = true;
                break;
            }
        }
        if ((!currentExists || m_allCliampTracks.isEmpty()) && !list.isEmpty()) {
            const QVariantMap firstPl = list.first().toMap();
            selectCliampPlaylist(firstPl.value("id").toString(),
                                 firstPl.value("name").toString(),
                                 firstPl.value("provider").toString(),
                                 false);
        }
        return;
    }

    if (jobType == "tracks") {
        const int total = res.value(QStringLiteral("total")).toInt(0);
        const QJsonArray arr = res.value(QStringLiteral("tracks")).toArray();

        if (m_pendingTracksOffset == 0) {
            m_allCliampTracks.clear();
        }

        const int idxOffset = m_pendingTracksOffset;
        for (int i = 0; i < arr.size(); ++i) {
            const QJsonObject to = arr.at(i).toObject();
            const QString path = to.value(QStringLiteral("path")).toString();
            const QString title = to.value(QStringLiteral("title")).toString();
            const QString artist = to.value(QStringLiteral("artist")).toString();
            const QString album = to.value(QStringLiteral("album")).toString();
            const int dur = static_cast<int>(std::round(to.value(QStringLiteral("duration_secs")).toDouble(0.0)));
            const bool unplayableSpotify = path.startsWith(QStringLiteral("spotify:"))
                && ((to.contains(QStringLiteral("playable")) && !to.value(QStringLiteral("playable")).toBool(true))
                    || (title.trimmed().isEmpty() && artist.trimmed().isEmpty() && dur <= 0));
            if (unplayableSpotify)
                continue;
            m_allCliampTracks.append(buildTrackItemMap(idxOffset + i, title, artist, album, path, dur, m_cliampPath));
        }

        applyCliampFilters();

        // Automatically paginate next 200-song batch until all 600 / 1,000+ songs are loaded!
        const int nextOffset = m_pendingTracksOffset + arr.size();
        if (!arr.isEmpty() && nextOffset < total) {
            m_pendingTracksOffset = nextOffset;
            m_cliampLoading = true;
            m_cliampLoadingStatus = tr("Loading songs (%1 / %2)...")
                .arg(m_allCliampTracks.size())
                .arg(total);
            emit audioChanged();

            QVariantMap nextParams;
            nextParams[QStringLiteral("provider")] = m_pendingJobProvider;
            nextParams[QStringLiteral("playlist")] = m_pendingJobPlaylistId;
            nextParams[QStringLiteral("offset")] = m_pendingTracksOffset;
            nextParams[QStringLiteral("limit")] = 200;
            submitCliampAsyncJob(QStringLiteral("provider.tracks"), nextParams, QStringLiteral("tracks"));
            return;
        }

        const QString cacheKey = m_pendingJobProvider + QStringLiteral(":") + m_pendingJobPlaylistId;
        m_cachedPlaylistTracks[cacheKey] = m_allCliampTracks;
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("%1 songs loaded").arg(m_allCliampTracks.size());
        emit audioChanged();
        return;
    }

    if (jobType == "provider_load") {
        const QString cacheKey = m_pendingJobProvider + QStringLiteral(":") + m_pendingJobPlaylistId;
        m_loadedCliampPlaylistKey = cacheKey;
        const QJsonArray arr = res.value(QStringLiteral("tracks")).toArray();
        if (!arr.isEmpty() && m_selectedCliampPlaylistId == m_pendingJobPlaylistId) {
            QVariantList fullTracks;
            fullTracks.reserve(arr.size());
            for (int i = 0; i < arr.size(); ++i) {
                const QJsonObject to = arr.at(i).toObject();
                const QString path = to.value(QStringLiteral("path")).toString();
                const QString title = to.value(QStringLiteral("title")).toString();
                const QString artist = to.value(QStringLiteral("artist")).toString();
                const int dur = static_cast<int>(std::round(to.value(QStringLiteral("duration_secs")).toDouble(0.0)));
                const bool unplayableSpotify = path.startsWith(QStringLiteral("spotify:"))
                    && ((to.contains(QStringLiteral("playable")) && !to.value(QStringLiteral("playable")).toBool(true))
                        || (title.trimmed().isEmpty() && artist.trimmed().isEmpty() && dur <= 0));
                if (unplayableSpotify)
                    continue;
                fullTracks.append(buildTrackItemMap(
                    i,
                    title,
                    artist,
                    to.value(QStringLiteral("album")).toString(),
                    path,
                    dur,
                    m_cliampPath));
            }
            m_allCliampTracks = fullTracks;
            m_cachedPlaylistTracks[cacheKey] = fullTracks;
            applyCliampFilters();
        }
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("Playing \"%1\" (%2 songs)")
            .arg(m_pendingJobPlaylistName)
            .arg(m_allCliampTracks.size());
        pollCliampSocketState();
        emit audioChanged();
    }
}

bool Backend::refreshCliampProviderPlaylists() {
    if (m_cliampProvider == "local") {
        reloadCliampPlaylistsAndTracks();
        emit audioChanged();
        return true;
    }

    m_pendingJobProvider = m_cliampProvider;
    m_cliampLoading = true;
    m_cliampLoadingStatus = tr("Loading %1 playlists...").arg(m_cliampProvider.toUpper());
    emit audioChanged();

    QVariantMap params;
    params[QStringLiteral("provider")] = m_cliampProvider;
    params[QStringLiteral("offset")] = 0;
    params[QStringLiteral("limit")] = 500;
    return submitCliampAsyncJob(QStringLiteral("provider.playlists"), params, QStringLiteral("playlists"));
}

bool Backend::selectCliampPlaylist(const QString &playlistId,
                                   const QString &playlistName,
                                   const QString &provider,
                                   bool forceReload) {
    const QString cleanId = playlistId.trimmed();
    if (cleanId.isEmpty())
        return false;

    const QString cleanProv = provider.trimmed().isEmpty() ? m_cliampProvider : provider.trimmed().toLower();
    const QString cleanName = playlistName.trimmed().isEmpty() ? cleanId : playlistName.trimmed();

    m_selectedCliampPlaylistId = cleanId;
    m_selectedCliampPlaylist = cleanName;
    m_cliampTrackFilter.clear();

    if (cleanProv == "local") {
        m_cliampLoading = false;
        const QDir cfgDir(cliampConfigDir());
        if (cleanName.compare(QStringLiteral("Recently Played"), Qt::CaseInsensitive) == 0) {
            m_allCliampTracks = parseCliampTomlEntries(cfgDir.filePath(QStringLiteral("history.toml")), m_cliampPath);
        } else {
            m_allCliampTracks = parseCliampTomlEntries(cfgDir.filePath(QString("playlists/%1.toml").arg(cleanName)), m_cliampPath);
        }
        if (m_cliampProvider == "local") {
            reloadCliampPlaylistsAndTracks();
        } else {
            applyCliampFilters();
        }
        m_cliampLoadingStatus = tr("%1 songs loaded").arg(m_allCliampTracks.size());
        emit audioChanged();
        return true;
    }

    m_cliampProvider = cleanProv;
    if (m_cachedProviderPlaylists.contains(cleanProv) && !m_cachedProviderPlaylists.value(cleanProv).isEmpty()) {
        m_allCliampPlaylists = m_cachedProviderPlaylists.value(cleanProv);
    }

    const QString cacheKey = cleanProv + QStringLiteral(":") + cleanId;
    if (!forceReload && m_cachedPlaylistTracks.contains(cacheKey) && !m_cachedPlaylistTracks.value(cacheKey).isEmpty()) {
        m_allCliampTracks = m_cachedPlaylistTracks.value(cacheKey);
        m_cliampLoading = false;
        m_cliampLoadingStatus = tr("%1 songs loaded").arg(m_allCliampTracks.size());
        applyCliampFilters();
        emit audioChanged();
        return true;
    }

    m_pendingJobProvider = cleanProv;
    m_pendingJobPlaylistId = cleanId;
    m_pendingJobPlaylistName = cleanName;
    m_pendingTracksOffset = 0;
    m_allCliampTracks.clear();
    applyCliampFilters();

    m_cliampLoading = true;
    m_cliampLoadingStatus = tr("Loading songs from \"%1\"...").arg(cleanName);
    emit audioChanged();

    QVariantMap params;
    params[QStringLiteral("provider")] = cleanProv;
    params[QStringLiteral("playlist")] = cleanId;
    params[QStringLiteral("offset")] = 0;
    params[QStringLiteral("limit")] = 200;
    return submitCliampAsyncJob(QStringLiteral("provider.tracks"), params, QStringLiteral("tracks"));
}

bool Backend::cliampPlayPlaylistTrack(int rawIndex,
                                      const QString &pathOrUri,
                                      const QString &titleHint,
                                      const QString &artistHint) {
    const int safeIdx = std::max(0, rawIndex);
    bool selectedIsLocal = (m_cliampProvider == "local");
    for (const QVariant &v : m_allCliampPlaylists) {
        const QVariantMap m = v.toMap();
        if (m.value("id").toString() == m_selectedCliampPlaylistId
            || m.value("name").toString() == m_selectedCliampPlaylist) {
            if (m.value("provider").toString() == "local")
                selectedIsLocal = true;
            break;
        }
    }
    if (selectedIsLocal) {
        return cliampPlayTrack(pathOrUri, titleHint, artistHint);
    }

    const QString cacheKey = m_cliampProvider + QStringLiteral(":") + m_selectedCliampPlaylistId;
    if (!titleHint.trimmed().isEmpty())
        m_cliampTitle = titleHint.trimmed();
    if (!artistHint.trimmed().isEmpty())
        m_cliampArtist = artistHint.trimmed();
    if (!pathOrUri.trimmed().isEmpty())
        m_cliampPath = pathOrUri.trimmed();
    applyCliampFilters();
    emit audioChanged();

    // If this provider playlist is already loaded in cliamp's live queue, jump directly via queue.play
    const bool liveQueueMatchesSelected =
        (m_loadedCliampPlaylistKey == cacheKey)
        && (m_cliampTrackTotal > safeIdx)
        && (m_cliampPlaylist.isEmpty() || m_cliampPlaylist == m_selectedCliampPlaylist)
        && (m_allCliampTracks.isEmpty() || m_cliampTrackTotal == m_allCliampTracks.size());
    if (liveQueueMatchesSelected) {
        QVariantMap qParams;
        qParams[QStringLiteral("index")] = safeIdx;
        const bool ok = sendCliampOperation(QStringLiteral("queue.play"), qParams);
        if (ok) {
            setStatusMessage(tr("Playing #%1: %2").arg(safeIdx + 1).arg(m_cliampTitle));
            return true;
        }
    }

    // Otherwise load the full provider playlist starting right at safeIdx!
    m_pendingJobProvider = m_cliampProvider;
    m_pendingJobPlaylistId = m_selectedCliampPlaylistId;
    m_pendingJobPlaylistName = m_selectedCliampPlaylist;
    m_cliampLoading = true;
    m_cliampLoadingStatus = tr("Loading & playing #%1 in \"%2\"...").arg(safeIdx + 1).arg(m_selectedCliampPlaylist);
    emit audioChanged();

    QVariantMap params;
    params[QStringLiteral("provider")] = m_cliampProvider;
    params[QStringLiteral("playlist")] = m_selectedCliampPlaylistId;
    params[QStringLiteral("index")] = safeIdx;
    return submitCliampAsyncJob(QStringLiteral("provider.load"), params, QStringLiteral("provider_load"));
}

void Backend::pollCliampSocketState() {
    const QJsonObject req{
        {QStringLiteral("version"), 2},
        {QStringLiteral("id"), QStringLiteral("cliamp")},
        {QStringLiteral("method"), QStringLiteral("state.get")}
    };
    const QJsonObject root = sendCliampRpcRaw(req, 200);
    if (root.isEmpty()) {
        const bool changed = m_cliampRunning || m_cliampState != "offline";
        m_cliampRunning = false;
        m_cliampState = QStringLiteral("offline");
        if (changed) {
            emit audioChanged();
        }
        return;
    }

    const QJsonObject snap = root.contains(QStringLiteral("snapshot"))
        ? root.value(QStringLiteral("snapshot")).toObject()
        : root;

    const QString prevPath = m_cliampPath;
    m_cliampRunning = true;
    m_cliampState = snap.value(QStringLiteral("state")).toString(QStringLiteral("stopped"));
    m_cliampPlaylist = snap.value(QStringLiteral("playlist")).toString();
    m_cliampTrackIndex = snap.value(QStringLiteral("index")).toInt(0);
    m_cliampTrackTotal = snap.value(QStringLiteral("total")).toInt(0);
    m_cliampPositionSecs = static_cast<int>(std::round(snap.value(QStringLiteral("position")).toDouble(0.0)));
    m_cliampVolumeDb = static_cast<int>(std::round(snap.value(QStringLiteral("volume")).toDouble(0.0)));
    m_cliampShuffle = snap.value(QStringLiteral("shuffle")).toBool(false);
    m_cliampRepeat = snap.value(QStringLiteral("repeat")).toString(QStringLiteral("Off"));

    const QJsonObject trackObj = snap.value(QStringLiteral("track")).toObject();
    if (!trackObj.isEmpty()) {
        m_cliampPath = trackObj.value(QStringLiteral("path")).toString();
        m_cliampTitle = trackObj.value(QStringLiteral("title")).toString(m_cliampPath);
        m_cliampArtist = trackObj.value(QStringLiteral("artist")).toString();
        m_cliampAlbum = trackObj.value(QStringLiteral("album")).toString();
        m_cliampDurationSecs = static_cast<int>(std::round(trackObj.value(QStringLiteral("duration_secs")).toDouble(0.0)));
    } else if (m_cliampState == "stopped" && m_cliampTrackTotal == 0) {
        m_cliampPath.clear();
        m_cliampTitle.clear();
        m_cliampArtist.clear();
        m_cliampAlbum.clear();
        m_cliampDurationSecs = 0;
    }

    if (prevPath != m_cliampPath) {
        applyCliampFilters();
    }
    emit audioChanged();
}

bool Backend::sendCliampOperation(const QString &operation, const QVariantMap &params) {
    const QString sockPath = cliampSocketPath();
    if (!QFileInfo::exists(sockPath)) {
        if (!startCliampDaemon()) {
            setErrorMessage(tr("Cliamp daemon is not running"));
            return false;
        }
    }

    QJsonObject msg;
    msg[QStringLiteral("version")] = 2;
    msg[QStringLiteral("id")] = QStringLiteral("cliamp");
    msg[QStringLiteral("method")] = QStringLiteral("operation.submit");
    msg[QStringLiteral("operation")] = operation;
    msg[QStringLiteral("params")] = QJsonObject::fromVariantMap(params);

    const QJsonObject resp = sendCliampRpcRaw(msg, 300);
    const bool ok = resp.isEmpty() ? false : resp.value(QStringLiteral("ok")).toBool(true);
    pollCliampSocketState();
    return ok;
}

bool Backend::startCliampDaemon(const QString &provider) {
    const QString sockPath = cliampSocketPath();
    if (QFileInfo::exists(sockPath)) {
        QLocalSocket probe;
        probe.connectToServer(sockPath);
        if (probe.waitForConnected(150)) {
            probe.disconnectFromServer();
            pollCliampSocketState();
            if (m_cliampProvider != "local" && m_allCliampPlaylists.isEmpty()) {
                refreshCliampProviderPlaylists();
            }
            setStatusMessage(tr("Connected to running cliamp daemon"));
            return true;
        }
        QFile::remove(sockPath);
    }

    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        setErrorMessage(tr("Cliamp socket not listening in test mode"));
        return false;
    }

    QStringList args;
    const QString cleanProv = provider.trimmed().toLower();
    if (!cleanProv.isEmpty()) {
        args << QStringLiteral("--provider") << cleanProv;
    }
    args << QStringLiteral("--daemon");

    const bool started = QProcess::startDetached(QStringLiteral("cliamp"), args);
    if (!started) {
        setErrorMessage(tr("Failed to launch cliamp --daemon"));
        return false;
    }

    // Wait up to 800ms for cliamp.sock to appear
    for (int i = 0; i < 16; ++i) {
        if (QFileInfo::exists(sockPath)) {
            QLocalSocket probe;
            probe.connectToServer(sockPath);
            if (probe.waitForConnected(100)) {
                probe.disconnectFromServer();
                break;
            }
        }
        QThread::msleep(50);
    }

    pollCliampSocketState();
    if (m_cliampRunning) {
        if (!cleanProv.isEmpty() && (cleanProv == "spotify" || cleanProv == "cliamp")) {
            m_cliampProvider = cleanProv;
        }
        refreshCliampProviderPlaylists();
    }
    setStatusMessage(tr("Cliamp daemon started (%1)").arg(cleanProv.isEmpty() ? QStringLiteral("spotify") : cleanProv));
    return m_cliampRunning;
}

bool Backend::stopCliampDaemon() {
    if (m_cliampRunning) {
        sendCliampOperation(QStringLiteral("stop"));
    }
    const QString pidFile = QDir(cliampConfigDir()).filePath(QStringLiteral("cliamp.sock.pid"));
    if (QFileInfo::exists(pidFile)) {
        QFile pf(pidFile);
        if (pf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const qint64 pid = QString::fromUtf8(pf.readAll()).trimmed().toLongLong();
            pf.close();
            if (pid > 0 && qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
                QProcess::execute(QStringLiteral("kill"), {QString::number(pid)});
            }
        }
    }
    QFile::remove(cliampSocketPath());
    m_cliampRunning = false;
    m_cliampState = QStringLiteral("offline");
    emit audioChanged();
    setStatusMessage(tr("Cliamp daemon stopped"));
    return true;
}

bool Backend::cliampTogglePlay() {
    if (!m_cliampRunning && !startCliampDaemon())
        return false;
    if (m_cliampTrackTotal == 0 && !m_selectedCliampPlaylistId.isEmpty()) {
        return cliampLoadPlaylist(m_selectedCliampPlaylist);
    }
    const bool ok = sendCliampOperation(QStringLiteral("toggle"));
    if (ok) {
        setStatusMessage(m_cliampState == "playing"
            ? tr("Cliamp playing: %1").arg(m_cliampTitle.isEmpty() ? tr("Track") : m_cliampTitle)
            : tr("Cliamp paused"));
    }
    return ok;
}

bool Backend::cliampNext() {
    const bool ok = sendCliampOperation(QStringLiteral("next"));
    if (ok)
        setStatusMessage(tr("Cliamp → Next track (%1)").arg(m_cliampTitle));
    return ok;
}

bool Backend::cliampPrev() {
    const bool ok = sendCliampOperation(QStringLiteral("prev"));
    if (ok)
        setStatusMessage(tr("Cliamp → Previous track (%1)").arg(m_cliampTitle));
    return ok;
}

bool Backend::cliampStop() {
    const bool ok = sendCliampOperation(QStringLiteral("stop"));
    if (ok)
        setStatusMessage(tr("Cliamp playback stopped"));
    return ok;
}

bool Backend::cliampSetVolume(int db) {
    const int clamped = std::clamp(db, -30, 6);
    QVariantMap params;
    params[QStringLiteral("value")] = clamped;
    const bool ok = sendCliampOperation(QStringLiteral("volume"), params);
    if (ok) {
        m_cliampVolumeDb = clamped;
        emit audioChanged();
        setStatusMessage(tr("Cliamp volume: %1%2 dB").arg(clamped > 0 ? "+" : "").arg(clamped));
    }
    return ok;
}

bool Backend::cliampSeekRelative(int deltaSecs) {
    if (deltaSecs == 0)
        return true;
    if (!m_cliampRunning && !startCliampDaemon())
        return false;

    const int basePos = m_cliampPositionSecs;
    QVariantMap params;
    params[QStringLiteral("value")] = deltaSecs;
    const bool ok = sendCliampOperation(QStringLiteral("seek"), params);
    if (ok) {
        int nextPos = std::max(0, basePos + deltaSecs);
        if (m_cliampDurationSecs > 0)
            nextPos = std::min(m_cliampDurationSecs, nextPos);
        m_cliampPositionSecs = nextPos;
        emit audioChanged();
        setStatusMessage(tr("Seek %1%2s (%3)").arg(deltaSecs > 0 ? "+" : "").arg(deltaSecs).arg(formatDurationClock(nextPos)));
    }
    return ok;
}

bool Backend::cliampSeekAbsolute(int targetSecs) {
    if (!m_cliampRunning && !startCliampDaemon())
        return false;

    int clamped = std::max(0, targetSecs);
    if (m_cliampDurationSecs > 0)
        clamped = std::min(m_cliampDurationSecs, clamped);

    QVariantMap params;
    params[QStringLiteral("value")] = clamped;
    const bool ok = sendCliampOperation(QStringLiteral("seek.absolute"), params);
    if (ok) {
        m_cliampPositionSecs = clamped;
        emit audioChanged();
        setStatusMessage(tr("Seek to %1").arg(formatDurationClock(clamped)));
    }
    return ok;
}

bool Backend::cliampToggleShuffle() {
    QVariantMap params;
    params[QStringLiteral("name")] = QStringLiteral("toggle");
    const bool ok = sendCliampOperation(QStringLiteral("shuffle"), params);
    if (ok) {
        setStatusMessage(tr("Cliamp shuffle: %1").arg(m_cliampShuffle ? tr("ON") : tr("OFF")));
    }
    return ok;
}

bool Backend::cliampCycleRepeat() {
    QString nextMode = QStringLiteral("all");
    if (m_cliampRepeat.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0) {
        nextMode = QStringLiteral("one");
    } else if (m_cliampRepeat.compare(QStringLiteral("One"), Qt::CaseInsensitive) == 0) {
        nextMode = QStringLiteral("off");
    }
    QVariantMap params;
    params[QStringLiteral("name")] = nextMode;
    const bool ok = sendCliampOperation(QStringLiteral("repeat"), params);
    if (ok) {
        setStatusMessage(tr("Cliamp repeat: %1").arg(nextMode.toUpper()));
    }
    return ok;
}

bool Backend::cliampLoadPlaylist(const QString &playlistName) {
    const QString clean = playlistName.trimmed().isEmpty() ? m_selectedCliampPlaylist : playlistName.trimmed();
    if (clean.isEmpty())
        return false;

    // Check if clean matches a non-local provider playlist in m_allCliampPlaylists
    if (m_cliampProvider != "local") {
        QString targetId;
        QString targetName;
        QString targetProv;
        for (const QVariant &v : m_allCliampPlaylists) {
            const QVariantMap m = v.toMap();
            if (m.value("name").toString().compare(clean, Qt::CaseInsensitive) == 0
                || m.value("id").toString().compare(clean, Qt::CaseInsensitive) == 0) {
                targetId = m.value("id").toString();
                targetName = m.value("name").toString();
                targetProv = m.value("provider").toString();
                break;
            }
        }
        if (!targetId.isEmpty() && !targetProv.isEmpty() && targetProv != "local") {
            m_selectedCliampPlaylistId = targetId;
            m_selectedCliampPlaylist = targetName;
            m_pendingJobProvider = targetProv;
            m_pendingJobPlaylistId = targetId;
            m_pendingJobPlaylistName = targetName;
            m_cliampLoading = true;
            m_cliampLoadingStatus = tr("Loading playlist \"%1\"...").arg(targetName);
            emit audioChanged();

            QVariantMap p;
            p[QStringLiteral("provider")] = targetProv;
            p[QStringLiteral("playlist")] = targetId;
            p[QStringLiteral("index")] = 0;
            return submitCliampAsyncJob(QStringLiteral("provider.load"), p, QStringLiteral("provider_load"));
        }
    }

    m_selectedCliampPlaylist = clean;
    m_selectedCliampPlaylistId = clean;
    reloadCliampPlaylistsAndTracks();

    QVariantMap params;
    params[QStringLiteral("playlist")] = clean;
    const bool ok = sendCliampOperation(QStringLiteral("load"), params);
    if (ok) {
        m_loadedCliampPlaylistKey = QStringLiteral("local:") + clean;
        sendCliampOperation(QStringLiteral("play"));
        setStatusMessage(tr("Cliamp loaded playlist \"%1\"").arg(clean));
    }
    return ok;
}

bool Backend::cliampPlayTrack(const QString &pathOrUri, const QString &titleHint, const QString &artistHint) {
    const QString clean = pathOrUri.trimmed();
    if (clean.isEmpty())
        return false;

    QVariantMap params;
    params[QStringLiteral("path")] = clean;
    const bool ok = sendCliampOperation(QStringLiteral("queue"), params);
    if (ok) {
        m_loadedCliampPlaylistKey.clear();
        sendCliampOperation(QStringLiteral("play"));
        if (!titleHint.trimmed().isEmpty())
            m_cliampTitle = titleHint.trimmed();
        if (!artistHint.trimmed().isEmpty())
            m_cliampArtist = artistHint.trimmed();
        m_cliampPath = clean;
        applyCliampFilters();
        emit audioChanged();
        setStatusMessage(tr("Cliamp queued & playing: %1").arg(m_cliampTitle.isEmpty() ? clean : m_cliampTitle));
    }
    return ok;
}

void Backend::refreshAudioState() {
    pollCliampSocketState();
    if (m_cliampProvider == "local") {
        reloadCliampPlaylistsAndTracks();
    } else if (m_allCliampPlaylists.isEmpty()) {
        refreshCliampProviderPlaylists();
    } else {
        applyCliampFilters();
    }
    rebuildBlanketSoundModels();
    emit audioChanged();
}

// ============================================================================
// Blanket Ambient Soundscape Engine (14 Channels + Presets + GSettings Sync)
// ============================================================================

void Backend::rebuildBlanketSoundModels() {
    QVariantList activeList;
    QVariantList inactiveList;
    for (const auto &def : kBlanketSoundDefs) {
        const QString id = QString::fromLatin1(def.id);
        const int vol = std::clamp(m_blanketVolumes.value(id, 0), 0, 100);
        QVariantMap item;
        item["id"] = id;
        item["title"] = QString::fromUtf8(def.title);
        item["category"] = QString::fromUtf8(def.category);
        item["icon"] = QString::fromUtf8(def.icon);
        item["volume"] = vol;
        item["active"] = (vol > 0);
        if (vol > 0) {
            activeList.append(item);
        } else {
            inactiveList.append(item);
        }
    }
    activeList.append(inactiveList);
    m_blanketSounds = activeList;
}

QString Backend::ensureBlanketSoundExtracted(const QString &soundId) const {
    const QString gresPath = QStringLiteral("/usr/share/blanket/blanket.gresource");
    if (!QFileInfo::exists(gresPath))
        return {};

    const QString cacheDir = QDir::homePath() + QStringLiteral("/.cache/levelup/blanket-sounds");
    QDir().mkpath(cacheDir);
    const QString outFile = QDir(cacheDir).filePath(soundId + QStringLiteral(".ogg"));
    if (QFileInfo::exists(outFile) && QFileInfo(outFile).size() > 1024)
        return outFile;

    QProcess proc;
    proc.setStandardOutputFile(outFile);
    proc.start(QStringLiteral("gresource"),
               {QStringLiteral("extract"),
                gresPath,
                QString("/com/rafaelmardojai/Blanket/sounds/%1.ogg").arg(soundId)});
    if (!proc.waitForFinished(3000) || proc.exitCode() != 0) {
        QFile::remove(outFile);
        return {};
    }
    return outFile;
}

void Backend::syncBlanketAudioEngine() {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE"))
        return;

    const double masterScale = std::clamp(m_blanketMasterVolume, 0, 100) / 100.0;
    for (const auto &def : kBlanketSoundDefs) {
        const QString id = QString::fromLatin1(def.id);
        const int volPct = std::clamp(m_blanketVolumes.value(id, 0), 0, 100);
        const bool shouldPlay = m_blanketPlaying && (volPct > 0) && (masterScale > 0.0);

        auto *player = qobject_cast<QMediaPlayer *>(m_blanketPlayers.value(id, nullptr));
        auto *audioOut = qobject_cast<QAudioOutput *>(m_blanketAudioOutputs.value(id, nullptr));

        if (!shouldPlay) {
            if (player && player->playbackState() == QMediaPlayer::PlayingState) {
                player->pause();
            }
            continue;
        }

        if (!player) {
            const QString oggPath = ensureBlanketSoundExtracted(id);
            if (oggPath.isEmpty())
                continue;
            audioOut = new QAudioOutput(this);
            player = new QMediaPlayer(this);
            player->setAudioOutput(audioOut);
            player->setSource(QUrl::fromLocalFile(oggPath));
            player->setLoops(QMediaPlayer::Infinite);
            m_blanketAudioOutputs.insert(id, audioOut);
            m_blanketPlayers.insert(id, player);
        }

        if (audioOut) {
            audioOut->setVolume(static_cast<float>((volPct / 100.0) * masterScale));
        }
        if (player && player->playbackState() != QMediaPlayer::PlayingState) {
            player->play();
        }
    }
}

void Backend::loadBlanketStateFromGSettings() {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE"))
        return;

    QProcess proc;
    proc.start(QStringLiteral("dconf"), {QStringLiteral("read"), QStringLiteral("/com/rafaelmardojai/Blanket/default/volumes")});
    if (proc.waitForFinished(400) && proc.exitCode() == 0) {
        const QString raw = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        static const QRegularExpression kPairRx(QStringLiteral(R"('([a-z0-9\-]+)'\s*:\s*([0-9]*\.?[0-9]+))"));
        auto it = kPairRx.globalMatch(raw);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QString sid = m.captured(1);
            const double val = m.captured(2).toDouble();
            const int pct = std::clamp(static_cast<int>(std::round(val <= 1.0 ? val * 100.0 : val)), 0, 100);
            if (m_blanketVolumes.contains(sid)) {
                m_blanketVolumes[sid] = pct;
                if (pct > 0)
                    m_blanketPrevVolumes[sid] = pct;
            }
        }
    }
}

void Backend::saveBlanketStateToGSettings() {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE"))
        return;

    QStringList entries;
    for (auto it = m_blanketVolumes.constBegin(); it != m_blanketVolumes.constEnd(); ++it) {
        if (it.value() > 0) {
            entries.append(QString("'%1': %2").arg(it.key(), QString::number(it.value() / 100.0, 'f', 2)));
        }
    }
    const QString dictVariant = entries.isEmpty()
        ? QStringLiteral("@a{sd} {}")
        : QString("{%1}").arg(entries.join(QStringLiteral(", ")));

    QProcess::startDetached(QStringLiteral("dconf"),
                            {QStringLiteral("write"),
                             QStringLiteral("/com/rafaelmardojai/Blanket/default/volumes"),
                             dictVariant});
    QProcess::startDetached(QStringLiteral("dconf"),
                            {QStringLiteral("write"),
                             QStringLiteral("/com/rafaelmardojai/Blanket/volume"),
                             QString::number(m_blanketMasterVolume / 100.0, 'f', 2)});
}

bool Backend::blanketTogglePlay() {
    m_blanketPlaying = !m_blanketPlaying;
    if (m_blanketPlaying && blanketActiveSoundCount() == 0) {
        // Default to gentle Rain + Coffee Shop if user presses Play with 0 active sounds
        m_blanketVolumes[QStringLiteral("rain")] = 50;
        m_blanketVolumes[QStringLiteral("coffee-shop")] = 35;
        m_blanketActivePreset = QStringLiteral("coffee-rain");
    }
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(m_blanketPlaying
        ? tr("Blanket ambient playing (%1 active sounds)").arg(blanketActiveSoundCount())
        : tr("Blanket ambient paused"));
    return true;
}

bool Backend::blanketSetMasterVolume(int volumePct) {
    m_blanketMasterVolume = std::clamp(volumePct, 0, 100);
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(tr("Blanket master volume: %1%").arg(m_blanketMasterVolume));
    return true;
}

bool Backend::blanketSetSoundVolume(const QString &soundId, int volumePct) {
    const QString clean = soundId.trimmed().toLower();
    if (!m_blanketVolumes.contains(clean))
        return false;

    const int clamped = std::clamp(volumePct, 0, 100);
    m_blanketVolumes[clean] = clamped;
    if (clamped > 0) {
        m_blanketPrevVolumes[clean] = clamped;
        if (!m_blanketPlaying)
            m_blanketPlaying = true;
    } else if (blanketActiveSoundCount() == 0) {
        m_blanketPlaying = false;
    }

    m_blanketActivePreset = QStringLiteral("custom");
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    return true;
}

bool Backend::blanketToggleSound(const QString &soundId) {
    const QString clean = soundId.trimmed().toLower();
    if (!m_blanketVolumes.contains(clean))
        return false;

    const int current = m_blanketVolumes.value(clean, 0);
    if (current > 0) {
        m_blanketPrevVolumes[clean] = current;
        return blanketSetSoundVolume(clean, 0);
    }
    const int restore = std::clamp(m_blanketPrevVolumes.value(clean, 50), 15, 100);
    return blanketSetSoundVolume(clean, restore);
}

bool Backend::blanketApplyPreset(const QString &presetId) {
    const QString clean = presetId.trimmed().toLower();
    for (auto it = m_blanketVolumes.begin(); it != m_blanketVolumes.end(); ++it) {
        it.value() = 0;
    }

    if (clean == "rainy-study") {
        m_blanketVolumes[QStringLiteral("rain")] = 55;
        m_blanketVolumes[QStringLiteral("storm")] = 25;
        m_blanketVolumes[QStringLiteral("fireplace")] = 35;
    } else if (clean == "coffee-rain") {
        m_blanketVolumes[QStringLiteral("coffee-shop")] = 45;
        m_blanketVolumes[QStringLiteral("rain")] = 40;
    } else if (clean == "forest-stream") {
        m_blanketVolumes[QStringLiteral("stream")] = 55;
        m_blanketVolumes[QStringLiteral("birds")] = 35;
        m_blanketVolumes[QStringLiteral("wind")] = 25;
    } else if (clean == "night-train") {
        m_blanketVolumes[QStringLiteral("train")] = 50;
        m_blanketVolumes[QStringLiteral("rain")] = 35;
        m_blanketVolumes[QStringLiteral("summer-night")] = 25;
    } else if (clean == "deep-noise") {
        m_blanketVolumes[QStringLiteral("pink-noise")] = 45;
        m_blanketVolumes[QStringLiteral("waves")] = 30;
    } else {
        return false;
    }

    m_blanketActivePreset = clean;
    m_blanketPlaying = true;
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(tr("Blanket preset active: %1").arg(clean));
    return true;
}

bool Backend::blanketResetAll() {
    for (auto it = m_blanketVolumes.begin(); it != m_blanketVolumes.end(); ++it) {
        it.value() = 0;
    }
    m_blanketPlaying = false;
    m_blanketActivePreset = QStringLiteral("custom");
    rebuildBlanketSoundModels();
    syncBlanketAudioEngine();
    saveBlanketStateToGSettings();
    emit audioChanged();
    setStatusMessage(tr("Blanket ambient sounds reset"));
    return true;
}

bool Backend::launchBlanketApp() {
    saveBlanketStateToGSettings();
    if (!qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")) {
        setStatusMessage(tr("Synced preset volumes to Blanket app"));
        return true;
    }
    // Pause internal mixer so external Blanket app doesn't double-play audio
    if (m_blanketPlaying) {
        m_blanketPlaying = false;
        syncBlanketAudioEngine();
        emit audioChanged();
    }
    const bool ok = QProcess::startDetached(QStringLiteral("blanket"), {});
    if (ok) {
        setStatusMessage(tr("Launched standalone Blanket app with synced mix"));
    } else {
        setErrorMessage(tr("Could not launch /usr/bin/blanket"));
    }
    return ok;
}

void Backend::setThemePreset(const QString &preset) {
    const QString normalized = preset.trimmed().toLower();
    static const QStringList valid{"omarchy", "nila", "diya", "kajal", "hari"};
    if (!valid.contains(normalized) || m_themePreset == normalized)
        return;
    m_themePreset = normalized;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('theme_preset', :val);");
        q.bindValue(":val", m_themePreset);
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setAccentFollowsOmarchy(bool follow) {
    if (m_accentFollowsOmarchy == follow)
        return;
    m_accentFollowsOmarchy = follow;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('accent_follows_omarchy', :val);");
        q.bindValue(":val", m_accentFollowsOmarchy ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setLoreLevel(const QString &level) {
    const QString normalized = level.trimmed().toLower();
    if ((normalized != "full" && normalized != "light") || m_loreLevel == normalized)
        return;
    m_loreLevel = normalized;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('lore_level', :val);");
        q.bindValue(":val", m_loreLevel);
        q.exec();
    }
    emit themeSettingsChanged();
}

QVariantMap Backend::loreData() const {
    static QVariantMap cached = []() {
        QFile f(QStringLiteral(":/lore/default.json"));
        if (!f.open(QIODevice::ReadOnly))
            return QVariantMap{};
        return QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    }();
    return cached;
}

bool Backend::walkthroughCompleted() const {
    if (!qEnvironmentVariableIsEmpty("LEVELUP_SKIP_WALKTHROUGH"))
        return true;
    return m_walkthroughCompleted;
}

void Backend::setWalkthroughCompleted(bool completed) {
    if (m_walkthroughCompleted == completed)
        return;
    m_walkthroughCompleted = completed;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('walkthrough_completed', :val);");
        q.bindValue(":val", m_walkthroughCompleted ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::loadChronicleEntries() {
    m_chronicleEntries.clear();
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    QSqlQuery q(db);
    if (q.exec("SELECT id, event_type, template_id, line, parva, COALESCE(adhyaya_title, ''), "
               "COALESCE(guna, ''), created_date FROM chronicle_entries ORDER BY id DESC LIMIT 120")) {
        while (q.next()) {
            QVariantMap row;
            row["id"] = q.value(0).toInt();
            row["eventType"] = q.value(1).toString();
            row["templateId"] = q.value(2).toString();
            row["line"] = q.value(3).toString();
            row["parva"] = q.value(4).toString();
            row["adhyayaTitle"] = q.value(5).toString();
            row["guna"] = q.value(6).toString();
            row["createdDate"] = q.value(7).toString();
            m_chronicleEntries.append(row);
        }
    }
}

bool Backend::recordChronicleEvent(const QString &eventType, const QVariantMap &context) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    const QDate today = QDate::currentDate();
    const QString todayIso = context.value("dateOverride").toString().isEmpty()
        ? today.toString(Qt::ISODate)
        : context.value("dateOverride").toString();

    // Quiet cadence: at most one entry per day unless explicitly forced (e.g. Dvara gate or Sandbox activation)
    const bool forceChronicle = context.value("force", false).toBool();
    if (!forceChronicle) {
        QSqlQuery dayQ(db);
        dayQ.prepare("SELECT 1 FROM chronicle_entries WHERE created_date = ? LIMIT 1");
        dayQ.addBindValue(todayIso);
        if (dayQ.exec() && dayQ.next())
            return false;
    }

    // Cooldown: never repeat a template within 14 days
    const QString cutoffIso = QDate::fromString(todayIso, Qt::ISODate).addDays(-14).toString(Qt::ISODate);
    QSet<QString> recentTemplates;
    QSqlQuery coolQ(db);
    coolQ.prepare("SELECT template_id FROM chronicle_entries WHERE created_date >= ?");
    coolQ.addBindValue(cutoffIso);
    if (coolQ.exec()) {
        while (coolQ.next())
            recentTemplates.insert(coolQ.value(0).toString());
    }

    static const QJsonArray templates = []() {
        QFile f(QStringLiteral(":/lore/chronicle_templates.json"));
        if (!f.open(QIODevice::ReadOnly))
            return QJsonArray{};
        return QJsonDocument::fromJson(f.readAll()).array();
    }();

    QList<QJsonObject> gunaMatches;
    QList<QJsonObject> anyMatches;
    for (const QJsonValue &val : templates) {
        const QJsonObject obj = val.toObject();
        if (obj.value("event").toString() != eventType)
            continue;
        const QString tid = obj.value("id").toString();
        if (recentTemplates.contains(tid))
            continue;
        const QString tg = obj.value("guna").toString("any");
        if (tg == m_gunaState)
            gunaMatches.append(obj);
        else if (tg == "any")
            anyMatches.append(obj);
    }

    const QList<QJsonObject> &pool = !gunaMatches.isEmpty() ? gunaMatches : anyMatches;
    if (pool.isEmpty())
        return false;

    const int pickIdx = (m_chronicleEntries.size() + today.dayOfYear()) % pool.size();
    const QJsonObject chosen = pool.at(pickIdx);
    const QString templateId = chosen.value("id").toString();
    QString line = chosen.value("text").toString();

    static const QMap<QString, QString> rankNames{
        {"E", "Jijnasu"}, {"D", "Shishya"}, {"C", "Sadhaka"},
        {"B", "Nipuna"},  {"A", "Acharya"}, {"S", "Siddha"}
    };
    const QString parvaName = rankNames.value(m_rank, m_rank);

    line.replace("{title}", context.value("title", "practice").toString());
    line.replace("{xp}", QString::number(context.value("xp", 0).toInt()));
    line.replace("{skill}", context.value("skill", "craft").toString());
    line.replace("{skill_level}", QString::number(context.value("skill_level", 1).toInt()));
    line.replace("{skill_ghatis}", QString::number(context.value("skill_ghatis", 1).toInt()));
    line.replace("{arc}", context.value("arc", "chapter").toString());
    line.replace("{arc_quests}", QString::number(context.value("arc_quests", 1).toInt()));
    line.replace("{arc_hours}", context.value("arc_hours", "1").toString());
    line.replace("{rank}", m_rank);
    line.replace("{parva}", parvaName);
    line.replace("{gap_days}", QString::number(context.value("gap_days", 2).toInt()));
    line.replace("{rhythm}", QString::number(m_rhythmDays));
    line.replace("{minutes}", QString::number(context.value("minutes", 24).toInt()));
    line.replace("{ghatis}", QString::number(context.value("ghatis", 1).toInt()));

    QSqlQuery ins(db);
    ins.prepare("INSERT INTO chronicle_entries (event_type, template_id, line, parva, adhyaya_title, guna, created_date) "
                "VALUES (?, ?, ?, ?, ?, ?, ?)");
    ins.addBindValue(eventType);
    ins.addBindValue(templateId);
    ins.addBindValue(line);
    ins.addBindValue(QString("Rank %1 · %2").arg(m_rank, parvaName));
    ins.addBindValue(context.value("arc").toString());
    ins.addBindValue(m_gunaState);
    ins.addBindValue(todayIso);
    if (!ins.exec())
        return false;

    loadChronicleEntries();
    emit stateChanged();
    return true;
}

void Backend::setReduceMotion(bool reduce) {
    if (m_reduceMotion == reduce)
        return;
    m_reduceMotion = reduce;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('reduce_motion', :val);");
        q.bindValue(":val", m_reduceMotion ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setCompletionSoundEnabled(bool enabled) {
    if (m_completionSoundEnabled == enabled)
        return;
    m_completionSoundEnabled = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('completion_sound', :val);");
        q.bindValue(":val", m_completionSoundEnabled ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::setNotificationsEnabled(bool enabled) {
    if (m_notificationsEnabled == enabled)
        return;
    m_notificationsEnabled = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('notifications_enabled', :val);");
        q.bindValue(":val", m_notificationsEnabled ? "1" : "0");
        q.exec();
    }
    emit themeSettingsChanged();
}

void Backend::openFullApp() {
    const QString exe = QCoreApplication::applicationFilePath();
    if (!exe.isEmpty())
        QProcess::startDetached(exe, {});
}

void Backend::sendDesktopNotification(const QString &title, const QString &body, const QString &urgency) const {
    if (!m_notificationsEnabled)
        return;
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen")
        || !qEnvironmentVariableIsEmpty("LEVELUP_AUDIO_TEST_MODE")
        || QCoreApplication::applicationName() == QLatin1String("levelup_tests")) {
        return;
    }
#ifdef Q_OS_LINUX
    const QString notifySend = QStandardPaths::findExecutable(QStringLiteral("notify-send"));
    if (!notifySend.isEmpty()) {
        QStringList args{
            QStringLiteral("-a"), QStringLiteral("LevelUp"),
            QStringLiteral("-i"), QStringLiteral("levelup"),
            QStringLiteral("-u"), urgency,
            title,
            body
        };
        QProcess::startDetached(notifySend, args);
    }
#else
    Q_UNUSED(title);
    Q_UNUSED(body);
    Q_UNUSED(urgency);
#endif
}

bool Backend::deleteSkill(int skillId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || skillId <= 0)
        return false;

    QSqlQuery nameQ(db);
    nameQ.prepare("SELECT name FROM skills WHERE id = ?");
    nameQ.addBindValue(skillId);
    if (!nameQ.exec() || !nameQ.next())
        return false;
    const QString skillName = nameQ.value(0).toString();

    db.transaction();
    QSqlQuery q1(db);
    q1.prepare("DELETE FROM task_skills WHERE skill_id = ?");
    q1.addBindValue(skillId);
    q1.exec();

    QSqlQuery q2(db);
    q2.prepare("DELETE FROM skill_perks WHERE skill_id = ?");
    q2.addBindValue(skillId);
    q2.exec();

    QSqlQuery q3(db);
    q3.prepare("DELETE FROM skills WHERE id = ?");
    q3.addBindValue(skillId);
    const bool ok = q3.exec() && q3.numRowsAffected() > 0;
    db.commit();

    if (ok) {
        refresh();
        setStatusMessage(tr("Deleted skill #%1").arg(skillName));
    }
    return ok;
}

bool Backend::assignSession(int sessionId, int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || sessionId <= 0 || taskId <= 0)
        return false;

    QSqlQuery sq(db);
    sq.prepare("SELECT COALESCE(task_id, -1), started_at, COALESCE(ended_at, 0) FROM dhyana_sessions WHERE id = ? AND ended_at IS NOT NULL");
    sq.addBindValue(sessionId);
    if (!sq.exec() || !sq.next())
        return false;

    const int oldTaskId = sq.value(0).toInt();
    const qint64 startedAt = sq.value(1).toLongLong();
    const qint64 endedAt = sq.value(2).toLongLong();
    if (oldTaskId == taskId)
        return false;

    QSqlQuery tq(db);
    tq.prepare("SELECT title FROM tasks WHERE id = ?");
    tq.addBindValue(taskId);
    if (!tq.exec() || !tq.next())
        return false;
    const QString targetTitle = tq.value(0).toString();

    const int activeSecs = computeSessionElapsedSecs(sessionId, startedAt, endedAt);
    db.transaction();
    QSqlQuery uq(db);
    uq.prepare("UPDATE dhyana_sessions SET task_id = ? WHERE id = ?");
    uq.addBindValue(taskId);
    uq.addBindValue(sessionId);
    uq.exec();

    if (oldTaskId > 0) {
        QSqlQuery subQ(db);
        subQ.prepare("UPDATE tasks SET tracked_secs = MAX(0, COALESCE(tracked_secs, 0) - ?) WHERE id = ?");
        subQ.addBindValue(activeSecs);
        subQ.addBindValue(oldTaskId);
        subQ.exec();
    }

    QSqlQuery addQ(db);
    addQ.prepare("UPDATE tasks SET tracked_secs = COALESCE(tracked_secs, 0) + ? WHERE id = ?");
    addQ.addBindValue(activeSecs);
    addQ.addBindValue(taskId);
    addQ.exec();
    db.commit();

    refresh();
    setStatusMessage(tr("Assigned %1 Dhyana session to \"%2\"").arg(formatDurationClock(activeSecs), targetTitle));
    return true;
}

bool Backend::logPastSession(int minutes, int taskId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || minutes <= 0)
        return false;

    const int secs = minutes * 60;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 startedAt = now - secs;

    QString loggedTitle = tr("Unassigned Dhyana");
    if (taskId > 0) {
        QSqlQuery tq(db);
        tq.prepare("SELECT title FROM tasks WHERE id = ?");
        tq.addBindValue(taskId);
        if (!tq.exec() || !tq.next())
            return false;
        loggedTitle = tq.value(0).toString();
    }

    db.transaction();
    QSqlQuery iq(db);
    iq.prepare("INSERT INTO dhyana_sessions (task_id, mode, target_secs, origin, started_at, ended_at, is_log) "
               "VALUES (?, 'timed', ?, ?, ?, ?, 1)");
    iq.addBindValue(taskId > 0 ? QVariant(taskId) : QVariant(QMetaType(QMetaType::Int)));
    iq.addBindValue(secs);
    iq.addBindValue(taskId > 0 ? QStringLiteral("quest") : QStringLiteral("screen"));
    iq.addBindValue(startedAt);
    iq.addBindValue(now);
    if (!iq.exec()) {
        db.rollback();
        return false;
    }

    if (taskId > 0) {
        QSqlQuery uq(db);
        uq.prepare("UPDATE tasks SET tracked_secs = COALESCE(tracked_secs, 0) + ? WHERE id = ?");
        uq.addBindValue(secs);
        uq.addBindValue(taskId);
        uq.exec();
    }
    db.commit();

    refresh();
    if (minutes >= 24) {
        QVariantMap ctx;
        ctx["title"] = loggedTitle;
        ctx["minutes"] = minutes;
        ctx["ghatis"] = std::max(1, minutes / 24);
        recordChronicleEvent(QStringLiteral("dhyana_ghati"), ctx);
    }
    setStatusMessage(tr("Logged %1 on \"%2\"").arg(formatDurationClock(secs), loggedTitle));
    return true;
}

void Backend::rebuildGateProgress() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    struct DayAccum {
        int live = 0;
        int log = 0;
    };
    QMap<QString, DayAccum> byDay;
    QSqlQuery sq(db);
    if (sq.exec("SELECT id, date(started_at, 'unixepoch', 'localtime'), started_at, ended_at, COALESCE(is_log, 0) "
                "FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
        while (sq.next()) {
            const int sid = sq.value(0).toInt();
            const QString day = sq.value(1).toString();
            const qint64 startedAt = sq.value(2).toLongLong();
            const qint64 endedAt = sq.value(3).toLongLong();
            const bool isLog = sq.value(4).toInt() != 0;
            const int elapsed = computeSessionElapsedSecs(sid, startedAt, endedAt);
            if (elapsed <= 0 || day.isEmpty())
                continue;
            if (isLog)
                byDay[day].log += elapsed;
            else
                byDay[day].live += elapsed;
        }
    }

    static constexpr int kMaxGateSecsPerDay = 3 * 3600; // 3 hours/day cap
    int totalLive = 0;
    int totalLog = 0;

    db.transaction();
    QSqlQuery delQ(db);
    delQ.exec("DELETE FROM gate_progress");

    QSqlQuery insQ(db);
    insQ.prepare("INSERT INTO gate_progress (day, live_secs, log_secs) VALUES (?, ?, ?)");
    for (auto it = byDay.cbegin(); it != byDay.cend(); ++it) {
        const int dayLiveCapped = std::min(it.value().live, kMaxGateSecsPerDay);
        const int roomLeft = std::max(0, kMaxGateSecsPerDay - dayLiveCapped);
        const int dayLogCapped = std::min(it.value().log, roomLeft);
        insQ.addBindValue(it.key());
        insQ.addBindValue(dayLiveCapped);
        insQ.addBindValue(dayLogCapped);
        insQ.exec();
        totalLive += dayLiveCapped;
        totalLog += dayLogCapped;
    }
    db.commit();

    m_gateLiveSecs = totalLive;
    m_gateLogSecs = totalLog;
}

int Backend::countedGateSecsForRequired(int requiredSecs) const {
    const int maxLogSecs = requiredSecs / 4; // offline Log time counts for at most 25% of required hours
    return m_gateLiveSecs + std::min(m_gateLogSecs, maxLogSecs);
}

void Backend::loadUnlocks() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    QStringList keys;
    QSqlQuery uq(db);
    if (uq.exec("SELECT key FROM unlocks ORDER BY key ASC")) {
        while (uq.next()) {
            keys.append(uq.value(0).toString());
        }
    }
    m_unlockedKeys = keys;
}

bool Backend::hasUnlock(const QString &key) const {
    if (key.isEmpty() || key == QLatin1String("pigment.nila") || key == QLatin1String("pigment.omarchy"))
        return true;
    if (m_unlockedKeys.contains(key))
        return true;
    if (m_sandboxMode && !key.startsWith(QLatin1String("record.")) && key != QLatin1String("pustaka"))
        return true;
    return false;
}

void Backend::unlockGateRewards(const QString &toRank) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    static const QMap<QString, QStringList> kGateUnlocks{
        {"D", {"drishti.2", "shakha.3", "pigment.kajal", "record.gate"}},
        {"C", {"dinacharya.3", "drishti.4", "samiksha.deep", "pigment.hari", "record.kala"}},
        {"B", {"counsel.weekly", "drishti.6", "shakha.8", "dinacharya.8", "pigment.diya", "record.adhyaya"}},
        {"A", {"teach.export", "surface.editor", "record.year"}},
        {"S", {"drishti.12", "mouna", "pustaka"}},
    };
    const QStringList keys = kGateUnlocks.value(toRank);
    if (keys.isEmpty())
        return;

    QSqlQuery iq(db);
    iq.prepare("INSERT OR IGNORE INTO unlocks (key, source) VALUES (?, 'gate')");
    for (const QString &k : keys) {
        iq.addBindValue(k);
        iq.exec();
    }
    loadUnlocks();
}

void Backend::setSandboxMode(bool enabled) {
    if (m_sandboxMode == enabled)
        return;
    m_sandboxMode = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('sandbox_mode', :val);");
        q.bindValue(":val", m_sandboxMode ? QStringLiteral("1") : QStringLiteral("0"));
        q.exec();
    }
    if (m_sandboxMode) {
        recordChronicleEvent(QStringLiteral("sandbox_enabled"), {{"force", true}});
    }
    emit stateChanged();
}

// ==================== Stage 2: Drishti, Shakha, Dinacharya ====================

int Backend::drishtiSlotLimit() const {
    if (hasUnlock(QStringLiteral("drishti.12"))) return 12;
    if (hasUnlock(QStringLiteral("drishti.6"))) return 6;
    if (hasUnlock(QStringLiteral("drishti.4"))) return 4;
    if (hasUnlock(QStringLiteral("drishti.2"))) return 2;
    return 0;
}

int Backend::shakhaSlotLimit() const {
    if (hasUnlock(QStringLiteral("shakha.8"))) return 8;
    if (hasUnlock(QStringLiteral("shakha.3"))) return 3;
    return 0;
}

int Backend::dinacharyaSlotLimit() const {
    if (hasUnlock(QStringLiteral("dinacharya.8"))) return 8;
    if (hasUnlock(QStringLiteral("dinacharya.3"))) return 3;
    return 0;
}

void Backend::setActiveViewQuery(const QString &query) {
    const QString trimmed = query.trimmed();
    if (m_activeViewQuery == trimmed)
        return;
    m_activeViewQuery = trimmed;
    if (m_activeViewQuery.isEmpty())
        m_activeViewName.clear();
    emit stateChanged();
}

void Backend::setActiveViewName(const QString &name) {
    const QString trimmed = name.trimmed();
    if (m_activeViewName == trimmed)
        return;
    m_activeViewName = trimmed;
    emit stateChanged();
}

bool Backend::addView(const QString &name, const QString &query) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    const QString cleanName = name.trimmed();
    const QString cleanQuery = query.trimmed();
    if (!db.isOpen() || cleanName.isEmpty() || cleanQuery.isEmpty())
        return false;

    const int limit = drishtiSlotLimit();
    if (m_views.size() >= limit) {
        setErrorMessage(limit == 0
            ? tr("Drishti unlocks at Rank D (or open gates in Sandbox)")
            : tr("Drishti slot limit reached (%1/%2)").arg(m_views.size()).arg(limit));
        return false;
    }

    QSqlQuery q(db);
    q.prepare("INSERT INTO views (name, query) VALUES (?, ?)");
    q.addBindValue(cleanName);
    q.addBindValue(cleanQuery);
    if (!q.exec()) {
        setErrorMessage(tr("Could not save Drishti: %1").arg(q.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(tr("Saved Drishti \"%1\"").arg(cleanName));
    return true;
}

bool Backend::deleteView(int viewId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || viewId <= 0)
        return false;

    QString removedQuery;
    for (const QVariant &v : m_views) {
        const QVariantMap vm = v.toMap();
        if (vm.value("id").toInt() == viewId) {
            removedQuery = vm.value("query").toString();
            break;
        }
    }

    QSqlQuery q(db);
    q.prepare("DELETE FROM views WHERE id = ?");
    q.addBindValue(viewId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    if (!removedQuery.isEmpty() && m_activeViewQuery == removedQuery) {
        m_activeViewQuery.clear();
        m_activeViewName.clear();
    }
    refresh();
    return true;
}

void Backend::applyView(int viewId) {
    for (const QVariant &v : m_views) {
        const QVariantMap vm = v.toMap();
        if (vm.value("id").toInt() == viewId) {
            m_activeViewName = vm.value("name").toString();
            m_activeViewQuery = vm.value("query").toString();
            emit stateChanged();
            setStatusMessage(tr("Drishti: %1").arg(m_activeViewName));
            return;
        }
    }
}

void Backend::clearActiveView() {
    if (m_activeViewQuery.isEmpty() && m_activeViewName.isEmpty())
        return;
    m_activeViewQuery.clear();
    m_activeViewName.clear();
    emit stateChanged();
}

bool Backend::taskMatchesViewQuery(const QVariantMap &task, const QString &query) const {
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty())
        return true;

    const QString titleLower = task.value("title").toString().toLower();
    const QString catLower = task.value("categoryName").toString().toLower();
    const QString shakhaLower = task.value("shakhaName").toString().toLower();
    const QString diffLower = task.value("difficulty").toString().toLower();
    const QString skillsLower = task.value("skills").toString().toLower();
    const QString arcLower = task.value("questTitle").toString().toLower();
    const QString deadlineIso = task.value("deadline").toString().left(10);
    const QDate today = QDate::currentDate();

    const QStringList tokens = trimmed.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    for (const QString &tok : tokens) {
        const QString t = tok.toLower();
        if (t.startsWith('@') && t.size() > 1) {
            const QString tag = t.mid(1);
            QString mappedCat;
            if (tag == "academics" || tag == "academic" || tag == "hetu") mappedCat = QStringLiteral("academics");
            else if (tag == "work" || tag == "shilpa") mappedCat = QStringLiteral("work");
            else if (tag == "health" || tag == "chikitsa") mappedCat = QStringLiteral("health");
            else if (tag == "personal" || tag == "vyavahara") mappedCat = QStringLiteral("personal");
            else if (tag == "self-growth" || tag == "selfgrowth" || tag == "growth" || tag == "adhyatma") mappedCat = QStringLiteral("self-growth");

            if (!mappedCat.isEmpty()) {
                if (catLower != mappedCat) return false;
            } else {
                if (shakhaLower != tag && catLower != tag) return false;
            }
        } else if (t.startsWith('#') && t.size() > 1) {
            if (!skillsLower.contains(t)) return false;
        } else if (t.startsWith('!') && t.size() > 1) {
            QString d = t.mid(1);
            if (d == "medium") d = QStringLiteral("med");
            if (diffLower != d) return false;
        } else if (t.startsWith('^') && t.size() > 1) {
            const QString when = t.mid(1);
            if (deadlineIso.isEmpty()) return false;
            const QDate due = QDate::fromString(deadlineIso, Qt::ISODate);
            if (!due.isValid()) return false;
            if (when == "today" && due != today) return false;
            if (when == "tomorrow" && due != today.addDays(1)) return false;
            if (when == "week" && (due < today || due > today.addDays(7))) return false;
            if (when == "overdue" && due >= today) return false;
        } else if (t.startsWith('&') && t.size() > 1) {
            const QString arcToken = t.mid(1).replace('-', ' ').replace('_', ' ');
            if (!arcLower.contains(arcToken)) return false;
        } else {
            if (!titleLower.contains(t) && !catLower.contains(t) && !shakhaLower.contains(t) && !skillsLower.contains(t))
                return false;
        }
    }
    return true;
}

bool Backend::addShakha(const QString &name, int categoryId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QString clean = name.trimmed().toLower();
    if (clean.startsWith('@'))
        clean = clean.mid(1);
    clean.replace(' ', '-');
    if (!db.isOpen() || clean.isEmpty() || categoryId < 1 || categoryId > 5)
        return false;

    const int limit = shakhaSlotLimit();
    if (m_shakhas.size() >= limit) {
        setErrorMessage(limit == 0
            ? tr("Shakhas unlock at Rank D (or open gates in Sandbox)")
            : tr("Shakha slot limit reached (%1/%2)").arg(m_shakhas.size()).arg(limit));
        return false;
    }

    QSqlQuery q(db);
    q.prepare("INSERT INTO shakhas (name, category_id) VALUES (?, ?)");
    q.addBindValue(clean);
    q.addBindValue(categoryId);
    if (!q.exec()) {
        setErrorMessage(tr("Could not create Shakha: %1").arg(q.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(tr("Added Shakha @%1").arg(clean));
    return true;
}

bool Backend::reparentShakha(int shakhaId, int newCategoryId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || shakhaId <= 0 || newCategoryId < 1 || newCategoryId > 5)
        return false;

    // Deliberately does NOT rewrite tasks or xp_events history.
    QSqlQuery q(db);
    q.prepare("UPDATE shakhas SET category_id = ? WHERE id = ?");
    q.addBindValue(newCategoryId);
    q.addBindValue(shakhaId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    return true;
}

bool Backend::deleteShakha(int shakhaId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || shakhaId <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM shakhas WHERE id = ?");
    q.addBindValue(shakhaId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    return true;
}

bool Backend::addRoutine(const QString &title, const QString &scheduleType, int categoryId, int shakhaId, const QString &difficulty, int estimatedMinutes) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    const QString cleanTitle = title.trimmed();
    const QString cleanSched = (scheduleType == QLatin1String("weekdays")) ? QStringLiteral("weekdays") : QStringLiteral("daily");
    const QString cleanDiff = (difficulty == "easy" || difficulty == "hard" || difficulty == "epic") ? difficulty.toLower() : QStringLiteral("med");
    if (!db.isOpen() || cleanTitle.isEmpty() || categoryId < 1 || categoryId > 5)
        return false;

    const int limit = dinacharyaSlotLimit();
    if (m_routines.size() >= limit) {
        setErrorMessage(limit == 0
            ? tr("Dinacharya unlocks at Rank C (or open gates in Sandbox)")
            : tr("Dinacharya slot limit reached (%1/%2)").arg(m_routines.size()).arg(limit));
        return false;
    }

    QSqlQuery q(db);
    q.prepare("INSERT INTO routines (title, schedule_type, category_id, shakha_id, difficulty, estimated_minutes) "
              "VALUES (?, ?, ?, ?, ?, ?)");
    q.addBindValue(cleanTitle);
    q.addBindValue(cleanSched);
    q.addBindValue(categoryId);
    q.addBindValue(shakhaId > 0 ? QVariant(shakhaId) : QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(cleanDiff);
    q.addBindValue(std::max(5, estimatedMinutes));
    if (!q.exec()) {
        setErrorMessage(tr("Could not create Dinacharya: %1").arg(q.lastError().text()));
        return false;
    }

    refresh();
    setStatusMessage(tr("Added Dinacharya \"%1\"").arg(cleanTitle));
    return true;
}

bool Backend::deleteRoutine(int routineId) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || routineId <= 0)
        return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM routines WHERE id = ?");
    q.addBindValue(routineId);
    if (!q.exec() || q.numRowsAffected() == 0)
        return false;

    refresh();
    return true;
}

bool Backend::syncRoutinesForDay(const QDate &day) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || !day.isValid())
        return false;

    const QString dayIso = day.toString(Qt::ISODate);
    const bool isWeekday = (day.dayOfWeek() >= 1 && day.dayOfWeek() <= 5);

    // Quietly lapse any uncompleted routine tasks from earlier days (no failure state, no penalty)
    QSqlQuery lapseQ(db);
    lapseQ.prepare("DELETE FROM tasks WHERE routine_id IS NOT NULL AND status = 'active' "
                   "AND COALESCE(routine_day, '') != '' AND routine_day != ?");
    lapseQ.addBindValue(dayIso);
    lapseQ.exec();

    // Spawn today's routine tasks if not yet spawned for `dayIso`
    QSqlQuery rq(db);
    if (!rq.exec("SELECT id, title, schedule_type, category_id, COALESCE(shakha_id, -1), difficulty, estimated_minutes, COALESCE(last_spawned_day, '') "
                 "FROM routines WHERE active = 1")) {
        return false;
    }

    while (rq.next()) {
        const int rid = rq.value(0).toInt();
        const QString title = rq.value(1).toString();
        const QString sched = rq.value(2).toString();
        const int catId = rq.value(3).toInt();
        const int shakhaId = rq.value(4).toInt();
        const QString diff = rq.value(5).toString();
        const int estMins = rq.value(6).toInt();
        const QString lastSpawned = rq.value(7).toString();

        if (lastSpawned == dayIso)
            continue;
        if (sched == QLatin1String("weekdays") && !isWeekday)
            continue;

        int priority = 2;
        if (diff == "epic") priority = 4;
        else if (diff == "hard") priority = 3;
        else if (diff == "easy") priority = 1;

        QSqlQuery ins(db);
        ins.prepare("INSERT INTO tasks (title, category_id, difficulty, estimated_minutes, priority, deadline, source, shakha_id, routine_id, routine_day) "
                    "VALUES (?, ?, ?, ?, ?, ?, 'user', ?, ?, ?)");
        ins.addBindValue(title);
        ins.addBindValue(catId);
        ins.addBindValue(diff);
        ins.addBindValue(estMins);
        ins.addBindValue(priority);
        ins.addBindValue(dayIso);
        ins.addBindValue(shakhaId > 0 ? QVariant(shakhaId) : QVariant(QMetaType(QMetaType::Int)));
        ins.addBindValue(rid);
        ins.addBindValue(dayIso);
        if (ins.exec()) {
            QSqlQuery upd(db);
            upd.prepare("UPDATE routines SET last_spawned_day = ? WHERE id = ?");
            upd.addBindValue(dayIso);
            upd.addBindValue(rid);
            upd.exec();
        }
    }
    return true;
}

// ==================== Stage 3: Mouna, Discoveries, Mudras, Pustaka, Teach ====================

static QString toRomanNumeral(int n) {
    static const QList<QPair<int, const char *>> kRomans{
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"},
        {100, "C"},  {90, "XC"},  {50, "L"},  {40, "XL"},
        {10, "X"},   {9, "IX"},   {5, "V"},   {4, "IV"}, {1, "I"}
    };
    QString out;
    int v = std::max(1, n);
    for (const auto &p : kRomans) {
        while (v >= p.first) {
            out += QLatin1String(p.second);
            v -= p.first;
        }
    }
    return out;
}

void Backend::setMounaEnabled(bool enabled) {
    if (enabled && !hasUnlock(QStringLiteral("mouna"))) {
        setErrorMessage(tr("Mouna unlocks at Rank S (or open gates in Sandbox)"));
        return;
    }
    if (m_mounaEnabled == enabled)
        return;
    m_mounaEnabled = enabled;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare("INSERT OR REPLACE INTO app_settings(key, value) VALUES('mouna_enabled', :val);");
        q.bindValue(":val", m_mounaEnabled ? QStringLiteral("1") : QStringLiteral("0"));
        q.exec();
    }
    if (m_mounaEnabled)
        m_directorOffers.clear();
    emit stateChanged();
}

bool Backend::pustakaUnlocked() const {
    // Pustaka is strictly gated behind Rank S (never opened by Sandbox)
    return hasUnlock(QStringLiteral("pustaka"));
}

bool Backend::evaluateDiscoveries(bool force) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    auto reloadDiscoveries = [&]() {
        m_discoveries.clear();
        m_latestDiscovery.clear();
        QSqlQuery dq(db);
        if (dq.exec("SELECT id, kind, text, session_count, created_date FROM discoveries ORDER BY id DESC LIMIT 20")) {
            while (dq.next()) {
                QVariantMap dm;
                dm["id"] = dq.value(0).toInt();
                dm["kind"] = dq.value(1).toString();
                dm["text"] = dq.value(2).toString();
                dm["sessionCount"] = dq.value(3).toInt();
                dm["createdDate"] = dq.value(4).toString();
                m_discoveries.append(dm);
            }
        }
        if (!m_discoveries.isEmpty())
            m_latestDiscovery = m_discoveries.first().toMap();
    };

    reloadDiscoveries();
    if (m_mounaEnabled)
        return false;

    // Require at least 10 completed Dhyana sessions
    int sessionCount = 0;
    {
        QSqlQuery cq(db);
        if (cq.exec("SELECT COUNT(*) FROM dhyana_sessions WHERE ended_at IS NOT NULL") && cq.next())
            sessionCount = cq.value(0).toInt();
    }
    if (sessionCount < 10)
        return false;

    const QDate today = QDate::currentDate();
    if (!force && !m_latestDiscovery.isEmpty()) {
        const QDate lastDate = QDate::fromString(m_latestDiscovery.value("createdDate").toString(), Qt::ISODate);
        if (lastDate.isValid() && lastDate.daysTo(today) < 7)
            return false;
    }

    // Kinds unlocked by rank
    QStringList allowedKinds{"busiest_weekday", "longest_session"};
    if (m_rank == "D" || m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S")
        allowedKinds << "time_by_school";
    if (m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S")
        allowedKinds << "time_of_day";
    if (m_rank == "B" || m_rank == "A" || m_rank == "S")
        allowedKinds << "estimate_drift";
    if (m_rank == "A" || m_rank == "S")
        allowedKinds << "laya_vs_output";

    const QString chosenKind = allowedKinds.at(m_discoveries.size() % allowedKinds.size());
    QString insightText;

    if (chosenKind == "busiest_weekday") {
        QMap<int, int> secsByDow;
        QSqlQuery sq(db);
        if (sq.exec("SELECT id, started_at, ended_at FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
            while (sq.next()) {
                const int el = computeSessionElapsedSecs(sq.value(0).toInt(), sq.value(1).toLongLong(), sq.value(2).toLongLong());
                const int dow = QDateTime::fromSecsSinceEpoch(sq.value(1).toLongLong()).date().dayOfWeek();
                secsByDow[dow] += el;
            }
        }
        int bestDow = 1, bestSecs = -1;
        for (auto it = secsByDow.cbegin(); it != secsByDow.cend(); ++it) {
            if (it.value() > bestSecs) { bestSecs = it.value(); bestDow = it.key(); }
        }
        static const QStringList kDays{"", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
        insightText = tr("Based on %1 sessions: your busiest day is %2 (%3h total).")
            .arg(sessionCount).arg(kDays.value(bestDow, "Monday")).arg(bestSecs / 3600.0, 0, 'f', 1);
    } else if (chosenKind == "longest_session") {
        int maxSecs = 0;
        QSqlQuery sq(db);
        if (sq.exec("SELECT id, started_at, ended_at FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
            while (sq.next()) {
                maxSecs = std::max(maxSecs, computeSessionElapsedSecs(sq.value(0).toInt(), sq.value(1).toLongLong(), sq.value(2).toLongLong()));
            }
        }
        insightText = tr("Based on %1 sessions: your longest unbroken session reached %2 minutes.")
            .arg(sessionCount).arg(std::max(1, maxSecs / 60));
    } else if (chosenKind == "time_by_school") {
        QSqlQuery sq(db);
        QString topSchool = QStringLiteral("Work");
        int topSecs = 0;
        if (sq.exec("SELECT c.name, SUM(COALESCE(t.effective_secs, t.tracked_secs, 0)) AS s "
                    "FROM tasks t JOIN categories c ON t.category_id = c.id "
                    "GROUP BY c.id ORDER BY s DESC LIMIT 1") && sq.next()) {
            topSchool = sq.value(0).toString();
            topSecs = sq.value(1).toInt();
        }
        insightText = tr("Based on %1 sessions: %2 holds your deepest time share (%3h).")
            .arg(sessionCount).arg(topSchool).arg(topSecs / 3600.0, 0, 'f', 1);
    } else if (chosenKind == "time_of_day") {
        int morning = 0, afternoon = 0, evening = 0;
        QSqlQuery sq(db);
        if (sq.exec("SELECT started_at FROM dhyana_sessions WHERE ended_at IS NOT NULL")) {
            while (sq.next()) {
                const int h = QDateTime::fromSecsSinceEpoch(sq.value(0).toLongLong()).time().hour();
                if (h < 12) morning++;
                else if (h < 18) afternoon++;
                else evening++;
            }
        }
        const QString peak = (morning >= afternoon && morning >= evening) ? tr("morning")
            : ((afternoon >= evening) ? tr("afternoon") : tr("evening"));
        insightText = tr("Based on %1 sessions: most of your Dhyana begins in the %2.").arg(sessionCount).arg(peak);
    } else if (chosenKind == "estimate_drift") {
        insightText = tr("Based on %1 sessions: calibration sits at %2% accuracy across timed estimates.")
            .arg(sessionCount).arg(m_calibrationAccuracyPct);
    } else {
        insightText = tr("Based on %1 sessions: your 7-beat Laya stands at %2/7 active or kept days.")
            .arg(sessionCount).arg(m_rhythmDays);
    }

    QSqlQuery ins(db);
    ins.prepare("INSERT INTO discoveries (kind, text, session_count, created_date) VALUES (?, ?, ?, ?)");
    ins.addBindValue(chosenKind);
    ins.addBindValue(insightText);
    ins.addBindValue(sessionCount);
    ins.addBindValue(today.toString(Qt::ISODate));
    if (!ins.exec())
        return false;

    recordChronicleEvent(QStringLiteral("discovery_insight"), {{"title", insightText}, {"force", true}});
    reloadDiscoveries();
    return true;
}

void Backend::evaluateMudras() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    struct MudraDef {
        const char *id;
        const char *title;
        const char *desc;
        bool hidden;
    };
    static const MudraDef kMudras[] = {
        {"first_khali",          "First Khali Kept",       "Marked your first intentional rest beat in the 7-beat Laya.", false},
        {"first_adhyaya_closed", "First Adhyaya Closed",   "Brought an entire Adhyaya chapter to completion.", false},
        {"first_shakha_karya",   "New Branch Struck",      "Completed a Karya inside a custom @shakha branch.", false},
        {"dinacharya_week",      "Steady Dinacharya",      "Kept recurring Dinacharya practice across 7 completions.", false},
        {"first_drishti",        "First Drishti Saved",    "Saved your first Drishti parser view.", false},
        {"first_ghati",          "One Ghati Held",         "Completed a 24-minute unbroken Dhyana session.", false},
        {"first_muhurta",        "One Muhurta Held",       "Completed a 48-minute unbroken Dhyana session.", false},
        {"first_kala_l5",        "Kala Awakened (Lv.5)",   "Raised a practiced Kala skill to Level 5.", false},
        {"first_kala_l10",       "Kala Mastery (Lv.10)",   "Raised a practiced Kala skill to Level 10.", false},
        {"five_schools_touched", "Fivefold Vidyapith",     "Completed at least one Karya in all five schools.", false},
        {"clean_estimate",       "True Measure",           "Completed a timed Karya within ±10% of its estimate.", false},
        {"full_laya_cycle",      "Complete Tala",          "Held a full 7/7 Laya week.", false},
        {"first_samiksha",       "First Samiksha",         "Recorded your first weekly Samiksha reflection.", false},
        {"gate_shishya",         "Seal of Shishya",        "Crossed Dvara D into Shishya.", true},
        {"gate_sadhaka",         "Seal of Sadhaka",        "Crossed Dvara C into Sadhaka.", true},
        {"gate_nipuna",          "Seal of Nipuna",         "Crossed Dvara B into Nipuna.", true},
        {"gate_acharya",         "Seal of Acharya",        "Crossed Dvara A into Acharya.", true},
        {"gate_siddha",          "Seal of Siddha",         "Crossed Dvara S into Siddha.", true},
        {"all_sattva_week",      "Sattva Clarity",         "Achieved Sattva balance with active clarity bonus.", true},
        {"teach_shared",         "Acharya's Scroll",       "Exported an Adhyaya template via Teach.", true},
    };

    for (const MudraDef &m : kMudras) {
        QSqlQuery iq(db);
        iq.prepare("INSERT OR IGNORE INTO mudras (id, title, description, hidden) VALUES (?, ?, ?, ?)");
        iq.addBindValue(QLatin1String(m.id));
        iq.addBindValue(QLatin1String(m.title));
        iq.addBindValue(QLatin1String(m.desc));
        iq.addBindValue(m.hidden ? 1 : 0);
        iq.exec();
    }

    auto grant = [&](const QString &id) {
        QSqlQuery uq(db);
        uq.prepare("UPDATE mudras SET earned_at = CURRENT_TIMESTAMP WHERE id = ? AND earned_at IS NULL");
        uq.addBindValue(id);
        uq.exec();
    };

    QSqlQuery q(db);
    if (q.exec("SELECT 1 FROM day_state WHERE kind = 'rest' LIMIT 1") && q.next()) grant("first_khali");
    if (q.exec("SELECT 1 FROM quests WHERE status = 'completed' LIMIT 1") && q.next()) grant("first_adhyaya_closed");
    if (q.exec("SELECT 1 FROM tasks WHERE status = 'completed' AND shakha_id IS NOT NULL LIMIT 1") && q.next()) grant("first_shakha_karya");
    if (q.exec("SELECT COUNT(*) FROM tasks WHERE status = 'completed' AND routine_id IS NOT NULL") && q.next() && q.value(0).toInt() >= 7) grant("dinacharya_week");
    if (q.exec("SELECT 1 FROM views LIMIT 1") && q.next()) grant("first_drishti");
    if (q.exec("SELECT 1 FROM dhyana_sessions WHERE ended_at IS NOT NULL AND (ended_at - started_at) >= 1440 LIMIT 1") && q.next()) grant("first_ghati");
    if (q.exec("SELECT 1 FROM dhyana_sessions WHERE ended_at IS NOT NULL AND (ended_at - started_at) >= 2880 LIMIT 1") && q.next()) grant("first_muhurta");
    if (q.exec("SELECT 1 FROM skills WHERE level >= 5 LIMIT 1") && q.next()) grant("first_kala_l5");
    if (q.exec("SELECT 1 FROM skills WHERE level >= 10 LIMIT 1") && q.next()) grant("first_kala_l10");
    if (q.exec("SELECT COUNT(DISTINCT category_id) FROM tasks WHERE status = 'completed'") && q.next() && q.value(0).toInt() >= 5) grant("five_schools_touched");
    if (q.exec("SELECT 1 FROM tasks WHERE status = 'completed' AND estimated_minutes > 0 AND effective_secs > 0 "
               "AND ABS((effective_secs / 60.0) - estimated_minutes) <= (estimated_minutes * 0.10) LIMIT 1") && q.next()) grant("clean_estimate");
    if (m_rhythmDays >= 7) grant("full_laya_cycle");
    if (q.exec("SELECT 1 FROM reviews WHERE TRIM(COALESCE(reflection, '')) != '' LIMIT 1") && q.next()) grant("first_samiksha");
    if (m_rank == "D" || m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S") grant("gate_shishya");
    if (m_rank == "C" || m_rank == "B" || m_rank == "A" || m_rank == "S") grant("gate_sadhaka");
    if (m_rank == "B" || m_rank == "A" || m_rank == "S") grant("gate_nipuna");
    if (m_rank == "A" || m_rank == "S") grant("gate_acharya");
    if (m_rank == "S") grant("gate_siddha");
    if (m_sattvaBonusActive) grant("all_sattva_week");

    m_mudras.clear();
    m_earnedMudraCount = 0;
    if (q.exec("SELECT id, title, description, hidden, COALESCE(earned_at, '') FROM mudras ORDER BY rowid ASC")) {
        while (q.next()) {
            const bool hidden = q.value(3).toInt() != 0;
            const QString earnedAt = q.value(4).toString();
            const bool earned = !earnedAt.isEmpty();
            if (earned) m_earnedMudraCount++;
            QVariantMap mm;
            mm["id"] = q.value(0).toString();
            mm["title"] = (hidden && !earned) ? tr("Hidden Mudra") : q.value(1).toString();
            mm["description"] = (hidden && !earned) ? tr("Unrevealed until earned through practice.") : q.value(2).toString();
            mm["hidden"] = hidden;
            mm["earned"] = earned;
            mm["earnedAt"] = earnedAt;
            m_mudras.append(mm);
        }
    }
}

void Backend::syncPustakas() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return;

    m_pustakas.clear();
    if (!pustakaUnlocked())
        return;

    // Total counted effective hours (S opens at 500h; each additional 100h seals current and opens next)
    const int countedSecs = countedGateSecsForRequired(500 * 3600);
    const double totalHours = countedSecs / 3600.0;
    const int extraHundreds = std::max(0, static_cast<int>(std::floor((totalHours - 500.0) / 100.0)));
    const int targetVolume = 1 + extraHundreds;

    int existingCount = 0;
    {
        QSqlQuery cq(db);
        if (cq.exec("SELECT COUNT(*) FROM pustakas") && cq.next())
            existingCount = cq.value(0).toInt();
    }

    for (int vol = 1; vol <= targetVolume; ++vol) {
        QSqlQuery chk(db);
        chk.prepare("SELECT sealed_at FROM pustakas WHERE volume = ?");
        chk.addBindValue(vol);
        const bool exists = chk.exec() && chk.next();
        const QString title = QString("Pustaka %1").arg(toRomanNumeral(vol));

        if (!exists) {
            QSqlQuery ins(db);
            ins.prepare("INSERT INTO pustakas (volume, title, total_hours) VALUES (?, ?, ?)");
            ins.addBindValue(vol);
            ins.addBindValue(title);
            ins.addBindValue(totalHours);
            ins.exec();
            if (vol == 1 && existingCount == 0) {
                emit pustakaSceneTriggered(1);
            }
        }
        if (vol < targetVolume) {
            QSqlQuery sealQ(db);
            sealQ.prepare("UPDATE pustakas SET sealed_at = CURRENT_TIMESTAMP, total_hours = ? WHERE volume = ? AND sealed_at IS NULL");
            sealQ.addBindValue(500.0 + vol * 100.0);
            sealQ.addBindValue(vol);
            if (sealQ.exec() && sealQ.numRowsAffected() > 0) {
                recordChronicleEvent(QStringLiteral("pustaka_sealed"), {
                    {"title", title},
                    {"arc_hours", QString::number(500 + vol * 100)},
                    {"force", true}
                });
            }
        }
    }

    QSqlQuery pq(db);
    if (pq.exec("SELECT volume, title, COALESCE(opened_at, ''), COALESCE(sealed_at, ''), total_hours FROM pustakas ORDER BY volume ASC")) {
        while (pq.next()) {
            QVariantMap pm;
            pm["volume"] = pq.value(0).toInt();
            pm["title"] = pq.value(1).toString();
            pm["openedAt"] = pq.value(2).toString();
            pm["sealedAt"] = pq.value(3).toString();
            pm["sealed"] = !pq.value(3).toString().isEmpty();
            pm["totalHours"] = pq.value(4).toDouble();
            m_pustakas.append(pm);
        }
    }
}

QString Backend::exportPustakaMarkdown(int volume, const QString &targetPath) {
    if (!pustakaUnlocked()) {
        setErrorMessage(tr("Pustaka is sealed until Rank S"));
        return QString();
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return QString();

    const QString volTitle = QString("Pustaka %1").arg(toRomanNumeral(volume));
    QString outPath = targetPath.trimmed();
    if (outPath.isEmpty()) {
        const QString docsDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString baseDir = docsDir.isEmpty() ? QDir::homePath() : docsDir;
        QDir().mkpath(baseDir + "/LevelUp");
        outPath = baseDir + QString("/LevelUp/pustaka_%1.md").arg(volume);
    }

    QStringList md;
    md << QString("# %1").arg(volTitle);
    md << QString("*Active pigment: %1 · All durations represent self-reported effective time.*").arg(m_themePreset);
    md << "";
    md << "## Gate Records";
    for (const QVariant &tv : m_rankTrials) {
        const QVariantMap tm = tv.toMap();
        if (tm.value("status").toString() == "passed") {
            md << QString("- **%1 → %2 (%3)**: %4h self-reported effective time")
                  .arg(tm.value("fromRank").toString(), tm.value("toRank").toString(),
                       tm.value("title").toString())
                  .arg(tm.value("countedHours").toDouble(), 0, 'f', 1);
        }
    }
    md << "";
    md << "## Kala Pages (Lv.10+)";
    for (const QVariant &sv : m_skills) {
        const QVariantMap sm = sv.toMap();
        if (sm.value("level").toInt() >= 10) {
            md << QString("- **#%1** — Lv.%2").arg(sm.value("name").toString()).arg(sm.value("level").toInt());
        }
    }
    md << "";
    md << "## Earned Mudras";
    for (const QVariant &mv : m_mudras) {
        const QVariantMap mm = mv.toMap();
        if (mm.value("earned").toBool()) {
            md << QString("- **%1** — %2").arg(mm.value("title").toString(), mm.value("description").toString());
        }
    }
    md << "";
    md << "## Itihasa Chronicle";
    for (const QVariant &cv : m_chronicleEntries) {
        const QVariantMap cm = cv.toMap();
        md << QString("- `%1` %2").arg(cm.value("createdDate").toString(), cm.value("line").toString());
    }

    QFile file(outPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setErrorMessage(tr("Could not write Pustaka to %1").arg(outPath));
        return QString();
    }
    file.write(md.join('\n').toUtf8());
    file.close();
    setStatusMessage(tr("Exported %1 to %2").arg(volTitle, outPath));
    return outPath;
}

QString Backend::exportAdhyayaTemplate(int questId, const QString &targetPath) {
    if (!hasUnlock(QStringLiteral("teach.export"))) {
        setErrorMessage(tr("Teach unlocks at Rank A (or open gates in Sandbox)"));
        return QString();
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen() || questId <= 0)
        return QString();

    QSqlQuery qq(db);
    qq.prepare("SELECT title, quest_type, xp_reward FROM quests WHERE id = ?");
    qq.addBindValue(questId);
    if (!qq.exec() || !qq.next())
        return QString();

    QJsonObject root;
    root["title"] = qq.value(0).toString();
    root["quest_type"] = qq.value(1).toString();
    root["xp_reward"] = qq.value(2).toInt();

    QJsonArray taskArr;
    QSqlQuery tq(db);
    tq.prepare("SELECT t.title, c.name, t.difficulty, t.estimated_minutes "
               "FROM tasks t JOIN categories c ON t.category_id = c.id WHERE t.quest_id = ? ORDER BY t.id ASC");
    tq.addBindValue(questId);
    if (tq.exec()) {
        while (tq.next()) {
            QJsonObject to;
            to["title"] = tq.value(0).toString();
            to["category"] = tq.value(1).toString();
            to["difficulty"] = tq.value(2).toString();
            to["estimated_minutes"] = tq.value(3).toInt();
            taskArr.append(to);
        }
    }
    root["tasks"] = taskArr;

    QString outPath = targetPath.trimmed();
    if (outPath.isEmpty()) {
        const QString docsDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString baseDir = docsDir.isEmpty() ? QDir::homePath() : docsDir;
        QDir().mkpath(baseDir + "/LevelUp");
        outPath = baseDir + QString("/LevelUp/adhyaya_%1.json").arg(questId);
    }

    QFile file(outPath);
    if (!file.open(QIODevice::WriteOnly))
        return QString();
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.close();

    QSqlQuery mq(db);
    mq.exec("UPDATE mudras SET earned_at = CURRENT_TIMESTAMP WHERE id = 'teach_shared' AND earned_at IS NULL");
    evaluateMudras();
    emit stateChanged();
    setStatusMessage(tr("Exported Adhyaya template to %1").arg(outPath));
    return outPath;
}

bool Backend::importAdhyayaTemplate(const QString &sourcePath) {
    QFile file(sourcePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const QString title = root.value("title").toString().trimmed();
    if (title.isEmpty())
        return false;

    const int qid = addQuestArc(title, root.value("quest_type").toString("main"), root.value("xp_reward").toInt(100));
    if (qid <= 0)
        return false;

    const QJsonArray tasks = root.value("tasks").toArray();
    for (const QJsonValue &tv : tasks) {
        const QJsonObject to = tv.toObject();
        const QString spec = QString("%1 @%2 !%3 ~%4m")
            .arg(to.value("title").toString(),
                 to.value("category").toString("personal").toLower(),
                 to.value("difficulty").toString("med").toLower())
            .arg(std::max(5, to.value("estimated_minutes").toInt(25)));
        if (addTask(spec) && !m_tasks.isEmpty()) {
            const int tid = m_tasks.first().toMap().value("id").toInt();
            assignTaskToQuestArc(tid, qid);
        }
    }
    return true;
}
