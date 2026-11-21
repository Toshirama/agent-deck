#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>

class ClaudeSession;
class SessionManager;

// The current session's agents: the main agent first, then every sub-agent
// in the lane for its kind of work (explore, plan, build, other), active ones
// before finished ones and the busiest first. Each node knows its type, model,
// state, what it is doing right now and the background shell tasks it
// started. `pulse` fires whenever a message moves between two agents, so the
// view can animate it.
class AgentGraph : public QAbstractListModel {
    Q_OBJECT
    // The largest token count of any agent shown, to scale the usage bars.
    Q_PROPERTY(double maxTokens READ maxTokens NOTIFY tokensChanged)
    // The lanes that have agents: [{key, title, count, running}], in order.
    Q_PROPERTY(QVariantList lanes READ lanes NOTIFY lanesChanged)

public:
    struct Node {
        QString id;          // "main", else the Agent tool_use id
        QString agentId;     // Claude's internal agent id, once known
        QString parentId;
        QString type;        // subagent_type, e.g. general-purpose
        QString description;
        QString model;
        QString task;        // what the agent is doing now
        QString state = "running";  // running | done | failed
        qint64 offset = 0;   // read position in the sub-agent transcript
        // Tokens for the agent's current task: a sub-agent's whole run, the
        // main agent's current turn. `in` is everything the model read per
        // call (cached context included), `out` what it wrote. Keyed by API
        // message, because one reply arrives as several records.
        QHash<QString, QPair<qint64, qint64>> usage;
        qint64 tokensIn = 0;
        qint64 tokensOut = 0;
        qint64 sessionIn = 0;   // main agent: all turns
        qint64 sessionOut = 0;
        bool turnOver = false;
    };

    struct State {
        QList<Node> nodes;
        QString subagentDir;
        // Every tool call seen, mapped to the agent that made it, so a
        // background shell task can be shown with the agent that started it.
        QHash<QString, QString> toolOwner;
    };

    enum Role { IdRole = Qt::UserRole + 1, ParentRole, TypeRole, DescriptionRole, ModelRole, TaskRole, StateRole,
                TokensInRole, TokensOutRole,
                SessionInRole, SessionOutRole, LaneRole, CompactRole, TasksRole, ParentLabelRole };

    explicit AgentGraph(SessionManager *manager, const QString &projectsRoot = {}, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    double maxTokens() const { return m_maxTokens; }
    QVariantList lanes() const { return m_lanes; }

    // The lane for a subagent_type: explore, plan, build or other.
    static QString laneFor(const QString &type);
    // The node ids of `session` in display order.
    QStringList order(ClaudeSession *session);
    // The agent that made tool call `toolUseId`; "main" when unknown.
    QString ownerOf(ClaudeSession *session, const QString &toolUseId);
    // `session`'s background tasks started by agent `nodeId`.
    QVariantList tasksOf(ClaudeSession *session, const QString &nodeId) const;

    // Feeds one record of `session` (main transcript or live stream).
    void handle(ClaudeSession *session, const QJsonObject &record, const QString &parent, bool live);
    // Reads new lines of the session's sub-agent transcripts.
    void pollSubagents(ClaudeSession *session, bool live);

    static QString prettyModel(const QString &model);
    State stateFor(ClaudeSession *session) const { return m_states.value(session); }

signals:
    void layoutChanged();
    void lanesChanged();
    void tokensChanged();
    void pulse(const QString &from, const QString &to);
    // A record from a sub-agent transcript, labelled with its description.
    void subagentRecord(ClaudeSession *session, const QJsonObject &record, const QString &agent);

private:
    State &state(ClaudeSession *session);
    Node *find(State &s, const QString &id);
    Node *findAgent(State &s, const QString &agentIdOrName);
    void addAgent(ClaudeSession *session, const QString &toolUseId, const QString &parentId, const QJsonObject &input,
                  bool live);
    void finishAgent(ClaudeSession *session, const QString &toolUseId, const QString &status, bool live);
    void handleSubagentLine(ClaudeSession *session, Node &node, const QJsonObject &record, bool live);
    void changed(ClaudeSession *session, bool structure);
    QList<Node> sorted(ClaudeSession *session, const State &s) const;
    bool active(ClaudeSession *session, const State &s, const Node &n) const;
    void applyOrder(const QList<Node> &target);
    QString findSubagentDir(ClaudeSession *session) const;

    SessionManager *m_manager;
    QString m_root;
    QHash<ClaudeSession *, State> m_states;
    QPointer<ClaudeSession> m_shown;
    QList<Node> m_view;
    double m_maxTokens = 0;
    QVariantList m_lanes;
    // Token counts change all the time; reordering on each would make the
    // cards jump, so busiest-first is applied at most every two seconds.
    QTimer m_sortTimer;
    bool m_sortDue = false;
    QHash<QString, bool> m_active;  // which shown agents were active last time
    void countUsage(Node &node, const QJsonObject &message);
    QTimer m_poll;
};
