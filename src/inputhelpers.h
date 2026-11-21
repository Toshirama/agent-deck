#pragma once

#include <QString>
#include <QtGlobal>

// The development switches (AGENT_DECK_*: feed records, send prompts,
// answer permission cards, drive keys, take screenshots) exist only in dev
// and test builds; a release build ignores the environment for them.
#ifdef AGENT_DECK_DEVHOOKS
inline QString devEnv(const char *name, const QString &fallback = {}) { return qEnvironmentVariable(name, fallback); }
inline bool devEnvSet(const char *name) { return qEnvironmentVariableIsSet(name); }
inline int devEnvInt(const char *name) { return qEnvironmentVariableIntValue(name); }
#else
inline QString devEnv(const char *, const QString &fallback = {}) { return fallback; }
inline bool devEnvSet(const char *) { return false; }
inline int devEnvInt(const char *) { return 0; }
#endif

#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>

// The prompt history the terminal keeps in ~/.claude/history.jsonl, shared:
// prompts sent here are written there too, so Up arrow recalls the same
// lines in both.
class PromptHistory : public QObject {
    Q_OBJECT
public:
    explicit PromptHistory(const QString &file = {}, QObject *parent = nullptr);

    // Newest first, without repeats, for one project folder.
    Q_INVOKABLE QStringList prompts(const QString &project) const;
    // Newest first, across all projects, containing `query`.
    Q_INVOKABLE QStringList search(const QString &query, int limit = 50) const;
    Q_INVOKABLE void add(const QString &text, const QString &project, const QString &sessionId);

private:
    QString m_file;
};

// Files of a project for @-mention completion: git's view of the tree
// (tracked plus untracked, ignores respected) or, outside git, a walk that
// skips the usual build and dependency folders.
class FileIndex : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    Q_INVOKABLE QStringList match(const QString &project, const QString &query, int limit = 12);
    static QStringList listFiles(const QString &project);
    static int score(const QString &path, const QString &query);

private:
    QHash<QString, QStringList> m_files;
    QHash<QString, qint64> m_loaded;   // when, to refresh after a while
};

// The playful words the CLI's spinner shows while Claude works ("Flibbertigibbeting…").
// The CLI's own list ships with the app; `spinnerVerbs` in ~/.claude/settings.json
// ({"mode": "append"|"replace", "verbs": [...]}) changes it as in the terminal.
QStringList spinnerVerbs(const QString &settingsFile = {});

// Agent replies are untrusted: this keeps their Markdown to text and links.
// sanitize() escapes raw HTML and turns images into plain links outside code,
// so a reply can't load anything by being shown. check() decides what a
// clicked link may do: "ask" (web, shown with its real address first),
// "open" (a file inside the project), or "block".
class LinkGuard : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE static QString sanitize(const QString &markdown);
    Q_INVOKABLE static QString check(const QString &url, const QString &project);
    // Opens a link after check(); asks first through confirmRequested.
    Q_INVOKABLE void activate(const QString &url, const QString &project);
    Q_INVOKABLE void open(const QString &url);
signals:
    void confirmRequested(const QString &url);
    void blocked(const QString &url);
};

// Runs git safely in folders an agent controls: a repository's own config
// could otherwise run programs (core.fsmonitor, hooks, diff/textconv
// drivers). Command-line -c settings override the repo's, and the
// environment loses anything that points git elsewhere.
void startGit(QProcess &git, const QStringList &arguments);

// A file name taken from transcript data (session id, backup name) may only
// be one plain name: no slashes, no "..", nothing that leaves its folder.
bool isSafeFileName(const QString &name);
