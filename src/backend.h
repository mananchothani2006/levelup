#pragma once

#include <QDate>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

struct ParsedTask {
    QString title;
    int categoryId = 4;
    QString difficulty = "med";
    int estimatedMinutes = 30;
    QString deadline; // YYYY-MM-DD or empty
    QStringList skills;
};

struct Modifiers {
    int fatigueThreshold = 5;
    double maxDurationFactor = 2.0;
    double hardEpicBonusPct = 0.0;
    int onTimeBonusPct = 10;
    int earlyBonusPct = 20;
    double comebackMultiplier = 1.25;
    int noveltyBonusPct = 15;
    int skillXpPerLevel = 100;
    double wisdomBonusPct = 0.0;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int level READ level NOTIFY stateChanged)
    Q_PROPERTY(QString rank READ rank NOTIFY stateChanged)
    Q_PROPERTY(int totalXp READ totalXp NOTIFY stateChanged)
    Q_PROPERTY(int requiredXp READ requiredXp NOTIFY stateChanged)
    Q_PROPERTY(int xpPercentage READ xpPercentage NOTIFY stateChanged)
    Q_PROPERTY(QVariantList attributes READ attributes NOTIFY stateChanged)
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY stateChanged)
    Q_PROPERTY(QVariantList skills READ skills NOTIFY stateChanged)
    Q_PROPERTY(int taskCount READ taskCount NOTIFY stateChanged)
    Q_PROPERTY(int rhythmDays READ rhythmDays NOTIFY stateChanged)
    Q_PROPERTY(bool todayIsRest READ todayIsRest NOTIFY stateChanged)
    Q_PROPERTY(bool comebackActive READ comebackActive NOTIFY stateChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectedIndexChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)

    // Phase 1B: Dhyana session state
    Q_PROPERTY(bool dhyanaActive READ dhyanaActive NOTIFY dhyanaChanged)
    Q_PROPERTY(bool dhyanaPaused READ dhyanaPaused NOTIFY dhyanaChanged)
    Q_PROPERTY(int dhyanaSessionId READ dhyanaSessionId NOTIFY dhyanaChanged)
    Q_PROPERTY(int dhyanaTaskId READ dhyanaTaskId NOTIFY dhyanaChanged)
    Q_PROPERTY(QString dhyanaTaskTitle READ dhyanaTaskTitle NOTIFY dhyanaChanged)
    Q_PROPERTY(QString dhyanaMode READ dhyanaMode NOTIFY dhyanaChanged)
    Q_PROPERTY(int dhyanaTargetSecs READ dhyanaTargetSecs NOTIFY dhyanaChanged)
    Q_PROPERTY(int dhyanaElapsedSecs READ dhyanaElapsedSecs NOTIFY dhyanaChanged)
    Q_PROPERTY(bool dhyanaOvertime READ dhyanaOvertime NOTIFY dhyanaChanged)
    Q_PROPERTY(QString dhyanaFormattedTime READ dhyanaFormattedTime NOTIFY dhyanaChanged)
    Q_PROPERTY(QVariantList recentSessions READ recentSessions NOTIFY stateChanged)

public:
    explicit Backend(const QString &dbPath = {}, QObject *parent = nullptr);
    ~Backend() override;

    int level() const { return m_level; }
    QString rank() const { return m_rank; }
    int totalXp() const { return m_totalXp; }
    int requiredXp() const { return m_requiredXp; }
    int xpPercentage() const { return m_xpPercentage; }
    QVariantList attributes() const { return m_attributes; }
    QVariantList tasks() const { return m_tasks; }
    QVariantList skills() const { return m_skills; }
    int taskCount() const { return m_tasks.size(); }
    int rhythmDays() const { return m_rhythmDays; }
    bool todayIsRest() const { return m_todayIsRest; }
    bool comebackActive() const { return m_comebackActive; }
    int selectedIndex() const { return m_selectedIndex; }
    void setSelectedIndex(int index);
    QString statusMessage() const { return m_statusMessage; }
    QString errorMessage() const { return m_errorMessage; }

    // Dhyana getters
    bool dhyanaActive() const { return m_dhyanaSessionId > 0; }
    bool dhyanaPaused() const { return m_dhyanaPaused; }
    int dhyanaSessionId() const { return m_dhyanaSessionId; }
    int dhyanaTaskId() const { return m_dhyanaTaskId; }
    QString dhyanaTaskTitle() const { return m_dhyanaTaskTitle; }
    QString dhyanaMode() const { return m_dhyanaMode; }
    int dhyanaTargetSecs() const { return m_dhyanaTargetSecs; }
    int dhyanaElapsedSecs() const { return m_dhyanaElapsedSecs; }
    bool dhyanaOvertime() const { return m_dhyanaMode == "timed" && m_dhyanaTargetSecs > 0 && m_dhyanaElapsedSecs > m_dhyanaTargetSecs; }
    QString dhyanaFormattedTime() const;
    QVariantList recentSessions() const { return m_recentSessions; }

    Q_INVOKABLE bool addTask(const QString &rawSpec);
    Q_INVOKABLE bool needsFocusPrompt(int taskId) const;
    Q_INVOKABLE bool needsFocusPromptForSelected() const;
    Q_INVOKABLE bool completeTask(int taskId);
    Q_INVOKABLE bool completeTaskWithFocus(int taskId, const QString &sourceMode, double value = 0.0);
    Q_INVOKABLE bool completeSelectedTask();
    Q_INVOKABLE bool deleteTask(int taskId);
    Q_INVOKABLE bool deleteSelectedTask();
    Q_INVOKABLE bool undoLastEvent();
    Q_INVOKABLE bool toggleRestDay();
    Q_INVOKABLE void selectNext();
    Q_INVOKABLE void selectPrevious();
    Q_INVOKABLE void refresh();

    // Dhyana actions
    Q_INVOKABLE bool startQuestSession(int taskId);
    Q_INVOKABLE bool startSelectedQuestSession();
    Q_INVOKABLE bool startScreenSession(const QString &mode, int targetMinutes = 0, int taskId = -1);
    Q_INVOKABLE bool togglePauseSession();
    Q_INVOKABLE bool stopSession(int assignTaskId = -1, int overrideSecs = -1);

    // Suggested time queries
    Q_INVOKABLE int suggestedMinutesFor(int categoryId, const QString &difficulty) const;
    Q_INVOKABLE QString suggestionHintForInput(const QString &rawInput) const;

    static ParsedTask parseTaskString(const QString &rawInput, const QDate &referenceDate = QDate::currentDate());
    static QString parseDeadlineToken(const QString &token, const QDate &referenceDate = QDate::currentDate());
    static QString formatDeadlineLabel(const QString &deadlineIso, const QDate &referenceDate = QDate::currentDate());
    static QString formatDurationClock(int totalSecs);
    static Modifiers computeModifiers(const QMap<QString, int> &attrs);
    static QString attributeEffectLabel(const QString &attrName, const Modifiers &mods);
    static int calculateXpRequired(int level);
    static QString rankForLevel(int level);
    static int calculateTaskXp(const QString &difficulty, int estimatedMinutes, int dailyCompletedCount = 0, const Modifiers &mods = {});
    static QMap<QString, int> calculateAttributeGains(const QString &categoryName, const QString &difficulty, int estimatedMinutes);

    QVariantMap statusJson() const;
    QVariantMap simulateReplay() const;

signals:
    void stateChanged();
    void selectedIndexChanged();
    void statusMessageChanged();
    void errorMessageChanged();
    void dhyanaChanged();

private:
    bool initDatabase();
    bool runMigrations();
    void refreshDhyanaState();
    int computeSessionElapsedSecs(int sessionId, qint64 startedAt, qint64 endedAtOrNow) const;
    void setStatusMessage(const QString &msg);
    void setErrorMessage(const QString &msg);

    QString m_dbPath;
    QString m_connectionName;
    int m_level = 1;
    QString m_rank = "E";
    int m_totalXp = 0;
    int m_requiredXp = 100;
    int m_xpPercentage = 0;
    QVariantList m_attributes;
    QVariantList m_tasks;
    QVariantList m_skills;
    QVariantList m_recentSessions;
    int m_rhythmDays = 0;
    bool m_todayIsRest = false;
    bool m_comebackActive = false;
    int m_selectedIndex = -1;
    QString m_statusMessage;
    QString m_errorMessage;

    // Dhyana state
    QTimer m_dhyanaTick;
    int m_dhyanaSessionId = -1;
    int m_dhyanaTaskId = -1;
    QString m_dhyanaTaskTitle;
    QString m_dhyanaMode = "endless";
    int m_dhyanaTargetSecs = 0;
    qint64 m_dhyanaStartedAt = 0;
    bool m_dhyanaPaused = false;
    int m_dhyanaElapsedSecs = 0;
};
