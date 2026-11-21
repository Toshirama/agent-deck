#include "sessionindex.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrent>
#include <algorithm>

namespace {

// A session counts as active while its transcript was written recently.
// Claude appends to the file on every event, so this tracks real activity.
constexpr qint64 activeSeconds = 90;

QString projectName(const QString &path) {
    if (path.isEmpty())
        return QObject::tr("Unknown project");
    if (QDir::cleanPath(path) == QDir::homePath())
        return "~";
    return QFileInfo(path).fileName();
}

QString oneLine(QString text, int max = 90) {
    text = text.simplified();
    return text.size() > max ? text.left(max - 1) + QChar(0x2026) : text;
}

} // namespace

SessionInfo SessionInfo::read(const QString &path) {
    SessionInfo info;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return info;
    const QFileInfo fi(path);

    QString customTitle, aiTitle, firstPrompt;
    bool conversation = false;
    // Peek at cheap substrings before parsing: transcripts reach megabytes and
    // only a handful of record types matter here.
    while (!file.atEnd()) {
        const QByteArray line = file.readLine();
        const bool user = line.contains("\"type\":\"user\"");
        if (line.contains("\"type\":\"custom-title\"")) {
            customTitle = QJsonDocument::fromJson(line).object().value("customTitle").toString();
        } else if (line.contains("\"type\":\"ai-title\"")) {
            aiTitle = QJsonDocument::fromJson(line).object().value("aiTitle").toString();
        } else if (line.contains("\"type\":\"last-prompt\"")) {
            info.lastPrompt = QJsonDocument::fromJson(line).object().value("lastPrompt").toString();
        } else if (user || line.contains("\"type\":\"assistant\"")) {
            conversation = true;
            if (info.projectPath.isEmpty() || (user && firstPrompt.isEmpty())) {
                const auto o = QJsonDocument::fromJson(line).object();
                if (info.projectPath.isEmpty())
                    info.projectPath = o.value("cwd").toString();
                const auto content = o.value("message").toObject().value("content");
                if (user && firstPrompt.isEmpty() && !o.value("isMeta").toBool() && content.isString())
                    firstPrompt = content.toString();
            }
        }
    }
    if (!conversation)
        return info;

    info.id = fi.completeBaseName();
    info.filePath = path;
    info.modified = fi.lastModified();
    info.size = fi.size();
    const QString prompt = info.lastPrompt.isEmpty() ? firstPrompt : info.lastPrompt;
    info.title = oneLine(!customTitle.isEmpty() ? customTitle
                         : !aiTitle.isEmpty()   ? aiTitle
                         : !prompt.isEmpty()    ? prompt
                                                : info.id.left(8));
    // Titles Claude generates are kebab-case slugs; make them read as words.
    if (customTitle.isEmpty() && !aiTitle.isEmpty() && !info.title.contains(' '))
        info.title = info.title.replace('-', ' ');
    return info;
}

SessionIndex::SessionIndex(const QString &projectsRoot, QObject *parent)
    : QAbstractListModel(parent),
      m_root(projectsRoot.isEmpty() ? QDir::homePath() + "/.claude/projects" : projectsRoot) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(400);
    connect(&m_debounce, &QTimer::timeout, this, &SessionIndex::rescan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });

    // Transcripts are appended to in place, which a directory watch does not
    // see, so a slow poll refreshes titles and activity of running sessions.
    m_clock.setInterval(15000);
    connect(&m_clock, &QTimer::timeout, this, [this] {
        rescan();
        if (!m_visible.isEmpty())
            emit dataChanged(index(0), index(m_visible.size() - 1), {AgeRole, ActiveRole});
    });
    m_clock.start();

    connect(&m_future, &QFutureWatcher<QList<SessionInfo>>::finished, this, [this] {
        applyResult(m_future.result());
        m_scanning = false;
        emit scanningChanged();
        if (m_rescanQueued) {
            m_rescanQueued = false;
            rescan();
        }
    });
    rescan();
}

void SessionIndex::rescan() {
    if (m_scanning) {
        m_rescanQueued = true;
        return;
    }
    m_scanning = true;
    emit scanningChanged();
    watchDirectories();

    const QString root = m_root;
    const QHash<QString, SessionInfo> cache = m_cache;
    m_future.setFuture(QtConcurrent::run([root, cache] {
        QList<SessionInfo> result;
        const auto projects = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const auto &project : projects) {
            const auto files = QDir(project.filePath()).entryInfoList({"*.jsonl"}, QDir::Files);
            for (const auto &file : files) {
                const auto cached = cache.constFind(file.filePath());
                SessionInfo info = cached != cache.cend() && cached->modified == file.lastModified()
                                           && cached->size == file.size()
                                       ? *cached
                                       : SessionInfo::read(file.filePath());
                if (info.id.isEmpty()) {
                    // Remember empty files too, so they are not re-read every poll.
                    info.filePath = file.filePath();
                    info.modified = file.lastModified();
                    info.size = file.size();
                }
                result << info;
            }
        }
        return result;
    }));
}

void SessionIndex::watchDirectories() {
    QStringList wanted{m_root};
    for (const auto &dir : QDir(m_root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        wanted << dir.filePath();
    const auto watched = m_watcher.directories();
    for (const auto &path : wanted)
        if (!watched.contains(path) && QFileInfo::exists(path))
            m_watcher.addPath(path);
}

void SessionIndex::applyResult(const QList<SessionInfo> &infos) {
    m_cache.clear();
    QList<SessionInfo> sessions;
    for (const auto &info : infos) {
        m_cache.insert(info.filePath, info);
        if (!info.id.isEmpty())
            sessions << info;
    }

    QHash<QString, QDateTime> newestPerProject;
    for (const auto &s : sessions)
        if (s.modified > newestPerProject.value(s.projectPath))
            newestPerProject[s.projectPath] = s.modified;
    std::sort(sessions.begin(), sessions.end(), [&](const SessionInfo &a, const SessionInfo &b) {
        if (a.projectPath != b.projectPath) {
            const auto na = newestPerProject.value(a.projectPath), nb = newestPerProject.value(b.projectPath);
            return na != nb ? na > nb : a.projectPath < b.projectPath;
        }
        return a.modified > b.modified;
    });
    m_all = sessions;
    rebuildVisible();
}

void SessionIndex::rebuildVisible() {
    QList<SessionInfo> visible;
    for (const auto &s : std::as_const(m_all))
        if (m_filter.isEmpty() || s.title.contains(m_filter, Qt::CaseInsensitive)
            || s.projectPath.contains(m_filter, Qt::CaseInsensitive)
            || s.lastPrompt.contains(m_filter, Qt::CaseInsensitive))
            visible << s;

    // Skip the reset when nothing visible changed, so the list keeps its
    // scroll position and selection on every poll.
    bool same = visible.size() == m_visible.size();
    for (int i = 0; same && i < visible.size(); ++i)
        same = visible[i].filePath == m_visible[i].filePath && visible[i].title == m_visible[i].title
            && visible[i].modified == m_visible[i].modified;
    if (same)
        return;
    beginResetModel();
    m_visible = visible;
    endResetModel();
    emit countChanged();
}

void SessionIndex::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    m_filter = filter;
    emit filterChanged();
    rebuildVisible();
}

int SessionIndex::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_visible.size();
}

QString SessionIndex::ageText(const QDateTime &when, const QDateTime &now) {
    const qint64 s = when.secsTo(now);
    if (s < 60)
        return tr("now");
    if (s < 3600)
        return tr("%1 min").arg(s / 60);
    if (s < 86400)
        return tr("%1 h").arg(s / 3600);
    if (s < 86400 * 30)
        return tr("%1 d").arg(s / 86400);
    return QLocale().toString(when.date(), QLocale::ShortFormat);
}

QVariant SessionIndex::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_visible.size())
        return {};
    const auto &s = m_visible.at(index.row());
    switch (role) {
    case IdRole: return s.id;
    case TitleRole: return s.title;
    case ProjectRole: return projectName(s.projectPath);
    case ProjectPathRole: return s.projectPath;
    case ModifiedRole: return s.modified;
    case AgeRole: return ageText(s.modified, QDateTime::currentDateTime());
    case ActiveRole: return s.modified.secsTo(QDateTime::currentDateTime()) < activeSeconds;
    case FilePathRole: return s.filePath;
    case LastPromptRole: return s.lastPrompt;
    }
    return {};
}

QHash<int, QByteArray> SessionIndex::roleNames() const {
    return {{IdRole, "sessionId"}, {TitleRole, "title"}, {ProjectRole, "project"},
            {ProjectPathRole, "projectPath"}, {ModifiedRole, "modified"}, {AgeRole, "age"},
            {ActiveRole, "active"}, {FilePathRole, "filePath"}, {LastPromptRole, "lastPrompt"}};
}

QVariantMap SessionIndex::get(int row) const {
    QVariantMap map;
    if (row < 0 || row >= m_visible.size())
        return map;
    const auto names = roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        map.insert(QString::fromUtf8(it.value()), data(index(row), it.key()));
    return map;
}
