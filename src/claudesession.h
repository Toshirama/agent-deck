#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QImage>
#include <QProcess>
#include <QTimer>
#include <functional>

#include "chatmodel.h"

// One Claude Code conversation, driven through the installed `claude` CLI in
// stream-json mode. The process starts on the first message and stays alive
// between turns; permission questions arrive as control requests on stdout
// and are answered on stdin. Past turns are read from the session's JSONL
// transcript with the same record handling as live events.
class ClaudeSession : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString sessionId READ sessionId NOTIFY sessionIdChanged)
    Q_PROPERTY(QString projectPath READ projectPath CONSTANT)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QString model READ model NOTIFY infoChanged)
    Q_PROPERTY(QString permissionMode READ permissionMode NOTIFY infoChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QString activity READ activity NOTIFY stateChanged)
    // False while the activity asks for you (waiting, stopping): the chat then
    // shows it as is, without mixing in the spinner's playful words.
    Q_PROPERTY(bool activityPlayful READ activityPlayful NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool runningElsewhere READ runningElsewhere NOTIFY stateChanged)
    Q_PROPERTY(ChatModel *chat READ chat CONSTANT)
    Q_PROPERTY(int contextTokens READ contextTokens NOTIFY usageChanged)
    Q_PROPERTY(double fiveHourUsage READ fiveHourUsage NOTIFY usageChanged)
    Q_PROPERTY(double weekUsage READ weekUsage NOTIFY usageChanged)
    // The CLI's guess at your next prompt, shown greyed in the empty input box.
    Q_PROPERTY(QString suggestion READ suggestion NOTIFY suggestionChanged)
    // Images waiting to go out with the next message, as data: URLs.
    Q_PROPERTY(QStringList attachments READ attachments NOTIFY attachmentsChanged)
    Q_PROPERTY(bool hasShellContext READ hasShellContext NOTIFY shellContextChanged)
    // Chosen in agent-deck's pickers; empty means the CLI's own setting.
    Q_PROPERTY(QString modelChoice READ modelChoice NOTIFY infoChanged)
    Q_PROPERTY(QString effort READ effort NOTIFY infoChanged)
    Q_PROPERTY(bool fastMode READ fastMode NOTIFY infoChanged)
    Q_PROPERTY(QString outputStyle READ outputStyle NOTIFY infoChanged)
    // Background shell tasks and monitors: [{id, description, type, status,
    // started, ended, summary, outputFile}], newest first.
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY tasksChanged)
    Q_PROPERTY(int runningTasks READ runningTasks NOTIFY tasksChanged)
    // Set while the session works in a git worktree (EnterWorktree or -w).
    Q_PROPERTY(QString worktreePath READ worktreePath NOTIFY infoChanged)
    Q_PROPERTY(QString worktreeBranch READ worktreeBranch NOTIFY infoChanged)
    Q_PROPERTY(QString gitBranch READ gitBranch NOTIFY infoChanged)
    // The bell: a desktop notification when a turn ends while agent-deck
    // is not the focused window. Remembered per chat.
    Q_PROPERTY(bool bell READ bell WRITE setBell NOTIFY bellChanged)

public:
    struct Options {
        QString sessionId;
        QString projectPath;
        QString model;           // empty = the CLI's default
        QString permissionMode;  // empty = the CLI's default
        bool resume = false;     // continue an existing transcript
        QStringList extraArgs;   // e.g. --mcp-config, added by the manager
        QString forkFrom;        // start as a fork of this session (--fork-session)
        QString resumeAt;        // with resume or forkFrom: continue after this message
    };

    explicit ClaudeSession(const Options &options, QObject *parent = nullptr);
    ~ClaudeSession() override;

    QString sessionId() const { return m_options.sessionId; }
    QString projectPath() const { return m_options.projectPath; }
    // Names this chat to the agent-deck MCP server (env AGENT_DECK_CHAT).
    QString chatToken() const { return m_chatToken; }
    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QString model() const { return m_model; }
    QString permissionMode() const { return m_permissionMode; }
    bool busy() const { return m_busy; }
    bool running() const { return m_process.state() != QProcess::NotRunning; }
    QString activity() const { return m_activity; }
    QString error() const { return m_error; }
    bool runningElsewhere() const { return m_runningElsewhere; }
    void setRunningElsewhere(bool value);
    // Watches the transcript while this app is not running the session: if
    // it still grows, another process (a terminal) is writing to it.
    void watchForOtherWriter(const QString &transcript);
    ChatModel *chat() { return &m_chat; }
    int contextTokens() const { return m_contextTokens; }
    double fiveHourUsage() const { return m_fiveHour; }
    double weekUsage() const { return m_week; }
    QString suggestion() const { return m_suggestion; }
    bool activityPlayful() const {
        return m_busy && m_activity != tr("Waiting for you") && m_activity != tr("Stopping…");
    }
    Q_INVOKABLE void clearSuggestion();

    // Replays a JSONL transcript into the chat (and the agent graph).
    void loadTranscript(const QString &path);
    // Feeds one record from stdout or the transcript. Public for tests.
    void handleRecord(const QJsonObject &record, bool live);

    Q_INVOKABLE void send(const QString &text);
    // Opens foot in a folder and runs a command given as separate words,
    // leaving the window open to read the result.
    static void openTerminal(const QString &folder, const QStringList &footArgs, const QStringList &command,
                             QProcess *process = nullptr);
    // Attaches the clipboard's image to the next message, like Ctrl+V in the
    // CLI. Returns false when the clipboard holds no image.
    Q_INVOKABLE bool pasteImage();
    // Drops: images attach, anything else returns false (inserted as @path).
    Q_INVOKABLE bool attachFile(const QString &path);
    // "!command": runs in the project folder; output goes with the next message.
    Q_INVOKABLE void runShell(const QString &command);
    bool hasShellContext() const { return !m_shellContext.isEmpty(); }
    Q_INVOKABLE bool attachImage(const QImage &image);
    Q_INVOKABLE void removeAttachment(int index);
    QStringList attachments() const;
    Q_INVOKABLE void interrupt();
    // Answers an inline Choice row (e.g. after /clear).
    Q_INVOKABLE void choose(int row, const QString &action);
    // decision: "allow", "always" or "deny". For AskUserQuestion, `answers`
    // maps each question's text to the chosen label(s).
    Q_INVOKABLE void respond(int row, const QString &decision, const QVariantMap &answers = {});
    Q_INVOKABLE void stop();
    // Rewind points: the user's messages, newest first, as
    // [{uuid, text, row}]. Only messages the CLI knows by id are listed.
    Q_INVOKABLE QVariantList checkpoints() const;
    // Asks what restoring files to before `uuid` would change; answers
    // with rewindPreview().
    Q_INVOKABLE void previewRewind(const QString &uuid);
    Q_INVOKABLE void rewindFiles(const QString &uuid);
    // Drops the conversation from that message on and returns its text, so
    // it can be edited and sent again (Esc Esc in the CLI).
    Q_INVOKABLE QString rewindConversation(const QString &uuid);
    QString parentOf(const QString &uuid) const;
    // Switches the permission mode, live if the process runs, else for the
    // next start. cycleMode() steps through them like Shift+Tab in the CLI.
    Q_INVOKABLE void setPermissionMode(const QString &mode);
    Q_INVOKABLE void cycleMode();
    // Model, effort, fast mode and output style switch live while the
    // process runs (set_model / apply_flag_settings), else at its start.
    Q_INVOKABLE void setModel(const QString &model);
    Q_INVOKABLE void setEffort(const QString &level);
    Q_INVOKABLE void setFastMode(bool on);
    Q_INVOKABLE void setOutputStyle(const QString &style);
    Q_INVOKABLE void renameSession(const QString &title);
    QString modelChoice() const { return m_options.model; }
    QString effort() const { return m_flags.value("effortLevel").toString(); }
    bool fastMode() const { return m_flags.value("fastMode").toBool(); }
    QString outputStyle() const { return m_flags.value("outputStyle").toString(); }
    // Asks the CLI; answers arrive as settingsReceived / mcpStatusReceived.
    Q_INVOKABLE void requestSettings();
    Q_INVOKABLE void requestMcpStatus();
    Q_INVOKABLE void mcpToggle(const QString &server, bool enabled);
    Q_INVOKABLE void mcpReconnect(const QString &server);
    QVariantList tasks() const;
    int runningTasks() const;
    Q_INVOKABLE void stopTask(const QString &id);
    // The last lines a background task wrote.
    Q_INVOKABLE QString taskOutput(const QString &id, int lines = 30) const;
    QString worktreePath() const { return m_worktreePath; }
    QString worktreeBranch() const { return m_worktreeBranch; }
    QString gitBranch() const { return m_gitBranch; }
    Q_INVOKABLE void refreshGitBranch();
    bool bell() const { return m_bell; }
    void setBell(bool on);
    static QStringList cycleOrder() { return {"default", "acceptEdits", "plan", "auto"}; }

    // Called before each message; returned text goes ahead of the message
    // for the agent but stays out of the chat bubble.
    void setContextProvider(std::function<QString(const QString &sessionId)> provider) { m_context = std::move(provider); }

    static QString findClaude();
    QStringList arguments() const;

signals:
    void titleChanged();
    // /clear makes the CLI start a new session; later resumes must use it.
    void sessionIdChanged(const QString &oldId);
    void infoChanged();
    void stateChanged();
    // Every record, live or replayed, for views beyond the chat. `parent` is
    // the tool_use id of the Agent call that owns the record, empty for the
    // main agent.
    void recordSeen(const QJsonObject &record, const QString &parent, bool live);
    void turnFinished(const QJsonObject &result);
    void usageChanged();
    void suggestionChanged();
    void rewindPreview(const QString &uuid, bool canRewind, const QStringList &files, int insertions, int deletions,
                       const QString &error);
    void filesRewound(bool ok, const QString &error);
    void settingsReceived(const QVariantMap &settings);
    void tasksChanged();
    void bellChanged();
    void mcpStatusReceived(const QVariantList &servers);
    void attachmentsChanged();
    void shellContextChanged();
    // A message the user sent (for the prompt history).
    void prompted(const QString &text);
    void loginRequested();

private:
    void start();
    void write(const QJsonObject &message);
    void readOutput();
    void setBusy(bool busy, const QString &activity = {});
    void setError(const QString &error);
    void handleAssistant(const QJsonObject &message);
    void handleUser(const QJsonObject &record, const QJsonObject &message);
    void handleStreamEvent(const QJsonObject &event, const QString &messageId);
    void handleControlRequest(const QJsonObject &record);
    void handleControlResponse(const QJsonObject &response);

    Options m_options;
    QString m_title;
    QString m_model;
    QString m_permissionMode;
    QString m_activity;
    QString m_error;
    QString m_suggestion;
    mutable QHash<QString, QString> m_taskOutputs;  // task id -> its output file, once found
    // Sub-agents' ordinary (not backgrounded) commands also report task_started; not shown as tasks.
    QSet<QString> m_foregroundTasks;
    bool m_busy = false;
    bool m_runningElsewhere = false;
    QString m_transcript;
    qint64 m_transcriptSize = -1;
    QTimer *m_writerCheck = nullptr;
    bool m_resumeNext = false;
    QProcess m_process;
    QString m_chatToken;
    QByteArray m_buffer;
    ChatModel m_chat;
    int m_requestCounter = 0;
    bool m_pendingClear = false;
    QString m_shellContext;
    int m_thinkingRow = -1;
    QString m_lastUuid;       // the newest main-thread record, parent of the next message
    QHash<QString, QString> m_rewindRequests;  // request id -> user message uuid
    QJsonObject m_flags;      // effortLevel, fastMode, outputStyle
    QString m_pendingTitle;
    QList<QVariantMap> m_tasks;
    QString m_worktreePath, m_worktreeBranch, m_gitBranch;
    QString m_exitWorktreeCall;
    bool m_bell = false;
    void notifyDesktop(const QString &title, const QString &body);
    QVariantMap *task(const QString &id);
    bool handleTaskRecord(const QJsonObject &record);
    void request(const QString &prefix, const QJsonObject &body);
    void applyFlag(const QString &key, const QJsonValue &value);
    QStringList m_terminalOnly{"login", "logout", "doctor", "color", "focus", "send-to-project", "reload-plugins", "vim", "terminal-setup"};
    bool handleLocalCommand(const QString &text);
    void appendChoice(const QString &text, const QList<QPair<QString, QString>> &options);
    int m_contextTokens = 0;
    double m_fiveHour = -1;
    double m_week = -1;
    std::function<QString(const QString &)> m_context;
    struct Attachment {
        QString mediaType;
        QByteArray base64;
    };
    QList<Attachment> m_attachments;
};
