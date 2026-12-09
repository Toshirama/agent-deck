#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "agentgraph.h"
#include "changedfiles.h"
#include "taskstore.h"
#include "projectbinding.h"
#include "notemodel.h"
#include "taskmodel.h"
#include "modekeys.h"
#include "inputhelpers.h"
#include "sessionmanager.h"
#include "settingsstore.h"
#include "dictation.h"
#include <QKeyEvent>
#include <QWindow>
#include "claudesession.h"
#include "sessionindex.h"
#include <QDirIterator>
#include <QtConcurrent>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {
void write(const QString &path, const QByteArray &content) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(content);
}
} // namespace

// Stands in for the chat view: records that the message box got the focus.
class FakeChat : public QObject {
    Q_OBJECT
public:
    int focused = 0;
    Q_INVOKABLE void focusInput() { ++focused; }
};

class Tests : public QObject {
    Q_OBJECT
private slots:
    void readsTitlePriorityAndCwd() {
        QTemporaryDir dir;
        const QString path = dir.filePath("abc.jsonl");
        write(path,
              R"({"type":"user","cwd":"/work/demo","message":{"role":"user","content":"first question"}})" "\n"
              R"({"type":"ai-title","aiTitle":"disk-layout-check"})" "\n"
              R"({"type":"assistant","cwd":"/work/demo","message":{"content":[]}})" "\n");
        auto info = SessionInfo::read(path);
        QCOMPARE(info.id, QString("abc"));
        QCOMPARE(info.projectPath, QString("/work/demo"));
        QCOMPARE(info.title, QString("disk layout check"));

        write(path, QByteArray(R"({"type":"user","cwd":"/w","message":{"content":"hi"}})" "\n"
                               R"({"type":"ai-title","aiTitle":"slug-title"})" "\n"
                               R"({"type":"custom-title","customTitle":"My name"})" "\n"));
        QCOMPARE(SessionInfo::read(path).title, QString("My name"));
    }

    void skipsFilesWithoutConversation() {
        QTemporaryDir dir;
        const QString path = dir.filePath("empty.jsonl");
        write(path, R"({"type":"mode","mode":"auto"})" "\n");
        QVERIFY(SessionInfo::read(path).id.isEmpty());
    }

    void indexGroupsByProjectNewestFirst() {
        QTemporaryDir root;
        QDir(root.path()).mkpath("p1");
        QDir(root.path()).mkpath("p2");
        write(root.filePath("p1/a.jsonl"), R"({"type":"user","cwd":"/p1","message":{"content":"a"}})" "\n");
        write(root.filePath("p2/b.jsonl"), R"({"type":"user","cwd":"/p2","message":{"content":"b"}})" "\n");
        QTest::qWait(1100);  // distinct mtimes
        write(root.filePath("p1/c.jsonl"), R"({"type":"user","cwd":"/p1","message":{"content":"c"}})" "\n");

        SessionIndex index(root.path());
        QTRY_COMPARE(index.rowCount(), 3);
        QCOMPARE(index.get(0)["sessionId"].toString(), QString("c"));
        QCOMPARE(index.get(1)["sessionId"].toString(), QString("a"));
        QCOMPARE(index.get(2)["sessionId"].toString(), QString("b"));
        index.setFilter("p2");
        QCOMPARE(index.rowCount(), 1);
    }

    void replaysToolCallsAndSkipsSubAgents() {
        ClaudeSession session({"id", "/tmp", {}, {}, true, {}});
        auto feed = [&](const char *json, bool live) { session.handleRecord(QJsonDocument::fromJson(json).object(), live); };
        feed(R"({"type":"user","message":{"content":"hello"}})", false);
        feed(R"({"type":"assistant","message":{"id":"m1","content":[{"type":"text","text":"hi"},{"type":"tool_use","id":"t1","name":"Bash","input":{"command":"ls","description":"List"}}]}})", false);
        feed(R"({"type":"user","message":{"content":[{"type":"tool_result","tool_use_id":"t1","content":"a.txt"}]}})", false);
        feed(R"({"type":"assistant","isSidechain":true,"message":{"id":"m2","content":[{"type":"text","text":"sub"}]}})", false);
        auto *chat = session.chat();
        QCOMPARE(chat->rowCount(), 3);
        QCOMPARE(chat->at(0).kind, ChatModel::User);
        QCOMPARE(chat->at(1).text, QString("hi"));
        QCOMPARE(chat->at(2).text, QString("List"));
        QCOMPARE(chat->at(2).status, QString("done"));
        QCOMPARE(chat->at(2).result, QString("a.txt"));
    }

    void streamsTextAndQueuesPermission() {
        ClaudeSession session({"id", "/tmp", {}, {}, false, {}});
        auto feed = [&](const char *json) { session.handleRecord(QJsonDocument::fromJson(json).object(), true); };
        feed(R"({"type":"stream_event","api_message_id":"m1","parent_tool_use_id":null,"event":{"type":"content_block_start","index":0,"content_block":{"type":"text","text":""}}})");
        feed(R"({"type":"stream_event","api_message_id":"m1","parent_tool_use_id":null,"event":{"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":"Hel"}}})");
        QCOMPARE(session.chat()->at(0).text, QString("Hel"));
        QVERIFY(session.chat()->at(0).streaming);
        feed(R"({"type":"assistant","parent_tool_use_id":null,"message":{"id":"m1","content":[{"type":"text","text":"Hello"}]}})");
        QCOMPARE(session.chat()->rowCount(), 1);
        QCOMPARE(session.chat()->at(0).text, QString("Hello"));
        QVERIFY(!session.chat()->at(0).streaming);

        feed(R"({"type":"control_request","request_id":"r1","request":{"subtype":"can_use_tool","tool_name":"Bash","input":{"command":"rm x"},"permission_suggestions":[{"type":"addRules"}]}})");
        QCOMPARE(session.chat()->at(1).kind, ChatModel::Permission);
        QCOMPARE(session.chat()->at(1).status, QString("pending"));
        QCOMPARE(session.chat()->at(1).detail, QString("rm x"));
        QVERIFY(session.busy());
    }

    void prettyModelNames() {
        QCOMPARE(AgentGraph::prettyModel("claude-sonnet-5-5"), QString("Sonnet 5.5"));
        QCOMPARE(AgentGraph::prettyModel("claude-opus-5-5[1m]"), QString("Opus 5.5"));
        QCOMPARE(AgentGraph::prettyModel("haiku"), QString("Haiku"));
        QCOMPARE(AgentGraph::prettyModel("claude-3-5-sonnet-20241022"), QString("Sonnet 3.5"));
    }

    void graphTracksSpawnAndFinish() {
        AgentGraph graph(nullptr);
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        QSignalSpy pulses(&graph, &AgentGraph::pulse);
        auto feed = [&](const char *json, const QString &parent = {}) {
            graph.handle(&session, QJsonDocument::fromJson(json).object(), parent, true);
        };
        feed(R"({"type":"assistant","message":{"model":"claude-opus-5-5","content":[{"type":"tool_use","id":"t1","name":"Agent","input":{"description":"Scan","subagent_type":"Explore","model":"haiku"}}]}})");
        feed(R"({"type":"user","tool_use_result":{"status":"async_launched","agentId":"a1","resolvedModel":"claude-haiku-5-5"},"message":{"content":[{"type":"tool_result","tool_use_id":"t1","content":"launched"}]}})");
        auto state = graph.stateFor(&session);
        QCOMPARE(state.nodes.size(), 2);
        QCOMPARE(state.nodes[1].model, QString("Haiku 5.5"));
        QCOMPARE(state.nodes[1].state, QString("running"));
        QCOMPARE(pulses.size(), 1);
        QCOMPARE(pulses[0][0].toString(), QString("main"));
        QCOMPARE(pulses[0][1].toString(), QString("t1"));

        feed(R"({"type":"user","message":{"content":"<task-notification>\n<task-id>a1</task-id>\n<tool-use-id>t1</tool-use-id>\n<status>completed</status>\n</task-notification>"}})");
        state = graph.stateFor(&session);
        QCOMPARE(state.nodes[1].state, QString("done"));
        QCOMPARE(pulses.size(), 2);
        QCOMPARE(pulses[1][0].toString(), QString("t1"));
        QCOMPARE(pulses[1][1].toString(), QString("main"));
    }

    void agentLanesAndOrder() {
        QCOMPARE(AgentGraph::laneFor("Explore"), QString("explore"));
        QCOMPARE(AgentGraph::laneFor("Plan"), QString("plan"));
        QCOMPARE(AgentGraph::laneFor("general-purpose"), QString("build"));
        QCOMPARE(AgentGraph::laneFor("fork"), QString("build"));
        QCOMPARE(AgentGraph::laneFor("statusline-setup"), QString("other"));

        AgentGraph graph(nullptr);
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        auto feed = [&](const char *json, const QString &parent = {}) {
            graph.handle(&session, QJsonDocument::fromJson(json).object(), parent, true);
        };
        feed(R"({"type":"assistant","message":{"content":[
            {"type":"tool_use","id":"b1","name":"Agent","input":{"description":"Fix","subagent_type":"general-purpose"}},
            {"type":"tool_use","id":"e1","name":"Agent","input":{"description":"Small scan","subagent_type":"Explore"}},
            {"type":"tool_use","id":"e2","name":"Agent","input":{"description":"Big scan","subagent_type":"Explore"}},
            {"type":"tool_use","id":"p1","name":"Agent","input":{"description":"Design","subagent_type":"Plan"}}]}})");
        feed(R"({"type":"assistant","message":{"id":"x1","usage":{"input_tokens":100,"output_tokens":1},"content":[]}})", "e1");
        feed(R"({"type":"assistant","message":{"id":"x2","usage":{"input_tokens":900,"output_tokens":1},"content":[]}})", "e2");
        // Main first, lanes in order, the busier explorer first.
        QCOMPARE(graph.order(&session), (QStringList{"main", "e2", "e1", "p1", "b1"}));
        // A finished agent moves behind the running ones of its lane.
        feed(R"({"type":"user","message":{"content":[{"type":"tool_result","tool_use_id":"e2","content":"done"}]}})");
        QCOMPARE(graph.order(&session), (QStringList{"main", "e1", "e2", "p1", "b1"}));
    }

    void shellTasksBelongToTheAgentThatStartedThem() {
        AgentGraph graph(nullptr);
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        auto feed = [&](const char *json, const QString &parent = {}) {
            const auto record = QJsonDocument::fromJson(json).object();
            graph.handle(&session, record, parent, true);
            session.handleRecord(record, true);
        };
        feed(R"({"type":"assistant","message":{"content":[{"type":"tool_use","id":"b1","name":"Agent","input":{"description":"Fix","subagent_type":"general-purpose"}}]}})");
        feed(R"({"type":"assistant","message":{"content":[{"type":"tool_use","id":"sh1","name":"Bash","input":{"command":"bin/test","run_in_background":true}}]}})", "b1");
        feed(R"({"type":"assistant","message":{"content":[{"type":"tool_use","id":"sh2","name":"Bash","input":{"command":"sleep 9","run_in_background":true}}]}})");
        // The sub-agent's task arrives tagged with its parent and still counts.
        feed(R"({"type":"system","subtype":"task_started","parent_tool_use_id":"b1","task_id":"k1","tool_use_id":"sh1","description":"Run tests","task_type":"local_bash"})");
        feed(R"({"type":"system","subtype":"task_started","task_id":"k2","tool_use_id":"sh2","description":"Sleep","task_type":"local_bash"})");
        feed(R"({"type":"system","subtype":"task_started","task_id":"k3","tool_use_id":"b1","description":"Fix","task_type":"local_agent"})");
        QCOMPARE(graph.ownerOf(&session, "sh1"), QString("b1"));
        QCOMPARE(graph.ownerOf(&session, "nope"), QString("main"));
        const auto sub = graph.tasksOf(&session, "b1");
        QCOMPARE(sub.size(), 1);
        QCOMPARE(sub[0].toMap()["id"].toString(), QString("k1"));
        const auto main = graph.tasksOf(&session, "main");
        QCOMPARE(main.size(), 1);  // the agent task is not a shell task
        QCOMPARE(main[0].toMap()["id"].toString(), QString("k2"));
    }

    void diffCountsLines() {
        QTemporaryDir dir;
        const QString path = dir.filePath("f.txt");
        write(path, "a\nc\nd\n");
        int added = 0, removed = 0;
        const QString diff = ChangedFiles::unifiedDiff("a\nb\n", true, path, &added, &removed);
        QCOMPARE(added, 2);
        QCOMPARE(removed, 1);
        QVERIFY(diff.startsWith("@@"));
        ChangedFiles::unifiedDiff({}, false, path, &added, &removed);
        QCOMPARE(added, 3);
        QCOMPARE(removed, 0);
    }

    void projectStoreInRepoIsExcludedOnce() {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/repo/.git");
        const QString root = dir.path() + "/repo";
        QVERIFY(TaskStore::isRepo(root));
        QCOMPARE(TaskStore::projectStorePath(root, dir.path() + "/c"), root + "/.agent-deck/tasks.json");
        QCOMPARE(TaskStore::projectNotesPath(root, dir.path() + "/c"), root + "/.agent-deck/notes.md");
        auto store = TaskStore::atPath(TaskStore::projectStorePath(root), root);
        QVERIFY(!store.add("one", {}, "agent").isEmpty());
        QVERIFY(!store.add("two", {}, "agent").isEmpty());
        QFile exclude(root + "/.git/info/exclude");
        QVERIFY(exclude.open(QIODevice::ReadOnly));
        QCOMPARE(exclude.readAll().count(".agent-deck/"), 1);
        QCOMPARE(TaskStore::atPath(store.path()).tasks().size(), 2);
    }

    void projectStoreOutsideRepoUsesCentralFile() {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/plain");
        const QString root = dir.path() + "/plain";
        QVERIFY(!TaskStore::isRepo(root));
        QCOMPARE(TaskStore::projectStorePath(root, dir.path() + "/c"), TaskStore::fileFor(root, dir.path() + "/c"));
        QVERIFY(TaskStore::projectNotesPath(root, dir.path() + "/c").endsWith(".md"));
        QVERIFY(TaskStore::scratchPath("../x", dir.path()).isEmpty());
        QCOMPARE(TaskStore::scratchPath("abc-1", dir.path()), dir.path() + "/scratch/abc-1.json");
    }

    void resolveRootWalksUpToGit() {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/repo/.git");
        QDir().mkpath(dir.path() + "/repo/a/b");
        QDir().mkpath(dir.path() + "/other/x");
        QCOMPARE(ProjectBinding::resolveRoot(dir.path() + "/repo/a/b"), dir.path() + "/repo");
        QCOMPARE(ProjectBinding::resolveRoot(dir.path() + "/repo/a/b/"), dir.path() + "/repo");
        // No .git above: the cleaned path itself (unless the temp dir sits inside a repo).
        const QString other = ProjectBinding::resolveRoot(dir.path() + "/other/x");
        QVERIFY(other == dir.path() + "/other/x" || QFileInfo::exists(other + "/.git"));
    }

    void bindingsRoundTrip() {
        QTemporaryDir dir;
        ProjectBinding binding(dir.path() + "/data");
        QVERIFY(binding.projectFor("s1").isEmpty());
        QVERIFY(binding.storePathFor("s1").contains("/scratch/s1.json"));
        QSignalSpy spy(&binding, &ProjectBinding::bindingChanged);
        binding.setChat("tok", "s1");
        binding.attach("s1", dir.path() + "/p1/");
        QCOMPARE(spy.size(), 1);
        binding.attach("s2", dir.path() + "/p2");
        binding.attach("s3", dir.path() + "/p1");
        ProjectBinding other(dir.path() + "/data");  // a second process sees the same file
        QCOMPARE(other.sessionForChat("tok"), QString("s1"));
        QCOMPARE(other.projectFor(other.sessionForChat("tok")), dir.path() + "/p1");
        QCOMPARE(other.recentProjects(), QStringList({dir.path() + "/p1", dir.path() + "/p2"}));
        QTest::qWait(5);  // the attach times tell the order
        other.copy("s2", "s4");
        QCOMPARE(other.projectFor("s4"), dir.path() + "/p2");
        QCOMPARE(other.recentProjects().first(), dir.path() + "/p2");
        binding.detach("s1");
        QVERIFY(other.projectFor("s1").isEmpty());
        binding.forgetChat("tok");
        QVERIFY(other.sessionForChat("tok").isEmpty());
    }

    void attachMergesScratchIntoProject() {
        QTemporaryDir dir;
        const QString data = dir.path() + "/data";
        const QString root = dir.path() + "/repo";
        QDir().mkpath(root + "/.git");
        ProjectBinding binding(data);
        const QString id = "0123456789abcdef";
        auto scratch = TaskStore::atPath(binding.storePathFor(id));
        const QString t = scratch.add("Scratch task", {}, "agent");
        scratch.update(t, {{"done", true}}, "user");
        QDir().mkpath(data + "/notes/sessions");
        QFile note(data + "/notes/sessions/" + id + ".md");
        QVERIFY(note.open(QIODevice::WriteOnly));
        note.write("remember the milk\n");
        note.close();
        auto project = TaskStore::atPath(TaskStore::projectStorePath(root), root);
        project.add("Existing", {}, "agent");
        binding.attach(id, root);
        QCOMPARE(project.tasks().size(), 2);
        QVERIFY(project.takeNotes().contains("Scratch task"));
        QVERIFY(!QFileInfo::exists(TaskStore::scratchPath(id, data)));
        QVERIFY(!QFileInfo::exists(data + "/notes/sessions/" + id + ".md"));
        QCOMPARE(binding.storePathFor(id), root + "/.agent-deck/tasks.json");
        QFile merged(binding.notesPathFor(id));
        QVERIFY(merged.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(merged.readAll());
        QVERIFY(text.contains("## From chat 01234567 ("));
        QVERIFY(text.contains("remember the milk"));
    }

    void taskNotesReachTheAgentOnce() {
        QTemporaryDir dir;
        TaskStore store("/work/demo", dir.path());
        const QString a = store.add("Reboot the Pi", {}, "agent");
        const QString b = store.add("Read the label", {}, "agent");
        QCOMPARE(store.tasks().size(), 2);
        store.update(a, {{"done", true}}, "agent");  // the agent's own change is no news
        QVERIFY(!store.hasNotes());
        store.update(b, {{"done", true}}, "user");
        QVERIFY(store.takeNotes().contains("Read the label"));
        QVERIFY(store.takeNotes().isEmpty());
        store.update(b, {{"done", false}}, "user");
        store.update(b, {{"done", true}}, "user");    // undone before anyone saw it
        QVERIFY(!store.hasNotes());
    }

    void resumeKeepsTheRecordedModeAndCycles() {
        QTemporaryDir dir;
        const QString path = dir.filePath("s.jsonl");
        write(path, R"({"type":"permission-mode","permissionMode":"plan"})" "\n"
                    R"({"type":"permission-mode","permissionMode":"acceptEdits"})" "\n");
        ClaudeSession session({"s", "/tmp", {}, "auto", true, {}});
        session.loadTranscript(path);
        QCOMPARE(session.permissionMode(), QString("acceptEdits"));
        QVERIFY(session.arguments().join(' ').contains("--permission-mode acceptEdits"));
        session.cycleMode();
        QCOMPARE(session.permissionMode(), QString("plan"));
        session.cycleMode();
        QCOMPARE(session.permissionMode(), QString("auto"));
        session.cycleMode();
        QCOMPARE(session.permissionMode(), QString("default"));
        // The CLI's own status reports win.
        session.handleRecord(QJsonDocument::fromJson(R"({"type":"system","subtype":"status","permissionMode":"auto"})").object(), true);
        QCOMPARE(session.permissionMode(), QString("auto"));
    }

    void spinnerVerbsFollowTheSettings() {
        QTemporaryDir dir;
        QFile settings(dir.filePath("settings.json"));
        QVERIFY(settings.open(QIODevice::WriteOnly));
        settings.write(R"({"spinnerVerbs":{"mode":"replace","verbs":["Pondering"," ","Noodling"]}})");
        settings.close();
        QCOMPARE(spinnerVerbs(settings.fileName()), QStringList({"Pondering", "Noodling"}));
    }

    void promptSuggestionShowsUntilNextTurn() {
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        QVERIFY(session.arguments().contains("--prompt-suggestions"));
        auto feed = [&](const char *json, bool live) { session.handleRecord(QJsonDocument::fromJson(json).object(), live); };
        feed(R"({"type":"prompt_suggestion","suggestion":"old one"})", false);
        QCOMPARE(session.suggestion(), QString());
        feed(R"({"type":"prompt_suggestion","suggestion":" run the tests "})", true);
        QCOMPARE(session.suggestion(), QString("run the tests"));
        session.clearSuggestion();
        QCOMPARE(session.suggestion(), QString());
    }

    void agentTokensCountPerTask() {
        AgentGraph graph(nullptr);
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        auto feed = [&](const char *json) { graph.handle(&session, QJsonDocument::fromJson(json).object(), {}, true); };
        // Two records of one reply repeat its usage; the second is larger.
        feed(R"({"type":"assistant","message":{"id":"m1","usage":{"input_tokens":10,"cache_read_input_tokens":90,"output_tokens":5},"content":[]}})");
        feed(R"({"type":"assistant","message":{"id":"m1","usage":{"input_tokens":10,"cache_read_input_tokens":90,"output_tokens":20},"content":[]}})");
        feed(R"({"type":"assistant","message":{"id":"m2","usage":{"input_tokens":5,"cache_read_input_tokens":195,"output_tokens":10},"content":[]}})");
        auto main = graph.stateFor(&session).nodes[0];
        QCOMPARE(main.tokensIn, qint64(300));
        QCOMPARE(main.tokensOut, qint64(30));
        feed(R"({"type":"result","subtype":"success"})");
        feed(R"({"type":"assistant","message":{"id":"m3","usage":{"input_tokens":1,"cache_read_input_tokens":299,"output_tokens":7},"content":[]}})");
        main = graph.stateFor(&session).nodes[0];
        QCOMPARE(main.tokensIn, qint64(300));   // the new turn only
        QCOMPARE(main.tokensOut, qint64(7));
        QCOMPARE(main.sessionIn, qint64(600));
        QCOMPARE(main.sessionOut, qint64(37));
    }

    void notesSavePerSession() {
        QTemporaryDir dir;
        ProjectBinding binding(dir.path());
        {
            NoteModel notes(nullptr, &binding);
            notes.setSession("s1", "/work/a");
            QCOMPARE(notes.text(), QString());   // a new chat starts empty
            notes.setText("first");
            notes.setSession("s2", "/work/a");  // own notes; switching saves at once
            QCOMPARE(notes.text(), QString());
            notes.setText("second");
            notes.renameSession("s2", "s3");     // /clear or fork: the notes follow
            QCOMPARE(notes.text(), QString("second"));
        }
        NoteModel again(nullptr, &binding);
        again.setSession("s1", "/work/a");
        QCOMPARE(again.text(), QString("first"));
        again.setSession("s3", "/work/a");
        QCOMPARE(again.text(), QString("second"));
    }

    void notesAndTasksFollowTheBinding() {
        QTemporaryDir dir;
        const QString repo = dir.filePath("repo");
        QDir().mkpath(repo + "/.git");
        ProjectBinding binding(dir.filePath("data"));
        NoteModel notes(nullptr, &binding);
        TaskModel tasks(nullptr, &binding);
        notes.setSession("s1", repo);
        tasks.setSession("s1");
        QVERIFY(tasks.projectRoot().isEmpty());
        tasks.add("scratch task");
        notes.setText("scratch note");
        notes.save();
        QCOMPARE(tasks.rowCount(), 1);

        binding.attach("s1", repo);  // moves both into the project
        QCOMPARE(tasks.projectRoot(), repo);
        QCOMPARE(tasks.file(), repo + "/.agent-deck/tasks.json");
        QCOMPARE(notes.file(), repo + "/.agent-deck/notes.md");
        QCOMPARE(tasks.rowCount(), 1);
        QVERIFY(notes.text().contains("scratch note"));

        // A second chat on the same project sees the same files; a fresh one is empty.
        binding.copy("s1", "s2");
        tasks.setSession("s2");
        QCOMPARE(tasks.rowCount(), 1);
        notes.renameSession("s1", "s2");  // no-op: s1 is not the open chat any more
        tasks.setSession("s9");
        QCOMPARE(tasks.rowCount(), 0);
        QVERIFY(tasks.projectRoot().isEmpty());

        // A bound chat keeps the project notes file when its id changes.
        notes.setSession("s1", repo);
        notes.renameSession("s1", "s5");
        QCOMPARE(notes.file(), repo + "/.agent-deck/notes.md");
        QVERIFY(notes.text().contains("scratch note"));

        binding.detach("s5");
        QCOMPARE(tasks.projectRoot(), QString());
    }

    void chatTokenResolvesToTheBoundStore() {
        QTemporaryDir dir;
        const QString repo = dir.filePath("repo");
        QDir().mkpath(repo + "/.git");
        ProjectBinding binding(dir.filePath("data"));
        QVERIFY(binding.storePathForChat("").isEmpty());
        QVERIFY(binding.storePathForChat("nobody").isEmpty());  // unknown chat: caller uses the cwd store
        binding.setChat("tok", "s1");
        QCOMPARE(binding.storePathForChat("tok"), TaskStore::scratchPath("s1", dir.filePath("data")));
        binding.attach("s1", repo);  // re-resolved per call, so the change shows at once
        QCOMPARE(binding.storePathForChat("tok"), repo + "/.agent-deck/tasks.json");
        binding.forgetChat("tok");
        QVERIFY(binding.storePathForChat("tok").isEmpty());
    }

    void recentProjectsIncludeOldCentralTasks() {
        QTemporaryDir dir;
        const QString data = dir.filePath("data");
        TaskStore old("/work/old", data + "/tasks");
        old.add("still open", {}, "user");
        TaskStore empty("/work/empty", data + "/tasks");
        empty.add("x", {}, "user");
        empty.remove(empty.tasks().first().toObject().value("id").toString());
        ProjectBinding binding(data);
        binding.attach("s1", dir.filePath("bound"));
        const auto recent = binding.recentProjects();
        QCOMPARE(recent.value(0), dir.filePath("bound"));  // bound ones first
        QVERIFY(recent.contains("/work/old"));
        QVERIFY(!recent.contains("/work/empty"));
    }

    void shiftTabInEveryForm() {
        QVERIFY(ModeKeys::isModeChord(Qt::Key_Backtab, Qt::ShiftModifier));   // X11, most platforms
        QVERIFY(ModeKeys::isModeChord(Qt::Key_Backtab, Qt::NoModifier));
        QVERIFY(ModeKeys::isModeChord(Qt::Key_Tab, Qt::ShiftModifier));       // Wayland
        QVERIFY(!ModeKeys::isModeChord(Qt::Key_Tab, Qt::NoModifier));
        QVERIFY(!ModeKeys::isModeChord(Qt::Key_Tab, Qt::ShiftModifier | Qt::ControlModifier));
    }

    void imagesShowInSentAndReplayedMessages() {
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        QImage image(40, 20, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(session.attachImage(image));
        QCOMPARE(session.attachments().size(), 1);
        QVERIFY(session.attachments().first().startsWith("data:image/png;base64,"));
        session.removeAttachment(0);
        QVERIFY(session.attachments().isEmpty());

        // A transcript message with an image: thumbnail, no "[image]" text.
        session.handleRecord(QJsonDocument::fromJson(R"({"type":"user","message":{"content":[
            {"type":"image","source":{"type":"base64","media_type":"image/png","data":"AAAA"}},
            {"type":"text","text":"what is this?"}]}})").object(), false);
        const auto &item = session.chat()->at(session.chat()->rowCount() - 1);
        QCOMPARE(item.text, QString("what is this?"));
        QCOMPARE(item.images, QStringList{"data:image/png;base64,AAAA"});
    }

    void warnsOnlyWhenSomethingElseWritesTheTranscript() {
        QTemporaryDir dir;
        const QString path = dir.filePath("t.jsonl");
        write(path, R"({"type":"user","cwd":"/w","message":{"content":"hi"}})" "\n");
        ClaudeSession quiet({"q", "/tmp", {}, {}, true, {}});
        quiet.watchForOtherWriter(path);
        ClaudeSession busy({"b", "/tmp", {}, {}, true, {}});
        busy.watchForOtherWriter(path);
        QTest::qWait(2300);
        QVERIFY(!quiet.runningElsewhere());   // a recent write alone is no warning
        QFile file(path);
        QVERIFY(file.open(QIODevice::Append));
        file.write(R"({"type":"assistant","message":{"content":[]}})" "\n");
        file.close();
        QTRY_VERIFY_WITH_TIMEOUT(busy.runningElsewhere(), 5000);
    }

    void terminalOnlyCommandsAnswerLocally() {
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        session.send("/doctor");                 // must not start a process
        QVERIFY(!session.running());
        QVERIFY(!session.busy());
        auto *chat = session.chat();
        QCOMPARE(chat->at(0).kind, ChatModel::User);
        QCOMPARE(chat->at(1).kind, ChatModel::Choice);
        QVERIFY(chat->at(1).text.contains("terminal"));
        session.send("/color red");
        QCOMPARE(chat->at(chat->rowCount() - 1).kind, ChatModel::Choice);
        QVERIFY(!session.running());
    }

    void clearOffersToKeepOrClearTheView() {
        ClaudeSession session({"old", "/tmp", {}, {}, false, {}});
        QSignalSpy idChanged(&session, &ClaudeSession::sessionIdChanged);
        auto feed = [&](const char *json) { session.handleRecord(QJsonDocument::fromJson(json).object(), true); };
        feed(R"({"type":"assistant","parent_tool_use_id":null,"message":{"id":"m1","content":[{"type":"text","text":"hi"}]}})");
        feed(R"({"type":"system","subtype":"init","session_id":"new"})");
        QCOMPARE(session.sessionId(), QString("new"));
        QCOMPARE(idChanged.size(), 1);
        QVERIFY(session.arguments().join(' ').contains("--resume new"));
        ChatModel::Item choice;
        choice.kind = ChatModel::Choice;
        session.chat()->append(choice);
        session.choose(session.chat()->rowCount() - 1, "clear-view");
        QCOMPARE(session.chat()->rowCount(), 1);
        QCOMPARE(session.chat()->at(0).kind, ChatModel::Notice);
    }

    void fileMatchesRankNameHitsFirst() {
        QVERIFY(FileIndex::score("src/chatview.qml", "chat") > FileIndex::score("docs/chat/notes.md", "chat"));
        QVERIFY(FileIndex::score("src/main.cpp", "smc") > 0);      // letters in order
        QCOMPARE(FileIndex::score("src/main.cpp", "xyz"), -1);
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("node_modules/x");
        QDir(dir.path()).mkpath("src");
        write(dir.filePath("src/app.cpp"), "");
        write(dir.filePath("node_modules/x/skip.js"), "");
        const auto files = FileIndex::listFiles(dir.path());
        QVERIFY(files.contains("src/app.cpp"));
        QVERIFY(!files.contains("node_modules/x/skip.js"));
    }

    void historyIsSharedPerProject() {
        QTemporaryDir dir;
        PromptHistory history(dir.filePath("h.jsonl"));
        history.add("one", "/p", "s");
        history.add("two", "/p", "s");
        history.add("elsewhere", "/q", "s");
        history.add("one", "/p", "s");
        QCOMPARE(history.prompts("/p"), (QStringList{"one", "two"}));
        QCOMPARE(history.search("else"), QStringList{"elsewhere"});
    }

    void queuedMessagesClearWhenTheCliTakesThemUp() {
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        ChatModel::Item item;
        item.kind = ChatModel::User;
        item.key = "u-2";
        item.status = "queued";
        session.chat()->append(item);
        session.handleRecord(QJsonDocument::fromJson(R"({"type":"user","isReplay":true,"uuid":"u-2","message":{"content":"x"}})").object(), true);
        QCOMPARE(session.chat()->at(0).status, QString("sent"));
        QCOMPARE(session.chat()->rowCount(), 1);   // the echo adds no second bubble
    }

    void trashMovesTranscriptAndFolder() {
        QTemporaryDir root, data;
        qputenv("XDG_DATA_HOME", data.path().toUtf8());   // a scratch trash, not the user's
        QDir(root.path()).mkpath("p/abc/subagents");
        write(root.filePath("p/abc.jsonl"), R"({"type":"user","cwd":"/p","message":{"content":"hi"}})" "\n");
        write(root.filePath("p/abc/subagents/agent-1.jsonl"), "{}\n");
        SessionIndex index(root.path());
        QTRY_COMPARE(index.rowCount(), 1);
        SessionManager deck(&index);
        QVERIFY(deck.trash(index.get(0)));
        QVERIFY(!QFile::exists(root.filePath("p/abc.jsonl")));
        QVERIFY(!QFile::exists(root.filePath("p/abc")));
        QVERIFY(QDir(data.filePath("Trash/files")).entryList(QDir::NoDotAndDotDot | QDir::AllEntries).size() >= 2);
    }

    void rewindDropsTheTailAndResumesBeforeIt() {
        ClaudeSession session({"s", "/tmp", {}, {}, true, {}});
        auto feed = [&](const char *json) { session.handleRecord(QJsonDocument::fromJson(json).object(), false); };
        feed(R"({"type":"user","uuid":"u1","parentUuid":null,"message":{"content":"first"}})");
        feed(R"({"type":"assistant","uuid":"a1","message":{"id":"m1","content":[{"type":"text","text":"one"}]}})");
        feed(R"({"type":"user","uuid":"u2","parentUuid":"a1","message":{"content":"second"}})");
        feed(R"({"type":"assistant","uuid":"a2","message":{"id":"m2","content":[{"type":"text","text":"two"}]}})");
        QCOMPARE(session.checkpoints().size(), 2);
        QCOMPARE(session.rewindConversation("u2"), QString("second"));
        QCOMPARE(session.chat()->at(session.chat()->rowCount() - 1).kind, ChatModel::Notice);
        QCOMPARE(session.chat()->rowCount(), 3);
        const QString args = session.arguments().join(' ');
        QVERIFY(args.contains("--resume s"));
        QVERIFY(args.contains("--resume-session-at a1"));
    }

    void permissionRulesAndUserSettingsRoundTrip() {
        QTemporaryDir home, project;
        SettingsStore store(home.path());
        QDir(home.path()).mkpath(".claude");
        write(home.filePath(".claude/settings.json"), R"({"theme":"dark","permissions":{"allow":["Read"]}})");
        QVERIFY(store.addRule(project.path(), "Bash(npm test:*)", "allow", "local"));
        QVERIFY(store.addRule(project.path(), "WebFetch", "deny", "user"));
        const auto rules = store.rules(project.path());
        QCOMPARE(rules.size(), 3);
        QVERIFY(store.removeRule(project.path(), "Read", "allow", "user"));
        QCOMPARE(store.rules(project.path()).size(), 2);
        QVERIFY(store.setUserSetting("permissions.defaultMode", "plan"));
        QCOMPARE(store.userSetting("permissions.defaultMode").toString(), QString("plan"));
        QCOMPARE(store.userSetting("theme").toString(), QString("dark"));          // other keys kept
        QCOMPARE(store.userSetting("permissions.deny").toStringList(), QStringList{"WebFetch"});
        QVERIFY(store.setUserSetting("permissions.defaultMode", QVariant()));
        QVERIFY(!store.userSetting("permissions.defaultMode").isValid() || store.userSetting("permissions.defaultMode").isNull());
        QVERIFY(QFile::exists(project.filePath(".claude/settings.local.json")));
    }

    void pickerChoicesGoInAtStartOrLive() {
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        session.setEffort("high");
        session.setFastMode(true);
        session.setOutputStyle("Concise");
        session.setModel("sonnet");
        const QString args = session.arguments().join(' ');
        QVERIFY(args.contains("--model sonnet"));
        QVERIFY(args.contains(R"("effortLevel":"high")"));
        QVERIFY(args.contains(R"("fastMode":true)"));
        QVERIFY(args.contains(R"("outputStyle":"Concise")"));
        session.setOutputStyle("default");
        QVERIFY(!session.arguments().join(' ').contains("outputStyle"));
    }

    void backgroundTasksAndWorktreeAreTracked() {
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        auto feed = [&](const char *json) { session.handleRecord(QJsonDocument::fromJson(json).object(), true); };
        feed(R"({"type":"system","subtype":"task_started","task_id":"t1","description":"Run tests","task_type":"local_bash"})");
        feed(R"({"type":"system","subtype":"task_started","task_id":"t2","description":"Watch logs","task_type":"local_bash"})");
        QCOMPARE(session.runningTasks(), 2);
        // moc misreads raw strings with ")" before the closing quote, so this one is escaped.
        feed("{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"t1\",\"status\":\"completed\","
             "\"summary\":\"Background command Run tests completed with exit code 0\",\"output_file\":\"/tmp/x.output\"}");
        feed(R"({"type":"system","subtype":"background_tasks_changed","tasks":[]})");
        QCOMPARE(session.runningTasks(), 0);
        const auto tasks = session.tasks();
        QCOMPARE(tasks.size(), 2);
        QCOMPARE(tasks[0].toMap()["status"].toString(), QString("stopped"));     // t2 left without a notice
        QCOMPARE(tasks[1].toMap()["status"].toString(), QString("completed"));
        // The finish notice shows in the chat.
        QVERIFY(session.chat()->at(session.chat()->rowCount() - 1).text.contains("Run tests"));

        feed(R"({"type":"assistant","parent_tool_use_id":null,"message":{"id":"m","content":[{"type":"tool_use","id":"w1","name":"EnterWorktree","input":{"name":"x"}}]}})");
        feed(R"({"type":"user","parent_tool_use_id":null,"tool_use_result":{"worktreePath":"/repo/.claude/worktrees/x","worktreeBranch":"worktree-x"},"message":{"content":[{"type":"tool_result","tool_use_id":"w1","content":"ok"}]}})");
        QCOMPARE(session.worktreeBranch(), QString("worktree-x"));
        feed(R"({"type":"assistant","parent_tool_use_id":null,"message":{"id":"m2","content":[{"type":"tool_use","id":"w2","name":"ExitWorktree","input":{}}]}})");
        feed(R"({"type":"user","parent_tool_use_id":null,"message":{"content":[{"type":"tool_result","tool_use_id":"w2","content":"left"}]}})");
        QVERIFY(session.worktreePath().isEmpty());
    }

    // Recorded from CLI 2.1.329: a background sub-agent runs one background
    // and one ordinary command.
    // Agent text must never be read as HTML: every multi-line Text block in the
    // QML states its format (PlainText, or Markdown on purpose).
    void everyTextStatesItsFormat() {
        QStringList missing;
        int checked = 0;
        QDirIterator it(SRC_DIR, {"*.qml"}, QDir::Files, QDirIterator::Subdirectories);
        static const QRegularExpression open(R"(^\s*Text \{\s*$)");
        while (it.hasNext()) {
            QFile f(it.next());
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
            for (int i = 0; i < lines.size(); ++i) {
                if (!open.match(lines[i]).hasMatch())
                    continue;
                ++checked;
                int depth = 0;
                bool stated = false;
                for (int j = i; j < lines.size(); ++j) {
                    if (depth == 1 && lines[j].trimmed().startsWith("textFormat:"))
                        stated = true;
                    depth += lines[j].count('{') - lines[j].count('}');
                    if (depth <= 0)
                        break;
                }
                if (!stated)
                    missing << QFileInfo(f).fileName() + ":" + QString::number(i + 1);
            }
        }
        QVERIFY(checked > 50);
        QVERIFY2(missing.isEmpty(), qPrintable("Text without textFormat: " + missing.join(", ")));
    }

    void dictationFollowsTheDaemonAndGuardsLists() {
        QTemporaryDir dir;
        const QString stateFile = dir.filePath("state");
        auto write = [&](const char *state) {
            QFile f(stateFile);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(state);
        };
        write("idle\n");
        Dictation dictation(stateFile);
        QCOMPARE(dictation.state(), QString("idle"));
        QVERIFY(!dictation.guarding());
        write("recording\n");
        dictation.readState();
        QVERIFY(dictation.recording());
        QVERIFY(dictation.guarding());
        // Keys typed while it records, aimed at no text field, go to the message box.
        QWindow window;
        FakeChat chat;
        chat.setObjectName("chatView");
        chat.setParent(&window);
        dictation.setWindow(&window);
        window.installEventFilter(&dictation);
        QKeyEvent n(QEvent::KeyPress, Qt::Key_N, Qt::NoModifier, "n");
        QCoreApplication::sendEvent(&window, &n);
        QCOMPARE(chat.focused, 1);
        QCOMPARE(dictation.redirectedKeys(), 1);
        // Shortcuts with Ctrl stay shortcuts.
        QKeyEvent ctrl(QEvent::KeyPress, Qt::Key_K, Qt::ControlModifier, "k");
        QCoreApplication::sendEvent(&window, &ctrl);
        QCOMPARE(dictation.redirectedKeys(), 1);
        // The guard outlasts recording, since the text is typed after transcription.
        write("transcribing\n");
        dictation.readState();
        write("idle\n");
        dictation.readState();
        QVERIFY(dictation.guarding());
        // Without dictation, keys are left alone.
        Dictation quiet(dir.filePath("none"));
        QVERIFY(!quiet.guarding());
    }

    void concurrentTaskWritersLoseNothing() {
        QTemporaryDir dir;
        QList<QFuture<void>> writers;
        for (int w = 0; w < 8; ++w)
            writers << QtConcurrent::run([&dir, w] {
                for (int i = 0; i < 10; ++i)
                    TaskStore("/work/a", dir.path()).add(QString("t%1-%2").arg(w).arg(i), {}, "agent");
            });
        for (auto &f : writers)
            f.waitForFinished();
        QCOMPARE(TaskStore("/work/a", dir.path()).tasks().size(), 80);
    }

    void namesFromTranscriptsStayInTheirFolder() {
        QVERIFY(isSafeFileName("0b4d2f1e-6c1a-4f4e-9d0e-2f6a7c1b9e33"));
        QVERIFY(isSafeFileName("abc123@v2"));
        QVERIFY(!isSafeFileName("../../.bashrc"));
        QVERIFY(!isSafeFileName("a/b"));
        QVERIFY(!isSafeFileName(".."));
        QVERIFY(!isSafeFileName(""));
        QTemporaryDir dir;
        ProjectBinding binding(dir.path());
        NoteModel notes(nullptr, &binding);
        notes.setSession("../../escape", "/work/a");
        notes.setText("x");
        notes.save();
        QVERIFY(!QFileInfo::exists(dir.filePath("../escape.md")));
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());
        QVERIFY(notes.file().isEmpty());
    }

    void gitIgnoresRepoConfigThatRunsPrograms() {
        QTemporaryDir dir;
        const QString repo = dir.filePath("repo"), marker = dir.filePath("ran");
        QDir().mkpath(repo);
        auto run = [&](const QStringList &args) {
            QProcess p;
            p.setWorkingDirectory(repo);
            p.start("git", args);
            p.waitForFinished(5000);
        };
        run({"init", "-q"});
        QFile script(dir.filePath("hook.sh"));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write(("#!/bin/sh\ntouch '" + marker + "'\n").toUtf8());
        script.close();
        script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
        run({"config", "core.fsmonitor", script.fileName()});
        // Control: plain git runs the planted program...
        run({"status"});
        QVERIFY(QFileInfo::exists(marker));
        QFile::remove(marker);
        // ...startGit doesn't.
        QProcess git;
        git.setWorkingDirectory(repo);
        startGit(git, {"status"});
        QVERIFY(git.waitForFinished(5000));
        QCOMPARE(git.exitCode(), 0);
        QVERIFY(!QFileInfo::exists(marker));
    }

    void reopenedChatsNeverStartBypassed() {
        QTemporaryDir dir;
        // A transcript that recorded bypassPermissions keeps the starting mode.
        const QString path = dir.filePath("t.jsonl");
        QFile t(path);
        QVERIFY(t.open(QIODevice::WriteOnly));
        t.write("{\"type\":\"permission-mode\",\"permissionMode\":\"bypassPermissions\"}\n");
        t.close();
        ClaudeSession::Options options{"s", "/tmp", {}, {}, false, {}};
        options.permissionMode = "auto";
        ClaudeSession session(options);
        session.loadTranscript(path);
        QCOMPARE(session.permissionMode(), QString("auto"));
        // The user's defaultMode is the starting mode, unless it's bypass.
        SessionIndex index(dir.filePath("projects"));
        SessionManager manager(&index);
        manager.setSettingsHome(dir.path());
        QCOMPARE(manager.resumeMode(), QString("auto"));
        SettingsStore store(dir.path());
        QVERIFY(store.setUserSetting("permissions.defaultMode", "default"));
        QCOMPARE(manager.resumeMode(), QString("default"));
        QVERIFY(store.setUserSetting("permissions.defaultMode", "bypassPermissions"));
        QCOMPARE(manager.resumeMode(), QString("auto"));
    }

    void brokenSettingsAreNeverOverwritten() {
        QTemporaryDir home;
        SettingsStore store(home.path());
        QDir().mkpath(home.filePath(".claude"));
        QFile f(home.filePath(".claude/settings.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ \"model\": \"opus\", oops }");
        f.close();
        QSignalSpy failed(&store, &SettingsStore::writeFailed);
        QVERIFY(!store.setUserSetting("theme", "dark"));
        QVERIFY(!store.addRule({}, "Bash(ls)", "allow", "user"));
        QCOMPARE(failed.count(), 2);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("{ \"model\": \"opus\", oops }"));
        // No project: project-scope writes are refused, not sent to "/.claude".
        QVERIFY(!store.removeRule({}, "Bash(ls)", "allow", "project"));
        // A missing file is created.
        QTemporaryDir other;
        SettingsStore fresh(other.path());
        QVERIFY(fresh.setUserSetting("permissions.defaultMode", "plan"));
        QCOMPARE(fresh.userSetting("permissions.defaultMode").toString(), QString("plan"));
    }

    void markdownFromAgentsStaysText() {
        // Raw HTML is escaped, images become links, code is left alone.
        QCOMPARE(LinkGuard::sanitize("hi <img src=x onerror=y> there"), QString("hi &lt;img src=x onerror=y> there"));
        QCOMPARE(LinkGuard::sanitize("see ![logo](http://evil/p.png)"), QString("see [logo](http://evil/p.png)"));
        QCOMPARE(LinkGuard::sanitize("use `a<b` and `![x](y)`"), QString("use `a<b` and `![x](y)`"));
        QCOMPARE(LinkGuard::sanitize("```\n<div>\n```\n<b>x</b>"), QString("```\n<div>\n```\n&lt;b>x&lt;/b>"));
        QCOMPARE(LinkGuard::sanitize("    <code block>"), QString("    <code block>"));
        // Links: web asks, files only inside the project, anything else is blocked.
        QCOMPARE(LinkGuard::check("https://example.com", "/p"), QString("ask"));
        QCOMPARE(LinkGuard::check("file:///p/src/a.cpp", "/p"), QString("open"));
        QCOMPARE(LinkGuard::check("/p/../etc/passwd", "/p"), QString("block"));
        QCOMPARE(LinkGuard::check("file:///home/u/.ssh/id_ed25519", "/p"), QString("block"));
        QCOMPARE(LinkGuard::check("file:///pother/x", "/p"), QString("block"));
        QCOMPARE(LinkGuard::check("javascript:alert(1)", "/p"), QString("block"));
        QCOMPARE(LinkGuard::check("ssh://host", "/p"), QString("block"));
    }

    void subAgentTasksStayShort() {
        ClaudeSession session({"s", "/tmp", {}, {}, false, {}});
        auto feed = [&](const char *json) { session.handleRecord(QJsonDocument::fromJson(json).object(), true); };
        feed(R"({"type":"system","subtype":"task_started","task_id":"a1","tool_use_id":"toolu_A","description":"Sleep then print done","is_backgrounded":true,"task_type":"local_agent"})");
        feed(R"({"type":"system","subtype":"task_started","task_id":"b1","owned_by_subagent":true,"tool_use_id":"toolu_B","description":"Sleep then print done","is_backgrounded":true,"parent_task_id":"a1","task_type":"local_bash"})");
        feed(R"({"type":"system","subtype":"task_started","task_id":"f1","owned_by_subagent":true,"tool_use_id":"toolu_F","description":"Wait and read output","is_backgrounded":false,"parent_task_id":"a1","task_type":"local_bash"})");
        QCOMPARE(session.tasks().size(), 2);  // the ordinary command is no task
        const int rows = session.chat()->rowCount();
        feed(R"({"type":"system","subtype":"task_notification","task_id":"f1","status":"completed","summary":"Wait and read output"})");
        QCOMPARE(session.chat()->rowCount(), rows);
        QCOMPARE(session.tasks().size(), 2);
        feed(R"({"type":"system","subtype":"task_notification","task_id":"a1","status":"completed","summary":"A long report.\n\nWith paragraphs and a code block.","summary_is_report":true})");
        const QString note = session.chat()->at(session.chat()->rowCount() - 1).text;
        QVERIFY(note.contains("Sleep then print done"));
        QVERIFY(!note.contains("long report"));
        // An ordinary command sent to the background later shows up after all.
        feed(R"({"type":"system","subtype":"task_started","task_id":"f2","description":"Build","is_backgrounded":false,"task_type":"local_bash"})");
        feed(R"({"type":"system","subtype":"background_tasks_changed","tasks":[{"task_id":"f2","task_type":"local_bash","description":"Build"}]})");
        QCOMPARE(session.runningTasks(), 1);
    }
};

QTEST_MAIN(Tests)
#include "agent-deck_tests.moc"
