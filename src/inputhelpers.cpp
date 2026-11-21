#include "inputhelpers.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDesktopServices>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

PromptHistory::PromptHistory(const QString &file, QObject *parent)
    : QObject(parent),
      // AGENT_DECK_HISTORY points tests at a scratch file instead of the real one.
      m_file(!file.isEmpty() ? file
             : devEnvSet("AGENT_DECK_HISTORY") ? devEnv("AGENT_DECK_HISTORY")
                                                              : QDir::homePath() + "/.claude/history.jsonl") {}

namespace {
QList<QJsonObject> readHistory(const QString &path) {
    QList<QJsonObject> entries;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return entries;
    while (!file.atEnd()) {
        const auto o = QJsonDocument::fromJson(file.readLine()).object();
        if (!o.value("display").toString().trimmed().isEmpty())
            entries << o;
    }
    return entries;
}
} // namespace

QStringList PromptHistory::prompts(const QString &project) const {
    QStringList result;
    const auto entries = readHistory(m_file);
    for (auto it = entries.crbegin(); it != entries.crend(); ++it) {
        if (QDir::cleanPath(it->value("project").toString()) != QDir::cleanPath(project))
            continue;
        const QString text = it->value("display").toString();
        if (!result.contains(text))
            result << text;
    }
    return result;
}

QStringList PromptHistory::search(const QString &query, int limit) const {
    QStringList result;
    const auto entries = readHistory(m_file);
    for (auto it = entries.crbegin(); it != entries.crend() && result.size() < limit; ++it) {
        const QString text = it->value("display").toString();
        if ((query.isEmpty() || text.contains(query, Qt::CaseInsensitive)) && !result.contains(text))
            result << text;
    }
    return result;
}

void PromptHistory::add(const QString &text, const QString &project, const QString &sessionId) {
    if (text.trimmed().isEmpty())
        return;
    QFile file(m_file);
    if (!file.open(QIODevice::Append))
        return;
    // One appended line, the same shape the CLI writes.
    file.write(QJsonDocument(QJsonObject{{"display", text}, {"pastedContents", QJsonObject{}},
                                         {"timestamp", QDateTime::currentMSecsSinceEpoch()},
                                         {"project", project}, {"sessionId", sessionId}})
                   .toJson(QJsonDocument::Compact) + '\n');
}

QStringList FileIndex::listFiles(const QString &project) {
    QStringList files;
    QProcess git;
    git.setWorkingDirectory(project);
    startGit(git, {"ls-files", "-co", "--exclude-standard"});
    if (git.waitForFinished(5000) && git.exitStatus() == QProcess::NormalExit && git.exitCode() == 0) {
        files = QString::fromUtf8(git.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        if (files.size() > 50000)
            files.resize(50000);
        return files;
    }
    static const QStringList skip{".git", "node_modules", "build", "target", "dist", ".venv", "__pycache__", ".cache"};
    QDirIterator it(project, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    const QDir root(project);
    while (it.hasNext() && files.size() < 20000) {
        const QString path = root.relativeFilePath(it.next());
        const auto parts = path.split('/');
        if (std::any_of(parts.begin(), parts.end() - 1, [&](const QString &p) { return skip.contains(p); }))
            continue;
        files << path;
    }
    return files;
}

// Higher is better; -1 means no match. Letters must appear in order; hits in
// the file name, at word starts and in a row count more.
int FileIndex::score(const QString &path, const QString &query) {
    if (query.isEmpty())
        return 1;
    const QString p = path.toLower(), q = query.toLower();
    const int nameStart = p.lastIndexOf('/') + 1;
    if (p.mid(nameStart).startsWith(q))
        return 1000 - p.size();
    if (p.contains(q))
        return 700 - p.size() + (p.indexOf(q) >= nameStart ? 100 : 0);
    int s = 0, at = 0, run = 0;
    for (const QChar c : q) {
        const int found = p.indexOf(c, at);
        if (found < 0)
            return -1;
        run = found == at ? run + 1 : 0;
        s += 10 + run * 5 + (found >= nameStart ? 5 : 0)
           + (found == 0 || QStringLiteral("/._-").contains(p.at(found - 1)) ? 8 : 0);
        at = found + 1;
    }
    return s - p.size() / 4;
}

QStringList FileIndex::match(const QString &project, const QString &query, int limit) {
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (!m_files.contains(project) || now - m_loaded.value(project) > 30) {
        m_files[project] = listFiles(project);
        m_loaded[project] = now;
    }
    QList<QPair<int, QString>> scored;
    for (const auto &f : std::as_const(m_files[project]))
        if (const int s = score(f, query); s >= 0)
            scored << qMakePair(s, f);
    std::sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) {
        return a.first != b.first ? a.first > b.first : a.second < b.second;
    });
    QStringList result;
    for (int i = 0; i < scored.size() && i < limit; ++i)
        result << scored[i].second;
    return result;
}

QStringList spinnerVerbs(const QString &settingsFile) {
    QStringList verbs;
    QFile builtIn(":/spinner-verbs.json");
    if (builtIn.open(QIODevice::ReadOnly))
        for (const auto &v : QJsonDocument::fromJson(builtIn.readAll()).array())
            verbs << v.toString();
    QFile settings(settingsFile.isEmpty() ? QDir::homePath() + "/.claude/settings.json" : settingsFile);
    if (settings.open(QIODevice::ReadOnly)) {
        const auto custom = QJsonDocument::fromJson(settings.readAll()).object().value("spinnerVerbs").toObject();
        QStringList own;
        for (const auto &v : custom.value("verbs").toArray())
            if (!v.toString().trimmed().isEmpty())
                own << v.toString().trimmed();
        if (!own.isEmpty())
            verbs = custom.value("mode").toString() == "replace" ? own : verbs + own;
    }
    verbs.removeAll(QString());
    return verbs;
}

namespace {
// Escapes HTML and turns images into links in Markdown text outside code spans.
QString neutralize(const QString &text) {
    QString out;
    out.reserve(text.size() + 16);
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == '<')
            out += "&lt;";
        else if (c == '!' && i + 1 < text.size() && text.at(i + 1) == '[')
            continue;  // ![alt](url) becomes [alt](url): a link, never a fetch
        else
            out += c;
    }
    return out;
}
}

QString LinkGuard::sanitize(const QString &markdown) {
    QStringList lines = markdown.split('\n');
    QString fence;
    for (QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (fence.isEmpty() && (trimmed.startsWith("```") || trimmed.startsWith("~~~"))) {
            fence = trimmed.left(3);
            continue;
        }
        if (!fence.isEmpty()) {
            if (trimmed.startsWith(fence))
                fence.clear();
            continue;
        }
        // Indented code blocks are code too.
        if (line.startsWith("    ") || line.startsWith('\t'))
            continue;
        // Inline code: backtick runs open and close spans of the same length.
        QString result;
        int i = 0;
        while (i < line.size()) {
            if (line.at(i) == '`') {
                int run = 0;
                while (i + run < line.size() && line.at(i + run) == '`')
                    ++run;
                const QString ticks(run, '`');
                const int close = line.indexOf(ticks, i + run);
                if (close >= 0) {
                    result += line.mid(i, close + run - i);
                    i = close + run;
                    continue;
                }
                result += ticks;
                i += run;
                continue;
            }
            const int next = line.indexOf('`', i);
            const int end = next < 0 ? line.size() : next;
            result += neutralize(line.mid(i, end - i));
            i = end;
        }
        line = result;
    }
    return lines.join('\n');
}

QString LinkGuard::check(const QString &url, const QString &project) {
    const QUrl u(url);
    const QString scheme = u.scheme().toLower();
    if (scheme == "http" || scheme == "https" || scheme == "mailto")
        return "ask";
    if (scheme == "file" || (scheme.isEmpty() && url.startsWith('/'))) {
        if (project.isEmpty())
            return "block";
        const QString path = QDir::cleanPath(scheme == "file" ? u.toLocalFile() : url);
        const QString root = QDir::cleanPath(project);
        return path == root || path.startsWith(root + "/") ? "open" : "block";
    }
    return "block";
}

void LinkGuard::activate(const QString &url, const QString &project) {
    const QString verdict = check(url, project);
    if (verdict == "open")
        open(url);
    else if (verdict == "ask")
        emit confirmRequested(url);
    else
        emit blocked(url);
}

void LinkGuard::open(const QString &url) {
    const QUrl u = url.startsWith('/') ? QUrl::fromLocalFile(url) : QUrl(url);
    QDesktopServices::openUrl(u);
}

void startGit(QProcess &git, const QStringList &arguments) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const auto &name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_EXTERNAL_DIFF", "GIT_PAGER", "GIT_CONFIG",
                             "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT", "GIT_EXEC_PATH", "GIT_SSH", "GIT_SSH_COMMAND",
                             "GIT_ASKPASS", "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES"})
        env.remove(name);
    env.insert("GIT_TERMINAL_PROMPT", "0");
    env.insert("GIT_OPTIONAL_LOCKS", "0");  // read-only: never rewrite the index
    git.setProcessEnvironment(env);
    git.start("git", QStringList{"-c", "core.fsmonitor=false", "-c", "core.hooksPath=/dev/null",
                                 "-c", "diff.external=", "-c", "core.pager=cat", "-c", "core.untrackedCache=false",
                                 "--no-pager"} + arguments);
}

bool isSafeFileName(const QString &name) {
    static const QRegularExpression plain(R"(^[A-Za-z0-9._@-]{1,200}$)");
    return name != "." && name != ".." && plain.match(name).hasMatch();
}
