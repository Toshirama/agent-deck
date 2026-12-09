#include "claudesession.h"
#include "inputhelpers.h"

#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <unistd.h>
#include <QGuiApplication>
#include <QMimeData>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>
#include <QDateTime>
#include <QDirIterator>
#include <QSet>
#include <QSettings>

namespace {

QString blockText(const QJsonValue &content) {
    if (content.isString())
        return content.toString();
    QStringList parts;
    for (const auto &v : content.toArray()) {
        const auto block = v.toObject();
        if (block.value("type") == "text")
            parts << block.value("text").toString();
        else if (block.value("type") == "image")
            parts << QObject::tr("[image]");
    }
    return parts.join("\n");
}

QString clip(const QString &text, int max = 6000) {
    return text.size() > max ? text.left(max) + "\n…" : text;
}

// Transcript lines carry wrappers that the terminal hides. Returns an empty
// string for records that are not something the user typed.
QString visibleUserText(QString text) {
    text = text.trimmed();
    // agent-deck puts task check-offs ahead of the message; hide them again.
    if (text.startsWith("[agent-deck] ")) {
        const int split = text.indexOf("\n\n");
        text = split < 0 ? QString() : text.mid(split + 2).trimmed();
    }
    static const QRegularExpression command("<command-name>([^<]*)</command-name>");
    if (const auto m = command.match(text); m.hasMatch())
        return m.captured(1).trimmed();
    if (text.startsWith("<local-command") || text.startsWith("<system-reminder") || text.startsWith("Caveat:")
        || text.startsWith("<task-notification") || text.startsWith("<command-"))
        return {};
    return text;
}

} // namespace

ClaudeSession::ClaudeSession(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_model(options.model), m_permissionMode(options.permissionMode),
      m_resumeNext(options.resume) {
    m_process.setWorkingDirectory(options.projectPath);
    m_process.setProcessChannelMode(QProcess::SeparateChannels);

    // Same environment the Omarchy agent launcher gives Claude in a terminal.
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("CLAUDE_CONFIG_DIR");
    env.insert("OMARCHY_AGENT_CLAUDE_HOME", "");
    // Lets rewind_files restore files to before any message (checkpoints).
    env.insert("CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING", "1");
    m_chatToken = QUuid::createUuid().toString(QUuid::Id128);
    env.insert("AGENT_DECK_CHAT", m_chatToken);
    m_process.setProcessEnvironment(env);

    m_bell = QSettings().value("bell/" + options.sessionId, false).toBool();
    refreshGitBranch();
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &ClaudeSession::readOutput);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            setError(tr("Could not start claude: %1").arg(m_process.errorString()));
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString err = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
        // Later messages continue the same transcript in a new process.
        m_resumeNext = true;
        if (!m_transcript.isEmpty())
            watchForOtherWriter(m_transcript);
        if (status != QProcess::NormalExit || (code != 0 && !err.isEmpty()))
            setError(err.isEmpty() ? tr("claude exited with code %1").arg(code) : err.right(600));
        setBusy(false);
    });
}

ClaudeSession::~ClaudeSession() {
    stop();
    // Helpers still running (git branch lookup, ! commands) end with the chat.
    for (auto *helper : findChildren<QProcess *>(Qt::FindDirectChildrenOnly))
        if (helper != &m_process && helper->state() != QProcess::NotRunning) {
            helper->kill();
            helper->waitForFinished(500);
        }
}

void ClaudeSession::setTitle(const QString &title) {
    if (title != m_title) {
        m_title = title;
        emit titleChanged();
    }
}

void ClaudeSession::watchForOtherWriter(const QString &transcript) {
    m_transcript = transcript;
    m_transcriptSize = QFileInfo(transcript).size();
    if (!m_writerCheck) {
        m_writerCheck = new QTimer(this);
        m_writerCheck->setInterval(2000);
        connect(m_writerCheck, &QTimer::timeout, this, [this] {
            // Our own process writes to the transcript too; only growth
            // while it is not running points at another writer.
            const qint64 size = QFileInfo(m_transcript).size();
            if (!running() && size != m_transcriptSize)
                setRunningElsewhere(true);
            m_transcriptSize = size;
        });
    }
    m_writerCheck->start();
}

void ClaudeSession::setRunningElsewhere(bool value) {
    if (value != m_runningElsewhere) {
        m_runningElsewhere = value;
        emit stateChanged();
    }
}

QString ClaudeSession::findClaude() {
    // A launcher-started app may not have mise's shims on PATH, so also look
    // where the native installer and mise put the binary.
    QString path = QStandardPaths::findExecutable("claude");
    if (!path.isEmpty())
        return path;
    const QString home = QDir::homePath();
    for (const auto &candidate : {home + "/.local/bin/claude", home + "/.claude/local/claude",
                                  home + "/.local/share/mise/installs/claude/latest/claude",
                                  home + "/.local/share/mise/shims/claude"})
        if (QFileInfo(candidate).isExecutable())
            return candidate;
    return {};
}

QStringList ClaudeSession::arguments() const {
    QStringList args{"-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
                     "--include-partial-messages", "--permission-prompt-tool", "stdio",
                     // Echoes each message when the CLI takes it up, so queued ones can show as such.
                     "--replay-user-messages",
                     // After each turn the CLI may send a prompt_suggestion: its guess at your next prompt.
                     "--prompt-suggestions"};
    if (!m_options.forkFrom.isEmpty())
        args << "--resume" << m_options.forkFrom << "--fork-session";
    else if (m_resumeNext)
        args << "--resume" << m_options.sessionId;
    else
        args << "--session-id" << m_options.sessionId;
    if (!m_options.resumeAt.isEmpty() && (m_resumeNext || !m_options.forkFrom.isEmpty()))
        args << "--resume-session-at" << m_options.resumeAt;
    if (!m_options.model.isEmpty())
        args << "--model" << m_options.model;
    if (!m_options.permissionMode.isEmpty())
        args << "--permission-mode" << m_options.permissionMode;
    // Picker choices made before the process ran go in at its start.
    if (!m_flags.isEmpty())
        args << "--settings" << QString::fromUtf8(QJsonDocument(m_flags).toJson(QJsonDocument::Compact));
    return args + m_options.extraArgs;
}

void ClaudeSession::request(const QString &prefix, const QJsonObject &body) {
    start();
    write({{"type", "control_request"}, {"request_id", QString("%1-%2").arg(prefix).arg(++m_requestCounter)},
           {"request", body}});
}

void ClaudeSession::applyFlag(const QString &key, const QJsonValue &value) {
    if (value.isNull() || (value.isString() && value.toString().isEmpty()))
        m_flags.remove(key);
    else
        m_flags.insert(key, value);
    if (running())
        write({{"type", "control_request"}, {"request_id", QString("flag-%1").arg(++m_requestCounter)},
               {"request", QJsonObject{{"subtype", "apply_flag_settings"}, {"settings", QJsonObject{{key, value}}}}}});
    emit infoChanged();
}

void ClaudeSession::setModel(const QString &model) {
    m_options.model = model;
    if (running())
        write({{"type", "control_request"}, {"request_id", QString("model-%1").arg(++m_requestCounter)},
               {"request", QJsonObject{{"subtype", "set_model"}, {"model", model}}}});
    emit infoChanged();
}

void ClaudeSession::setEffort(const QString &level) { applyFlag("effortLevel", level); }
void ClaudeSession::setFastMode(bool on) { applyFlag("fastMode", on); }
void ClaudeSession::setOutputStyle(const QString &style) { applyFlag("outputStyle", style == "default" ? QString() : style); }

void ClaudeSession::renameSession(const QString &title) {
    if (title.trimmed().isEmpty())
        return;
    setTitle(title.trimmed());
    if (running())
        write({{"type", "control_request"}, {"request_id", QString("rename-%1").arg(++m_requestCounter)},
               {"request", QJsonObject{{"subtype", "rename_session"}, {"title", title.trimmed()}}}});
    else
        m_pendingTitle = title.trimmed();
}

void ClaudeSession::requestSettings() { request("settings", {{"subtype", "get_settings"}}); }
void ClaudeSession::requestMcpStatus() { request("mcp", {{"subtype", "mcp_status"}}); }
void ClaudeSession::mcpToggle(const QString &server, bool enabled) {
    request("mcpset", {{"subtype", "mcp_toggle"}, {"serverName", server}, {"enabled", enabled}});
    QTimer::singleShot(600, this, &ClaudeSession::requestMcpStatus);
}
void ClaudeSession::mcpReconnect(const QString &server) {
    request("mcpset", {{"subtype", "mcp_reconnect"}, {"serverName", server}});
    QTimer::singleShot(1500, this, &ClaudeSession::requestMcpStatus);
}

void ClaudeSession::start() {
    if (running())
        return;
    const QString claude = findClaude();
    if (claude.isEmpty()) {
        setError(tr("The claude command was not found. Install Claude Code or add it to PATH."));
        return;
    }
    if (!QFileInfo(m_options.projectPath).isDir()) {
        setError(tr("The project folder %1 does not exist.").arg(m_options.projectPath));
        return;
    }
    setError({});
    m_buffer.clear();
    m_process.start(claude, arguments());
    // A fork or a rewind applies to this start only; the CLI continues the
    // (new) session normally afterwards.
    m_options.forkFrom.clear();
    m_options.resumeAt.clear();
    // From here on this app writes the transcript; the warning has done its job.
    if (m_writerCheck)
        m_writerCheck->stop();
    setRunningElsewhere(false);
    // The initialize handshake tells the CLI that this host answers
    // permission questions over stdio.
    write({{"type", "control_request"}, {"request_id", QString("init-%1").arg(++m_requestCounter)},
           {"request", QJsonObject{{"subtype", "initialize"}}}});
    emit stateChanged();
}

void ClaudeSession::write(const QJsonObject &message) {
    if (devEnvSet("AGENT_DECK_TRACE"))
        qInfo("agent-deck: >> %s", QJsonDocument(message).toJson(QJsonDocument::Compact).left(160).constData());
    m_process.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}

QStringList ClaudeSession::attachments() const {
    QStringList urls;
    for (const auto &a : m_attachments)
        urls << "data:" + a.mediaType + ";base64," + QString::fromLatin1(a.base64);
    return urls;
}

bool ClaudeSession::attachFile(const QString &path) {
    static const QStringList images{"png", "jpg", "jpeg", "gif", "webp", "bmp"};
    if (!images.contains(QFileInfo(path).suffix().toLower()))
        return false;
    return attachImage(QImage(path));
}

bool ClaudeSession::pasteImage() {
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime || !mime->hasImage())
        return false;
    return attachImage(qvariant_cast<QImage>(mime->imageData()));
}

bool ClaudeSession::attachImage(const QImage &source) {
    if (source.isNull())
        return false;
    // The API scales anything larger down anyway; doing it here keeps the
    // message small. PNG keeps screenshots crisp; very large ones go JPEG.
    QImage image = source;
    if (std::max(image.width(), image.height()) > 2000)
        image = image.scaled(2000, 2000, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QString type = "image/png";
    image.save(&buffer, "PNG");
    if (bytes.size() > 3'500'000) {
        bytes.clear();
        buffer.seek(0);
        image.convertToFormat(QImage::Format_RGB32).save(&buffer, "JPEG", 85);
        type = "image/jpeg";
    }
    m_attachments << Attachment{type, bytes.toBase64()};
    emit attachmentsChanged();
    return true;
}

void ClaudeSession::removeAttachment(int index) {
    if (index < 0 || index >= m_attachments.size())
        return;
    m_attachments.removeAt(index);
    emit attachmentsChanged();
}

void ClaudeSession::appendChoice(const QString &text, const QList<QPair<QString, QString>> &options) {
    QJsonArray list;
    for (const auto &o : options)
        list.append(QJsonObject{{"label", o.first}, {"action", o.second}});
    ChatModel::Item item;
    item.kind = ChatModel::Choice;
    item.text = text;
    item.input = {{"options", list}};
    item.status = "pending";
    m_chat.append(item);
}

// Commands that only make sense inside the terminal UI never reach the CLI
// (in this mode it would wait forever); each gets an answer here instead.
bool ClaudeSession::handleLocalCommand(const QString &text) {
    if (!text.startsWith('/'))
        return false;
    const QString name = text.mid(1).section(' ', 0, 0).trimmed();
    if (!m_terminalOnly.contains(name))
        return false;
    ChatModel::Item echo;
    echo.kind = ChatModel::User;
    echo.text = text;
    m_chat.append(echo);
    if (name == "reload-plugins") {
        if (running())
            write({{"type", "control_request"}, {"request_id", QString("reload-%1").arg(++m_requestCounter)},
                   {"request", QJsonObject{{"subtype", "reload_plugins"}}}});
        ChatModel::Item note;
        note.kind = ChatModel::Notice;
        note.text = running() ? tr("Plugins, skills and agents reloaded")
                              : tr("Plugins load fresh when the session starts");
        m_chat.append(note);
    } else if (name == "login") {
        appendChoice(tr("Signing in opens your browser from a terminal, as in Claude Code."),
                     {{tr("Log in"), "login"}});
    } else if (name == "logout") {
        appendChoice(tr("Log out of Claude Code on this computer? Terminal sessions are logged out too."),
                     {{tr("Log out"), "terminal:logout"}});
    } else if (name == "doctor") {
        appendChoice(tr("/doctor checks your Claude Code installation and only runs in a terminal."),
                     {{tr("Open in a terminal"), "terminal:doctor"}});
    } else if (name == "color") {
        appendChoice(tr("/color colours the terminal's prompt bar. agent-deck follows your Omarchy theme instead."), {});
    } else if (name == "focus") {
        appendChoice(tr("/focus hides tool output in the terminal. Here tool calls are already one-line rows you "
                        "can expand."), {});
    } else if (name == "send-to-project") {
        appendChoice(tr("/send-to-project hands a message to a Claude session open in another terminal. Open that "
                        "project's chat on the left and send it there instead."), {});
    } else {
        appendChoice(tr("/%1 only works in the terminal version of Claude Code.").arg(name),
                     {{tr("Open in a terminal"), "terminal:claude"}});
    }
    return true;
}

void ClaudeSession::openTerminal(const QString &folder, const QStringList &footArgs, const QStringList &command,
                                 QProcess *process) {
    // The command runs as "$0" "$@": its words are arguments, never shell text.
    const QStringList args = footArgs + QStringList{"--working-directory", folder.isEmpty() ? QDir::homePath() : folder,
                                                    "sh", "-c", "\"$0\" \"$@\"; echo; read -n1 -p 'Press any key to close.'"}
                             + command;
    if (process)
        process->start("foot", args);
    else
        QProcess::startDetached("foot", args);
}

void ClaudeSession::choose(int row, const QString &action) {
    if (row < 0 || row >= m_chat.rowCount() || m_chat.at(row).kind != ChatModel::Choice)
        return;
    if (action.startsWith("terminal:")) {
        // A fixed set of terminal actions; the action text never reaches a shell.
        static const QHash<QString, QStringList> actions{
            {"terminal:logout", {"auth", "logout"}}, {"terminal:doctor", {"doctor"}}, {"terminal:claude", {}}};
        const auto it = actions.constFind(action);
        const QString claude = findClaude();
        if (it == actions.cend() || claude.isEmpty())
            return;
        openTerminal(m_options.projectPath, {}, QStringList{claude} + *it);
        return;
    }
    if (action == "login") {
        emit loginRequested();
        return;
    }
    if (action == "clear-view") {
        m_chat.clear();
        ChatModel::Item note;
        note.kind = ChatModel::Notice;
        note.text = tr("Context cleared");
        m_chat.append(note);
        return;
    }
    auto &item = m_chat.at(row);
    item.status = "done";
    if (action == "keep-view")
        item.text = tr("Context cleared. The messages above stay visible, but Claude no longer sees them.");
    m_chat.touch(row);
}

QVariantList ClaudeSession::checkpoints() const {
    QVariantList list;
    for (int i = m_chat.rowCount() - 1; i >= 0; --i) {
        const auto &item = m_chat.at(i);
        if (item.kind == ChatModel::User && !item.key.isEmpty())
            list << QVariantMap{{"uuid", item.key}, {"text", item.text.isEmpty() ? tr("[image]") : item.text}, {"row", i}};
    }
    return list;
}

QString ClaudeSession::parentOf(const QString &uuid) const {
    const int row = m_chat.findKey(uuid);
    return row >= 0 ? m_chat.at(row).parent : QString();
}

void ClaudeSession::previewRewind(const QString &uuid) {
    start();
    const QString id = QString("rwd-%1").arg(++m_requestCounter);
    m_rewindRequests.insert(id, uuid);
    write({{"type", "control_request"}, {"request_id", id},
           {"request", QJsonObject{{"subtype", "rewind_files"}, {"user_message_id", uuid}, {"dry_run", true}}}});
}

void ClaudeSession::rewindFiles(const QString &uuid) {
    start();
    const QString id = QString("rwf-%1").arg(++m_requestCounter);
    m_rewindRequests.insert(id, uuid);
    write({{"type", "control_request"}, {"request_id", id},
           {"request", QJsonObject{{"subtype", "rewind_files"}, {"user_message_id", uuid}}}});
}

void ClaudeSession::handleControlResponse(const QJsonObject &response) {
    const QString id = response.value("request_id").toString();
    const auto answer = response.value("response").toObject();
    if (id.startsWith("settings-")) {
        emit settingsReceived(answer.toVariantMap());
        return;
    }
    if (id.startsWith("mcp-")) {
        emit mcpStatusReceived(answer.value("mcpServers").toArray().toVariantList());
        return;
    }
    if (id.startsWith("init-") && !m_pendingTitle.isEmpty()) {
        write({{"type", "control_request"}, {"request_id", QString("rename-%1").arg(++m_requestCounter)},
               {"request", QJsonObject{{"subtype", "rename_session"}, {"title", m_pendingTitle}}}});
        m_pendingTitle.clear();
    }
    if (!m_rewindRequests.contains(id))
        return;
    const QString uuid = m_rewindRequests.take(id);
    const auto body = response.value("response").toObject();
    const QString error = response.value("subtype") == "error" ? response.value("error").toString()
                                                                : body.value("error").toString();
    if (id.startsWith("rwd-")) {
        QStringList files;
        for (const auto &f : body.value("filesChanged").toArray())
            files << f.toString();
        emit rewindPreview(uuid, body.value("canRewind").toBool(), files, body.value("insertions").toInt(),
                           body.value("deletions").toInt(), error);
    } else {
        const bool ok = error.isEmpty() && body.value("canRewind").toBool(true);
        ChatModel::Item note;
        note.kind = ok ? ChatModel::Notice : ChatModel::Error;
        note.text = ok ? tr("Files restored to before “%1”").arg(m_chat.findKey(uuid) >= 0
                                                                     ? m_chat.at(m_chat.findKey(uuid)).text.left(60)
                                                                     : uuid.left(8))
                       : tr("Could not restore files: %1").arg(error);
        m_chat.append(note);
        emit filesRewound(ok, error);
    }
}

QString ClaudeSession::rewindConversation(const QString &uuid) {
    const int row = m_chat.findKey(uuid);
    if (row < 0 || m_busy)
        return {};
    const QString text = m_chat.at(row).text;
    const QString parent = m_chat.at(row).parent;
    stop();
    if (parent.isEmpty()) {
        // Before the first message there is nothing to resume: start afresh.
        m_options.sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_options.forkFrom.clear();
        m_resumeNext = false;
    } else {
        m_options.resumeAt = parent;
        m_resumeNext = true;
    }
    m_lastUuid = parent;
    while (m_chat.rowCount() > row)
        m_chat.removeLast();
    ChatModel::Item note;
    note.kind = ChatModel::Notice;
    note.text = tr("Rewound to before this message");
    m_chat.append(note);
    return text;
}

QVariantMap *ClaudeSession::task(const QString &id) {
    for (auto &t : m_tasks)
        if (t.value("id") == id)
            return &t;
    return nullptr;
}

QVariantList ClaudeSession::tasks() const {
    QVariantList list;
    for (const auto &t : m_tasks)
        list << t;
    return list;
}

int ClaudeSession::runningTasks() const {
    return int(std::count_if(m_tasks.begin(), m_tasks.end(), [](const QVariantMap &t) { return t.value("status") == "running"; }));
}

void ClaudeSession::stopTask(const QString &id) {
    if (running())
        write({{"type", "control_request"}, {"request_id", QString("stop-%1").arg(++m_requestCounter)},
               {"request", QJsonObject{{"subtype", "stop_task"}, {"task_id", id}}}});
}

QString ClaudeSession::taskOutput(const QString &id, int lines) const {
    // The CLI names the file in the finish notice; while a task runs it
    // lives in <tmp>/claude-<uid>/<project>/<session>/tasks/<id>.output.
    // Only that folder is trusted: other users can write to /tmp too.
    const QString root = QFileInfo(QDir::tempPath() + "/claude-" + QString::number(getuid())).canonicalFilePath();
    auto inside = [&root](const QString &candidate) {
        const QString real = QFileInfo(candidate).canonicalFilePath();
        return !root.isEmpty() && !real.isEmpty() && real.startsWith(root + "/");
    };
    QString path = m_taskOutputs.value(id);
    if (path.isEmpty()) {
        for (const auto &t : m_tasks)
            if (t.value("id") == id && inside(t.value("outputFile").toString()))
                path = t.value("outputFile").toString();
    }
    if (path.isEmpty() && !root.isEmpty() && !id.contains('/')) {
        QDirIterator it(root, {id + ".output"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString candidate = it.next();
            if (candidate.contains("/" + m_options.sessionId + "/") && inside(candidate)) {
                path = candidate;
                break;
            }
        }
    }
    if (!path.isEmpty())
        m_taskOutputs.insert(id, path);
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    if (file.size() > 64 * 1024)
        file.seek(file.size() - 64 * 1024);
    const QStringList all = QString::fromUtf8(file.readAll()).split('\n');
    return all.mid(std::max<qsizetype>(0, all.size() - lines)).join('\n').trimmed();
}

void ClaudeSession::refreshGitBranch() {
    auto *git = new QProcess(this);
    git->setWorkingDirectory(m_worktreePath.isEmpty() ? m_options.projectPath : m_worktreePath);
    connect(git, &QProcess::finished, this, [this, git](int code) {
        const QString branch = code == 0 ? QString::fromUtf8(git->readAllStandardOutput()).trimmed() : QString();
        git->deleteLater();
        if (branch != m_gitBranch) {
            m_gitBranch = branch;
            emit infoChanged();
        }
    });
    startGit(*git, {"branch", "--show-current"});
}

void ClaudeSession::setBell(bool on) {
    if (on == m_bell)
        return;
    m_bell = on;
    QSettings().setValue("bell/" + m_options.sessionId, on);
    emit bellChanged();
}

void ClaudeSession::notifyDesktop(const QString &title, const QString &body) {
    // Only when the user looks elsewhere; a focused window shows it anyway.
    // AGENT_DECK_NOTIFY_ALWAYS ignores focus, for testing offscreen.
    if (!m_bell || (QGuiApplication::focusWindow() && !devEnvSet("AGENT_DECK_NOTIFY_ALWAYS")))
        return;
    // Titles can be AI-made; daemons such as mako read markup, so escape it.
    QProcess::startDetached("notify-send", {"--app-name=agent-deck", "--icon=agent-deck",
                                            (title.isEmpty() ? QStringLiteral("agent-deck") : title).toHtmlEscaped(),
                                            body.toHtmlEscaped()});
}

void ClaudeSession::runShell(const QString &command) {
    ChatModel::Item item;
    item.kind = ChatModel::Tool;
    item.toolName = "!";
    item.text = command;
    item.detail = "$ " + command;
    item.status = "running";
    item.key = "shell-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString key = item.key;
    m_chat.append(item);
    auto *shell = new QProcess(this);
    shell->setWorkingDirectory(m_options.projectPath);
    connect(shell, &QProcess::finished, this, [this, shell, key, command](int code, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(shell->readAllStandardOutput());
        const QString err = QString::fromUtf8(shell->readAllStandardError());
        shell->deleteLater();
        const int row = m_chat.findKey(key);
        if (row >= 0) {
            auto &it = m_chat.at(row);
            it.result = clip((out + (err.isEmpty() ? QString() : "\n" + err)).trimmed());
            it.status = status == QProcess::NormalExit && code == 0 ? "done" : "error";
            m_chat.touch(row);
        }
        // The same tags the terminal uses for its bash mode.
        m_shellContext += (m_shellContext.isEmpty() ? QString() : "\n") + "<bash-input>" + command
                          + "</bash-input>\n<bash-stdout>" + clip(out, 20000) + "</bash-stdout>\n<bash-stderr>"
                          + clip(err, 5000) + "</bash-stderr>";
        emit shellContextChanged();
    });
    shell->start("bash", {"-lc", command});
}

void ClaudeSession::send(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() && m_attachments.isEmpty())
        return;
    if (m_attachments.isEmpty() && handleLocalCommand(trimmed))
        return;
    // "!command" runs in the project folder right here, as in the terminal;
    // its output goes along with the next message.
    if (m_attachments.isEmpty() && trimmed.startsWith('!') && trimmed.size() > 1) {
        runShell(trimmed.mid(1).trimmed());
        return;
    }
    clearSuggestion();
    emit prompted(trimmed);
    if (trimmed == "/clear")
        m_pendingClear = true;
    start();
    if (!running() && m_process.state() != QProcess::Starting)
        return;
    QString context = m_context ? m_context(m_options.sessionId) : QString();
    if (!m_shellContext.isEmpty()) {
        context = context.isEmpty() ? m_shellContext : context + "\n\n" + m_shellContext;
        m_shellContext.clear();
        emit shellContextChanged();
        ChatModel::Item note;
        note.kind = ChatModel::Notice;
        note.text = tr("Shell output goes along with this message");
        m_chat.append(note);
    }
    if (!context.isEmpty() && !context.startsWith("<bash-input>")) {
        ChatModel::Item note;
        note.kind = ChatModel::Notice;
        note.text = tr("Told Claude about your task check-offs");
        m_chat.append(note);
    }
    ChatModel::Item item;
    item.kind = ChatModel::User;
    item.text = trimmed;
    item.images = attachments();
    // Until the CLI echoes it back, a message sent mid-turn waits in its queue.
    item.key = QUuid::createUuid().toString(QUuid::WithoutBraces);
    item.status = m_busy ? "queued" : "sent";
    item.parent = m_lastUuid;
    const QString uuid = item.key;
    m_lastUuid = uuid;
    m_chat.append(item);
    const QString body = context.isEmpty() ? trimmed : (trimmed.isEmpty() ? context : context + "\n\n" + trimmed);
    QJsonValue content = body;
    if (!m_attachments.isEmpty()) {
        QJsonArray blocks;
        for (const auto &a : std::as_const(m_attachments))
            blocks.append(QJsonObject{{"type", "image"},
                                      {"source", QJsonObject{{"type", "base64"}, {"media_type", a.mediaType},
                                                             {"data", QString::fromLatin1(a.base64)}}}});
        if (!body.isEmpty())
            blocks.append(QJsonObject{{"type", "text"}, {"text", body}});
        content = blocks;
        m_attachments.clear();
        emit attachmentsChanged();
    }
    write({{"type", "user"},
           {"uuid", uuid},
           {"message", QJsonObject{{"role", "user"}, {"content", content}}},
           {"parent_tool_use_id", QJsonValue::Null},
           {"session_id", m_options.sessionId}});
    setBusy(true, tr("Thinking…"));
}

void ClaudeSession::interrupt() {
    if (!running() || !m_busy)
        return;
    write({{"type", "control_request"}, {"request_id", QString("int-%1").arg(++m_requestCounter)},
           {"request", QJsonObject{{"subtype", "interrupt"}}}});
    setBusy(true, tr("Stopping…"));
}

void ClaudeSession::stop() {
    if (m_process.state() == QProcess::NotRunning)
        return;
    m_process.closeWriteChannel();
    if (!m_process.waitForFinished(1500)) {
        m_process.terminate();
        if (!m_process.waitForFinished(1500))
            m_process.kill();
    }
}

void ClaudeSession::setPermissionMode(const QString &mode) {
    if (mode.isEmpty())
        return;
    m_options.permissionMode = mode;
    if (running())
        write({{"type", "control_request"}, {"request_id", QString("mode-%1").arg(++m_requestCounter)},
               {"request", QJsonObject{{"subtype", "set_permission_mode"}, {"mode", mode}}}});
    if (mode != m_permissionMode) {
        m_permissionMode = mode;
        emit infoChanged();
    }
}

void ClaudeSession::cycleMode() {
    const auto order = cycleOrder();
    const int at = order.indexOf(m_permissionMode.isEmpty() ? QStringLiteral("default") : m_permissionMode);
    setPermissionMode(order.value((at + 1) % order.size()));
}

void ClaudeSession::respond(int row, const QString &decision, const QVariantMap &answers) {
    if (row < 0 || row >= m_chat.rowCount())
        return;
    auto &item = m_chat.at(row);
    if (item.status != "pending" || item.requestId.isEmpty())
        return;

    QJsonObject response;
    // Approving a plan picks the mode the work continues in, like the
    // terminal's "Yes, and auto-accept edits" choices.
    if (decision.startsWith("plan:")) {
        setPermissionMode(decision.mid(5));
        response = {{"behavior", "allow"}, {"updatedInput", item.input}};
        item.status = "allowed";
        item.result = tr("Plan approved, continuing in %1").arg(decision.mid(5));
        write({{"type", "control_response"},
               {"response", QJsonObject{{"subtype", "success"}, {"request_id", item.requestId}, {"response", response}}}});
        m_chat.touch(row);
        setBusy(true, tr("Working…"));
        return;
    }
    if (decision == "deny") {
        response = {{"behavior", "deny"},
                    {"message", item.toolName == "mcp__agent-deck__project_attach"
                                    ? tr("User declined; do not ask again for this project in this chat.")
                                    : item.toolName == "ExitPlanMode" ? tr("The user wants to keep planning. Ask what to change.")
                                                                : tr("The user denied this in agent-deck.")}};
        item.status = "denied";
    } else {
        QJsonObject input = item.input;
        if (!answers.isEmpty())
            input.insert("answers", QJsonObject::fromVariantMap(answers));
        response = {{"behavior", "allow"}, {"updatedInput", input}};
        if (decision == "always" && !item.suggestions.isEmpty())
            response.insert("updatedPermissions", item.suggestions);
        item.status = "allowed";
        if (!answers.isEmpty()) {
            QStringList lines;
            for (auto it = answers.cbegin(); it != answers.cend(); ++it)
                lines << it.key() + " → " + it.value().toString();
            item.result = lines.join("\n");
        }
    }
    write({{"type", "control_response"},
           {"response", QJsonObject{{"subtype", "success"}, {"request_id", item.requestId}, {"response", response}}}});
    m_chat.touch(row);
    setBusy(true, tr("Working…"));
}

void ClaudeSession::clearSuggestion() {
    if (m_suggestion.isEmpty())
        return;
    m_suggestion.clear();
    emit suggestionChanged();
}

void ClaudeSession::setBusy(bool busy, const QString &activity) {
    // A new turn makes the last guess stale.
    if (busy)
        clearSuggestion();
    if (busy == m_busy && activity == m_activity)
        return;
    m_busy = busy;
    m_activity = busy ? activity : QString();
    emit stateChanged();
}

void ClaudeSession::setError(const QString &error) {
    if (error == m_error)
        return;
    m_error = error;
    if (!error.isEmpty()) {
        ChatModel::Item item;
        item.kind = ChatModel::Error;
        item.text = error;
        m_chat.append(item);
    }
    emit stateChanged();
}

void ClaudeSession::readOutput() {
    m_buffer += m_process.readAllStandardOutput();
    int newline;
    while ((newline = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(newline).trimmed();
        m_buffer.remove(0, newline + 1);
        if (line.isEmpty())
            continue;
        QJsonParseError parseError;
        const auto doc = QJsonDocument::fromJson(line, &parseError);
        if (doc.isObject()) {
            static const bool trace = devEnvSet("AGENT_DECK_TRACE");
            if (trace && doc.object().value("type") != "stream_event")
                qInfo("agent-deck: << %s", line.left(160).constData());
            handleRecord(doc.object(), true);
        } else
            // Length only: the line may hold prompts, file contents or tool output.
            qWarning("agent-deck: skipped an unreadable line from claude (%lld bytes)", static_cast<long long>(line.size()));
    }
}

void ClaudeSession::loadTranscript(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    while (!file.atEnd()) {
        const QByteArray line = file.readLine();
        // The session continues in the mode it was last in, as `claude
        // --resume` does in a terminal; without this it would fall back to
        // asking before every tool.
        if (line.contains("\"type\":\"permission-mode\"")) {
            const QString mode = QJsonDocument::fromJson(line).object().value("permissionMode").toString();
            // A transcript is only data: it may not switch off every prompt.
            if (!mode.isEmpty() && mode != "bypassPermissions" && !running()) {
                m_options.permissionMode = mode;
                m_permissionMode = mode;
                emit infoChanged();
            }
            continue;
        }
        // Only conversation records matter; skip the rest before parsing.
        if (!line.contains("\"type\":\"user\"") && !line.contains("\"type\":\"assistant\""))
            continue;
        const auto doc = QJsonDocument::fromJson(line);
        if (doc.isObject())
            handleRecord(doc.object(), false);
    }
}

bool ClaudeSession::handleTaskRecord(const QJsonObject &record) {
    // Background shell tasks, the main agent's and its sub-agents' alike.
    if (record.value("type") != "system")
        return false;
    const QString subtype = record.value("subtype").toString();
    if (subtype == "task_started") {
        if (record.contains("is_backgrounded") && !record.value("is_backgrounded").toBool()) {
            m_foregroundTasks.insert(record.value("task_id").toString());
            return true;
        }
        QVariantMap t{{"id", record.value("task_id").toString()},
                      {"description", record.value("description").toString()},
                      {"type", record.value("task_type").toString()}, {"status", "running"},
                      {"started", QDateTime::currentDateTime()}, {"toolUseId", record.value("tool_use_id").toString()}};
        if (!task(t.value("id").toString()))
            m_tasks.prepend(t);
        emit tasksChanged();
    } else if (subtype == "task_notification") {
        if (m_foregroundTasks.remove(record.value("task_id").toString()))
            return true;
        QVariantMap *t = task(record.value("task_id").toString());
        if (!t) {
            m_tasks.prepend({{"id", record.value("task_id").toString()}, {"description", record.value("summary").toString()}});
            t = &m_tasks.first();
        }
        t->insert("status", record.value("status").toString("completed"));
        t->insert("ended", QDateTime::currentDateTime());
        t->insert("summary", record.value("summary").toString());
        t->insert("outputFile", record.value("output_file").toString());
        emit tasksChanged();
        // The CLI tells the agent in a hidden message; tell the user too.
        ChatModel::Item note;
        note.kind = t->value("status") == "completed" ? ChatModel::Notice : ChatModel::Error;
        // A background sub-agent's "summary" is its whole report; the agent
        // gets that anyway, the chat only needs to say it is done.
        const bool report = record.value("summary_is_report").toBool() || t->value("type").toString().contains("agent");
        const QString description = t->value("description").toString();
        note.text = report ? (description.isEmpty() ? tr("Sub-agent finished") : tr("Sub-agent finished: %1").arg(description))
                           : record.value("summary").toString(tr("Background task finished"));
        m_chat.append(note);
    } else if (subtype == "background_tasks_changed") {
        // A task that left the list without a notification was stopped.
        QSet<QString> live;
        for (const auto &v : record.value("tasks").toArray()) {
            const auto o = v.toObject();
            const QString id = o.value("task_id").toString();
            live.insert(id);
            // A command that started in the foreground and was sent to the background later.
            if (m_foregroundTasks.remove(id) && !task(id))
                m_tasks.prepend({{"id", id}, {"description", o.value("description").toString()},
                                 {"type", o.value("task_type").toString()}, {"status", "running"},
                                 {"started", QDateTime::currentDateTime()}});
        }
        for (auto &t : m_tasks)
            if (t.value("status") == "running" && !live.contains(t.value("id").toString())) {
                t.insert("status", "stopped");
                t.insert("ended", QDateTime::currentDateTime());
            }
        emit tasksChanged();
    } else {
        return false;
    }
    return true;
}

void ClaudeSession::handleRecord(const QJsonObject &record, bool live) {
    const QString type = record.value("type").toString();
    // Live records name their owning Agent call; transcripts only flag
    // sidechains (sub-agents keep their own files beside the transcript).
    QString parent = record.value("parent_tool_use_id").toString();
    if (!live && record.value("isSidechain").toBool())
        return;
    emit recordSeen(record, parent, live);
    if (handleTaskRecord(record) || !parent.isEmpty())
        return;
    if (type == "control_response") {
        handleControlResponse(record.value("response").toObject());
        return;
    }
    // Every main-thread message is a possible rewind point for the next.
    struct LastUuid {
        ClaudeSession *s;
        QString uuid;
        ~LastUuid() { if (!uuid.isEmpty()) s->m_lastUuid = uuid; }
    } lastUuid{this, (type == "user" || type == "assistant") ? record.value("uuid").toString() : QString()};

    if (type == "system") {
        const QString subtype = record.value("subtype").toString();
        if (subtype == "init") {
            const QString id = record.value("session_id").toString();
            if (!id.isEmpty() && id != m_options.sessionId) {
                const QString old = m_options.sessionId;
                m_options.sessionId = id;
                m_resumeNext = true;
                emit sessionIdChanged(old);
            }
            const auto worktree = record.value("worktree");
            if (worktree.isObject()) {
                m_worktreePath = worktree.toObject().value("path").toString(worktree.toObject().value("worktreePath").toString());
                m_worktreeBranch = worktree.toObject().value("branch").toString(worktree.toObject().value("worktreeBranch").toString());
            } else if (worktree.isString()) {
                m_worktreePath = worktree.toString();
            }
            refreshGitBranch();
            for (const auto &v : record.value("terminal_slash_commands").toArray())
                if (!m_terminalOnly.contains(v.toString()))
                    m_terminalOnly << v.toString();
            m_model = record.value("model").toString(m_model);
            m_permissionMode = record.value("permissionMode").toString(m_permissionMode);
            emit infoChanged();
        } else if (subtype == "status") {
            // The CLI reports every mode change here, its own included
            // (approving a plan leaves plan mode).
            const QString mode = record.value("permissionMode").toString();
            if (!mode.isEmpty() && mode != m_permissionMode) {
                m_permissionMode = mode;
                m_options.permissionMode = mode;
                emit infoChanged();
            }
            if (record.value("status") == "requesting")
                setBusy(true, tr("Thinking…"));
        } else if (subtype == "thinking_tokens") {
            const int tokens = record.value("estimated_tokens").toInt();
            if (m_thinkingRow >= 0 && m_thinkingRow < m_chat.rowCount()
                && m_chat.at(m_thinkingRow).kind == ChatModel::Thinking) {
                m_chat.at(m_thinkingRow).detail = QString::number(tokens);
                m_chat.touch(m_thinkingRow);
            }
            setBusy(true, tr("Thinking… ~%1 tokens").arg(tokens));
        } else if (subtype == "compact_boundary") {
            ChatModel::Item item;
            item.kind = ChatModel::Notice;
            item.text = tr("Conversation compacted");
            m_chat.append(item);
        }
    } else if (type == "rate_limit_event") {
        const auto windows = record.value("rate_limit_info").toObject().value("unifiedWindows").toObject();
        m_fiveHour = windows.value("five_hour").toObject().value("utilization").toDouble(m_fiveHour);
        m_week = windows.value("seven_day").toObject().value("utilization").toDouble(m_week);
        emit usageChanged();
    } else if (type == "prompt_suggestion") {
        if (live && !m_busy) {
            m_suggestion = record.value("suggestion").toString().trimmed();
            emit suggestionChanged();
        }
    } else if (type == "command_lifecycle") {
        // Turns the CLI starts by itself (/loop, cron, ScheduleWakeup) get
        // a marker, so their output is not mistaken for an answer to you.
        if (record.value("state") == "started" && record.contains("wakeup_source")) {
            ChatModel::Item note;
            note.kind = ChatModel::Notice;
            note.text = tr("Scheduled run");
            m_chat.append(note);
            setBusy(true, tr("Scheduled run…"));
        }
    } else if (type == "stream_event") {
        handleStreamEvent(record.value("event").toObject(), record.value("api_message_id").toString());
    } else if (type == "assistant") {
        handleAssistant(record.value("message").toObject());
    } else if (type == "user" && record.value("isReplay").toBool()) {
        // The CLI took up a message we sent; it is no longer queued.
        const int row = m_chat.findKey(record.value("uuid").toString());
        if (row >= 0 && m_chat.at(row).status == "queued") {
            m_chat.at(row).status = "sent";
            m_chat.touch(row);
        }
    } else if (type == "user") {
        if (!record.value("isMeta").toBool())
            handleUser(record, record.value("message").toObject());
    } else if (type == "control_request") {
        handleControlRequest(record);
    } else if (type == "result") {
        if (record.value("is_error").toBool() && record.value("subtype") != "error_during_execution") {
            // Limit and API errors also arrive as the reply's text; show them once, as an error.
            const QString text = record.value("result").toString(tr("The turn ended with an error."));
            const int last = m_chat.rowCount() - 1;
            if (last >= 0 && m_chat.at(last).kind == ChatModel::Assistant && m_chat.at(last).text.trimmed() == text.trimmed())
                m_chat.removeLast();
            setError(text);
            static const QRegularExpression authError(R"(/login|log ?in|authenticat|OAuth|API key|401|token has expired)",
                                                      QRegularExpression::CaseInsensitiveOption);
            if (authError.match(text).hasMatch())
                appendChoice(tr("Claude Code needs you to sign in again."), {{tr("Log in"), "login"}});
        }
        if (live) {
            const bool failed = record.value("is_error").toBool();
            const bool stopped = record.value("subtype") == "error_during_execution";
            notifyDesktop(m_title, failed && !stopped ? tr("Stopped with an error")
                                   : stopped ? tr("Stopped") : tr("Finished — waiting for you"));
            refreshGitBranch();
        }
        // An interrupted turn leaves streamed text and tool calls open.
        for (int i = 0; i < m_chat.rowCount(); ++i) {
            auto &item = m_chat.at(i);
            if (item.streaming || item.status == "running" || item.status == "pending") {
                item.streaming = false;
                if (item.status == "running" || item.status == "pending")
                    item.status = item.kind == ChatModel::Tool ? "stopped" : "denied";
                m_chat.touch(i);
            }
        }
        setBusy(false);
        if (m_pendingClear) {
            m_pendingClear = false;
            appendChoice(tr("Context cleared. Clear the chat view as well?"),
                         {{tr("Clear view"), "clear-view"}, {tr("Keep view"), "keep-view"}});
        }
        emit turnFinished(record);
    }
}

void ClaudeSession::handleStreamEvent(const QJsonObject &event, const QString &messageId) {
    const QString type = event.value("type").toString();
    const QString key = messageId + ":" + QString::number(event.value("index").toInt());
    if (type == "content_block_start") {
        const auto block = event.value("content_block").toObject();
        if (block.value("type") == "text") {
            ChatModel::Item item;
            item.kind = ChatModel::Assistant;
            item.key = key;
            item.streaming = true;
            item.text = block.value("text").toString();
            m_chat.append(item);
            setBusy(true, tr("Writing…"));
        } else if (block.value("type") == "tool_use") {
            setBusy(true, tr("Using %1…").arg(block.value("name").toString()));
        } else if (block.value("type") == "thinking") {
            // Most thinking arrives without readable text; the row still
            // shows that it happened and roughly how much.
            ChatModel::Item item;
            item.kind = ChatModel::Thinking;
            item.key = key;
            item.status = "running";
            m_chat.append(item);
            m_thinkingRow = m_chat.rowCount() - 1;
        }
    } else if (type == "content_block_stop") {
        const int row = m_chat.findKey(key);
        if (row >= 0 && m_chat.at(row).kind == ChatModel::Thinking) {
            m_chat.at(row).status = "done";
            m_chat.touch(row);
            m_thinkingRow = -1;
        }
    } else if (type == "content_block_delta") {
        const auto delta = event.value("delta").toObject();
        if (delta.value("type") == "thinking_delta") {
            const int row = m_chat.findKey(key);
            if (row >= 0) {
                m_chat.at(row).text += delta.value("thinking").toString();
                m_chat.touch(row);
            }
        } else if (delta.value("type") == "text_delta") {
            const int row = m_chat.findKey(key);
            if (row >= 0) {
                m_chat.at(row).text += delta.value("text").toString();
                m_chat.touch(row);
            }
        }
    }
}

void ClaudeSession::handleAssistant(const QJsonObject &message) {
    const QString messageId = message.value("id").toString();
    // Everything the model read for this reply is the context in use.
    const auto usage = message.value("usage").toObject();
    if (!usage.isEmpty()) {
        const int tokens = usage.value("input_tokens").toInt() + usage.value("cache_read_input_tokens").toInt()
                         + usage.value("cache_creation_input_tokens").toInt();
        if (tokens > 0 && tokens != m_contextTokens) {
            m_contextTokens = tokens;
            emit usageChanged();
        }
    }
    if (!message.value("model").toString().isEmpty() && message.value("model") != "<synthetic>"
        && message.value("model").toString() != m_model) {
        m_model = message.value("model").toString();
        emit infoChanged();
    }
    for (const auto &v : message.value("content").toArray()) {
        const auto block = v.toObject();
        const QString type = block.value("type").toString();
        if (type == "thinking") {
            const QString text = block.value("thinking").toString().trimmed();
            int row = -1;
            for (int i = m_chat.rowCount() - 1; i >= 0 && row < 0; --i)
                if (m_chat.at(i).kind == ChatModel::Thinking && m_chat.at(i).key.startsWith(messageId + ":"))
                    row = i;
            if (row >= 0) {
                if (!text.isEmpty()) {
                    m_chat.at(row).text = text;
                    m_chat.touch(row);
                }
            } else if (!text.isEmpty()) {
                // A replayed transcript only shows thinking that has words.
                ChatModel::Item item;
                item.kind = ChatModel::Thinking;
                item.text = text;
                item.status = "done";
                item.key = messageId;
                m_chat.append(item);
            }
            continue;
        }
        if (type == "text") {
            const QString text = block.value("text").toString();
            if (text.trimmed().isEmpty())
                continue;
            // The full text replaces what streamed in, which may have missed
            // deltas; a transcript replay has no streamed item at all.
            int row = -1;
            for (int i = m_chat.rowCount() - 1; i >= 0; --i)
                if (m_chat.at(i).streaming && m_chat.at(i).key.startsWith(messageId + ":")) {
                    row = i;
                    break;
                }
            if (row >= 0) {
                m_chat.at(row).text = text;
                m_chat.at(row).streaming = false;
                m_chat.touch(row);
            } else {
                ChatModel::Item item;
                item.kind = ChatModel::Assistant;
                item.text = text;
                item.key = messageId;
                m_chat.append(item);
            }
        } else if (type == "tool_use") {
            const QString id = block.value("id").toString();
            if (block.value("name") == "ExitWorktree")
                m_exitWorktreeCall = id;
            if (m_chat.findKey(id) >= 0)
                continue;
            const auto input = block.value("input").toObject();
            ChatModel::Item item;
            item.kind = ChatModel::Tool;
            item.key = id;
            item.toolName = block.value("name").toString();
            item.input = input;
            item.text = ChatModel::summarize(item.toolName, input);
            item.detail = clip(QString::fromUtf8(QJsonDocument(input).toJson(QJsonDocument::Indented)));
            item.status = "running";
            m_chat.append(item);
        }
    }
}

void ClaudeSession::handleUser(const QJsonObject &record, const QJsonObject &message) {
    const auto content = message.value("content");
    const auto meta = record.contains("toolUseResult") ? record.value("toolUseResult").toObject()
                                                         : record.value("tool_use_result").toObject();
    if (meta.contains("worktreePath")) {
        m_worktreePath = meta.value("worktreePath").toString();
        m_worktreeBranch = meta.value("worktreeBranch").toString();
        emit infoChanged();
    }
    for (const auto &v : content.toArray())
        if (!m_exitWorktreeCall.isEmpty() && v.toObject().value("tool_use_id") == m_exitWorktreeCall
            && !v.toObject().value("is_error").toBool()) {
            m_exitWorktreeCall.clear();
            m_worktreePath.clear();
            m_worktreeBranch.clear();
            emit infoChanged();
        }
    bool hadToolResult = false;
    for (const auto &v : content.toArray()) {
        const auto block = v.toObject();
        if (block.value("type") != "tool_result")
            continue;
        hadToolResult = true;
        const int row = m_chat.findKey(block.value("tool_use_id").toString());
        if (row < 0)
            continue;
        auto &item = m_chat.at(row);
        item.result = clip(blockText(block.value("content")));
        item.status = block.value("is_error").toBool() ? "error" : "done";
        m_chat.touch(row);
    }
    if (hadToolResult)
        return;
    QStringList images;
    for (const auto &v : content.toArray()) {
        const auto source = v.toObject().value("source").toObject();
        if (v.toObject().value("type") == "image" && source.value("type") == "base64")
            images << "data:" + source.value("media_type").toString("image/png") + ";base64,"
                          + source.value("data").toString();
    }
    QString text = visibleUserText(blockText(content));
    // The images show as thumbnails, so their placeholders can go.
    if (!images.isEmpty())
        text = text.remove(QObject::tr("[image]")).trimmed();
    if (text.isEmpty() && images.isEmpty())
        return;
    if (text.startsWith("[Request interrupted")) {
        ChatModel::Item item;
        item.kind = ChatModel::Notice;
        item.text = tr("Interrupted");
        m_chat.append(item);
        return;
    }
    // Live user messages were added when sent; only transcripts add them here.
    if (record.contains("parent_tool_use_id"))
        return;
    ChatModel::Item item;
    item.kind = ChatModel::User;
    item.text = text;
    item.images = images;
    item.key = record.value("uuid").toString();
    item.parent = record.value("parentUuid").toString(m_lastUuid);
    m_chat.append(item);
}

void ClaudeSession::handleControlRequest(const QJsonObject &record) {
    const auto request = record.value("request").toObject();
    const QString requestId = record.value("request_id").toString();
    if (request.value("subtype") != "can_use_tool") {
        // Unknown requests are refused so the CLI never waits forever.
        write({{"type", "control_response"},
               {"response", QJsonObject{{"subtype", "error"}, {"request_id", requestId},
                                        {"error", "agent-deck does not handle this request"}}}});
        return;
    }
    ChatModel::Item item;
    item.toolName = request.value("tool_name").toString();
    item.input = request.value("input").toObject();
    item.requestId = requestId;
    item.status = "pending";
    item.suggestions = request.value("permission_suggestions").toArray();
    if (item.toolName == "AskUserQuestion") {
        item.kind = ChatModel::Question;
        item.text = tr("Claude has a question");
    } else if (item.toolName == "ExitPlanMode") {
        item.kind = ChatModel::Permission;
        item.text = tr("Ready to start on this plan?");
        item.detail = item.input.value("plan").toString();
    } else if (item.toolName == "mcp__agent-deck__project_attach") {
        // The card shows the path and the reason itself.
        item.kind = ChatModel::Permission;
        item.text = item.input.value("reason").toString();
        item.detail = item.input.value("path").toString();
    } else {
        item.kind = ChatModel::Permission;
        item.text = request.value("description").toString(ChatModel::summarize(item.toolName, item.input));
        item.detail = item.toolName == "Bash" ? item.input.value("command").toString()
                    : clip(QString::fromUtf8(QJsonDocument(item.input).toJson(QJsonDocument::Indented)), 3000);
    }
    m_chat.append(item);
    setBusy(true, tr("Waiting for you"));
}
