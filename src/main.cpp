// agent-deck — a workspace window for Claude Code: chats, tasks for the user,
// the live chat, the agent graph, and the files the agents changed.

#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QFont>
#include <QClipboard>
#include <QIcon>
#include <QImage>
#include <QKeyEvent>
#include <QKeySequence>
#include <functional>
#include <memory>
#include <qpa/qwindowsysteminterface.h>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQml>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QTextStream>

#include "agentgraph.h"
#include "changedfiles.h"
#include "claudesession.h"
#include "sessionindex.h"
#include "sessionmanager.h"
#include "inputhelpers.h"
#include "dictation.h"
#include "modekeys.h"
#include "settingsstore.h"
#include "notemodel.h"
#include "projectbinding.h"
#include "taskmodel.h"
#include "taskstore.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("agent-deck");
    app.setOrganizationName("agent-deck");
    app.setDesktopFileName("agent-deck");
    app.setWindowIcon(QIcon::fromTheme("agent-deck"));

    const QStringList args = app.arguments().mid(1);
    if (args.contains("--help") || args.contains("-h")) {
        QTextStream(stdout) << "Usage: agent-deck [open]\n";
        return 0;
    }

    Translator translator;
    app.installTranslator(&translator);
    // The Basic style draws almost nothing itself, so every control can be
    // painted with the Omarchy shell's own tokens (see qml kit/).
    QQuickStyle::setStyle("Basic");

    // Declared before the engine so QML never outlives the objects it uses.
    Theme theme;
    SessionIndex sessions;
    SessionManager deck(&sessions);
    ProjectBinding binding;
    TaskModel tasks(&deck, &binding);
    NoteModel notes(&deck, &binding);
    PromptHistory history;
    SettingsStore settingsStore;
    FileIndex files;
    // Each chat tells the binding which session it is (its token reaches the
    // agent's MCP server as AGENT_DECK_CHAT); a new id (fork, /clear) keeps
    // the project, and a closed chat is forgotten.
    QObject::connect(&deck, &SessionManager::sessionOpened, &binding, [&binding](ClaudeSession *s) {
        const QString token = s->chatToken();
        binding.setChat(token, s->sessionId());
        QObject::connect(s, &ClaudeSession::sessionIdChanged, &binding, [&binding, s, token](const QString &old) {
            binding.copy(old, s->sessionId());
            binding.setChat(token, s->sessionId());
        });
        QObject::connect(s, &QObject::destroyed, &binding, [&binding, token] { binding.forgetChat(token); });
    });
    // Every prompt sent here joins the terminal's shared history.
    QObject::connect(&deck, &SessionManager::sessionOpened, &history, [&history](ClaudeSession *s) {
        QObject::connect(s, &ClaudeSession::prompted, &history,
                         [&history, s](const QString &text) { history.add(text, s->projectPath(), s->sessionId()); });
    });

    // Every session gets the task server and is told what it is for; its
    // tools need no permission prompt. Check-offs ride along with the next
    // message.
    QString mcp = QCoreApplication::applicationDirPath() + "/agent-deck-mcp";
    if (!QFileInfo(mcp).isExecutable())
        mcp = QStandardPaths::findExecutable("agent-deck-mcp");
    if (!mcp.isEmpty()) {
        const QJsonObject config{{"mcpServers", QJsonObject{{"agent-deck", QJsonObject{
            {"type", "stdio"}, {"command", mcp}, {"args", QJsonArray()}}}}}};
        deck.setExtraArgs({"--mcp-config", QString::fromUtf8(QJsonDocument(config).toJson(QJsonDocument::Compact)),
                           "--allowedTools", "mcp__agent-deck__user_task_add,mcp__agent-deck__user_task_list,"
                           "mcp__agent-deck__user_task_update,mcp__agent-deck__user_task_remove",
                           "--append-system-prompt",
                           "You are running inside agent-deck, which shows the user a task list. Whenever the user "
                           "has to do something themselves (a manual step, a decision, a login, hardware, a review), "
                           "add it with the user_task_add tool in addition to mentioning it, and check user_task_list "
                           "when the user says they finished something. "
                           "When the conversation is clearly about one specific project or repository, call "
                           "project_attach once with its root folder (the user confirms). Until then, tasks go "
                           "to this chat's own list."});
    }
    deck.setContextProvider([&binding](const QString &sessionId) {
        const QString path = binding.storePathFor(sessionId);
        return path.isEmpty() ? QString() : TaskStore::atPath(path).takeNotes();
    });
    AgentGraph agents(&deck);
    ChangedFiles changes(&deck);
    // Restored files show at once in Changed files.
    QObject::connect(&deck, &SessionManager::sessionOpened, &changes, [&changes](ClaudeSession *s) {
        QObject::connect(s, &ClaudeSession::filesRewound, &changes, &ChangedFiles::refresh);
    });
    QObject::connect(&agents, &AgentGraph::subagentRecord, &changes,
                     [&changes](ClaudeSession *s, const QJsonObject &r, const QString &agent) { changes.handle(s, r, agent); });
    qmlRegisterUncreatableType<ClaudeSession>("AgentDeck", 1, 0, "ClaudeSession", "owned by the deck");
    qmlRegisterUncreatableType<ChatModel>("AgentDeck", 1, 0, "ChatModel", "owned by a session");
    // Text items outside controls use the application font, so it follows
    // the system monospace family and the theme's base size too.
    auto applyFont = [&app, &theme] {
        QFont font(theme.fontFamily());
        font.setPixelSize(theme.body());
        app.setFont(font);
    };
    applyFont();
    QObject::connect(&theme, &Theme::changed, &app, applyFont);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("sessions", &sessions);
    engine.rootContext()->setContextProperty("deck", &deck);
    engine.rootContext()->setContextProperty("agents", &agents);
    engine.rootContext()->setContextProperty("changes", &changes);
    engine.rootContext()->setContextProperty("binding", &binding);
    engine.rootContext()->setContextProperty("tasks", &tasks);
    engine.rootContext()->setContextProperty("notes", &notes);
    LinkGuard links;
    Dictation dictation;
    dictation.refreshAvailability();
    engine.rootContext()->setContextProperty("dictation", &dictation);
    engine.rootContext()->setContextProperty("links", &links);
    engine.rootContext()->setContextProperty("promptHistory", &history);
    engine.rootContext()->setContextProperty("settingsStore", &settingsStore);
    engine.rootContext()->setContextProperty("fileIndex", &files);
    engine.rootContext()->setContextProperty("devShow", devEnv("AGENT_DECK_SHOW"));
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("spinnerVerbs", spinnerVerbs());
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    ModeKeys modeKeys(&deck);
    modeKeys.setWindow(engine.rootObjects().first());
    app.installEventFilter(&modeKeys);
    dictation.setWindow(qobject_cast<QWindow *>(engine.rootObjects().first()));
    app.installEventFilter(&dictation);

    // Development aids for checking the engine offscreen:
    // AGENT_DECK_OPEN=<session id> opens a saved chat, AGENT_DECK_NEW=<folder>
    // starts one (AGENT_DECK_MODEL picks the model), AGENT_DECK_SEND=<text>
    // sends a first message.
    if (const QString open = devEnv("AGENT_DECK_OPEN"); !open.isEmpty()) {
        QObject::connect(&sessions, &SessionIndex::countChanged, &deck, [&sessions, &deck, open] {
            for (int i = 0; i < sessions.rowCount(); ++i)
                if (sessions.get(i).value("sessionId") == open && deck.currentId() != open)
                    deck.open(sessions.get(i));
        });
    }
    // AGENT_DECK_SELECT=<text> selects the first changed file whose path contains it.
    if (const QString pick = devEnv("AGENT_DECK_SELECT"); !pick.isEmpty())
        QObject::connect(&changes, &ChangedFiles::countChanged, &changes, [&changes, pick] {
            for (int i = 0; i < changes.rowCount(); ++i)
                if (const QString p = changes.data(changes.index(i), ChangedFiles::PathRole).toString(); p.contains(pick)) {
                    changes.select(p);
                    break;
                }
        });
    if (const QString folder = devEnv("AGENT_DECK_NEW"); !folder.isEmpty())
        deck.newSession(folder, devEnv("AGENT_DECK_MODEL"), devEnv("AGENT_DECK_MODE", "default"));
    // AGENT_DECK_PASTE=<image file> puts the image on the clipboard and
    // presses Ctrl+V in the message box, as a user would, before sending.
    if (const QString paste = devEnv("AGENT_DECK_PASTE"); !paste.isEmpty() && deck.current()) {
        QGuiApplication::clipboard()->setImage(QImage(paste));
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QMetaObject::invokeMethod(window->findChild<QObject *>("chatView"), "focusInput");
        QCoreApplication::processEvents();
        QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
            window, QEvent::KeyPress, Qt::Key_V, Qt::ControlModifier, "\x16");
        QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
            window, QEvent::KeyRelease, Qt::Key_V, Qt::ControlModifier, "\x16");
        QTextStream(stdout) << "attachments after Ctrl+V: " << deck.current()->attachments().size() << "\n";
    }
    // AGENT_DECK_FEED=<file> feeds its JSON lines to the open session as if
    // the CLI sent them: UI checks without spending any usage.
    if (const QString feed = devEnv("AGENT_DECK_FEED"); !feed.isEmpty() && deck.current()) {
        QFile file(feed);
        if (file.open(QIODevice::ReadOnly))
            while (!file.atEnd()) {
                const auto doc = QJsonDocument::fromJson(file.readLine());
                if (doc.isObject())
                    deck.current()->handleRecord(doc.object(), true);
            }
    }
    if (const QString text = devEnv("AGENT_DECK_SEND"); !text.isEmpty() && deck.current()) {
        auto *session = deck.current();
        // AGENT_DECK_AUTOANSWER=allow|deny answers permission cards after a
        // second; AGENT_DECK_SEND2 is sent once the first turn has finished.
        if (const QString answer = devEnv("AGENT_DECK_AUTOANSWER"); !answer.isEmpty())
            QObject::connect(session->chat(), &ChatModel::rowsInserted, session, [session, answer](const QModelIndex &, int row) {
                if (session->chat()->at(row).kind == ChatModel::Permission)
                    QTimer::singleShot(1000, session, [session, row, answer] { session->respond(row, answer); });
            });
        // AGENT_DECK_DONE_ALL=1 ticks every open task off after the first turn,
        // like the user would, before AGENT_DECK_SEND2 goes out.
        if (devEnvSet("AGENT_DECK_DONE_ALL"))
            QObject::connect(session, &ClaudeSession::turnFinished, &tasks, [&tasks, done = false]() mutable {
                if (done) return;
                done = true;
                for (int i = 0; i < tasks.rowCount(); ++i)
                    tasks.setDone(tasks.data(tasks.index(i), TaskModel::IdRole).toString(), true);
            });
        if (const QString second = devEnv("AGENT_DECK_SEND2"); !second.isEmpty())
            QObject::connect(session, &ClaudeSession::turnFinished, session, [session, second, sent = false]() mutable {
                if (!sent) { sent = true; session->send(second); }
            });
        session->send(text);
        // AGENT_DECK_INTERRUPT_AFTER=<ms> presses Stop, to check interrupts.
        if (const int ms = devEnvInt("AGENT_DECK_INTERRUPT_AFTER"); ms > 0)
            QTimer::singleShot(ms, session, [session] { session->interrupt(); });
    }

    // AGENT_DECK_NOTE=<text> writes a note once a session is open.
    if (const QString note = devEnv("AGENT_DECK_NOTE"); !note.isEmpty()) {
        auto write = [&notes, note] {
            if (!notes.sessionId().isEmpty() && notes.text().isEmpty()) notes.setText(note);
        };
        QObject::connect(&notes, &NoteModel::projectChanged, &notes, write);
        write();
    }

    // AGENT_DECK_KEYS="focus;text:@REA;key:Down;key:Tab;wait:300;key:Ctrl+R"
    // drives the window through the platform input path, step by step,
    // starting a second after launch. Steps: focus (message box), text:…,
    // key:<QKeySequence>, wait:<ms>, print (current input text to stdout).
    if (const QString script = devEnv("AGENT_DECK_KEYS"); !script.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto steps = std::make_shared<QStringList>(script.split(';'));
        auto run = std::make_shared<std::function<void()>>();
        *run = [window, steps, run] {
            while (!steps->isEmpty()) {
                const QString step = steps->takeFirst();
                if (step.startsWith("wait:")) {
                    QTimer::singleShot(step.mid(5).toInt(), window, *run);
                    return;
                }
                if (step == "focus") {
                    QMetaObject::invokeMethod(window->findChild<QObject *>("chatView"), "focusInput");
                } else if (step == "title") {
                    auto *deckObject = qvariant_cast<QObject *>(qmlContext(window)->contextProperty("deck"));
                    auto *current = deckObject ? qvariant_cast<QObject *>(deckObject->property("current")) : nullptr;
                    QTextStream(stdout) << "open chat: " << (current ? current->property("title").toString() : "-") << "\n";
                } else if (step == "print") {
                    QObject *view = window->findChild<QObject *>("chatView");
                    QVariant text;
                    QMetaObject::invokeMethod(view, "inputText", Q_RETURN_ARG(QVariant, text));
                    QTextStream(stdout) << "input: " << text.toString() << "\n";
                } else if (step.startsWith("text:")) {
                    for (const QChar c : step.mid(5)) {
                        QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
                            window, QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
                        QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
                            window, QEvent::KeyRelease, 0, Qt::NoModifier, QString(c));
                    }
                } else if (step.startsWith("key:")) {
                    const QKeyCombination combo = QKeySequence(step.mid(4))[0];
                    QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
                        window, QEvent::KeyPress, combo.key(), combo.keyboardModifiers());
                    QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
                        window, QEvent::KeyRelease, combo.key(), combo.keyboardModifiers());
                }
                QCoreApplication::processEvents();
            }
        };
        QTimer::singleShot(1000, window, *run);
    }

    // AGENT_DECK_PRESS_BACKTAB=<n> focuses the message box and presses
    // Shift+Tab n times, then prints the mode, to check the key handling.
    if (const int presses = devEnvInt("AGENT_DECK_PRESS_BACKTAB"); presses > 0) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QTimer::singleShot(800, &app, [window, presses, &deck] {
            QMetaObject::invokeMethod(window->findChild<QObject *>("chatView"), "focusInput");
            // Through the platform input path, as a real keyboard delivers it
            // (shortcut map included), not straight to the window.
            const bool asTab = devEnvSet("AGENT_DECK_PRESS_AS_TAB");
            const int key = asTab ? Qt::Key_Tab : Qt::Key_Backtab;
            for (int i = 0; i < presses; ++i) {
                QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
                    window, QEvent::KeyPress, key, Qt::ShiftModifier, asTab ? "\t" : "");
                QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
                    window, QEvent::KeyRelease, key, Qt::ShiftModifier, asTab ? "\t" : "");
            }
            QTextStream(stdout) << "mode after " << presses << ": "
                                << (deck.current() ? deck.current()->permissionMode() : QString("-")) << "\n";
            QCoreApplication::quit();
        });
    }

    // Development aid: AGENT_DECK_SCREENSHOT=out.png grabs the window after it
    // settles and quits, so the layout can be checked offscreen.
    const QString shot = devEnv("AGENT_DECK_SCREENSHOT");
    if (!shot.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const int delay = devEnvInt("AGENT_DECK_SCREENSHOT_DELAY") ?: 1500;
        // A path with %1 takes a frame every 300 ms until the delay is over.
        if (shot.contains("%1")) {
            auto *frames = new QTimer(&app);
            QObject::connect(frames, &QTimer::timeout, &app, [window, shot, n = 0]() mutable {
                window->grabWindow().save(shot.arg(n++, 3, 10, QChar('0')));
            });
            frames->start(devEnvInt("AGENT_DECK_SCREENSHOT_EVERY") ?: 300);
        }
        QTimer::singleShot(delay, &app, [window, shot] {
            if (!shot.contains("%1"))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
