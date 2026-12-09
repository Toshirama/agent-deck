#pragma once

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>

class ClaudeSession;
class ProjectBinding;
class SessionManager;

// The user's tasks for the current chat, live from the shared TaskStore file
// that agents write through agent-deck-mcp: the chat's project store when it
// is bound to a project, else its own scratch store. Open tasks come
// first; checking one off queues a note for the agent's next turn.
class TaskModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
    Q_PROPERTY(int openCount READ openCount NOTIFY changed)
    Q_PROPERTY(QString project READ project NOTIFY projectChanged)
    Q_PROPERTY(QString projectRoot READ projectRoot NOTIFY projectChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, TitleRole, DetailRole, DoneRole, SourceRole };

    explicit TaskModel(SessionManager *manager, ProjectBinding *binding, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int openCount() const;
    // The chat's tasks file (empty when no chat is open); "project" stays
    // non-empty whenever tasks can be added.
    QString project() const { return m_file; }
    // The project folder the chat is bound to, empty when it is not.
    QString projectRoot() const { return m_root; }
    // Follows another chat (re-reads the binding too).
    void setSession(const QString &sessionId);
    QString file() const { return m_file; }

    Q_INVOKABLE void setDone(const QString &id, bool done);
    Q_INVOKABLE void add(const QString &title);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void clearDone();

signals:
    void changed();
    void projectChanged();

private:
    void repoint();
    void reload();
    void watch();

    SessionManager *m_manager;
    ProjectBinding *m_binding;
    ClaudeSession *m_session = nullptr;
    QString m_sessionId;
    QString m_root;
    QString m_file;
    QJsonArray m_tasks;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
