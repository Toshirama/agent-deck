#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QLockFile>
#include <QString>

// Tasks for the user, kept per project in <root>/.agent-deck/tasks.json when
// the root is a git repo, else in ~/.local/share/agent-deck/tasks/<hash>.json;
// chats without a project use ~/.local/share/agent-deck/scratch/<id>.json.
// Shared by the app, the MCP server the agents call, and the prompt hook for
// terminal sessions.
//
// File: {"project": "/path", "tasks": [{id, title, detail, done, source,
// created, changed}], "notes": [{id, title, change}]}. `notes` holds the
// user's check-offs that no agent has been told about yet.
// The app and every agent's agent-deck-mcp change the same files; each
// read-modify-write holds one of these, so no change is lost. A lock left by
// a crashed process goes stale after a few seconds.
struct FileLock {
    explicit FileLock(const QString &path);
    QLockFile lock;
    bool locked = false;
};

class TaskStore {
public:
    // The store for a folder in the central directory (the fallback for a cwd).
    explicit TaskStore(const QString &project, const QString &directory = {});
    // The store in an explicit file.
    static TaskStore atPath(const QString &path, const QString &project = {});

    QString project() const { return m_project; }
    QString path() const { return m_path; }

    QJsonArray tasks() const;
    QString add(const QString &title, const QString &detail, const QString &source);
    bool update(const QString &id, const QJsonObject &changes, const QString &by, QString *error = nullptr);
    bool remove(const QString &id);

    // Pending check-offs as one sentence for the agent, then forgets them.
    QString takeNotes();
    bool hasNotes() const;

    // Takes over another store's tasks (ids already here are skipped) and its
    // pending check-offs. The caller removes the other file afterwards.
    bool mergeFrom(const TaskStore &other);
    // Deletes the store file and its lock.
    bool removeFile();

    static QString defaultDirectory();
    static QString fileFor(const QString &project, const QString &directory = {});
    // A git repo (a .git dir or file) keeps its data in <root>/.agent-deck/.
    static bool isRepo(const QString &root);
    static QString projectStorePath(const QString &root, const QString &centralDirectory = {});
    static QString projectNotesPath(const QString &root, const QString &centralDirectory = {});
    // Empty for an unsafe id. dataDirectory replaces ~/.local/share/agent-deck.
    static QString scratchPath(const QString &sessionId, const QString &dataDirectory = {});
    // Adds .agent-deck/ to <root>/.git/info/exclude once; false if not needed or not possible.
    static bool ensureExcluded(const QString &root);

private:
    QJsonObject load() const;
    bool save(const QJsonObject &data) const;

    QString m_project;
    QString m_path;
};
