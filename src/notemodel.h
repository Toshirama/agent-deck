#pragma once

#include <QObject>
#include <QTimer>

#include "projectbinding.h"
#include <QTimer>

class ClaudeSession;
class ProjectBinding;
class SessionManager;

// The user's own notes on next steps for the current chat, a plain Markdown
// file: the project's notes file when the chat is bound to a project, else
// one per session in ~/.local/share/agent-deck/notes/sessions/.
// Typing saves after a short pause; switching chats saves at once.
class NoteModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QString project READ project NOTIFY projectChanged)
    Q_PROPERTY(QString projectRoot READ projectRoot NOTIFY projectChanged)
    Q_PROPERTY(QString sessionId READ sessionId NOTIFY projectChanged)
    Q_PROPERTY(bool saved READ saved NOTIFY savedChanged)

public:
    explicit NoteModel(SessionManager *manager, ProjectBinding *binding, QObject *parent = nullptr);
    ~NoteModel() override;

    QString text() const { return m_text; }
    void setText(const QString &text);
    QString project() const { return m_project; }
    bool saved() const { return !m_dirty; }
    // The project folder the chat is bound to, empty when it is not.
    QString projectRoot() const { return m_binding && !m_sessionId.isEmpty() ? m_binding->projectFor(m_sessionId) : QString(); }
    QString sessionId() const { return m_sessionId; }
    void setSession(const QString &sessionId, const QString &project);
    // The CLI gave the open session a new id (fork, /clear): its notes follow.
    void renameSession(const QString &oldId, const QString &newId);
    QString file() const { return m_file; }

    Q_INVOKABLE void save();

signals:
    void textChanged();
    void projectChanged();
    void savedChanged();

private:
    QString fileFor(const QString &sessionId) const;
    void load();

    SessionManager *m_manager;
    ProjectBinding *m_binding;
    ClaudeSession *m_session = nullptr;
    QString m_project;
    QString m_sessionId;
    QString m_file;
    QString m_text;
    bool m_dirty = false;
    QTimer m_debounce;
};
