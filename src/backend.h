#pragma once

#include <QDate>
#include <QJsonObject>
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
    QString questArc; // optional Main Quest arc name from &arc syntax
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
    Q_PROPERTY(QVariantList questTimeBreakdown READ questTimeBreakdown NOTIFY stateChanged)

    // Phase 2: Quests, System Director, and Gunas
    Q_PROPERTY(QVariantList questArcs READ questArcs NOTIFY stateChanged)
    Q_PROPERTY(QVariantList directorOffers READ directorOffers NOTIFY stateChanged)
    Q_PROPERTY(QString gunaState READ gunaState NOTIFY stateChanged)
    Q_PROPERTY(QString gunaSummary READ gunaSummary NOTIFY stateChanged)
    Q_PROPERTY(int dailyDoneCount READ dailyDoneCount NOTIFY stateChanged)
    Q_PROPERTY(QString questStripSummary READ questStripSummary NOTIFY stateChanged)

    // Phase 3: Calibration, Rank-Up Trials, Skill Perks, Weekly Review, Capacity Hint
    Q_PROPERTY(int calibrationAccuracyPct READ calibrationAccuracyPct NOTIFY stateChanged)
    Q_PROPERTY(int calibrationSampleCount READ calibrationSampleCount NOTIFY stateChanged)
    Q_PROPERTY(QString calibrationSummary READ calibrationSummary NOTIFY stateChanged)
    Q_PROPERTY(QVariantList rankTrials READ rankTrials NOTIFY stateChanged)
    Q_PROPERTY(QVariantList skillPerks READ skillPerks NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap weeklyReview READ weeklyReview NOTIFY stateChanged)
    Q_PROPERTY(QString capacityHint READ capacityHint NOTIFY stateChanged)

    // Morning Check-in
    Q_PROPERTY(bool todayCheckedIn READ todayCheckedIn NOTIFY stateChanged)
    Q_PROPERTY(int todaySleepScore READ todaySleepScore NOTIFY stateChanged)
    Q_PROPERTY(int todayEnergyScore READ todayEnergyScore NOTIFY stateChanged)
    Q_PROPERTY(QString todayIntention READ todayIntention NOTIFY stateChanged)
    Q_PROPERTY(QString todayCheckinSummary READ todayCheckinSummary NOTIFY stateChanged)

    // Theme preset & accent settings
    Q_PROPERTY(QString themePreset READ themePreset WRITE setThemePreset NOTIFY themeSettingsChanged)
    Q_PROPERTY(bool accentFollowsOmarchy READ accentFollowsOmarchy WRITE setAccentFollowsOmarchy NOTIFY themeSettingsChanged)
    Q_PROPERTY(QString loreLevel READ loreLevel WRITE setLoreLevel NOTIFY themeSettingsChanged)
    Q_PROPERTY(QVariantMap loreData READ loreData CONSTANT)
    Q_PROPERTY(bool walkthroughCompleted READ walkthroughCompleted WRITE setWalkthroughCompleted NOTIFY themeSettingsChanged)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY themeSettingsChanged)
    Q_PROPERTY(bool completionSoundEnabled READ completionSoundEnabled WRITE setCompletionSoundEnabled NOTIFY themeSettingsChanged)
    Q_PROPERTY(bool notificationsEnabled READ notificationsEnabled WRITE setNotificationsEnabled NOTIFY themeSettingsChanged)
    Q_PROPERTY(QVariantList chronicleEntries READ chronicleEntries NOTIFY stateChanged)

    // Stage 1: Gate Progress & Unlocks & Sandbox
    Q_PROPERTY(bool sandboxMode READ sandboxMode WRITE setSandboxMode NOTIFY stateChanged)
    Q_PROPERTY(QStringList unlockedKeys READ unlockedKeys NOTIFY stateChanged)
    Q_PROPERTY(double gateLiveHours READ gateLiveHours NOTIFY stateChanged)
    Q_PROPERTY(double gateLogHours READ gateLogHours NOTIFY stateChanged)

    // Stage 2: Drishti (Views), Shakha (Branches), Dinacharya (Routines)
    Q_PROPERTY(QVariantList views READ views NOTIFY stateChanged)
    Q_PROPERTY(QString activeViewQuery READ activeViewQuery WRITE setActiveViewQuery NOTIFY stateChanged)
    Q_PROPERTY(QString activeViewName READ activeViewName WRITE setActiveViewName NOTIFY stateChanged)
    Q_PROPERTY(QVariantList shakhas READ shakhas NOTIFY stateChanged)
    Q_PROPERTY(QVariantList routines READ routines NOTIFY stateChanged)
    Q_PROPERTY(int drishtiSlotLimit READ drishtiSlotLimit NOTIFY stateChanged)
    Q_PROPERTY(int shakhaSlotLimit READ shakhaSlotLimit NOTIFY stateChanged)
    Q_PROPERTY(int dinacharyaSlotLimit READ dinacharyaSlotLimit NOTIFY stateChanged)

    // Stage 3: Mouna, Discoveries, Mudras, Pustaka
    Q_PROPERTY(bool mounaEnabled READ mounaEnabled WRITE setMounaEnabled NOTIFY stateChanged)
    Q_PROPERTY(QVariantList discoveries READ discoveries NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap latestDiscovery READ latestDiscovery NOTIFY stateChanged)
    Q_PROPERTY(QVariantList mudras READ mudras NOTIFY stateChanged)
    Q_PROPERTY(int earnedMudraCount READ earnedMudraCount NOTIFY stateChanged)
    Q_PROPERTY(bool pustakaUnlocked READ pustakaUnlocked NOTIFY stateChanged)
    Q_PROPERTY(QVariantList pustakas READ pustakas NOTIFY stateChanged)

    // Playbook (Sutra): Field manual & Tamas inertia nudges
    Q_PROPERTY(QVariantList playbookEntries READ playbookEntries NOTIFY playbookChanged)
    Q_PROPERTY(QVariantMap tamasTip READ tamasTip NOTIFY playbookChanged)

    // Dhyana Audio Sanctum: Dual Cliamp + Blanket Integration
    Q_PROPERTY(QString activeAudioApp READ activeAudioApp WRITE setActiveAudioApp NOTIFY audioChanged)
    Q_PROPERTY(bool syncAudioWithDhyana READ syncAudioWithDhyana WRITE setSyncAudioWithDhyana NOTIFY audioChanged)
    Q_PROPERTY(QString audioSummaryLabel READ audioSummaryLabel NOTIFY audioChanged)
    Q_PROPERTY(bool cliampInstalled READ cliampInstalled NOTIFY audioChanged)
    Q_PROPERTY(bool cliampRunning READ cliampRunning NOTIFY audioChanged)
    Q_PROPERTY(QString cliampState READ cliampState NOTIFY audioChanged)
    Q_PROPERTY(QString cliampTitle READ cliampTitle NOTIFY audioChanged)
    Q_PROPERTY(QString cliampArtist READ cliampArtist NOTIFY audioChanged)
    Q_PROPERTY(QString cliampAlbum READ cliampAlbum NOTIFY audioChanged)
    Q_PROPERTY(QString cliampPlaylist READ cliampPlaylist NOTIFY audioChanged)
    Q_PROPERTY(int cliampTrackIndex READ cliampTrackIndex NOTIFY audioChanged)
    Q_PROPERTY(int cliampTrackTotal READ cliampTrackTotal NOTIFY audioChanged)
    Q_PROPERTY(int cliampPositionSecs READ cliampPositionSecs NOTIFY audioChanged)
    Q_PROPERTY(int cliampDurationSecs READ cliampDurationSecs NOTIFY audioChanged)
    Q_PROPERTY(QString cliampFormattedProgress READ cliampFormattedProgress NOTIFY audioChanged)
    Q_PROPERTY(int cliampVolumeDb READ cliampVolumeDb NOTIFY audioChanged)
    Q_PROPERTY(bool cliampShuffle READ cliampShuffle NOTIFY audioChanged)
    Q_PROPERTY(QString cliampRepeat READ cliampRepeat NOTIFY audioChanged)
    Q_PROPERTY(QString cliampProvider READ cliampProvider WRITE setCliampProvider NOTIFY audioChanged)
    Q_PROPERTY(QString selectedCliampPlaylist READ selectedCliampPlaylist WRITE setSelectedCliampPlaylist NOTIFY audioChanged)
    Q_PROPERTY(QString selectedCliampPlaylistId READ selectedCliampPlaylistId NOTIFY audioChanged)
    Q_PROPERTY(QString cliampPlaylistFilter READ cliampPlaylistFilter WRITE setCliampPlaylistFilter NOTIFY audioChanged)
    Q_PROPERTY(QString cliampTrackFilter READ cliampTrackFilter WRITE setCliampTrackFilter NOTIFY audioChanged)
    Q_PROPERTY(bool cliampLoading READ cliampLoading NOTIFY audioChanged)
    Q_PROPERTY(QString cliampLoadingStatus READ cliampLoadingStatus NOTIFY audioChanged)
    Q_PROPERTY(int cliampTotalPlaylistCount READ cliampTotalPlaylistCount NOTIFY audioChanged)
    Q_PROPERTY(int cliampTotalTrackCount READ cliampTotalTrackCount NOTIFY audioChanged)
    Q_PROPERTY(QVariantList cliampPlaylists READ cliampPlaylists NOTIFY audioChanged)
    Q_PROPERTY(QVariantList cliampTracks READ cliampTracks NOTIFY audioChanged)
    Q_PROPERTY(bool blanketInstalled READ blanketInstalled NOTIFY audioChanged)
    Q_PROPERTY(bool blanketPlaying READ blanketPlaying NOTIFY audioChanged)
    Q_PROPERTY(int blanketMasterVolume READ blanketMasterVolume NOTIFY audioChanged)
    Q_PROPERTY(int blanketActiveSoundCount READ blanketActiveSoundCount NOTIFY audioChanged)
    Q_PROPERTY(QString blanketActivePreset READ blanketActivePreset NOTIFY audioChanged)
    Q_PROPERTY(QVariantList blanketPresets READ blanketPresets NOTIFY audioChanged)
    Q_PROPERTY(QVariantList blanketSounds READ blanketSounds NOTIFY audioChanged)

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
    QVariantList questTimeBreakdown() const { return m_questTimeBreakdown; }

    // Phase 2 getters
    QVariantList questArcs() const { return m_questArcs; }
    QVariantList directorOffers() const { return m_directorOffers; }
    QString gunaState() const { return m_gunaState; }
    QString gunaSummary() const { return m_gunaSummary; }
    int dailyDoneCount() const { return m_dailyDoneCount; }
    QString questStripSummary() const { return m_questStripSummary; }

    // Phase 3 getters
    int calibrationAccuracyPct() const { return m_calibrationAccuracyPct; }
    int calibrationSampleCount() const { return m_calibrationSampleCount; }
    QString calibrationSummary() const { return m_calibrationSummary; }
    QVariantList rankTrials() const { return m_rankTrials; }
    QVariantList skillPerks() const { return m_skillPerks; }
    QVariantMap weeklyReview() const { return m_weeklyReview; }
    QString capacityHint() const { return m_capacityHint; }

    // Morning Check-in getters
    bool todayCheckedIn() const { return m_todayCheckedIn; }
    int todaySleepScore() const { return m_todaySleepScore; }
    int todayEnergyScore() const { return m_todayEnergyScore; }
    QString todayIntention() const { return m_todayIntention; }
    QString todayCheckinSummary() const;

    // Theme preset & accent getters
    QString themePreset() const { return m_themePreset; }
    void setThemePreset(const QString &preset);
    bool accentFollowsOmarchy() const { return m_accentFollowsOmarchy; }
    void setAccentFollowsOmarchy(bool follow);
    QString loreLevel() const { return m_loreLevel; }
    void setLoreLevel(const QString &level);
    QVariantMap loreData() const;
    bool walkthroughCompleted() const;
    void setWalkthroughCompleted(bool completed);
    bool reduceMotion() const { return m_reduceMotion; }
    void setReduceMotion(bool reduce);
    bool completionSoundEnabled() const { return m_completionSoundEnabled; }
    void setCompletionSoundEnabled(bool enabled);
    bool notificationsEnabled() const { return m_notificationsEnabled; }
    void setNotificationsEnabled(bool enabled);
    QVariantList chronicleEntries() const { return m_chronicleEntries; }

    bool sandboxMode() const { return m_sandboxMode; }
    void setSandboxMode(bool enabled);
    QStringList unlockedKeys() const { return m_unlockedKeys; }
    double gateLiveHours() const { return m_gateLiveSecs / 3600.0; }
    double gateLogHours() const { return m_gateLogSecs / 3600.0; }

    QVariantList views() const { return m_views; }
    QString activeViewQuery() const { return m_activeViewQuery; }
    void setActiveViewQuery(const QString &query);
    QString activeViewName() const { return m_activeViewName; }
    void setActiveViewName(const QString &name);
    QVariantList shakhas() const { return m_shakhas; }
    QVariantList routines() const { return m_routines; }
    int drishtiSlotLimit() const;
    int shakhaSlotLimit() const;
    int dinacharyaSlotLimit() const;

    bool mounaEnabled() const { return m_mounaEnabled; }
    void setMounaEnabled(bool enabled);
    QVariantList discoveries() const { return m_discoveries; }
    QVariantMap latestDiscovery() const { return m_latestDiscovery; }
    QVariantList mudras() const { return m_mudras; }
    int earnedMudraCount() const { return m_earnedMudraCount; }
    bool pustakaUnlocked() const;
    QVariantList pustakas() const { return m_pustakas; }

    // Playbook getters
    QVariantList playbookEntries() const { return m_playbookEntries; }
    QVariantMap tamasTip() const { return m_tamasTip; }
    Q_INVOKABLE bool recordChronicleEvent(const QString &eventType, const QVariantMap &context = {});
    Q_INVOKABLE bool deleteSkill(int skillId);

    // Dhyana Audio Sanctum getters
    QString activeAudioApp() const { return m_activeAudioApp; }
    void setActiveAudioApp(const QString &app);
    bool syncAudioWithDhyana() const { return m_syncAudioWithDhyana; }
    void setSyncAudioWithDhyana(bool sync);
    QString audioSummaryLabel() const;
    bool cliampInstalled() const { return m_cliampInstalled; }
    bool cliampRunning() const { return m_cliampRunning; }
    QString cliampState() const { return m_cliampState; }
    QString cliampTitle() const { return m_cliampTitle; }
    QString cliampArtist() const { return m_cliampArtist; }
    QString cliampAlbum() const { return m_cliampAlbum; }
    QString cliampPlaylist() const { return m_cliampPlaylist; }
    int cliampTrackIndex() const { return m_cliampTrackIndex; }
    int cliampTrackTotal() const { return m_cliampTrackTotal; }
    int cliampPositionSecs() const { return m_cliampPositionSecs; }
    int cliampDurationSecs() const { return m_cliampDurationSecs; }
    QString cliampFormattedProgress() const;
    int cliampVolumeDb() const { return m_cliampVolumeDb; }
    bool cliampShuffle() const { return m_cliampShuffle; }
    QString cliampRepeat() const { return m_cliampRepeat; }
    QString cliampProvider() const { return m_cliampProvider; }
    void setCliampProvider(const QString &provider);
    QString selectedCliampPlaylist() const { return m_selectedCliampPlaylist; }
    void setSelectedCliampPlaylist(const QString &playlistName);
    QString selectedCliampPlaylistId() const { return m_selectedCliampPlaylistId; }
    QString cliampPlaylistFilter() const { return m_cliampPlaylistFilter; }
    void setCliampPlaylistFilter(const QString &filter);
    QString cliampTrackFilter() const { return m_cliampTrackFilter; }
    void setCliampTrackFilter(const QString &filter);
    bool cliampLoading() const { return m_cliampLoading; }
    QString cliampLoadingStatus() const { return m_cliampLoadingStatus; }
    int cliampTotalPlaylistCount() const { return m_allCliampPlaylists.size(); }
    int cliampTotalTrackCount() const { return m_allCliampTracks.size(); }
    QVariantList cliampPlaylists() const { return m_cliampPlaylists; }
    QVariantList cliampTracks() const { return m_cliampTracks; }
    bool blanketInstalled() const { return m_blanketInstalled; }
    bool blanketPlaying() const { return m_blanketPlaying; }
    int blanketMasterVolume() const { return m_blanketMasterVolume; }
    int blanketActiveSoundCount() const;
    QString blanketActivePreset() const { return m_blanketActivePreset; }
    QVariantList blanketPresets() const { return m_blanketPresets; }
    QVariantList blanketSounds() const { return m_blanketSounds; }

    Q_INVOKABLE bool addTask(const QString &rawSpec);
    Q_INVOKABLE bool logCompletedTask(const QString &rawSpec);
    Q_INVOKABLE bool needsFocusPrompt(int taskId) const;
    Q_INVOKABLE bool needsFocusPromptForSelected() const;
    Q_INVOKABLE bool completeTask(int taskId);
    Q_INVOKABLE bool completeTaskWithFocus(int taskId, const QString &sourceMode, double value = 0.0);
    Q_INVOKABLE bool completeSelectedTask();
    Q_INVOKABLE bool claimPartialCredit(int taskId);
    Q_INVOKABLE bool claimSelectedPartialCredit();
    Q_INVOKABLE bool deleteTask(int taskId);
    Q_INVOKABLE bool deleteSelectedTask();
    Q_INVOKABLE bool undoLastEvent();
    Q_INVOKABLE bool toggleRestDay();
    Q_INVOKABLE void selectNext();
    Q_INVOKABLE void selectPrevious();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openFullApp();

    // Dhyana actions
    Q_INVOKABLE bool startQuestSession(int taskId);
    Q_INVOKABLE bool startSelectedQuestSession();
    Q_INVOKABLE bool startScreenSession(const QString &mode, int targetMinutes = 0, int taskId = -1);
    Q_INVOKABLE bool togglePauseSession();
    Q_INVOKABLE bool stopSession(int assignTaskId = -1, int overrideSecs = -1);
    Q_INVOKABLE bool trimSession(int sessionId, int newMinutes);
    Q_INVOKABLE bool assignSession(int sessionId, int taskId);
    Q_INVOKABLE bool logPastSession(int minutes, int taskId = -1);

    // Phase 2: Quest Arc & Director actions
    Q_INVOKABLE int addQuestArc(const QString &title, const QString &questType = "main", int xpReward = 100, qint64 expiresAt = 0);
    Q_INVOKABLE bool assignTaskToQuestArc(int taskId, int questId);
    Q_INVOKABLE bool deleteQuestArc(int questId);
    Q_INVOKABLE bool acceptDirectorOffer(int index = 0);
    Q_INVOKABLE bool dismissDirectorOffer(int index = 0);

    // Phase 3: Calibration, Rank-Up Trials, Skill Perks, Weekly Review, Markdown Export
    Q_INVOKABLE bool startRankTrial(int trialId = -1);
    Q_INVOKABLE bool setSkillPerk(const QString &skillName, int atLevel, const QString &reward);
    Q_INVOKABLE bool submitWeeklyReflection(const QString &reflection);
    Q_INVOKABLE bool submitMorningCheckin(int sleepScore, int energyScore, const QString &intention = QString());
    Q_INVOKABLE QString exportMarkdownJournal(const QString &targetPath = QString());

    // Dhyana Audio Sanctum: Cliamp + Blanket controls
    Q_INVOKABLE bool startCliampDaemon(const QString &provider = QString());
    Q_INVOKABLE bool stopCliampDaemon();
    Q_INVOKABLE bool cliampTogglePlay();
    Q_INVOKABLE bool cliampNext();
    Q_INVOKABLE bool cliampPrev();
    Q_INVOKABLE bool cliampStop();
    Q_INVOKABLE bool cliampSetVolume(int db);
    Q_INVOKABLE bool cliampSeekRelative(int deltaSecs);
    Q_INVOKABLE bool cliampSeekAbsolute(int targetSecs);
    Q_INVOKABLE bool cliampToggleShuffle();
    Q_INVOKABLE bool cliampCycleRepeat();
    Q_INVOKABLE bool cliampLoadPlaylist(const QString &playlistName);
    Q_INVOKABLE bool selectCliampPlaylist(const QString &playlistId, const QString &playlistName = QString(), const QString &provider = QString(), bool forceReload = false);
    Q_INVOKABLE bool cliampPlayPlaylistTrack(int rawIndex, const QString &pathOrUri = QString(), const QString &titleHint = QString(), const QString &artistHint = QString());
    Q_INVOKABLE bool refreshCliampProviderPlaylists();
    Q_INVOKABLE bool cliampPlayTrack(const QString &pathOrUri, const QString &titleHint = QString(), const QString &artistHint = QString());
    Q_INVOKABLE void refreshAudioState();

    Q_INVOKABLE bool blanketTogglePlay();
    Q_INVOKABLE bool blanketSetMasterVolume(int volumePct);
    Q_INVOKABLE bool blanketSetSoundVolume(const QString &soundId, int volumePct);
    Q_INVOKABLE bool blanketToggleSound(const QString &soundId);
    Q_INVOKABLE bool blanketApplyPreset(const QString &presetId);
    Q_INVOKABLE bool blanketResetAll();
    Q_INVOKABLE bool launchBlanketApp();

    // Suggested time queries
    Q_INVOKABLE int suggestedMinutesFor(int categoryId, const QString &difficulty) const;
    Q_INVOKABLE QString suggestionHintForInput(const QString &rawInput) const;

    // Stage 1: Unlocks helper
    Q_INVOKABLE bool hasUnlock(const QString &key) const;

    // Stage 2: Drishti (Views), Shakha (Branches), Dinacharya (Routines)
    Q_INVOKABLE bool addView(const QString &name, const QString &query);
    Q_INVOKABLE bool deleteView(int viewId);
    Q_INVOKABLE void applyView(int viewId);
    Q_INVOKABLE void clearActiveView();
    Q_INVOKABLE bool taskMatchesViewQuery(const QVariantMap &task, const QString &query) const;

    Q_INVOKABLE bool addShakha(const QString &name, int categoryId);
    Q_INVOKABLE bool reparentShakha(int shakhaId, int newCategoryId);
    Q_INVOKABLE bool deleteShakha(int shakhaId);

    Q_INVOKABLE bool addRoutine(const QString &title, const QString &scheduleType, int categoryId, int shakhaId = -1, const QString &difficulty = "med", int estimatedMinutes = 25);
    Q_INVOKABLE bool deleteRoutine(int routineId);
    Q_INVOKABLE bool syncRoutinesForDay(const QDate &day = QDate::currentDate());

    // Stage 3: Discoveries, Mudras, Pustaka, Teach
    Q_INVOKABLE bool evaluateDiscoveries(bool force = false);
    Q_INVOKABLE void evaluateMudras();
    Q_INVOKABLE void syncPustakas();
    Q_INVOKABLE QString exportPustakaMarkdown(int volume = 1, const QString &targetPath = QString());
    Q_INVOKABLE QString exportAdhyayaTemplate(int questId, const QString &targetPath = QString());
    Q_INVOKABLE bool importAdhyayaTemplate(const QString &sourcePath);

    // Playbook (Sutra) actions
    Q_INVOKABLE QVariantMap randomPlaybookTip(const QString &kind = QString(), const QString &guna = QString(), const QString &excludeId = QString());
    Q_INVOKABLE void shuffleTamasTip();
    Q_INVOKABLE bool togglePinPlaybookEntry(const QString &entryId);
    Q_INVOKABLE bool toggleMutePlaybookEntry(const QString &entryId);
    Q_INVOKABLE bool addPlaybookEntry(const QString &kind, const QString &title, const QString &body, const QString &source = QString(), const QString &guna = QStringLiteral("any"), const QString &tags = QString(), int quickDhyanaMins = 0, const QString &quickQuestTemplate = QString());
    Q_INVOKABLE bool deletePlaybookEntry(const QString &entryId);
    Q_INVOKABLE bool applyPlaybookQuickAction(const QString &entryId);

    // Git hook helpers (opt-in only)
    static bool installGitHook(const QString &repoPath, QString *messageOut = nullptr);
    static bool removeGitHook(const QString &repoPath, QString *messageOut = nullptr);
    static bool isGitHookInstalled(const QString &repoPath);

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
    void audioChanged();
    void themeSettingsChanged();
    void playbookChanged();
    void questCompletedMoment(int xpGained, bool rankedUp);
    void gateCeremonyTriggered(const QString &toRank, const QString &pigmentId);
    void pustakaSceneTriggered(int volume);

private:
    bool initDatabase();
    bool runMigrations();
    void initAudioSanctum();
    void pollCliampSocketState();
    void pollCliampPendingJob();
    QJsonObject sendCliampRpcRaw(const QJsonObject &requestObj, int timeoutMs = 400) const;
    bool submitCliampAsyncJob(const QString &operation, const QVariantMap &params, const QString &jobType);
    void handleCliampJobResult(const QJsonObject &jobObj);
    void applyCliampFilters();
    bool sendCliampOperation(const QString &operation, const QVariantMap &params = QVariantMap());
    void reloadCliampPlaylistsAndTracks();
    void rebuildBlanketSoundModels();
    void syncBlanketAudioEngine();
    void saveBlanketStateToGSettings();
    void loadBlanketStateFromGSettings();
    QString ensureBlanketSoundExtracted(const QString &soundId) const;
    QString cliampConfigDir() const;
    QString cliampSocketPath() const;
    void refreshDhyanaState();
    void rebuildGateProgress();
    void loadUnlocks();
    void unlockGateRewards(const QString &toRank);
    int countedGateSecsForRequired(int requiredSecs) const;
    void loadChronicleEntries();
    void reloadPlaybook();
    void refreshPhase3State(const QMap<QString, int> &attrMap, const Modifiers &mods);
    void refreshQuestArcsAndDirector(const QMap<QString, int> &attrMap, const Modifiers &mods);
    QString effectiveRankForLevel(int level) const;
    int ensureQuestArcByName(const QString &arcName);
    int computeSessionElapsedSecs(int sessionId, qint64 startedAt, qint64 endedAtOrNow) const;
    void setStatusMessage(const QString &msg);
    void setErrorMessage(const QString &msg);
    void sendDesktopNotification(const QString &title, const QString &body, const QString &urgency = QStringLiteral("normal")) const;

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
    QVariantList m_questTimeBreakdown;
    QVariantList m_questArcs;
    QVariantList m_directorOffers;
    QString m_gunaState = "Sattva";
    QString m_gunaSummary;
    int m_dailyDoneCount = 0;
    bool m_sattvaBonusActive = false;
    QString m_questStripSummary;
    int m_calibrationAccuracyPct = 0;
    int m_calibrationSampleCount = 0;
    int m_avgFocusedMins = 30;
    QString m_calibrationSummary;
    QVariantList m_rankTrials;
    QVariantList m_skillPerks;
    QVariantMap m_weeklyReview;
    QString m_capacityHint;
    bool m_sandboxMode = false;
    QStringList m_unlockedKeys;
    int m_gateLiveSecs = 0;
    int m_gateLogSecs = 0;
    QVariantList m_views;
    QString m_activeViewQuery;
    QString m_activeViewName;
    QVariantList m_shakhas;
    QVariantList m_routines;
    bool m_mounaEnabled = false;
    QVariantList m_discoveries;
    QVariantMap m_latestDiscovery;
    QVariantList m_mudras;
    int m_earnedMudraCount = 0;
    QVariantList m_pustakas;
    bool m_todayCheckedIn = false;
    int m_todaySleepScore = 0;
    int m_todayEnergyScore = 0;
    QString m_todayIntention;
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

    // Theme preset & accent settings
    QString m_themePreset = "omarchy";
    bool m_accentFollowsOmarchy = true;
    QString m_loreLevel = "full";
    bool m_walkthroughCompleted = false;
    bool m_reduceMotion = false;
    bool m_completionSoundEnabled = false;
    bool m_notificationsEnabled = true;
    int m_notifiedDhyanaSessionId = -1;
    QVariantList m_chronicleEntries;
    QVariantList m_playbookEntries;
    QVariantMap m_tamasTip;

    // Dhyana Audio Sanctum state (Cliamp + Blanket)
    QTimer m_audioPollTimer;
    QTimer m_cliampJobTimer;
    QString m_activeAudioApp = "cliamp";
    bool m_syncAudioWithDhyana = false;
    bool m_cliampInstalled = false;
    bool m_cliampRunning = false;
    QString m_cliampState = "offline";
    QString m_cliampTitle;
    QString m_cliampArtist;
    QString m_cliampAlbum;
    QString m_cliampPath;
    QString m_cliampPlaylist;
    int m_cliampTrackIndex = -1;
    int m_cliampTrackTotal = 0;
    int m_cliampPositionSecs = 0;
    int m_cliampDurationSecs = 0;
    int m_cliampVolumeDb = 0;
    bool m_cliampShuffle = false;
    QString m_cliampRepeat = "Off";
    QString m_cliampProvider = "spotify";
    QString m_selectedCliampPlaylist = "Recently Played";
    QString m_selectedCliampPlaylistId = "Recently Played";
    QString m_loadedCliampPlaylistKey;
    QString m_cliampPlaylistFilter;
    QString m_cliampTrackFilter;
    bool m_cliampLoading = false;
    QString m_cliampLoadingStatus;
    QString m_pendingCliampJobId;
    QString m_pendingCliampJobType;
    QString m_pendingJobProvider;
    QString m_pendingJobPlaylistId;
    QString m_pendingJobPlaylistName;
    int m_pendingTracksOffset = 0;
    QVariantList m_allCliampPlaylists;
    QVariantList m_allCliampTracks;
    QVariantList m_cliampPlaylists;
    QVariantList m_cliampTracks;
    QMap<QString, QVariantList> m_cachedProviderPlaylists;
    QMap<QString, QVariantList> m_cachedPlaylistTracks;

    bool m_blanketInstalled = false;
    bool m_blanketPlaying = false;
    int m_blanketMasterVolume = 75;
    QString m_blanketActivePreset = "custom";
    QMap<QString, int> m_blanketVolumes;
    QMap<QString, int> m_blanketPrevVolumes;
    QVariantList m_blanketPresets;
    QVariantList m_blanketSounds;
    QMap<QString, QObject *> m_blanketPlayers;
    QMap<QString, QObject *> m_blanketAudioOutputs;
};
