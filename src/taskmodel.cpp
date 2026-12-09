#include "taskmodel.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <algorithm>

#include "claudesession.h"
#include "projectbinding.h"
#include "sessionmanager.h"
#include "taskstore.h"

TaskModel::TaskModel(SessionManager *manager, ProjectBinding *binding, QObject *parent)
    : QAbstractListModel(parent), m_manager(manager), m_binding(binding) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120);
    connect(&m_debounce, &QTimer::timeout, this, [this] { reload(); watch(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    if (binding)
        connect(binding, &ProjectBinding::bindingChanged, this, [this](const QString &sid) {
            if (sid == m_sessionId)
                repoint();
        });
    if (manager)
        connect(manager, &SessionManager::currentChanged, this, [this] {
            if (m_session)
                disconnect(m_session, nullptr, this, nullptr);
            m_session = m_manager->current();
            if (m_session)
                connect(m_session, &ClaudeSession::sessionIdChanged, this, [this] { setSession(m_session->sessionId()); });
            setSession(m_session ? m_session->sessionId() : QString());
        });
}

void TaskModel::setSession(const QString &sessionId) {
    m_sessionId = sessionId;
    repoint();
}

void TaskModel::repoint() {
    const QString file = m_binding && !m_sessionId.isEmpty() ? m_binding->storePathFor(m_sessionId) : QString();
    const QString root = file.isEmpty() ? QString() : m_binding->projectFor(m_sessionId);
    if (file == m_file && root == m_root)
        return;
    m_file = file;
    m_root = root;
    emit projectChanged();
    reload();
    watch();
}

void TaskModel::watch() {
    // Saving renames a new file over the old one, which ends a file watch, so
    // the directory is watched too and the file re-armed after each change.
    // A directory that does not exist yet (<repo>/.agent-deck) is replaced by
    // the nearest one that does, so the first save is seen.
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (m_file.isEmpty())
        return;
    QDir dir = QFileInfo(m_file).dir();
    while (!dir.exists() && dir.cdUp()) {}
    m_watcher.addPath(dir.path());
    if (QFileInfo::exists(m_file))
        m_watcher.addPath(m_file);
}

void TaskModel::reload() {
    QJsonArray tasks = m_file.isEmpty() ? QJsonArray() : TaskStore::atPath(m_file, m_root).tasks();
    QList<QJsonObject> sorted;
    for (const auto &v : tasks)
        sorted << v.toObject();
    // Open tasks first, each group in the order it was created.
    std::stable_sort(sorted.begin(), sorted.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return !a.value("done").toBool() && b.value("done").toBool();
    });
    QJsonArray ordered;
    for (const auto &t : sorted)
        ordered.append(t);
    if (ordered == m_tasks)
        return;
    beginResetModel();
    m_tasks = ordered;
    endResetModel();
    emit changed();
}

int TaskModel::openCount() const {
    return int(std::count_if(m_tasks.begin(), m_tasks.end(), [](const QJsonValue &v) { return !v.toObject().value("done").toBool(); }));
}

void TaskModel::setDone(const QString &id, bool done) {
    if (m_file.isEmpty())
        return;
    TaskStore::atPath(m_file, m_root).update(id, {{"done", done}}, "user");
    reload();
}

void TaskModel::add(const QString &title) {
    if (m_file.isEmpty() || title.trimmed().isEmpty())
        return;
    TaskStore::atPath(m_file, m_root).add(title, {}, "user");
    reload();
    watch();
}

void TaskModel::remove(const QString &id) {
    if (m_file.isEmpty())
        return;
    TaskStore::atPath(m_file, m_root).remove(id);
    reload();
}

void TaskModel::clearDone() {
    for (const auto &v : std::as_const(m_tasks))
        if (v.toObject().value("done").toBool())
            TaskStore::atPath(m_file, m_root).remove(v.toObject().value("id").toString());
    reload();
}

int TaskModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_tasks.size();
}

QVariant TaskModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_tasks.size())
        return {};
    const auto t = m_tasks.at(index.row()).toObject();
    switch (role) {
    case IdRole: return t.value("id").toString();
    case TitleRole: return t.value("title").toString();
    case DetailRole: return t.value("detail").toString();
    case DoneRole: return t.value("done").toBool();
    case SourceRole: return t.value("source").toString();
    }
    return {};
}

QHash<int, QByteArray> TaskModel::roleNames() const {
    return {{IdRole, "taskId"}, {TitleRole, "title"}, {DetailRole, "detail"}, {DoneRole, "done"}, {SourceRole, "source"}};
}
