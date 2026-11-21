# agent-deck: a native Claude Code workspace window

> The original design plan (2026-11), kept as a record. The current design is in [../ARCHITECTURE.md](../ARCHITECTURE.md); what comes next is in [../ROADMAP.md](../ROADMAP.md).

## Context
The user wants one window that replaces the foot/Claude terminal and shows everything that happens in a session: saved chats, the live chat, tasks for the user, the agent/sub-agent graph with animated interactions, and the changed files with diffs. It should work for any project, not only one repo. Decisions made with the user:
- **Full replacement:** the app runs Claude itself and has its own input box.
- **Stack:** C++ / Qt Quick, built like Omarchy's apps (follow the `omarchy-app` skill: qmake6, a single binary, live Omarchy theme, PKGBUILD, launcher entry).
- **Tasks link:** an MCP server provides the task tools, plus a hook for terminal sessions.

## Feedback on the sketch (built into the plan)
- **Chats:** group sessions by project (the `cwd` that Claude stores per session) and show the AI title, last activity and a "running" dot. When collapsed, the panel shrinks to a narrow rail with the toggle button still visible, not to nothing. Add a **New session** button with a folder picker; that is what makes the app usable across projects.
- **Tasks / chat split:** make the divider draggable. When there are no open tasks, the tasks area shrinks to a one-line header so the chat gets the space. Show a badge count of open tasks.
- **Chat:** needs an input box, a Stop/interrupt button and inline **permission prompts** (allow / deny / always). The chat has to work without the terminal, so these are essential. Tool calls appear as collapsed one-liners that expand on click.
- **Agent graph:** lay it out as a top-down tree (main agent at the top, sub-agents below) with orthogonal, rounded-corner connectors as sketched. Each node shows type, model and current task, and its state (running / waiting / done) is shown with colour. Finished sub-agents fade out but stay visible until the session ends. Dots travel main→sub when a sub-agent is spawned or receives a message, and sub→main when it returns its result.
- **Changed files:** the list-collapses-up, diff-below behaviour is good. Add a Back action and per-file +/− counts.
- Every divider is resizable, and the layout is remembered.

## Architecture
```
agent-deck (Qt Quick app)
 ├─ SessionIndex     scans ~/.claude/projects/*/*.jsonl (+ subagents/*.meta.json); a file watcher keeps it live
 ├─ ClaudeEngine     one QProcess per open session:
 │                   claude -p --input-format stream-json --output-format stream-json --verbose
 │                          --include-partial-messages --permission-prompts host
 │                          --mcp-config <agent-deck-mcp.json> [--resume <id>]   (cwd = project dir)
 │                   → parses the event stream; sub-agent events carry parent_tool_use_id
 ├─ models: ChatModel, AgentGraphModel, ChangedFilesModel, TaskModel  (QAbstractListModel → QML)
 ├─ DiffProvider     `git diff` in the cwd; outside git, the ~/.claude/file-history backups
 └─ QML: ChatsPanel, TasksPanel, ChatView, AgentGraph (Shape + PathAnimation), FilesPanel/DiffView
agent-deck-mcp (small Qt console binary in the same repo, MCP over stdio)
   tools: user_task_add / user_task_update / user_task_list
   storage: ~/.local/share/agent-deck/tasks/<project-hash>.json (the app watches it)
hooks/user-task-sync (UserPromptSubmit) – only for sessions still run in a plain terminal
```
- **Uses the existing CLI and login.** No API key and no SDK runtime are needed; `claude` stays the engine, so subscription auth, CLAUDE.md, skills and memory all keep working.
- **Task check-offs inside the app:** the app adds a short "Task updates: X done, Y reopened" note to your next message, so no hook is needed there.
- **Fragile formats are isolated:** the JSONL and stream-json formats aren't stable APIs, so all parsing lives in `src/claude/` behind one parser. It logs and skips unknown event types instead of crashing, and the CLI version is shown in the status bar.
- **Fallback for permissions:** if host-mode permission control turns out to be unreliable, switch to `--permission-prompt-tool` served by agent-deck-mcp.

## Phases
0. **Scaffold:** Qt Quick skeleton per the `omarchy-app` skill, with the four-pane layout using placeholder panels and resizable dividers, live Omarchy theme, README, and this plan as `docs/PLAN.md`.
1. **Chats panel:** SessionIndex grouped by project, titles and timestamps, collapsible rail, live updates.
2. **Engine + chat:** start or resume a session, show streaming text, collapsed tool calls, input box, Stop, permission prompts, and a New session folder picker. Closing a session ends its process cleanly.
3. **Agent graph:** build nodes and edges from Agent tool calls, `parent_tool_use_id` and the subagent meta (model). Draw the tree with rounded orthogonal connectors and animate dots for spawn, message and result events. The graph also replays from the JSONL when you open an older session.
4. **Changed files + diff:** collect the files from Edit/Write tool calls, show the list → selected-file diff view with syntax colouring and +/− counts.
5. **User tasks:** agent-deck-mcp, the task panel with checkboxes, the feedback note added to your next message, and the optional user-scope MCP registration plus the hook for terminal sessions.
6. **Packaging and polish:** PKGBUILD and launcher entry, remembered layout, status bar (model, permission mode, context use, CLI version), and an optional Hyprland window rule.

## Critical files (new repo)
`agent-deck.pro`, `src/main.cpp`, `src/claude/{ClaudeEngine,StreamParser,SessionIndex}.cpp`, `src/models/*.cpp`, `src/mcp/main.cpp`, `qml/Main.qml`, `qml/panels/*.qml`, `qml/graph/AgentGraph.qml`, `packaging/PKGBUILD`, `hooks/user-task-sync`.
Reuse: the `omarchy-app` skill templates (Omacut's theme loader and qmake/PKGBUILD layout).

## Verification
- After each phase: `qmake6 && make`, launch the app, and check the phase's feature against a real project .
- Phase 2: send a prompt, see it stream, trigger a Bash permission prompt and allow or deny it, interrupt a long run, then resume the same session from the Chats panel and in the terminal (`claude --resume`), so both stay compatible.
- Phase 3: ask the agent to start 2 parallel sub-agents and confirm the nodes show the right model and task, and that dots move in the right direction on spawn and on return.
- Phase 4: edit files in a git and a non-git folder and check the diffs.
- Phase 5: have the agent add tasks, check one off, and confirm the next turn's agent sees it was done.

## Changes made while building

- **Permissions:** `--permission-prompts host` alone denied tools. The app uses `--permission-prompt-tool stdio`
  plus an `initialize` control request, which is how the SDK does it. `can_use_tool` requests arrive on stdout
  and are answered with `control_response`.
- **Agent graph:** first an indented, top-down tree instead of a wide horizontal one. That grew too long in a
  swarm and said nothing about what each agent does, so it became **role lanes**: the main agent across the top,
  sub-agents in explore / plan / build / other lanes, active before finished and busiest first (by tokens;
  reorders are throttled to every 2 s so cards don't jump), finished ones folded to chips. No hover pop-up or
  details strip; the cards already show everything.
- **Shell tasks:** the separate Shell tasks pane is gone. Every tool call is mapped to the agent that made it,
  so each background task shows inside the card of the agent that started it, with stop and output. Pane
  shortcuts are now Ctrl+1…6.
- **Diff baseline:** the `originalFile` from the first Edit/Write result (main agent or sub-agent), then Claude's
  file-history backups, then `git HEAD`. Sub-agents don't write file-history snapshots, and commits would hide changes.
- **Source layout:** `src/` stays flat as Omarchy apps do; the MCP server lives in `src/mcp/`.
