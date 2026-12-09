#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

// Which project a chat belongs to, shared by the app and the MCP server.
//
// File <dataDirectory>/bindings.json:
//   {"sessions": {sessionId: {"root": "/path", "at": "ISO time"}},
//    "chats": {chatToken: sessionId}}
// (a plain string instead of the {root, at} object is read as root only).
// Every read goes to the file, so both processes see each other's changes.
// An unbound session keeps its tasks in a scratch store and its notes in the
// per-session notes file; attach() moves both into the project.
class ProjectBinding : public QObject {
    Q_OBJECT
public:
    // dataDirectory replaces ~/.local/share/agent-deck (for tests).
    explicit ProjectBinding(const QString &dataDirectory = {}, QObject *parent = nullptr);

    QString projectFor(const QString &sessionId) const;
    QString sessionForChat(const QString &token) const;
    void setChat(const QString &token, const QString &sessionId);
    void forgetChat(const QString &token);

    // Binds the session and moves its scratch tasks and notes into the project.
    Q_INVOKABLE void attach(const QString &sessionId, const QString &root);
    Q_INVOKABLE void detach(const QString &sessionId);
    // Gives toSession the same project as fromSession (forks, new ids).
    void copy(const QString &fromSession, const QString &toSession);
    // Distinct roots, most recently attached first, then the roots of older
    // central task files that still hold tasks.
    Q_INVOKABLE QStringList recentProjects() const;

    // Where this session's tasks and notes live now (empty for an unsafe id).
    QString storePathFor(const QString &sessionId) const;
    QString notesPathFor(const QString &sessionId) const;
    // The store of the session a chat token belongs to; empty if the token
    // is empty or has no session (callers then fall back to the cwd store).
    QString storePathForChat(const QString &token) const;

    // The git root at or above path, else the cleaned path itself.
    Q_INVOKABLE static QString resolveRoot(const QString &path);

signals:
    void bindingChanged(const QString &sessionId);

private:
    QJsonObject load() const;
    bool save(const QJsonObject &data) const;
    static QString rootOf(const QJsonValue &entry);
    void mergeScratch(const QString &sessionId, const QString &root);

    QString m_directory;
    QString m_file;
};
