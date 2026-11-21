#include "settingsstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace {
QJsonObject readJson(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
// For writing: a missing file starts empty, but one that exists and isn't a
// JSON object is never replaced; that would wipe the user's settings.
bool readForWrite(const QString &path, QJsonObject *out, QString *error) {
    QFile f(path);
    if (!f.exists()) {
        *out = {};
        return true;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QObject::tr("%1 can't be read.").arg(path);
        return false;
    }
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) {
        *error = QObject::tr("%1 is not valid JSON (%2), so it was left unchanged. Fix it and try again.")
                     .arg(path, parse.error != QJsonParseError::NoError ? parse.errorString() : QObject::tr("not an object"));
        return false;
    }
    *out = doc.object();
    return true;
}
bool writeJson(const QString &path, const QJsonObject &o) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return f.commit();
}
const QStringList scopes{"user", "project", "local"};
} // namespace

SettingsStore::SettingsStore(const QString &home, QObject *parent)
    : QObject(parent), m_home(home.isEmpty() ? QDir::homePath() : home) {}

bool SettingsStore::load(const QString &file, QJsonObject *out) {
    QString error;
    if (readForWrite(file, out, &error))
        return true;
    emit writeFailed(error);
    return false;
}

QString SettingsStore::fileFor(const QString &project, const QString &scope) const {
    if (scope == "user")
        return m_home + "/.claude/settings.json";
    if (project.isEmpty())
        return {};
    return project + (scope == "local" ? "/.claude/settings.local.json" : "/.claude/settings.json");
}

QVariantList SettingsStore::rules(const QString &project) const {
    QVariantList list;
    for (const auto &scope : scopes) {
        const QString file = fileFor(project, scope);
        if (file.isEmpty())
            continue;
        const auto permissions = readJson(file).value("permissions").toObject();
        for (const auto &kind : {"allow", "ask", "deny"})
            for (const auto &v : permissions.value(kind).toArray())
                list << QVariantMap{{"rule", v.toString()}, {"kind", kind}, {"scope", scope}};
    }
    return list;
}

bool SettingsStore::addRule(const QString &project, const QString &rule, const QString &kind, const QString &scope) {
    const QString file = fileFor(project, scope);
    if (file.isEmpty() || rule.trimmed().isEmpty())
        return false;
    QJsonObject o;
    if (!load(file, &o))
        return false;
    auto permissions = o.value("permissions").toObject();
    auto list = permissions.value(kind).toArray();
    if (list.contains(rule.trimmed()))
        return true;
    list.append(rule.trimmed());
    permissions.insert(kind, list);
    o.insert("permissions", permissions);
    const bool ok = writeJson(file, o);
    emit changed();
    return ok;
}

bool SettingsStore::removeRule(const QString &project, const QString &rule, const QString &kind, const QString &scope) {
    const QString file = fileFor(project, scope);
    QJsonObject o;
    if (file.isEmpty() || !load(file, &o))
        return false;
    auto permissions = o.value("permissions").toObject();
    auto list = permissions.value(kind).toArray();
    for (int i = list.size() - 1; i >= 0; --i)
        if (list[i].toString() == rule)
            list.removeAt(i);
    permissions.insert(kind, list);
    o.insert("permissions", permissions);
    const bool ok = writeJson(file, o);
    emit changed();
    return ok;
}

QVariantList SettingsStore::hooks(const QString &project) const {
    QVariantList list;
    for (const auto &scope : scopes) {
        const QString file = fileFor(project, scope);
        if (file.isEmpty())
            continue;
        const auto hooks = readJson(file).value("hooks").toObject();
        for (auto it = hooks.begin(); it != hooks.end(); ++it)
            for (const auto &group : it.value().toArray())
                for (const auto &h : group.toObject().value("hooks").toArray())
                    list << QVariantMap{{"event", it.key()}, {"matcher", group.toObject().value("matcher").toString()},
                                        {"command", h.toObject().value("command").toString(h.toObject().value("type").toString())},
                                        {"scope", scope}};
    }
    return list;
}

QVariant SettingsStore::userSetting(const QString &key) const {
    QJsonValue v = readJson(fileFor({}, "user"));
    for (const auto &part : key.split('.'))
        v = v.toObject().value(part);
    return v.toVariant();
}

bool SettingsStore::setUserSetting(const QString &key, const QVariant &value) {
    const QString file = fileFor({}, "user");
    QJsonObject root;
    if (!load(file, &root))
        return false;
    const QStringList parts = key.split('.');
    // Rebuild the path of objects down to the key, then back up.
    QList<QJsonObject> chain{root};
    for (int i = 0; i < parts.size() - 1; ++i)
        chain << chain.last().value(parts[i]).toObject();
    if (!value.isValid() || value.isNull())
        chain.last().remove(parts.last());
    else
        chain.last().insert(parts.last(), QJsonValue::fromVariant(value));
    for (int i = parts.size() - 2; i >= 0; --i)
        chain[i].insert(parts[i], chain[i + 1]);
    const bool ok = writeJson(file, chain.first());
    emit changed();
    return ok;
}
