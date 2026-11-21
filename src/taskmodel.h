#pragma once

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>

class SessionManager;

// The user's tasks for the current session's project, live from the shared
// TaskStore file that agents write through agent-deck-mcp. Open tasks come
// first; checking one off queues a note for the agent's next turn.
class TaskModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
    Q_PROPERTY(int openCount READ openCount NOTIFY changed)
    Q_PROPERTY(QString project READ project NOTIFY projectChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, TitleRole, DetailRole, DoneRole, SourceRole };

    explicit TaskModel(SessionManager *manager, const QString &directory = {}, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int openCount() const;
    QString project() const { return m_project; }
    void setProject(const QString &project);

    Q_INVOKABLE void setDone(const QString &id, bool done);
    Q_INVOKABLE void add(const QString &title);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void clearDone();

signals:
    void changed();
    void projectChanged();

private:
    void reload();
    void watch();

    SessionManager *m_manager;
    QString m_directory;
    QString m_project;
    QString m_file;
    QJsonArray m_tasks;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
