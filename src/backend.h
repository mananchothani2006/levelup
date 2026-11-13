#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

struct ParsedTask {
    QString title;
    int categoryId = 4;
    QString difficulty = "med";
    int estimatedMinutes = 30;
    QStringList skills;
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
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectedIndexChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)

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
    int selectedIndex() const { return m_selectedIndex; }
    void setSelectedIndex(int index);
    QString statusMessage() const { return m_statusMessage; }
    QString errorMessage() const { return m_errorMessage; }

    Q_INVOKABLE bool addTask(const QString &rawSpec);
    Q_INVOKABLE bool completeTask(int taskId);
    Q_INVOKABLE bool completeSelectedTask();
    Q_INVOKABLE bool deleteTask(int taskId);
    Q_INVOKABLE bool deleteSelectedTask();
    Q_INVOKABLE bool undoLastEvent();
    Q_INVOKABLE void selectNext();
    Q_INVOKABLE void selectPrevious();
    Q_INVOKABLE void refresh();

    static ParsedTask parseTaskString(const QString &rawInput);
    static int calculateXpRequired(int level);
    static QString rankForLevel(int level);
    static int calculateTaskXp(const QString &difficulty, int estimatedMinutes, int dailyCompletedCount = 0);
    static QMap<QString, int> calculateAttributeGains(const QString &categoryName, const QString &difficulty, int estimatedMinutes);

    QVariantMap statusJson() const;

signals:
    void stateChanged();
    void selectedIndexChanged();
    void statusMessageChanged();
    void errorMessageChanged();

private:
    bool initDatabase();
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
    int m_selectedIndex = -1;
    QString m_statusMessage;
    QString m_errorMessage;
};
