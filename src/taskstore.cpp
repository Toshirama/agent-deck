#include "taskstore.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSet>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

TaskStore::TaskStore(const QString &project, const QString &directory)
    : m_project(QDir::cleanPath(project)), m_path(fileFor(project, directory)) {}

QString TaskStore::defaultDirectory() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/agent-deck/tasks";
}

QString TaskStore::fileFor(const QString &project, const QString &directory) {
    const QByteArray hash = QCryptographicHash::hash(QDir::cleanPath(project).toUtf8(), QCryptographicHash::Sha1).toHex();
    return (directory.isEmpty() ? defaultDirectory() : directory) + "/" + QString::fromLatin1(hash.left(16)) + ".json";
}

FileLock::FileLock(const QString &path) : lock(path + ".lock") {
    QDir().mkpath(QFileInfo(path).absolutePath());
    lock.setStaleLockTime(5000);
    locked = lock.tryLock(4000);
}

TaskStore TaskStore::atPath(const QString &path, const QString &project) {
    TaskStore store(project);
    store.m_path = path;
    return store;
}

bool TaskStore::isRepo(const QString &root) {
    return !root.isEmpty() && QFileInfo::exists(QDir::cleanPath(root) + "/.git");
}

QString TaskStore::projectStorePath(const QString &root, const QString &centralDirectory) {
    return isRepo(root) ? QDir::cleanPath(root) + "/.agent-deck/tasks.json" : fileFor(root, centralDirectory);
}

QString TaskStore::projectNotesPath(const QString &root, const QString &centralDirectory) {
    if (isRepo(root))
        return QDir::cleanPath(root) + "/.agent-deck/notes.md";
    return fileFor(root, centralDirectory).replace(".json", ".md");
}

QString TaskStore::scratchPath(const QString &sessionId, const QString &dataDirectory) {
    static const QRegularExpression plain(R"(^[A-Za-z0-9_-]{1,200}$)");
    if (!plain.match(sessionId).hasMatch())
        return {};
    const QString base = dataDirectory.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/agent-deck" : dataDirectory;
    return base + "/scratch/" + sessionId + ".json";
}

bool TaskStore::ensureExcluded(const QString &root) {
    const QString git = QDir::cleanPath(root) + "/.git";
    if (!QFileInfo(git).isDir())
        return false;
    QFile file(git + "/info/exclude");
    QByteArray text;
    if (file.open(QIODevice::ReadOnly)) {
        text = file.readAll();
        file.close();
        for (const auto &line : text.split('\n'))
            if (line.trimmed() == ".agent-deck/")
                return false;
    }
    QDir().mkpath(git + "/info");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
        return false;
    if (!text.isEmpty() && !text.endsWith('\n'))
        file.write("\n");
    file.write(".agent-deck/\n");
    return true;
}

bool TaskStore::mergeFrom(const TaskStore &other) {
    FileLock guard(m_path);
    if (!guard.locked)
        return false;
    auto data = load();
    const auto theirs = other.load();
    auto tasks = data.value("tasks").toArray();
    QSet<QString> ids;
    for (const auto &t : tasks)
        ids.insert(t.toObject().value("id").toString());
    for (const auto &t : theirs.value("tasks").toArray())
        if (!ids.contains(t.toObject().value("id").toString()))
            tasks.append(t);
    data.insert("tasks", tasks);
    auto notes = data.value("notes").toArray();
    for (const auto &n : theirs.value("notes").toArray())
        notes.append(n);
    if (!notes.isEmpty())
        data.insert("notes", notes);
    return save(data);
}

bool TaskStore::removeFile() {
    FileLock guard(m_path);
    const bool ok = QFile::remove(m_path) || !QFileInfo::exists(m_path);
    guard.lock.unlock();
    QFile::remove(m_path + ".lock");
    return ok;
}

QJsonObject TaskStore::load() const {
    QFile file(m_path);
    QJsonObject data;
    if (file.open(QIODevice::ReadOnly))
        data = QJsonDocument::fromJson(file.readAll()).object();
    data.insert("project", m_project);
    return data;
}

bool TaskStore::save(const QJsonObject &data) const {
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    // Written beside the target and renamed, so readers never see half a file.
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(data).toJson(QJsonDocument::Indented));
    if (!file.commit())
        return false;
    const QDir dir = QFileInfo(m_path).absoluteDir();
    if (dir.dirName() == ".agent-deck") {
        QDir root = dir;
        root.cdUp();
        ensureExcluded(root.path());
    }
    return true;
}

QJsonArray TaskStore::tasks() const {
    return load().value("tasks").toArray();
}

QString TaskStore::add(const QString &title, const QString &detail, const QString &source) {
    FileLock guard(m_path);
    if (!guard.locked)
        return {};
    auto data = load();
    auto tasks = data.value("tasks").toArray();
    const QString id = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    tasks.append(QJsonObject{{"id", id}, {"title", title.trimmed()}, {"detail", detail.trimmed()}, {"done", false},
                             {"source", source}, {"created", now}, {"changed", now}});
    data.insert("tasks", tasks);
    return save(data) ? id : QString();
}

bool TaskStore::update(const QString &id, const QJsonObject &changes, const QString &by, QString *error) {
    FileLock guard(m_path);
    if (!guard.locked)
        return false;
    auto data = load();
    auto tasks = data.value("tasks").toArray();
    for (int i = 0; i < tasks.size(); ++i) {
        auto task = tasks[i].toObject();
        if (task.value("id") != id)
            continue;
        const bool wasDone = task.value("done").toBool();
        for (const auto &key : {"title", "detail", "done"})
            if (changes.contains(key))
                task.insert(key, changes.value(key));
        task.insert("changed", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        tasks[i] = task;
        data.insert("tasks", tasks);
        // Only the user's own check-offs are news for the agent.
        if (by == "user" && wasDone != task.value("done").toBool()) {
            auto notes = data.value("notes").toArray();
            bool hadNote = false;
            for (int n = notes.size() - 1; n >= 0; --n)
                if (notes[n].toObject().value("id") == id) {
                    notes.removeAt(n);
                    hadNote = true;
                }
            // A toggle undone before any agent saw it is no news at all.
            if (!hadNote)
                notes.append(QJsonObject{{"id", id}, {"title", task.value("title")},
                                         {"change", task.value("done").toBool() ? "done" : "reopened"}});
            data.insert("notes", notes);
        }
        return save(data);
    }
    if (error)
        *error = QString("No task with id %1").arg(id);
    return false;
}

bool TaskStore::remove(const QString &id) {
    FileLock guard(m_path);
    if (!guard.locked)
        return false;
    auto data = load();
    auto tasks = data.value("tasks").toArray();
    for (int i = 0; i < tasks.size(); ++i)
        if (tasks[i].toObject().value("id") == id) {
            tasks.removeAt(i);
            data.insert("tasks", tasks);
            return save(data);
        }
    return false;
}

bool TaskStore::hasNotes() const {
    return !load().value("notes").toArray().isEmpty();
}

QString TaskStore::takeNotes() {
    FileLock guard(m_path);
    if (!guard.locked)
        return {};
    auto data = load();
    const auto notes = data.value("notes").toArray();
    if (notes.isEmpty())
        return {};
    QStringList done, reopened;
    for (const auto &v : notes) {
        const auto note = v.toObject();
        const QString item = QString("\"%1\" (id %2)").arg(note.value("title").toString(), note.value("id").toString());
        (note.value("change") == "done" ? done : reopened) << item;
    }
    data.remove("notes");
    save(data);
    QStringList parts;
    if (!done.isEmpty())
        parts << "marked as done: " + done.join(", ");
    if (!reopened.isEmpty())
        parts << "marked as not done again: " + reopened.join(", ");
    return "[agent-deck] Since your last turn the user " + parts.join("; and ") + ".";
}
