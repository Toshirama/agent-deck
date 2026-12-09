# Architecture

agent-deck is a single C++/Qt Quick binary plus a small MCP server. It is built the way Omarchy's own apps are
(qmake6, one binary with the QML compiled in, live Omarchy theme, Arch package). The source tree stays flat, as in
those apps.

```
agent-deck (Qt Quick)
 ├─ SessionManager   open sessions, CLI info (version, models, auth), new / resume / fork / worktree
 │   └─ ClaudeSession  one `claude` process per open chat, stream-json in and out
 ├─ SessionIndex     ~/.claude/projects/*/*.jsonl → the Chats list, kept live by a file watcher
 ├─ ChatModel        chat rows (user, assistant, tool, permission, question, notice, error, choice, thinking)
 ├─ AgentGraph       main agent + sub-agents, lanes, tokens, shell tasks per agent
 ├─ ChangedFiles     files touched by Edit/Write, baselines, diffs, undo
 ├─ TaskStore/Model  "Tasks for you" and notes follow the chat's binding (ProjectBinding, bindings.json):
 │                    <repo>/.agent-deck/ (git-excluded locally), a central file outside a repo, or a per-chat
 │                    scratch store while unbound; the store is shared with agent-deck-mcp
 ├─ NoteModel        "Next steps", one Markdown file per session
 ├─ SettingsStore    Claude Code settings.json in user / project / local scope
 ├─ inputhelpers     prompt history (~/.claude/history.jsonl), @-file index, spinner words
 ├─ Dictation        Omarchy dictation: toggle, state from Voxtype's state file, list guard
 ├─ Theme, Translator  Omarchy theme, font, rounding; i18n catalogs in src/i18n/
 └─ QML              src/Main.qml, src/panels/*, src/kit/* (shared controls)
agent-deck-mcp (src/mcp/)  MCP over stdio: user_task_add / update / list / remove, project_attach;
                           finds its chat through the AGENT_DECK_CHAT env var, re-read on every call;
                           `agent-deck-mcp hook` is the UserPromptSubmit hook for terminal sessions
pkgbuild/                  local PKGBUILD (builds the working tree; bin/install), desktop entry, icon
packaging/aur/             the AUR PKGBUILD (builds a release tag; runs the tests in check())
.github/workflows/ci.yml   release build + tests in an Arch container on every push and PR
bin/                       build, test, install
```

## How a session runs

`ClaudeSession::arguments()` starts:

```
claude -p --input-format stream-json --output-format stream-json --verbose
       --include-partial-messages --permission-prompt-tool stdio --replay-user-messages
       --prompt-suggestions
       (--session-id <id> | --resume <id> [--fork-session] [--resume-session-at <uuid>])
       [--model …] [--permission-mode …] [--settings <picker choices>]
       --mcp-config <agent-deck-mcp> --allowedTools mcp__agent-deck__user_task_* --append-system-prompt …
```

The process runs in the project folder. Messages go in as stream-json user records. Everything the CLI prints is fed
through `ClaudeSession::handleRecord`. Control requests (`initialize`, `interrupt`, `set_model`,
`set_permission_mode`, `apply_flag_settings`, `rewind_files`, `stop_task`, `mcp_status` …) change a live session
without restarting it. Opening an older chat replays its JSONL transcript through the same code (`live = false`).

## Claude Code protocol notes

These are things the code relies on that aren't documented as stable API. They were checked against Claude Code
2.1.3xx. All parsing lives in ClaudeSession, AgentGraph, ChangedFiles and SessionIndex. Unknown records are skipped,
not fatal.

- **Permissions:** `--permission-prompts host` alone denied every tool. The app uses `--permission-prompt-tool stdio`
  plus an `initialize` control request, as the SDK does. `can_use_tool` requests arrive on stdout and are answered
  with a `control_response`. "Always" sends the CLI's own `permission_suggestions` back as `updatedPermissions`.
- **Prompt suggestions:** with `--prompt-suggestions`, a `{"type":"prompt_suggestion","suggestion":…}` record may
  follow a turn. The CLI skips some turns, for example short conversations or a cold cache.
- **Background tasks:** `system/task_started`, `task_progress`, `task_updated`, `task_notification` and
  `background_tasks_changed`.
  - A background sub-agent is itself a task (`task_type: local_agent`). Its notification's `summary` is the
    sub-agent's whole report (`summary_is_report: true`), so the chat only says "Sub-agent finished: …".
  - Sub-agents' ordinary (foreground) commands also send `task_started`, with `is_backgrounded: false`. They are not
    shown as tasks unless a later `background_tasks_changed` lists them.
  - Sub-agent tasks carry `owned_by_subagent`, `parent_task_id`, and the `tool_use_id` of the Bash call. AgentGraph
    maps that id to the agent that made the call.
- **Sub-agents:** live records carry `parent_tool_use_id` (the Agent call). Transcripts only flag `isSidechain`, and
  the sub-agent's own records live in `<session>/subagents/agent-*.jsonl` with a `*.meta.json` beside it.
- **Diff baseline:** the `originalFile` from the first Edit/Write result (main agent or sub-agent), then Claude's
  file-history backups, then `git HEAD`. Sub-agents don't write file-history snapshots, and commits would hide changes.
- **Session id changes:** the `init` record may report a new id (after `/clear` or a fork). The session adopts it,
  resumes with it next time, and its notes follow.

## UI rules worth knowing

- The QML is compiled into the binary, so you have to rebuild after every QML edit.
- **Saved layout:** changing the number of panes in a SplitView needs a new saved-state key, or `restoreState`
  segfaults.
- **Plain text:** agent-produced text belongs in `Text.PlainText` unless it is meant to be Markdown. See ROADMAP R1.
- **Spinner words:** the playful words are the CLI's own list, in `src/spinner-verbs.json`. `spinnerVerbs` from
  `~/.claude/settings.json` is applied on top.

## Development hooks

For offscreen checks, the app reads these environment variables, **in dev builds only**. `bin/build` and `bin/test`
turn them on (`CONFIG+=devhooks`). The package builds with `AGENT_DECK_RELEASE=1`, which compiles them out, so a
installed agent-deck ignores them. `bin/build` cleans its objects when the mode changes.

| Variable | Effect |
|---|---|
| `AGENT_DECK_NEW=<dir>` | Start a new session in that folder |
| `AGENT_DECK_OPEN=<id>` / `AGENT_DECK_SELECT` | Open a saved chat |
| `AGENT_DECK_FEED=<file.jsonl>` | Feed records to the open session as if the CLI sent them (no usage spent) |
| `AGENT_DECK_SHOW=new\|help\|project` | Open that sheet at start |
| `AGENT_DECK_SEND`, `AGENT_DECK_SEND2` | Send a prompt, then a second one after the first turn |
| `AGENT_DECK_AUTOANSWER=allow\|deny` | Answer permission cards after a second |
| `AGENT_DECK_INTERRUPT_AFTER=<ms>` | Press Stop after a delay |
| `AGENT_DECK_KEYS="focus;text:…;key:Ctrl+6;wait:300;print"` | Drive the window with key presses |
| `AGENT_DECK_SCREENSHOT=<png>` (`_DELAY=<ms>`, `%1` for frames) | Save a screenshot, then quit |
| `AGENT_DECK_NOTE`, `AGENT_DECK_PASTE`, `AGENT_DECK_DONE_ALL`, `AGENT_DECK_MODE`, `AGENT_DECK_TRACE`, `AGENT_DECK_HISTORY`, `AGENT_DECK_NOTIFY_ALWAYS`, `AGENT_DECK_PRESS_BACKTAB` | Smaller helpers; see `src/main.cpp` |

Example: check a UI change without spending usage.

```sh
QT_QPA_PLATFORM=offscreen AGENT_DECK_NEW=/tmp/demo AGENT_DECK_FEED=feed.jsonl \
  AGENT_DECK_KEYS="wait:1000;focus;key:Ctrl+6;key:Return;wait:300" \
  AGENT_DECK_SCREENSHOT=out.png AGENT_DECK_SCREENSHOT_DELAY=3000 build/agent-deck
```

The README screenshot was made this way, with `HOME` pointed at a throwaway folder holding a few made-up chats.

## Testing

`bin/test` builds `tests/agent-deck_tests.pro`, which compiles `src/*.cpp` straight in, and runs it offscreen.
- Tests pass temporary folders to anything that reads the disk.
- Protocol tests feed recorded CLI records (see `subAgentTasksStayShort`, `promptSuggestionShowsUntilNextTurn`).
- When a new CLI behaviour turns up, record a few real lines and add them as a test before changing the parser.
