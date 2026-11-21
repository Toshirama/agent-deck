#include "sessionmanager.h"
#include "settingsstore.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <memory>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QUuid>

#include "sessionindex.h"

SessionManager::SessionManager(SessionIndex *index, QObject *parent) : QObject(parent), m_index(index) {
    // The CLI version goes in the status bar: the stream formats this app
    // reads are tied to it.
    const QString claude = ClaudeSession::findClaude();
    if (claude.isEmpty())
        return;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process] {
        m_cliVersion = QString::fromUtf8(process->readAllStandardOutput()).section(' ', 0, 0).trimmed();
        emit cliVersionChanged();
        process->deleteLater();
    });
    process->start(claude, {"--version"});
    loadCliInfo();
    checkAuth();
    m_authTimer.setInterval(60 * 60 * 1000);
    connect(&m_authTimer, &QTimer::timeout, this, &SessionManager::checkAuth);
    m_authTimer.start();
}

bool SessionManager::loginNeeded() const {
    if (m_auth.isEmpty())
        return false;   // not checked yet
    const QDateTime ends = loginExpires();
    return !loggedIn() || (ends.isValid() && QDateTime::currentDateTimeUtc().secsTo(ends) < 3 * 24 * 3600);
}

void SessionManager::checkAuth() {
    const QString claude = ClaudeSession::findClaude();
    if (claude.isEmpty())
        return;
    auto *status = new QProcess(this);
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("CLAUDE_CONFIG_DIR");
    status->setProcessEnvironment(env);
    connect(status, &QProcess::finished, this, [this, status] {
        const auto o = QJsonDocument::fromJson(status->readAllStandardOutput()).object();
        status->deleteLater();
        if (o.isEmpty())
            return;
        m_auth = o.toVariantMap();
        emit authChanged();
    });
    status->start(claude, {"auth", "status", "--json"});
}

void SessionManager::login() {
    const QString claude = ClaudeSession::findClaude();
    if (claude.isEmpty())
        return;
    auto *term = new QProcess(this);
    connect(term, &QProcess::finished, this, [this, term] {
        term->deleteLater();
        checkAuth();
    });
    ClaudeSession::openTerminal(QDir::homePath(), {"--app-id=agent-deck-login", "--title=Claude login"},
                                {claude, "auth", "login"}, term);
}

SessionManager::~SessionManager() {
    // Startup probes (--version, the initialize handshake) end with the app.
    for (auto *probe : findChildren<QProcess *>(Qt::FindDirectChildrenOnly))
        if (probe->state() != QProcess::NotRunning) {
            probe->kill();
            probe->waitForFinished(500);
        }
}

void SessionManager::loadCliInfo() {
    const QString claude = ClaudeSession::findClaude();
    if (claude.isEmpty())
        return;
    // The initialize handshake alone answers with everything the pickers
    // need; closing stdin right after ends the process without a turn.
    auto *probe = new QProcess(this);
    auto buffer = std::make_shared<QByteArray>();
    probe->setWorkingDirectory(QDir::homePath());
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("CLAUDE_CONFIG_DIR");
    probe->setProcessEnvironment(env);
    connect(probe, &QProcess::readyReadStandardOutput, this, [this, probe, buffer] {
        *buffer += probe->readAllStandardOutput();
        int nl;
        while ((nl = buffer->indexOf('\n')) >= 0) {
            const auto o = QJsonDocument::fromJson(buffer->left(nl)).object();
            buffer->remove(0, nl + 1);
            if (o.value("type") == "control_response") {
                m_cliInfo = o.value("response").toObject().value("response").toObject().toVariantMap();
                emit cliInfoChanged();
                probe->closeWriteChannel();
            }
        }
    });
    connect(probe, &QProcess::finished, probe, &QObject::deleteLater);
    probe->start(claude, {"-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose"});
    probe->write(R"({"type":"control_request","request_id":"info","request":{"subtype":"initialize"}})" "\n");
}

QStringList SessionManager::runningIds() const {
    QStringList ids;
    for (auto *s : m_sessions)
        if (s->running())
            ids << s->sessionId();
    return ids;
}

ClaudeSession *SessionManager::adopt(ClaudeSession *session) {
    m_sessions.insert(session->sessionId(), session);
    if (m_context)
        session->setContextProvider(m_context);
    connect(session, &ClaudeSession::stateChanged, this, &SessionManager::runningChanged);
    connect(session, &ClaudeSession::recordSeen, this,
            [this, session](const QJsonObject &r, const QString &p, bool live) { emit recordSeen(session, r, p, live); });
    // A finished turn usually brings a new title or prompt into the list.
    connect(session, &ClaudeSession::turnFinished, m_index, &SessionIndex::rescan);
    connect(session, &ClaudeSession::loginRequested, this, &SessionManager::login);
    connect(session, &ClaudeSession::sessionIdChanged, this, [this, session](const QString &old) {
        m_sessions.remove(old);
        m_sessions.insert(session->sessionId(), session);
        if (session == m_current)
            emit currentIdChanged();
        m_index->rescan();
    });
    return session;
}

void SessionManager::setCurrent(ClaudeSession *session) {
    if (m_current == session)
        return;
    m_current = session;
    emit currentChanged();
    emit currentIdChanged();
}

void SessionManager::open(const QVariantMap &row) {
    const QString id = row.value("sessionId").toString();
    if (id.isEmpty())
        return;
    if (auto *existing = m_sessions.value(id)) {
        setCurrent(existing);
        return;
    }
    ClaudeSession::Options options;
    options.sessionId = id;
    options.projectPath = row.value("projectPath").toString();
    options.resume = true;
    // The user's own default mode, else Omarchy's (its agent launcher runs
    // `claude --permission-mode auto`). The transcript's last recorded mode
    // wins when it has one, except bypassPermissions (see loadTranscript).
    options.permissionMode = resumeMode();
    options.extraArgs = m_extraArgs;
    auto *session = adopt(new ClaudeSession(options, this));
    session->setTitle(row.value("title").toString());
    // Warn only if something else keeps writing the transcript (a terminal
    // still running this chat); a recent write alone is no proof, the app's
    // own previous instance may have made it.
    session->watchForOtherWriter(row.value("filePath").toString());
    // Announce first, so views that follow the session see the replay.
    setCurrent(session);
    emit sessionOpened(session);
    session->loadTranscript(row.value("filePath").toString());
}

QString SessionManager::resumeMode() const {
    const QString mode = SettingsStore(m_settingsHome).userSetting("permissions.defaultMode").toString();
    // Skipping every prompt is never the starting point of a chat reopened from disk.
    return mode.isEmpty() || mode == "bypassPermissions" ? QStringLiteral("auto") : mode;
}

void SessionManager::newSession(const QString &projectPath, const QString &model, const QString &permissionMode,
                                const QString &worktree) {
    ClaudeSession::Options options;
    options.sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    options.projectPath = expandPath(projectPath);
    options.model = model;
    options.permissionMode = permissionMode;
    options.extraArgs = m_extraArgs;
    // "-" asks for a worktree with a generated name, like `claude -w`.
    if (!worktree.isEmpty())
        options.extraArgs << (worktree == "-" ? QStringList{"--worktree"} : QStringList{"--worktree", worktree});
    auto *session = adopt(new ClaudeSession(options, this));
    session->setTitle(tr("New session in %1").arg(QDir(options.projectPath).dirName()));
    setCurrent(session);
    emit sessionOpened(session);
}

void SessionManager::fork(const QVariantMap &row, const QString &beforeMessage) {
    const QString source = row.value("sessionId").toString();
    if (source.isEmpty())
        return;
    ClaudeSession::Options options;
    // A placeholder id until the CLI names the fork in its first init.
    options.sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    options.projectPath = row.value("projectPath").toString();
    options.forkFrom = source;
    options.permissionMode = resumeMode();
    options.extraArgs = m_extraArgs;
    auto *session = adopt(new ClaudeSession(options, this));
    session->setTitle(tr("Fork of %1").arg(row.value("title").toString()));
    setCurrent(session);
    emit sessionOpened(session);
    session->loadTranscript(row.value("filePath").toString());
    if (!beforeMessage.isEmpty()) {
        // Same as a rewind, but in the copy: the original stays untouched.
        session->rewindConversation(beforeMessage);
    }
}

void SessionManager::forkCurrent(const QString &beforeMessage) {
    if (!m_current)
        return;
    for (const auto &s : m_index->sessions())
        if (s.id == m_current->sessionId()) {
            fork({{"sessionId", s.id}, {"projectPath", s.projectPath}, {"title", m_current->title()},
                  {"filePath", s.filePath}}, beforeMessage);
            return;
        }
}

bool SessionManager::trash(const QVariantMap &row) {
    const QString id = row.value("sessionId").toString();
    const QString file = row.value("filePath").toString();
    if (id.isEmpty() || file.isEmpty())
        return false;
    if (auto *open = m_sessions.take(id)) {
        if (open == m_current)
            setCurrent(nullptr);
        open->stop();
        open->deleteLater();
    }
    // The transcript, and beside it a folder of the same name with the
    // sub-agent transcripts and tool results.
    bool ok = QFile::moveToTrash(file);
    const QString folder = file.left(file.size() - 6);
    if (QFileInfo(folder).isDir())
        ok = QFile::moveToTrash(folder) && ok;
    m_index->rescan();
    return ok;
}

QStringList SessionManager::recentProjects() const {
    QStringList projects;
    for (const auto &s : m_index->sessions())
        if (!s.projectPath.isEmpty() && !projects.contains(s.projectPath))
            projects << s.projectPath;
    return projects;
}

QString SessionManager::expandPath(const QString &path) const {
    QString p = path.trimmed();
    if (p == "~" || p.startsWith("~/"))
        p = QDir::homePath() + p.mid(1);
    return QDir::cleanPath(p);
}
