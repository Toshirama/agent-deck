#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QHash>
#include <QTimer>

// What agent-deck knows about one saved Claude Code session, read from its
// JSONL transcript under ~/.claude/projects/<encoded-cwd>/<id>.jsonl.
struct SessionInfo {
    QString id;
    QString filePath;
    QString title;        // custom-title, else ai-title, else the last prompt
    QString lastPrompt;
    QString projectPath;  // the session's cwd
    QDateTime modified;
    qint64 size = 0;

    // Reads one transcript. Returns an info without an id when the file holds
    // no conversation (hook-only or empty files Claude sometimes leaves).
    static SessionInfo read(const QString &path);
};

// All saved sessions, sorted so that projects with the newest activity come
// first and, inside a project, the newest session comes first. QML groups the
// list into sections by `project`.
class SessionIndex : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, TitleRole, ProjectRole, ProjectPathRole, ModifiedRole,
                AgeRole, ActiveRole, FilePathRole, LastPromptRole };

    explicit SessionIndex(const QString &projectsRoot = {}, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    bool scanning() const { return m_scanning; }

    Q_INVOKABLE void rescan();
    Q_INVOKABLE QVariantMap get(int row) const;
    // A short "5 min", "3 h", "2 d" age that QML re-reads on the clock tick.
    static QString ageText(const QDateTime &when, const QDateTime &now);

    QList<SessionInfo> sessions() const { return m_all; }

signals:
    void countChanged();
    void filterChanged();
    void scanningChanged();

private:
    void applyResult(const QList<SessionInfo> &infos);
    void rebuildVisible();
    void watchDirectories();

    QString m_root;
    QString m_filter;
    QList<SessionInfo> m_all;
    QList<SessionInfo> m_visible;
    QHash<QString, SessionInfo> m_cache;  // by path, reused while mtime and size match
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QTimer m_clock;
    QFutureWatcher<QList<SessionInfo>> m_future;
    bool m_scanning = false;
    bool m_rescanQueued = false;
};
