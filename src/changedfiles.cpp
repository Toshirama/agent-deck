#include "changedfiles.h"
#include "inputhelpers.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUrl>
#include <QtConcurrent>

#include "claudesession.h"
#include "sessionmanager.h"

namespace {

bool isWriteTool(const QString &name) {
    return name == "Edit" || name == "Write" || name == "MultiEdit" || name == "NotebookEdit";
}

QString transcriptFor(const QString &claudeHome, const QString &sessionId) {
    if (!isSafeFileName(sessionId))
        return {};
    for (const auto &project : QDir(claudeHome + "/projects").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString path = project.filePath() + "/" + sessionId + ".jsonl";
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

// The earliest backup Claude kept of each file in this session. A null
// backup name means the file did not exist before the session touched it.
QHash<QString, QString> earliestBackups(const QString &transcript, const QString &backupDir) {
    QHash<QString, QPair<int, QString>> best;
    QFile file(transcript);
    if (file.open(QIODevice::ReadOnly)) {
        while (!file.atEnd()) {
            const QByteArray line = file.readLine();
            if (!line.contains("\"file-history-snapshot\""))
                continue;
            const auto backups = QJsonDocument::fromJson(line).object().value("snapshot").toObject()
                                     .value("trackedFileBackups").toObject();
            for (auto it = backups.begin(); it != backups.end(); ++it) {
                const auto b = it.value().toObject();
                QString path = it.key();
                if (QDir::isRelativePath(path))
                    path = b.value("realParentDir").toString() + "/" + QFileInfo(path).fileName();
                const int version = b.value("version").toInt();
                const QString name = b.value("backupFileName").toString();
                if (!name.isEmpty() && !isSafeFileName(name))
                    continue;  // only plain names inside the backup folder
                const bool exists = name.isEmpty() || QFileInfo::exists(backupDir + "/" + name);
                if (exists && (!best.contains(path) || version < best[path].first))
                    best[path] = {version, name.isEmpty() ? QString() : backupDir + "/" + name};
            }
        }
    }
    QHash<QString, QString> result;
    for (auto it = best.cbegin(); it != best.cend(); ++it)
        result.insert(it.key(), it.value().second);
    return result;
}

bool gitHead(const QString &path, QByteArray *content) {
    QProcess git;
    git.setWorkingDirectory(QFileInfo(path).absolutePath());
    startGit(git, {"show", "--no-textconv", "HEAD:./" + QFileInfo(path).fileName()});
    if (!git.waitForFinished(4000) || git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0)
        return false;
    *content = git.readAllStandardOutput();
    return true;
}

} // namespace

ChangedFiles::ChangedFiles(SessionManager *manager, const QString &claudeHome, QObject *parent)
    : QAbstractListModel(parent), m_manager(manager),
      m_claudeHome(claudeHome.isEmpty() ? QDir::homePath() + "/.claude" : claudeHome) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(700);
    connect(&m_debounce, &QTimer::timeout, this, &ChangedFiles::refresh);
    connect(&m_future, &QFutureWatcher<QList<Entry>>::finished, this, [this] {
        m_busy = false;
        emit busyChanged();
        if (!m_shown)
            return;
        files(m_shown).entries = m_future.result();
        show(m_shown);
    });
    if (manager) {
        connect(manager, &SessionManager::recordSeen, this,
                [this](ClaudeSession *s, const QJsonObject &r, const QString &parent, bool) {
                    handle(s, r, parent.isEmpty() ? tr("Main agent") : tr("Sub-agent"));
                });
        connect(manager, &SessionManager::currentChanged, this, [this] {
            m_shown = m_manager->current();
            m_selected.clear();
            emit selectedChanged();
            show(m_shown);
            // The transcript replay has filled the list; compute the diffs.
            QTimer::singleShot(0, this, &ChangedFiles::refresh);
        });
    }
}

ChangedFiles::SessionFiles &ChangedFiles::files(ClaudeSession *session) {
    auto it = m_sessions.find(session);
    if (it == m_sessions.end()) {
        it = m_sessions.insert(session, {});
        if (session)
            connect(session, &QObject::destroyed, this, [this, session] { m_sessions.remove(session); });
    }
    return *it;
}

void ChangedFiles::handle(ClaudeSession *session, const QJsonObject &record, const QString &agent) {
    // The file changes when the tool's result comes back, not when the call
    // is made, so the result triggers the diff refresh.
    if (record.value("type") == "user") {
        const auto result = record.contains("toolUseResult") ? record.value("toolUseResult").toObject()
                                                              : record.value("tool_use_result").toObject();
        if (result.contains("originalFile") && result.contains("filePath")) {
            QString path = result.value("filePath").toString();
            if (QDir::isRelativePath(path))
                path = QDir(session->projectPath()).filePath(path);
            path = QDir::cleanPath(path);
            for (auto &e : files(session).entries)
                if (e.path == path && !e.baselineKnown) {
                    e.baselineKnown = true;
                    e.baselineExists = !result.value("originalFile").isNull();
                    e.baseline = result.value("originalFile").toString().toUtf8();
                }
        }
        if (session != m_shown)
            return;
        const auto &seen = files(session).toolUses;
        for (const auto &v : record.value("message").toObject().value("content").toArray())
            if (seen.contains(v.toObject().value("tool_use_id").toString()))
                m_debounce.start();
        return;
    }
    if (record.value("type") != "assistant")
        return;
    bool touched = false;
    for (const auto &v : record.value("message").toObject().value("content").toArray()) {
        const auto block = v.toObject();
        if (block.value("type") != "tool_use" || !isWriteTool(block.value("name").toString()))
            continue;
        auto &seen = files(session).toolUses;
        const QString toolUseId = block.value("id").toString();
        if (seen.contains(toolUseId))
            continue;
        seen.insert(toolUseId);
        const auto input = block.value("input").toObject();
        QString path = input.value("file_path").toString(input.value("notebook_path").toString());
        if (path.isEmpty())
            continue;
        if (QDir::isRelativePath(path))
            path = QDir(session->projectPath()).filePath(path);
        path = QDir::cleanPath(path);
        auto &list = files(session).entries;
        auto it = std::find_if(list.begin(), list.end(), [&](const Entry &e) { return e.path == path; });
        // The most recently changed file goes to the top.
        Entry e;
        e.path = path;
        if (it != list.end()) {
            e = *it;
            list.erase(it);
        }
        e.edits++;
        e.agent = agent;
        list.prepend(e);
        touched = true;
    }
    if (touched && session == m_shown) {
        show(session);
        m_debounce.start();
    }
}

void ChangedFiles::refresh() {
    if (!m_shown || m_busy)
        return;
    auto &f = files(m_shown);
    if (f.entries.isEmpty())
        return;
    if (f.transcript.isEmpty())
        f.transcript = transcriptFor(m_claudeHome, m_shown->sessionId());
    m_busy = true;
    emit busyChanged();
    const auto entries = f.entries;
    const QString transcript = f.transcript;
    const QString backupDir = m_claudeHome + "/file-history/" + m_shown->sessionId();
    m_future.setFuture(QtConcurrent::run([entries, transcript, backupDir] {
        const auto backups = earliestBackups(transcript, backupDir);
        QList<Entry> result = entries;
        for (auto &e : result) {
            QByteArray before;
            bool beforeExists = false;
            if (e.baselineKnown) {
                before = e.baseline;
                beforeExists = e.baselineExists;
            } else if (backups.contains(e.path)) {
                const QString backup = backups.value(e.path);
                beforeExists = !backup.isEmpty();
                if (beforeExists) {
                    QFile file(backup);
                    beforeExists = file.open(QIODevice::ReadOnly);
                    before = file.readAll();
                }
            } else {
                beforeExists = gitHead(e.path, &before);
            }
            const bool afterExists = QFileInfo::exists(e.path);
            e.status = !afterExists ? "deleted" : !beforeExists ? "new" : "modified";
            e.diff = ChangedFiles::unifiedDiff(before, beforeExists, e.path, &e.added, &e.removed);
            if (e.status == "modified" && e.added == 0 && e.removed == 0)
                e.status = "unchanged";
        }
        return result;
    }));
}

QString ChangedFiles::unifiedDiff(const QByteArray &before, bool beforeExists, const QString &afterPath, int *added,
                                  int *removed) {
    *added = *removed = 0;
    QTemporaryFile old;
    if (!old.open())
        return {};
    old.write(before);
    old.flush();
    const QString after = QFileInfo::exists(afterPath) ? afterPath : QStringLiteral("/dev/null");
    QProcess git;
    startGit(git, {"diff", "--no-index", "--no-color", "--no-ext-diff", "--no-textconv", "-U3",
                      beforeExists ? old.fileName() : QStringLiteral("/dev/null"), after});
    if (!git.waitForFinished(8000))
        return {};
    const QString out = QString::fromUtf8(git.readAllStandardOutput());
    QStringList kept;
    bool inHunks = false;
    for (const auto &line : out.split('\n')) {
        // Drop git's header, which names the temporary file.
        if (line.startsWith("@@"))
            inHunks = true;
        if (!inHunks) {
            if (line.startsWith("Binary files"))
                kept << QObject::tr("Binary file changed");
            continue;
        }
        if (line.startsWith('+'))
            ++*added;
        else if (line.startsWith('-'))
            ++*removed;
        kept << line;
    }
    while (!kept.isEmpty() && kept.last().isEmpty())
        kept.removeLast();
    return kept.join('\n');
}

void ChangedFiles::show(ClaudeSession *session) {
    if (session != m_shown)
        return;
    beginResetModel();
    m_view = session ? files(session).entries : QList<Entry>();
    endResetModel();
    emit countChanged();
    emit selectedChanged();  // the diff of the selected file may have changed
}

void ChangedFiles::select(const QString &path) {
    if (path == m_selected)
        return;
    m_selected = path;
    emit selectedChanged();
}

QVariantList ChangedFiles::diffLines() const {
    QVariantList lines;
    for (const auto &e : m_view) {
        if (e.path != m_selected)
            continue;
        if (e.diff.isEmpty())
            return {QVariantMap{{"text", m_busy ? tr("Computing…") : tr("No differences.")}, {"kind", "info"}}};
        int oldLine = 0, newLine = 0;
        static const QRegularExpression hunk(R"(^@@ -(\d+)(?:,\d+)? \+(\d+))");
        for (const auto &line : e.diff.split('\n')) {
            QString kind = "context";
            QString number;
            if (const auto m = hunk.match(line); m.hasMatch()) {
                oldLine = m.captured(1).toInt();
                newLine = m.captured(2).toInt();
                kind = "hunk";
            } else if (line.startsWith('+')) {
                kind = "add";
                number = QString::number(newLine++);
            } else if (line.startsWith('-')) {
                kind = "remove";
                number = QString::number(oldLine++);
            } else if (line.startsWith('\\')) {
                kind = "info";
            } else {
                number = QString::number(newLine++);
                ++oldLine;
            }
            lines << QVariantMap{{"text", line}, {"kind", kind}, {"number", number}};
        }
    }
    return lines;
}

void ChangedFiles::openInEditor(const QString &path) const {
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

int ChangedFiles::indexOf(const QString &path) const {
    for (int i = 0; i < m_view.size(); ++i)
        if (m_view[i].path == path)
            return i;
    return -1;
}

int ChangedFiles::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_view.size();
}

QVariant ChangedFiles::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_view.size())
        return {};
    const auto &e = m_view.at(index.row());
    const QString project = m_shown ? m_shown->projectPath() : QString();
    switch (role) {
    case PathRole: return e.path;
    case NameRole: return QFileInfo(e.path).fileName();
    case DirRole: {
        QString dir = QFileInfo(e.path).absolutePath();
        if (!project.isEmpty() && (dir == project || dir.startsWith(project + "/")))
            dir = dir.mid(project.size() + 1);
        else if (dir.startsWith(QDir::homePath()))
            dir = "~" + dir.mid(QDir::homePath().size());
        return dir;
    }
    case AgentRole: return e.agent;
    case EditsRole: return e.edits;
    case AddedRole: return e.added;
    case RemovedRole: return e.removed;
    case StatusRole: return e.status;
    }
    return {};
}

QHash<int, QByteArray> ChangedFiles::roleNames() const {
    return {{PathRole, "path"}, {NameRole, "name"}, {DirRole, "dir"}, {AgentRole, "agent"}, {EditsRole, "edits"},
            {AddedRole, "added"}, {RemovedRole, "removed"}, {StatusRole, "status"}};
}
