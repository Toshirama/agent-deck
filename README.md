# agent-deck

A desktop workspace for [Claude Code](https://claude.com/claude-code) on [Omarchy](https://omarchy.org): your chats,
the live conversation, what every sub-agent is doing, the files they changed, and the things they need *you* to do, in
one keyboard-driven window.

![agent-deck with two sub-agents at work](docs/screenshot.png)

agent-deck doesn't replace Claude Code, it drives it. It runs the `claude` CLI you already have, in its stream-json
mode, so your login, `CLAUDE.md`, skills, hooks, MCP servers and memory all keep working. Every session stays
resumable in the terminal (`claude --resume`) and the other way round.

## Install

**From the AUR** *(coming soon)*:

```sh
yay -S agent-deck-qt
```

The package is called `agent-deck-qt` because the AUR's `agent-deck` is an unrelated project. It still installs the
`agent-deck` command and a launcher entry.

**From source:**

```sh
bin/build && build/agent-deck   # build and run from the tree
bin/test                        # unit tests, offscreen
bin/install                     # build the package and install it with pacman
```

**Requirements:** Omarchy (or another Hyprland desktop), Qt 6 (`qt6-base`, `qt6-declarative`, `qt6-wayland`), `git`,
and Claude Code installed and logged in (`claude auth login`). No API key is needed; agent-deck uses the CLI's own
login. Only `foot` (for the terminal actions) and `notify-send` are optional.

## The window

| Pane | What it shows |
|---|---|
| **Chats** | Every saved Claude Code session, grouped by project, newest first, searchable. New session (with folder picker, model, and optionally a fresh git worktree), fork, move to trash. Collapses to a rail. |
| **Tasks for you** | Things an agent needs you to do (approve a design, set a secret, test on a device). Tick them off and the agent hears about it on its next turn. |
| **Next steps** | Your own notes for the open chat, saved as you type. *Add to message* copies them into the chat box. |
| **Chat** | Streaming replies, collapsible tool calls, permission / plan / question cards, Stop, and the permission mode (Shift+Tab: ask → accept edits → plan → auto). |
| **Agents** | The main agent on top, sub-agents in lanes by kind of work (explore, plan, build, other). Busiest first, with model, current action, tokens and an effort bar; finished ones fold to chips. Each card lists the background shell commands its agent started, with elapsed time, output and a stop button. |
| **Changed files** | Every file the agents touched, with +/− counts. Select one for its diff, open it in your editor, or undo changes. |
| **Status bar** | Project, git branch or worktree, context size, 5-hour and weekly usage, running tasks, Claude Code version. |

### In the chat

- **Prompt suggestions:** after a turn, Claude's guess at your next prompt shows greyed in the empty box; Tab takes it.
- **Activity line:** alternates the spinner's playful words ("Flibbertigibbeting…") with what is really happening
  ("Using Bash…"). A `spinnerVerbs` entry in `~/.claude/settings.json` changes the words, as in the terminal.
- `@` completes project files, `!command` runs a shell command whose output goes with your next message, Ctrl+V pastes
  text or attaches an image, and drag & drop attaches images or inserts other files as `@path`.
- **Dictation:** with Omarchy's dictation set up (Setup › Defaults › Dictation, e.g. Voxtype), the microphone button
  next to Send, or Alt+Space anywhere, puts what you say into the message box. It also works in every other text
  field: notes, a new task, search. While dictation runs, text that would land in a list (where letters are shortcuts)
  goes to the message box instead.
- **Rewind** (Esc Esc): roll back the conversation, the files, or both to before one of your messages, or fork from there.
- Notes in the chat mark scheduled runs, finished background commands and finished sub-agents.
- A warning shows when a chat is still active somewhere else (e.g. a terminal), so two processes don't write to it.
- **Notification bell** (Ctrl+Shift+B): a desktop notification when that chat finishes or waits for you.
- Terminal-only commands such as `/login`, `/logout` and `/doctor` open in a terminal window.

### Sheets

Ctrl+K opens the command palette: every action, slash command and skill. Several of them open a sheet:

| Sheet | Does | Writes |
|---|---|---|
| Model (Ctrl+M) | Model, effort, fast mode for the open chat | nothing (live) |
| Output style | Pick an output style | nothing (live) |
| Permission rules | Allow / ask / deny rules per scope | `~/.claude/settings.json`, `<project>/.claude/settings.json` or `settings.local.json` |
| Settings | A few common Claude Code settings | `~/.claude/settings.json` |
| MCP servers | Status, turn on/off, reconnect | nothing (live) |
| Agents & hooks | Installed agents and hooks | nothing |
| Prompt history (Ctrl+R) | Search everything you ever sent | nothing |
| Rewind / Undo | See above | your project files (on undo) |

## Tasks for you

Agents add tasks through a small MCP server, `agent-deck-mcp`, which every session started in agent-deck gets
automatically. Its tools are `user_task_add`, `user_task_update`, `user_task_list` and `user_task_remove`. When you tick
a task off, the agent is told on its next turn.

Tasks and notes belong to a project. A new chat starts empty, with its own list. When the conversation is clearly about
one repository, the agent calls `project_attach` with its root folder and you confirm in a card ("Load tasks & notes
for ...?"). From then on the chat uses that project's tasks and notes, kept in `<repo>/.agent-deck/` (added to the
repo's local `.git/info/exclude`, so nothing is committed). Outside a git repo they live in
`~/.local/share/agent-deck/`. The chip next to the "Tasks for you" and "Next steps" titles shows the project; click it
to switch by hand, choose a folder, or detach the chat. Sessions started in agent-deck get `AGENT_DECK_CHAT` in their
environment, which is how the MCP server knows which chat is calling.

To get the same in sessions you run in a plain terminal, register the server and the prompt hook once:

```sh
claude mcp add --scope user agent-deck -- agent-deck-mcp
```

Terminal sessions have no chat token, so they keep working by their folder, as before.

and add to `~/.claude/settings.json`:

```json
"hooks": { "UserPromptSubmit": [ { "hooks": [ { "type": "command", "command": "agent-deck-mcp hook" } ] } ] }
```

## Shortcuts

Everything works from the keyboard. Ctrl+I (or F1, or the book button in the status bar) shows this list in the app;
Ctrl+K searches all of it.

| Key | Action |
|---|---|
| Ctrl+K | Command palette: actions, slash commands, skills |
| Ctrl+1 … Ctrl+6 | Focus Chats · Tasks · Notes · Chat · Agents · Changed files |
| Ctrl+L | Focus the message box |
| Ctrl+N | New session |
| Ctrl+M | Model, effort and fast mode |
| Shift+Tab | Cycle permission mode: ask → accept edits → plan → auto |
| Enter / Shift+Enter | Send / new line |
| Tab | Take the greyed prompt suggestion (empty box) |
| Alt+Space, hold Right Alt | Omarchy dictation: toggle, push-to-talk (or the microphone button) |
| ↑ / ↓, Ctrl+R | Earlier / later prompts, search them (history shared with the terminal) |
| @ | Complete a project file (↑↓ choose, Tab/Enter insert, Esc close) |
| !command | Run a shell command; its output goes with the next message |
| Ctrl+V / Shift+Insert | Paste text, or attach the clipboard's image |
| ↑ ↓ + Enter, Alt+1 … 9, Alt+Enter | Answer a waiting permission, plan, question or choice card (message box empty) |
| Esc | Stop the agent |
| Esc Esc | Rewind: conversation, files, both, or fork from a message |
| Ctrl+O | Expand / collapse all tool calls |
| PgUp / PgDn, Ctrl+End | Scroll the chat, jump to the newest message |
| Ctrl+Shift+B | Notification bell for the open chat |
| Ctrl+B | Collapse / expand the chats panel |
| Ctrl+Shift+T | Collapse / expand tasks & notes |
| Ctrl+T | New task (opens the field in Tasks for you) |
| Ctrl+I, F1 | Shortcuts and commands |
| Ctrl+Q | Quit |

**In the panes:**

- **Chats:** ↑↓ move, Enter open, / search, N new, K fork, Del trash.
- **Tasks:** Space done/undone, A add, Del remove.
- **Agents:** ↑↓ agents and their shell commands, ←→ lanes, Enter opens a finished agent or a command's output, S stops a command.
- **Changed files:** Enter diff (then ↑↓ PgUp PgDn ←→ scroll), Esc or Backspace back, O open in editor, U undo.
- **Rewind:** C conversation, F files, B both, K fork.
- **Sheets:** the hint line at the bottom lists their keys; Esc closes.

Omarchy apps usually use `?` and `Q`. agent-deck avoids single-letter global shortcuts on purpose, because the window
always has a text box you are typing into.

## Look and language

agent-deck looks like the Omarchy shell and follows it live:
- the monospace font from `omarchy font set`;
- the type scale, spacing and colours from the current theme;
- Hyprland's corner rounding;
- Nerd Font icons.

The interface language follows `~/.config/omarchy/language` (English and German so far).

## Data and privacy

agent-deck has no network access of its own and never reads your Claude credentials; the `claude` CLI does all the
talking to Anthropic. It reads Claude Code's own files (`~/.claude/projects/`, `file-history/`, `settings.json`) and
stores:

| What | Where |
|---|---|
| Tasks for you | `<repo>/.agent-deck/tasks.json`; else `~/.local/share/agent-deck/tasks/<project-hash>.json`; unattached chats `scratch/<session-id>.json` |
| Next-steps notes | `<repo>/.agent-deck/notes.md`; unattached chats `~/.local/share/agent-deck/notes/sessions/<session-id>.md` |
| Chat-to-project bindings | `~/.local/share/agent-deck/bindings.json` (shared with agent-deck-mcp) |
| Prompt history | `~/.claude/history.jsonl` (shared with the terminal, same format) |
| Layout, bell flags | `~/.config/agent-deck/agent-deck.conf` |

The Settings and Permission rules sheets write Claude Code's settings files listed above, and only when you change
something there. See [SECURITY.md](SECURITY.md) for the trust model and how to report a problem.

## More

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how it works, CLI protocol notes, development hooks, testing
- [docs/ROADMAP.md](docs/ROADMAP.md): security hardening, AUR and Omarchy, other agents (Grok, Codex, OpenCode), multi-agent work, optional features
- [SECURITY.md](SECURITY.md): trust model, known issues, reporting
- [docs/history/PLAN-v0.md](docs/history/PLAN-v0.md): the original design plan

## License

MIT. See [LICENSE](LICENSE). The theme and translator helpers and the build layout follow Omacut.
