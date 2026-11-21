#include "taskstore.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QLockFile>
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

// The app and every agent's agent-deck-mcp change the same file; each
// read-modify-write holds this lock, so no change is lost. A lock left by a
// crashed process goes stale after a few seconds.
namespace {
struct FileLock {
    explicit FileLock(const QString &path) : lock(path + ".lock") {
        QDir().mkpath(QFileInfo(path).absolutePath());
        lock.setStaleLockTime(5000);
        locked = lock.tryLock(4000);
    }
    QLockFile lock;
    bool locked = false;
};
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
    return file.commit();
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
