#include "taskmodel.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <algorithm>

#include "sessionmanager.h"
#include "taskstore.h"

TaskModel::TaskModel(SessionManager *manager, const QString &directory, QObject *parent)
    : QAbstractListModel(parent), m_manager(manager),
      m_directory(directory.isEmpty() ? TaskStore::defaultDirectory() : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120);
    connect(&m_debounce, &QTimer::timeout, this, [this] { reload(); watch(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    if (manager)
        connect(manager, &SessionManager::currentChanged, this, [this] {
            setProject(m_manager->current() ? m_manager->current()->projectPath() : QString());
        });
}

void TaskModel::setProject(const QString &project) {
    if (project == m_project)
        return;
    m_project = project;
    m_file = project.isEmpty() ? QString() : TaskStore::fileFor(project, m_directory);
    emit projectChanged();
    reload();
    watch();
}

void TaskModel::watch() {
    // Saving renames a new file over the old one, which ends a file watch, so
    // the directory is watched too and the file re-armed after each change.
    QDir().mkpath(m_directory);
    if (!m_watcher.directories().contains(m_directory))
        m_watcher.addPath(m_directory);
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    if (!m_file.isEmpty() && QFileInfo::exists(m_file))
        m_watcher.addPath(m_file);
}

void TaskModel::reload() {
    QJsonArray tasks = m_project.isEmpty() ? QJsonArray() : TaskStore(m_project, m_directory).tasks();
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
    if (m_project.isEmpty())
        return;
    TaskStore(m_project, m_directory).update(id, {{"done", done}}, "user");
    reload();
}

void TaskModel::add(const QString &title) {
    if (m_project.isEmpty() || title.trimmed().isEmpty())
        return;
    TaskStore(m_project, m_directory).add(title, {}, "user");
    reload();
    watch();
}

void TaskModel::remove(const QString &id) {
    if (m_project.isEmpty())
        return;
    TaskStore(m_project, m_directory).remove(id);
    reload();
}

void TaskModel::clearDone() {
    for (const auto &v : std::as_const(m_tasks))
        if (v.toObject().value("done").toBool())
            TaskStore(m_project, m_directory).remove(v.toObject().value("id").toString());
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
