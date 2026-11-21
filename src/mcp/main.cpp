// agent-deck-mcp — gives agents tools to put tasks on the user's list in
// agent-deck, over MCP on stdio. `agent-deck-mcp hook` is a UserPromptSubmit
// hook that tells terminal sessions which tasks the user checked off.

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QTextStream>
#include <cstdio>
#include <iostream>
#include <string>

#include "../taskstore.h"

namespace {

QJsonObject schema(const QJsonObject &properties, const QStringList &required) {
    return {{"type", "object"}, {"properties", properties}, {"required", QJsonArray::fromStringList(required)}};
}

QJsonArray toolList() {
    const QJsonObject str{{"type", "string"}};
    return {
        QJsonObject{{"name", "user_task_add"},
                    {"description", "Put a task on the user's to-do list in agent-deck. Use it for anything the user "
                                    "has to do themselves: manual steps, decisions, logins, hardware, reviews. The "
                                    "user checks tasks off there, and you are told on your next turn."},
                    {"inputSchema", schema({{"title", QJsonObject{{"type", "string"}, {"description", "Short imperative, e.g. 'Reboot the Pi'"}}},
                                            {"detail", QJsonObject{{"type", "string"}, {"description", "Optional how-to or context"}}}},
                                           {"title"})}},
        QJsonObject{{"name", "user_task_update"},
                    {"description", "Change a user task's title or detail, or mark it done or not done."},
                    {"inputSchema", schema({{"id", str}, {"title", str}, {"detail", str},
                                            {"done", QJsonObject{{"type", "boolean"}}}},
                                           {"id"})}},
        QJsonObject{{"name", "user_task_list"},
                    {"description", "List the user's tasks for this project with their ids and done state."},
                    {"inputSchema", schema({}, {})}},
        QJsonObject{{"name", "user_task_remove"},
                    {"description", "Remove a user task that is no longer needed."},
                    {"inputSchema", schema({{"id", str}}, {"id"})}},
    };
}

QJsonObject textResult(const QString &text, bool error = false) {
    QJsonObject r{{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", text}}}}};
    if (error)
        r.insert("isError", true);
    return r;
}

QJsonObject callTool(TaskStore &store, const QString &name, const QJsonObject &args) {
    if (name == "user_task_add") {
        const QString title = args.value("title").toString().trimmed();
        if (title.isEmpty())
            return textResult("A title is required.", true);
        const QString id = store.add(title, args.value("detail").toString(), "agent");
        return id.isEmpty() ? textResult("Could not save the task.", true)
                            : textResult(QString("Added task %1 for the user.").arg(id));
    }
    if (name == "user_task_update") {
        QString error;
        QJsonObject changes;
        for (const auto &key : {"title", "detail", "done"})
            if (args.contains(key))
                changes.insert(key, args.value(key));
        return store.update(args.value("id").toString(), changes, "agent", &error) ? textResult("Updated.")
                                                                                 : textResult(error, true);
    }
    if (name == "user_task_remove")
        return store.remove(args.value("id").toString()) ? textResult("Removed.") : textResult("No such task.", true);
    if (name == "user_task_list") {
        QStringList lines;
        for (const auto &v : store.tasks()) {
            const auto t = v.toObject();
            lines << QString("- [%1] %2 (id %3)%4").arg(t.value("done").toBool() ? "x" : " ", t.value("title").toString(),
                                                       t.value("id").toString(),
                                                       t.value("detail").toString().isEmpty() ? QString() : ": " + t.value("detail").toString());
        }
        return textResult(lines.isEmpty() ? "The user has no tasks for this project." : lines.join('\n'));
    }
    return textResult("Unknown tool " + name, true);
}

void reply(const QJsonValue &id, const QJsonObject &result) {
    const QByteArray line = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}})
                                .toJson(QJsonDocument::Compact);
    std::fwrite(line.constData(), 1, line.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

void replyError(const QJsonValue &id, int code, const QString &message) {
    const QByteArray line = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", id},
                                                      {"error", QJsonObject{{"code", code}, {"message", message}}}})
                                .toJson(QJsonDocument::Compact);
    std::fwrite(line.constData(), 1, line.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

int serve(const QString &project) {
    TaskStore store(project);
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto message = QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
        const QString method = message.value("method").toString();
        const QJsonValue id = message.value("id");
        if (!message.contains("id"))
            continue;  // notifications need no answer
        if (method == "initialize") {
            const QString version = message.value("params").toObject().value("protocolVersion").toString("2025-06-18");
            reply(id, {{"protocolVersion", version},
                       {"capabilities", QJsonObject{{"tools", QJsonObject{}}}},
                       {"serverInfo", QJsonObject{{"name", "agent-deck"}, {"version", "0.1.0"}}}});
        } else if (method == "tools/list") {
            reply(id, {{"tools", toolList()}});
        } else if (method == "tools/call") {
            const auto params = message.value("params").toObject();
            reply(id, callTool(store, params.value("name").toString(), params.value("arguments").toObject()));
        } else if (method == "ping") {
            reply(id, {});
        } else {
            replyError(id, -32601, "Method not found: " + method);
        }
    }
    return 0;
}

// UserPromptSubmit hook: stdin carries the hook input with the session's cwd.
int hook() {
    std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    const auto event = QJsonDocument::fromJson(QByteArray::fromStdString(input)).object();
    const QString cwd = event.value("cwd").toString(QDir::currentPath());
    TaskStore store(cwd);
    const QString notes = store.takeNotes();
    if (notes.isEmpty())
        return 0;
    const QByteArray out = QJsonDocument(QJsonObject{{"hookSpecificOutput", QJsonObject{
        {"hookEventName", "UserPromptSubmit"}, {"additionalContext", notes}}}}).toJson(QJsonDocument::Compact);
    std::fwrite(out.constData(), 1, out.size(), stdout);
    return 0;
}

} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    if (args.value(0) == "hook")
        return hook();
    if (args.value(0) == "--help" || args.value(0) == "-h") {
        QTextStream(stdout) << "Usage: agent-deck-mcp [--project DIR]   MCP server on stdio\n"
                               "       agent-deck-mcp hook               UserPromptSubmit hook\n";
        return 0;
    }
    const int at = args.indexOf("--project");
    return serve(at >= 0 ? args.value(at + 1) : QDir::currentPath());
}
