#pragma once

#include <QJsonObject>
#include <QObject>
#include <QVariantList>

// Claude Code's settings files, as /permissions, /hooks and /config edit
// them: the user's ~/.claude/settings.json, the project's shared
// .claude/settings.json and its private .claude/settings.local.json. Writes
// go beside the file and are renamed over it; other keys stay as they are.
class SettingsStore : public QObject {
    Q_OBJECT
public:
    explicit SettingsStore(const QString &home = {}, QObject *parent = nullptr);

    // [{rule, kind: allow|ask|deny, scope: user|project|local}]
    Q_INVOKABLE QVariantList rules(const QString &project) const;
    Q_INVOKABLE bool addRule(const QString &project, const QString &rule, const QString &kind, const QString &scope);
    Q_INVOKABLE bool removeRule(const QString &project, const QString &rule, const QString &kind, const QString &scope);
    // [{event, matcher, command, scope}]
    Q_INVOKABLE QVariantList hooks(const QString &project) const;
    // The user's settings file; dotted keys reach into objects
    // ("permissions.defaultMode"). A null value removes the key.
    Q_INVOKABLE QVariant userSetting(const QString &key) const;
    Q_INVOKABLE bool setUserSetting(const QString &key, const QVariant &value);

    QString fileFor(const QString &project, const QString &scope) const;

signals:
    void changed();
    // A settings file exists but can't be parsed; nothing was written.
    void writeFailed(const QString &message);

private:
    bool load(const QString &file, QJsonObject *out);
    QString m_home;
};
