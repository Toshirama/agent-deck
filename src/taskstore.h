#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

// Tasks for the user, kept per project folder in
// ~/.local/share/agent-deck/tasks/<hash>.json and shared by the app, the MCP
// server the agents call, and the prompt hook for terminal sessions.
//
// File: {"project": "/path", "tasks": [{id, title, detail, done, source,
// created, changed}], "notes": [{id, title, change}]}. `notes` holds the
// user's check-offs that no agent has been told about yet.
class TaskStore {
public:
    explicit TaskStore(const QString &project, const QString &directory = {});

    QString project() const { return m_project; }
    QString path() const { return m_path; }

    QJsonArray tasks() const;
    QString add(const QString &title, const QString &detail, const QString &source);
    bool update(const QString &id, const QJsonObject &changes, const QString &by, QString *error = nullptr);
    bool remove(const QString &id);

    // Pending check-offs as one sentence for the agent, then forgets them.
    QString takeNotes();
    bool hasNotes() const;

    static QString defaultDirectory();
    static QString fileFor(const QString &project, const QString &directory = {});

private:
    QJsonObject load() const;
    bool save(const QJsonObject &data) const;

    QString m_project;
    QString m_path;
};
