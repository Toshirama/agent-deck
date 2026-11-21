#pragma once

#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

class ClaudeSession;
class SessionManager;

// Files the current session's agents edited or wrote, with a unified diff
// for each. The "before" side is the file as the first change found it
// (the edit result's originalFile, so later commits do not hide changes),
// else the earliest copy in Claude's file history, else git HEAD.
class ChangedFiles : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QString selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(QVariantList diffLines READ diffLines NOTIFY selectedChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    struct Entry {
        QString path;      // absolute
        QString agent;     // who changed it last
        int edits = 0;
        int added = 0;
        int removed = 0;
        QString status = "modified";  // modified | new | deleted | unchanged
        QString diff;
        // Content before the session's first change, from that change's
        // tool result (originalFile). Unknown until the result arrives.
        bool baselineKnown = false;
        bool baselineExists = false;
        QByteArray baseline;
    };

    enum Role { PathRole = Qt::UserRole + 1, NameRole, DirRole, AgentRole, EditsRole, AddedRole, RemovedRole, StatusRole };

    explicit ChangedFiles(SessionManager *manager, const QString &claudeHome = {}, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString selected() const { return m_selected; }
    QVariantList diffLines() const;
    bool busy() const { return m_busy; }

    Q_INVOKABLE void select(const QString &path);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openInEditor(const QString &path) const;
    Q_INVOKABLE int indexOf(const QString &path) const;

    // Feeds a record from the session or one of its sub-agents.
    void handle(ClaudeSession *session, const QJsonObject &record, const QString &agent);

    // Unified diff of `before` (may be empty for a new file) against `after`.
    static QString unifiedDiff(const QByteArray &before, bool beforeExists, const QString &afterPath, int *added,
                               int *removed);

signals:
    void countChanged();
    void selectedChanged();
    void busyChanged();

private:
    struct SessionFiles {
        QList<Entry> entries;
        QString transcript;
        QSet<QString> toolUses;  // a sync sub-agent's edit arrives twice
    };
    SessionFiles &files(ClaudeSession *session);
    void show(ClaudeSession *session);

    SessionManager *m_manager;
    QString m_claudeHome;
    QHash<ClaudeSession *, SessionFiles> m_sessions;
    QPointer<ClaudeSession> m_shown;
    QList<Entry> m_view;
    QString m_selected;
    QTimer m_debounce;
    QFutureWatcher<QList<Entry>> m_future;
    bool m_busy = false;
};
