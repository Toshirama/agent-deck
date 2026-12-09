#include "projectbinding.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

#include "taskstore.h"

ProjectBinding::ProjectBinding(const QString &dataDirectory, QObject *parent)
    : QObject(parent),
      m_directory(dataDirectory.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/agent-deck"
                      : dataDirectory),
      m_file(m_directory + "/bindings.json") {}

QJsonObject ProjectBinding::load() const {
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool ProjectBinding::save(const QJsonObject &data) const {
    QDir().mkpath(m_directory);
    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(data).toJson(QJsonDocument::Indented));
    return file.commit();
}

QString ProjectBinding::rootOf(const QJsonValue &entry) {
    return entry.isObject() ? entry.toObject().value("root").toString() : entry.toString();
}

QString ProjectBinding::projectFor(const QString &sessionId) const {
    return rootOf(load().value("sessions").toObject().value(sessionId));
}

QString ProjectBinding::sessionForChat(const QString &token) const {
    return load().value("chats").toObject().value(token).toString();
}

void ProjectBinding::setChat(const QString &token, const QString &sessionId) {
    FileLock guard(m_file);
    if (!guard.locked)
        return;
    auto data = load();
    auto chats = data.value("chats").toObject();
    chats.insert(token, sessionId);
    data.insert("chats", chats);
    save(data);
}

void ProjectBinding::forgetChat(const QString &token) {
    FileLock guard(m_file);
    if (!guard.locked)
        return;
    auto data = load();
    auto chats = data.value("chats").toObject();
    chats.remove(token);
    data.insert("chats", chats);
    save(data);
}

void ProjectBinding::mergeScratch(const QString &sessionId, const QString &root) {
    const QString scratch = TaskStore::scratchPath(sessionId, m_directory);
    if (!scratch.isEmpty() && QFileInfo::exists(scratch)) {
        auto from = TaskStore::atPath(scratch);
        if (TaskStore::atPath(TaskStore::projectStorePath(root, m_directory + "/tasks"), root).mergeFrom(from))
            from.removeFile();
    }
    const QString old = m_directory + "/notes/sessions/" + sessionId + ".md";
    QFile in(old);
    if (TaskStore::scratchPath(sessionId, m_directory).isEmpty() || !in.open(QIODevice::ReadOnly))
        return;
    const QByteArray text = in.readAll().trimmed();
    in.close();
    if (!text.isEmpty()) {
        const QString target = TaskStore::projectNotesPath(root, m_directory + "/tasks");
        FileLock guard(target);
        if (!guard.locked)
            return;
        QDir().mkpath(QFileInfo(target).absolutePath());
        QFile out(target);
        if (!out.open(QIODevice::ReadWrite | QIODevice::Append))
            return;
        if (out.size() > 0)
            out.write("\n\n");
        out.write(QString("## From chat %1 (%2)\n\n").arg(sessionId.left(8), QDate::currentDate().toString("yyyy-MM-dd")).toUtf8());
        out.write(text + "\n");
        if (QFileInfo(target).absoluteDir().dirName() == ".agent-deck") {
            QDir parent = QFileInfo(target).absoluteDir();
            parent.cdUp();
            TaskStore::ensureExcluded(parent.path());
        }
    }
    QFile::remove(old);
}

void ProjectBinding::attach(const QString &sessionId, const QString &root) {
    if (sessionId.isEmpty() || root.isEmpty())
        return;
    const QString clean = QDir::cleanPath(root);
    {
        FileLock guard(m_file);
        if (!guard.locked)
            return;
        auto data = load();
        auto sessions = data.value("sessions").toObject();
        sessions.insert(sessionId, QJsonObject{{"root", clean}, {"at", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}});
        data.insert("sessions", sessions);
        if (!save(data))
            return;
    }
    mergeScratch(sessionId, clean);
    emit bindingChanged(sessionId);
}

void ProjectBinding::detach(const QString &sessionId) {
    {
        FileLock guard(m_file);
        if (!guard.locked)
            return;
        auto data = load();
        auto sessions = data.value("sessions").toObject();
        if (!sessions.contains(sessionId))
            return;
        sessions.remove(sessionId);
        data.insert("sessions", sessions);
        if (!save(data))
            return;
    }
    emit bindingChanged(sessionId);
}

void ProjectBinding::copy(const QString &fromSession, const QString &toSession) {
    const QString root = projectFor(fromSession);
    if (!root.isEmpty())
        attach(toSession, root);
}

QStringList ProjectBinding::recentProjects() const {
    QList<QPair<QString, QString>> entries;  // at, root
    const auto sessions = load().value("sessions").toObject();
    for (auto it = sessions.begin(); it != sessions.end(); ++it) {
        const QString root = rootOf(it.value());
        if (!root.isEmpty())
            entries.append({it.value().toObject().value("at").toString(), root});
    }
    std::sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList roots;
    for (const auto &e : entries)
        if (!roots.contains(e.second))
            roots << e.second;
    // Tasks kept in the central directory before projects were bound.
    const QDir central(m_directory + "/tasks");
    for (const auto &name : central.entryList({"*.json"}, QDir::Files, QDir::Name)) {
        QFile file(central.filePath(name));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const auto data = QJsonDocument::fromJson(file.readAll()).object();
        const QString root = data.value("project").toString();
        if (!root.isEmpty() && !data.value("tasks").toArray().isEmpty() && !roots.contains(root))
            roots << root;
    }
    return roots;
}

QString ProjectBinding::storePathFor(const QString &sessionId) const {
    const QString root = projectFor(sessionId);
    return root.isEmpty() ? TaskStore::scratchPath(sessionId, m_directory)
                          : TaskStore::projectStorePath(root, m_directory + "/tasks");
}

QString ProjectBinding::notesPathFor(const QString &sessionId) const {
    const QString root = projectFor(sessionId);
    if (!root.isEmpty())
        return TaskStore::projectNotesPath(root, m_directory + "/tasks");
    return TaskStore::scratchPath(sessionId, m_directory).isEmpty()
        ? QString() : m_directory + "/notes/sessions/" + sessionId + ".md";
}

QString ProjectBinding::storePathForChat(const QString &token) const {
    const QString sid = token.isEmpty() ? QString() : sessionForChat(token);
    return sid.isEmpty() ? QString() : storePathFor(sid);
}

QString ProjectBinding::resolveRoot(const QString &path) {
    const QString clean = QDir::cleanPath(path);
    QDir dir(clean);
    while (true) {
        if (QFileInfo::exists(dir.filePath(".git")))
            return dir.path();
        if (!dir.cdUp())
            return clean;
    }
}
