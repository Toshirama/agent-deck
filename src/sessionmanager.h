#pragma once

#include <QHash>
#include <QObject>
#include <QDateTime>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>

#include "claudesession.h"

class SessionIndex;

// Owns the open conversations. Switching chats keeps the others alive, so a
// session keeps working in the background while another one is on screen.
class SessionManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(ClaudeSession *current READ current NOTIFY currentChanged)
    Q_PROPERTY(QString currentId READ currentId NOTIFY currentIdChanged)
    Q_PROPERTY(QStringList runningIds READ runningIds NOTIFY runningChanged)
    Q_PROPERTY(bool claudeFound READ claudeFound CONSTANT)
    Q_PROPERTY(QString cliVersion READ cliVersion NOTIFY cliVersionChanged)
    // What the installed CLI offers, read once at startup (no tokens used):
    // models with their effort levels and fast-mode support, output styles,
    // agent types and the slash commands with descriptions.
    Q_PROPERTY(QVariantList models READ models NOTIFY cliInfoChanged)
    Q_PROPERTY(QStringList outputStyles READ outputStyles NOTIFY cliInfoChanged)
    Q_PROPERTY(QVariantList agentTypes READ agentTypes NOTIFY cliInfoChanged)
    Q_PROPERTY(QVariantList commands READ commands NOTIFY cliInfoChanged)
    // `claude auth status`: signed in, as whom, and until when.
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY authChanged)
    Q_PROPERTY(QDateTime loginExpires READ loginExpires NOTIFY authChanged)
    Q_PROPERTY(QString account READ account NOTIFY authChanged)
    Q_PROPERTY(bool loginNeeded READ loginNeeded NOTIFY authChanged)

public:
    explicit SessionManager(SessionIndex *index, QObject *parent = nullptr);
    ~SessionManager() override;
    // The mode a chat reopened from disk starts in (before its transcript's).
    QString resumeMode() const;
    // For tests: where ~/.claude/settings.json is looked up.
    void setSettingsHome(const QString &home) { m_settingsHome = home; }

    ClaudeSession *current() const { return m_current; }
    QString currentId() const { return m_current ? m_current->sessionId() : QString(); }
    QStringList runningIds() const;
    bool claudeFound() const { return !ClaudeSession::findClaude().isEmpty(); }
    QString cliVersion() const { return m_cliVersion; }
    QVariantList models() const { return m_cliInfo.value("models").toList(); }
    QStringList outputStyles() const { return m_cliInfo.value("available_output_styles").toStringList(); }
    QVariantList agentTypes() const { return m_cliInfo.value("agents").toList(); }
    QVariantList commands() const { return m_cliInfo.value("commands").toList(); }
    Q_INVOKABLE void loadCliInfo();
    bool loggedIn() const { return m_auth.value("loggedIn").toBool(); }
    QDateTime loginExpires() const { return QDateTime::fromString(m_auth.value("loginExpiresAt").toString(), Qt::ISODate); }
    QString account() const { return m_auth.value("email").toString(); }
    // Logged out, or the sign-in ends within three days.
    bool loginNeeded() const;
    Q_INVOKABLE void checkAuth();
    // `claude auth login` in a terminal (it opens the browser); the status
    // is checked again when that terminal closes.
    Q_INVOKABLE void login();

    // Opens a saved session from the chats list (a SessionIndex row).
    Q_INVOKABLE void open(const QVariantMap &session);
    Q_INVOKABLE void newSession(const QString &projectPath, const QString &model, const QString &permissionMode,
                                const QString &worktree = {});
    // Project folders seen in saved sessions, most recent first.
    Q_INVOKABLE QStringList recentProjects() const;
    // A copy of a chat that continues on its own (the CLI's --fork-session),
    // from its end or from just before one of its messages.
    Q_INVOKABLE void fork(const QVariantMap &session, const QString &beforeMessage = {});
    Q_INVOKABLE void forkCurrent(const QString &beforeMessage = {});
    // Moves a chat's transcript and sub-agent files to the desktop trash.
    Q_INVOKABLE bool trash(const QVariantMap &session);
    Q_INVOKABLE QString expandPath(const QString &path) const;

    // Extra CLI arguments for every new process (the task MCP server).
    void setExtraArgs(const QStringList &args) { m_extraArgs = args; }
    void setContextProvider(std::function<QString(const QString &)> provider) { m_context = std::move(provider); }

signals:
    void currentChanged();
    void currentIdChanged();
    void cliVersionChanged();
    void cliInfoChanged();
    void authChanged();
    void runningChanged();
    // Every session's records, for views that follow the current session.
    void recordSeen(ClaudeSession *session, const QJsonObject &record, const QString &parent, bool live);
    void sessionOpened(ClaudeSession *session);

private:
    QString m_settingsHome;
    ClaudeSession *adopt(ClaudeSession *session);
    void setCurrent(ClaudeSession *session);

    SessionIndex *m_index;
    QHash<QString, ClaudeSession *> m_sessions;
    QPointer<ClaudeSession> m_current;
    QStringList m_extraArgs;
    std::function<QString(const QString &)> m_context;
    QString m_cliVersion;
    QVariantMap m_cliInfo;
    QVariantMap m_auth;
    QTimer m_authTimer;
};
