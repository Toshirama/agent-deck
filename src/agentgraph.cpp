#include "agentgraph.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include "chatmodel.h"
#include "claudesession.h"
#include "sessionmanager.h"

namespace {

bool isAgentTool(const QString &name) { return name == "Agent" || name == "Task"; }

QString tag(const QString &text, const QString &name) {
    const QRegularExpression re("<" + name + ">([^<]*)</" + name + ">");
    const auto m = re.match(text);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

QString contentText(const QJsonValue &content) {
    if (content.isString())
        return content.toString();
    QString text;
    for (const auto &v : content.toArray())
        if (v.toObject().value("type") == "text")
            text += v.toObject().value("text").toString();
    return text;
}

} // namespace

AgentGraph::AgentGraph(SessionManager *manager, const QString &projectsRoot, QObject *parent)
    : QAbstractListModel(parent), m_manager(manager),
      m_root(projectsRoot.isEmpty() ? QDir::homePath() + "/.claude/projects" : projectsRoot) {
    if (manager) {
        connect(manager, &SessionManager::recordSeen, this,
                [this](ClaudeSession *s, const QJsonObject &r, const QString &p, bool live) { handle(s, r, p, live); });
        connect(manager, &SessionManager::currentChanged, this, [this] {
            m_shown = m_manager->current();
            changed(m_shown, true);
            // After the transcript replay, catch up on sub-agent files.
            QTimer::singleShot(0, this, [this] {
                if (!m_shown)
                    return;
                pollSubagents(m_shown, false);
                // A replayed transcript ends wherever it was saved; unless a
                // turn is running here, the main agent is waiting.
                if (!m_shown->busy()) {
                    find(state(m_shown), "main")->task = tr("Waiting for you");
                    changed(m_shown, false);
                }
            });
        });
        connect(manager, &SessionManager::currentChanged, this, [this] {
            auto *s = m_manager->current();
            if (!s || s->property("agentGraphWired").toBool())
                return;
            s->setProperty("agentGraphWired", true);
            connect(s, &ClaudeSession::tasksChanged, this, [this, s] { changed(s, false); });
            connect(s, &ClaudeSession::infoChanged, this, [this, s] {
                if (auto *main = find(state(s), "main"); main && !s->model().isEmpty()) {
                    main->model = prettyModel(s->model());
                    changed(s, false);
                }
            });
        });
    }
    // Sub-agent transcripts grow in place, which directory watches miss.
    m_poll.setInterval(1000);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        if (m_shown)
            pollSubagents(m_shown, true);
    });
    m_poll.start();
    m_sortTimer.setSingleShot(true);
    m_sortTimer.setInterval(2000);
    connect(&m_sortTimer, &QTimer::timeout, this, [this] {
        m_sortDue = true;
        changed(m_shown, false);
    });
}

QString AgentGraph::laneFor(const QString &type) {
    const QString t = type.toLower();
    if (t == "explore")
        return "explore";
    if (t == "plan")
        return "plan";
    static const QStringList build{"general-purpose", "fork", "claude", ""};
    return build.contains(t) ? "build" : "other";
}

QString AgentGraph::ownerOf(ClaudeSession *session, const QString &toolUseId) {
    const auto &s = state(session);
    const QString owner = s.toolOwner.value(toolUseId);
    for (const auto &n : s.nodes)
        if (n.id == owner)
            return owner;
    return "main";
}

QVariantList AgentGraph::tasksOf(ClaudeSession *session, const QString &nodeId) const {
    QVariantList list;
    if (!session)
        return list;
    const auto it = m_states.constFind(session);
    for (const auto &v : session->tasks()) {
        // Sub-agents run as tasks too, but they have their own cards.
        if (v.toMap().value("type").toString().contains("agent"))
            continue;
        const QString tool = v.toMap().value("toolUseId").toString();
        QString owner = it != m_states.cend() ? it->toolOwner.value(tool) : QString();
        if (owner.isEmpty() || it == m_states.cend()
            || std::none_of(it->nodes.begin(), it->nodes.end(), [&](const Node &n) { return n.id == owner; }))
            owner = "main";
        if (owner == nodeId)
            list << v;
    }
    return list;
}

bool AgentGraph::active(ClaudeSession *session, const State &, const Node &n) const {
    if (n.state == "running")
        return true;
    for (const auto &t : tasksOf(session, n.id))
        if (t.toMap().value("status") == "running")
            return true;
    return false;
}

QList<AgentGraph::Node> AgentGraph::sorted(ClaudeSession *session, const State &s) const {
    static const QStringList laneOrder{"explore", "plan", "build", "other"};
    QList<Node> list = s.nodes;
    std::stable_sort(list.begin(), list.end(), [&](const Node &a, const Node &b) {
        const bool am = a.id == "main", bm = b.id == "main";
        if (am != bm)
            return am;
        const int la = laneOrder.indexOf(laneFor(a.type)), lb = laneOrder.indexOf(laneFor(b.type));
        if (la != lb)
            return la < lb;
        const bool aa = active(session, s, a), ba = active(session, s, b);
        if (aa != ba)
            return aa;
        return a.tokensIn + a.tokensOut > b.tokensIn + b.tokensOut;
    });
    return list;
}

QStringList AgentGraph::order(ClaudeSession *session) {
    QStringList ids;
    for (const auto &n : sorted(session, state(session)))
        ids << n.id;
    return ids;
}

void AgentGraph::applyOrder(const QList<Node> &target) {
    // Moves rather than a reset, so the view keeps its delegates.
    for (int i = 0; i < target.size(); ++i) {
        if (m_view.at(i).id == target.at(i).id)
            continue;
        int j = i + 1;
        while (j < m_view.size() && m_view.at(j).id != target.at(i).id)
            ++j;
        if (j >= m_view.size())
            continue;
        beginMoveRows({}, j, j, {}, i);
        m_view.move(j, i);
        endMoveRows();
    }
}

QString AgentGraph::prettyModel(const QString &model) {
    QString m = model;
    m.remove(QRegularExpression("\\[.*\\]$"));
    if (m.startsWith("claude-"))
        m = m.mid(7);
    QString family;
    QStringList version;
    for (const auto &part : m.split('-', Qt::SkipEmptyParts)) {
        if (part.size() >= 8 && part.toLongLong() > 0)
            continue;  // a release date
        bool number = false;
        part.toInt(&number);
        if (number)
            version << part;
        else if (family.isEmpty())
            family = part.left(1).toUpper() + part.mid(1);
    }
    if (family.isEmpty())
        return model;
    return version.isEmpty() ? family : family + " " + version.join('.');
}

AgentGraph::State &AgentGraph::state(ClaudeSession *session) {
    auto it = m_states.find(session);
    if (it == m_states.end()) {
        State s;
        Node main;
        main.id = "main";
        main.type = tr("Main agent");
        main.model = session ? prettyModel(session->model()) : QString();
        main.task = tr("Waiting for you");
        s.nodes << main;
        it = m_states.insert(session, s);
        if (session)
            connect(session, &QObject::destroyed, this, [this, session] { m_states.remove(session); });
    }
    return *it;
}

AgentGraph::Node *AgentGraph::find(State &s, const QString &id) {
    for (auto &n : s.nodes)
        if (n.id == id)
            return &n;
    return nullptr;
}

AgentGraph::Node *AgentGraph::findAgent(State &s, const QString &key) {
    if (key.isEmpty())
        return nullptr;
    if (key == "main" || key == "team-lead" || key == "parent")
        return find(s, "main");
    for (auto &n : s.nodes)
        if (n.agentId == key || n.id == key || n.description.compare(key, Qt::CaseInsensitive) == 0)
            return &n;
    return nullptr;
}

void AgentGraph::addAgent(ClaudeSession *session, const QString &toolUseId, const QString &parentId,
                          const QJsonObject &input, bool live) {
    auto &s = state(session);
    Node *node = find(s, toolUseId);
    const bool isNew = !node;
    if (isNew) {
        Node n;
        n.id = toolUseId;
        s.nodes << n;
        node = &s.nodes.last();
    }
    node->parentId = find(s, parentId) ? parentId : "main";
    node->type = input.value("subagent_type").toString(node->type.isEmpty() ? "general-purpose" : node->type);
    node->description = input.value("description").toString(node->description);
    if (node->model.isEmpty() && input.contains("model"))
        node->model = prettyModel(input.value("model").toString());
    if (node->task.isEmpty())
        node->task = node->description;
    changed(session, true);
    if (live && isNew)
        emit pulse(node->parentId, node->id);
}

void AgentGraph::countUsage(Node &node, const QJsonObject &message) {
    const auto usage = message.value("usage").toObject();
    const QString id = message.value("id").toString();
    if (usage.isEmpty() || id.isEmpty())
        return;
    if (node.turnOver) {
        node.turnOver = false;
        node.usage.clear();
    }
    const qint64 in = usage.value("input_tokens").toInteger() + usage.value("cache_read_input_tokens").toInteger()
                    + usage.value("cache_creation_input_tokens").toInteger();
    const qint64 out = usage.value("output_tokens").toInteger();
    // Records of one reply repeat its usage as it grows; keep the largest.
    auto &seen = node.usage[id];
    const qint64 dIn = std::max<qint64>(0, in - seen.first), dOut = std::max<qint64>(0, out - seen.second);
    seen = {std::max(seen.first, in), std::max(seen.second, out)};
    qint64 tin = 0, tout = 0;
    for (const auto &u : std::as_const(node.usage)) {
        tin += u.first;
        tout += u.second;
    }
    node.tokensIn = tin;
    node.tokensOut = tout;
    node.sessionIn += dIn;
    node.sessionOut += dOut;
}

void AgentGraph::finishAgent(ClaudeSession *session, const QString &toolUseId, const QString &status, bool live) {
    auto &s = state(session);
    Node *node = find(s, toolUseId);
    if (!node || node->state != "running")
        return;
    node->state = status == "failed" || status == "error" ? "failed" : status == "stopped" || status == "killed" ? "failed" : "done";
    node->task = node->state == "done" ? tr("Finished") : tr("Failed");
    changed(session, false);
    if (live)
        emit pulse(node->id, node->parentId);
}

void AgentGraph::handle(ClaudeSession *session, const QJsonObject &record, const QString &parent, bool live) {
    auto &s = state(session);
    const QString owner = !parent.isEmpty() && find(s, parent) ? parent : "main";
    const QString type = record.value("type").toString();

    if (type == "system" && record.value("subtype") == "init") {
        find(s, "main")->model = prettyModel(record.value("model").toString());
        changed(session, false);
    } else if (type == "assistant") {
        const auto message = record.value("message").toObject();
        Node *ownerNode = find(s, owner);
        // Finished agents keep their final label; late lines of their
        // transcript only add detail nobody is watching any more.
        countUsage(*ownerNode, message);
        const bool keepTask = ownerNode->state != "running";
        const QString keptTask = ownerNode->task;
        const QString model = message.value("model").toString();
        if (!model.isEmpty() && model != "<synthetic>")
            ownerNode->model = prettyModel(model);
        for (const auto &v : message.value("content").toArray()) {
            const auto block = v.toObject();
            if (block.value("type") == "tool_use") {
                s.toolOwner.insert(block.value("id").toString(), owner);
                const QString name = block.value("name").toString();
                const auto input = block.value("input").toObject();
                if (isAgentTool(name)) {
                    addAgent(session, block.value("id").toString(), owner, input, live);
                    ownerNode = find(s, owner);  // the list may have grown
                    ownerNode->task = tr("Delegating: %1").arg(input.value("description").toString());
                } else if (name == "SendMessage") {
                    if (Node *target = findAgent(s, input.value("to").toString())) {
                        if (live)
                            emit pulse(owner, target->id);
                    }
                    ownerNode->task = tr("Messaging an agent");
                } else {
                    ownerNode->task = name + ": " + ChatModel::summarize(name, input);
                }
            } else if (block.value("type") == "text" && !block.value("text").toString().trimmed().isEmpty()) {
                ownerNode->task = tr("Writing a reply");
            }
        }
        if (keepTask)
            find(s, owner)->task = keptTask;
        changed(session, false);
    } else if (type == "user") {
        const auto message = record.value("message").toObject();
        const auto content = message.value("content");
        const QJsonObject meta = record.contains("toolUseResult") ? record.value("toolUseResult").toObject()
                                                                   : record.value("tool_use_result").toObject();
        for (const auto &v : content.toArray()) {
            const auto block = v.toObject();
            if (block.value("type") != "tool_result")
                continue;
            const QString id = block.value("tool_use_id").toString();
            Node *node = find(s, id);
            if (!node)
                continue;
            if (!meta.value("agentId").toString().isEmpty())
                node->agentId = meta.value("agentId").toString();
            if (!meta.value("resolvedModel").toString().isEmpty())
                node->model = prettyModel(meta.value("resolvedModel").toString());
            if (meta.value("status") == "async_launched") {
                node->task = node->description;
                changed(session, false);
            } else {
                finishAgent(session, id, block.value("is_error").toBool() ? "failed" : "completed", live);
            }
        }
        const QString text = contentText(content);
        // A prompt typed by the user starts the main agent's next task.
        if (owner == "main" && content.isString() && !text.startsWith("<") && !record.value("isMeta").toBool()) {
            Node *main = find(s, "main");
            main->usage.clear();
            main->tokensIn = main->tokensOut = 0;
            changed(session, false);
        }
        if (text.contains("<task-notification>")) {
            const QString id = tag(text, "tool-use-id");
            if (Node *node = find(s, id); node && node->agentId.isEmpty())
                node->agentId = tag(text, "task-id");
            finishAgent(session, id, tag(text, "status"), live);
        }
    } else if (type == "result" && parent.isEmpty()) {
        // Live sessions echo no prompt, so the next reply starts a new turn.
        find(s, "main")->turnOver = true;
        find(s, "main")->task = tr("Waiting for you");
        changed(session, false);
    }
}

QString AgentGraph::findSubagentDir(ClaudeSession *session) const {
    for (const auto &project : QDir(m_root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString dir = project.filePath() + "/" + session->sessionId() + "/subagents";
        if (QFileInfo(dir).isDir())
            return dir;
    }
    return {};
}

void AgentGraph::pollSubagents(ClaudeSession *session, bool live) {
    if (!session)
        return;
    auto &s = state(session);
    if (s.subagentDir.isEmpty())
        s.subagentDir = findSubagentDir(session);
    if (s.subagentDir.isEmpty())
        return;
    const QDir dir(s.subagentDir);

    // Meta files name the Agent call each transcript belongs to.
    for (const auto &metaInfo : dir.entryInfoList({"agent-*.meta.json"}, QDir::Files, QDir::Time | QDir::Reversed)) {
        QFile metaFile(metaInfo.filePath());
        if (!metaFile.open(QIODevice::ReadOnly))
            continue;
        const auto meta = QJsonDocument::fromJson(metaFile.readAll()).object();
        const QString toolUseId = meta.value("toolUseId").toString();
        if (toolUseId.isEmpty())
            continue;
        const QString agentId = metaInfo.fileName().section('.', 0, 0).mid(6);
        Node *node = find(s, toolUseId);
        if (!node) {
            addAgent(session, toolUseId, "main",
                     {{"subagent_type", meta.value("agentType")}, {"description", meta.value("description")},
                      {"model", meta.value("model")}}, live);
            node = find(s, toolUseId);
        }
        node->agentId = agentId;
        if (meta.value("finished").toBool() && node->state == "running")
            finishAgent(session, toolUseId, "completed", live);

        QFile log(dir.filePath("agent-" + agentId + ".jsonl"));
        if (!log.open(QIODevice::ReadOnly) || log.size() <= node->offset)
            continue;
        log.seek(node->offset);
        while (!log.atEnd()) {
            const QByteArray line = log.readLine();
            if (!line.endsWith('\n'))
                break;  // a line still being written; read it next time
            node = find(s, toolUseId);
            node->offset += line.size();
            const auto record = QJsonDocument::fromJson(line).object();
            handleSubagentLine(session, *node, record, live);
        }
    }
    changed(session, false);
}

void AgentGraph::handleSubagentLine(ClaudeSession *session, Node &node, const QJsonObject &record, bool live) {
    const QString type = record.value("type").toString();
    if (type != "assistant" && type != "user")
        return;
    // A sub-agent's records go through the same handling, owned by its node.
    const QString id = node.id;
    emit subagentRecord(session, record, node.description.isEmpty() ? node.type : node.description);
    QJsonObject copy = record;
    copy.remove("isSidechain");
    handle(session, copy, id, live);
}

void AgentGraph::changed(ClaudeSession *session, bool structure) {
    if (session != m_shown)
        return;
    if (!session) {
        beginResetModel();
        m_view.clear();
        endResetModel();
        emit layoutChanged();
        if (!m_lanes.isEmpty()) {
            m_lanes.clear();
            emit lanesChanged();
        }
        return;
    }
    auto &s = state(session);
    const QList<Node> target = sorted(session, s);
    QHash<QString, bool> activity;
    for (const auto &n : target)
        activity.insert(n.id, active(session, s, n));
    const bool activityChanged = activity != m_active;
    m_active = activity;
    QSet<QString> shownIds;
    for (const auto &n : std::as_const(m_view))
        shownIds.insert(n.id);
    bool sameSet = target.size() == m_view.size();
    for (const auto &n : target)
        sameSet = sameSet && shownIds.contains(n.id);
    if (!sameSet) {
        beginResetModel();
        m_view = target;
        endResetModel();
        m_sortDue = false;
        emit layoutChanged();
    } else {
        // Fresh data in the current order; a state change (an agent or one
        // of its tasks finishing) reorders now, token changes on the timer.
        for (auto &shown : m_view)
            for (const auto &n : target)
                if (n.id == shown.id) {
                    shown = n;
                    break;
                }
        if (!m_view.isEmpty())
            emit dataChanged(index(0), index(m_view.size() - 1));
        bool sameOrder = true;
        for (int i = 0; i < target.size(); ++i)
            sameOrder = sameOrder && target.at(i).id == m_view.at(i).id;
        if (!sameOrder) {
            if (structure || activityChanged || m_sortDue) {
                applyOrder(target);
                m_sortDue = false;
                m_sortTimer.stop();
            } else if (!m_sortTimer.isActive()) {
                m_sortTimer.start();
            }
        } else {
            m_sortDue = false;
        }
    }
    QVariantList lanes;
    static const QList<std::pair<QString, const char *>> laneTitles{
        {"explore", QT_TR_NOOP("Explore")}, {"plan", QT_TR_NOOP("Plan")},
        {"build", QT_TR_NOOP("Build")}, {"other", QT_TR_NOOP("Other")}};
    for (const auto &[key, title] : laneTitles) {
        int count = 0, running = 0;
        for (const auto &n : std::as_const(m_view))
            if (n.id != "main" && laneFor(n.type) == key) {
                ++count;
                running += active(session, s, n) ? 1 : 0;
            }
        if (count)
            lanes << QVariantMap{{"key", key}, {"title", tr(title)}, {"count", count}, {"running", running}};
    }
    if (lanes != m_lanes) {
        m_lanes = lanes;
        emit lanesChanged();
    }
    double most = 0;
    for (const auto &n : std::as_const(m_view))
        most = std::max(most, double(n.tokensIn + n.tokensOut));
    if (most != m_maxTokens) {
        m_maxTokens = most;
        emit tokensChanged();
    }
}

int AgentGraph::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_view.size();
}

QVariant AgentGraph::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_view.size())
        return {};
    const auto &n = m_view.at(index.row());
    auto parentNode = [&]() -> const Node * {
        for (const auto &p : m_view)
            if (p.id == n.parentId)
                return &p;
        return nullptr;
    };
    switch (role) {
    case IdRole: return n.id;
    case ParentRole: return n.parentId;
    case TypeRole: return n.type;
    case DescriptionRole: return n.description;
    case ModelRole: return n.model;
    case TaskRole: return n.task;
    case StateRole: return n.state;
    case TokensInRole: return double(n.tokensIn);
    case TokensOutRole: return double(n.tokensOut);
    case SessionInRole: return double(n.sessionIn);
    case SessionOutRole: return double(n.sessionOut);
    case LaneRole: return n.id == "main" ? QString() : laneFor(n.type);
    case CompactRole: {
        if (n.id == "main" || n.state == "running")
            return false;
        const auto it = m_states.constFind(m_shown.data());
        return it == m_states.cend() || !active(m_shown, *it, n);
    }
    case TasksRole: return tasksOf(m_shown, n.id);
    case ParentLabelRole: {
        auto *p = parentNode();
        return !p || p->id == "main" ? QString() : p->description.isEmpty() ? p->type : p->description;
    }
    }
    return {};
}

QHash<int, QByteArray> AgentGraph::roleNames() const {
    return {{IdRole, "nodeId"}, {ParentRole, "parentId"}, {TypeRole, "agentType"}, {DescriptionRole, "description"},
            {ModelRole, "model"}, {TaskRole, "task"}, {StateRole, "status"},
            {TokensInRole, "tokensIn"}, {TokensOutRole, "tokensOut"}, {SessionInRole, "sessionIn"},
            {SessionOutRole, "sessionOut"}, {LaneRole, "lane"}, {CompactRole, "compact"}, {TasksRole, "tasks"},
            {ParentLabelRole, "parentLabel"}};
}
