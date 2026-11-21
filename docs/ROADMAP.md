# Roadmap

Where agent-deck goes next: a public release on the AUR, a place in Omarchy's Install menu, and support for agents
from other vendors working together on one project. Each phase is planned and approved on its own before work starts.

```
R1 security ✓ ──► R2 public + AUR ──► R3 Omarchy
        └─────► R4 provider seam ──► R5 Grok / Codex / OpenCode ──► R6 lead + workers
R7 optional features: small independent PRs, any time after R1
```

## R1: Security hardening (done)

Done in November 2026; see [SECURITY.md](../SECURITY.md#hardening). Kept here for the record. Item 3 does not keep
key order, because Qt's JSON writer always sorts keys. Item 5's "`git show` stays inside the project" was replaced by the
config overrides, which make a foreign folder harmless. Item 12 leaves the history decision to the owner.

This is the gate before the repository goes public. It comes from a read-only audit; line numbers refer to the code
as of November 2026. Every fix gets a test where possible.

1. **Plain text for everything agent-produced.** Set `textFormat: Text.PlainText` on:
   - the permission card title and Bash command (`PermissionCard.qml:62,94`);
   - question and option texts (`QuestionCard.qml:163,184,194`);
   - errors (`ChatView.qml:241`);
   - `ChoiceRow`, the file name and folder in `FilesPanel`, and the Rewind and History rows.

   Test: an offscreen render of an HTML-looking command shows it verbatim.
2. **Markdown:**
   - Strip raw HTML and remote images before rendering (`AssistantText.qml`, the plan card).
   - Links open only for `http(s)`, and for `file://` inside the project. Ask before opening (`AssistantText.qml:28`).
3. **Settings safety:**
   - If `settings.json` doesn't parse, refuse to write and say so; today it becomes `{}` and is overwritten.
   - Keep key order where possible.
   - Never write project-scope settings with an empty project path (`settingsstore.cpp`).
4. **Permission mode on resume:**
   - Resumed and forked chats start in the user's default mode, not `auto` (`sessionmanager.cpp:161,201`).
   - A `bypassPermissions` mode read from a transcript is ignored (`claudesession.cpp:822-829`).
5. **Git in agent-controlled folders:**
   - Run git with `-c core.fsmonitor= -c core.hooksPath=/dev/null` and a clean `GIT_CONFIG_*` environment
     (`claudesession.cpp:558`, `inputhelpers.cpp:76`, `changedfiles.cpp:67`).
   - `git show` stays inside the project's repository.
6. **Development hooks** (`AGENT_DECK_*`) are compiled only into dev and test builds (`CONFIG+=devhooks`). `bin/build`
   and `bin/test` turn them on; the PKGBUILD doesn't.
7. **No shell strings:**
   - Terminal actions launch argv-only from a fixed action list (`claudesession.cpp:376`, `sessionmanager.cpp:68`).
   - They use `findClaude()` instead of a bare `claude`.
8. **Environment:**
   - The CLI keeps the user's environment, as documented in SECURITY.md.
   - `git` and `notify-send` get a minimal one.
   - Notification titles are escaped for markup.
9. **Paths:**
   - Session ids must look like ids before they become note file names.
   - Task output is read only from the CLI's own `/tmp/claude-<uid>/`, off the UI thread.
   - File-history names with `..` are rejected.
10. **Task store locking:** use `QLockFile` around read-modify-write, because the app and several MCP processes share
    one file. R6 needs this too.
11. **Logs:** the always-on warning for unreadable CLI lines logs length and type, never content.
12. **Before going public:**
    - Scan the git history for secrets and personal data (gitleaks).
    - Decide on the commit author addresses (rewriting history is destructive and needs the owner's call).
    - Remove stray files.

## R2: Public release and AUR

**Status:** 0.2.0 is published on GitHub, with the CI checks below and `packaging/aur/PKGBUILD`, which is tested locally. The AUR
upload waits until AUR account registration reopens.

- Version tags (`v0.2.0` …) and a `CHANGELOG.md`.
- **AUR package `agent-deck-qt`:**
  - Builds from a tagged source in `$srcdir` (not from the working tree), with checksums and a `.SRCINFO`.
  - `namcap` clean. Dependencies: `qt6-base qt6-declarative qt6-wayland git`.
  - Claude Code as an `optdepends`, because Omarchy, mise and npm install it differently.
  - Keeps `provides`/`conflicts` = `agent-deck`.
  - A `-git` variant is optional.
- **CI:** a GitHub Actions job in an `archlinux` container runs `bin/build` and `bin/test` (offscreen), plus
  `makepkg` to check the PKGBUILD.
- Make the repository public, then publish to the AUR.

## R3: Omarchy readiness, and asking to be in Omarchy

Follow the conventions of Omarchy's `omarchy-app` skill:
- **i18n** for every locale Omarchy ships (`$OMARCHY_PATH/default/i18n/locales.json`), not just English and German.
  Check that longer words don't clip.
- **Headless commands** for agents and scripts, following Hype's `src/cli.cpp`, with the GUI behind `agent-deck open`.
  Each takes `--json` and exits 0 or 1:
  - `agent-deck list --json` (chats, tasks);
  - `agent-deck open <chat|folder>`;
  - `agent-deck skill install`.
- **Accounts:** work with `omarchy agent account`, launching through `account exec` / `account home`, so switching
  Claude accounts near a limit also applies here. Today the app clears `CLAUDE_CONFIG_DIR` and
  `OMARCHY_AGENT_CLAUDE_HOME`.
- **Shortcuts:** the `?` and `Q` convention can't apply in a window with a chat box. Ctrl+I/F1 and Ctrl+Q are
  documented as the deliberate alternative.
- An optional Hyprland window rule.
- **Upstream:** propose a pull request to `omacom/omarchy` that adds `omarchy install ai agent-deck` and an entry
  under Install › AI. It would install `agent-deck-qt` from the AUR via `omarchy-pkg-aur-add`, like
  `install ai t3 code`. Whether it's accepted is up to the Omarchy maintainers.

The Omarchy Plugin Marketplace lists QML shell plugins only, so agent-deck as a standalone app isn't listed there. A
small companion bar widget (R7) could be, later.

## R4: Provider seam

This is the prerequisite for agents other than Claude.
- **`AgentBackend` interface:** today's ClaudeSession contract, i.e.
  - send, interrupt, answer a permission;
  - set model, set permission mode, rewind;
  - tasks, usage, suggestion;
  - plus a normaliser from provider records to `ChatModel` rows.

  `ClaudeSession` becomes the Claude backend.
- **Per provider:**
  - a transcript store (Chats list and replay);
  - a CLI info / auth probe;
  - a settings store, so sheets show only what a provider supports.
- **Neutral events:** AgentGraph and ChangedFiles take "agent started / finished", "tool call by agent" and "file
  changed, with baseline" instead of Claude record shapes.
- **Already neutral:** ChatModel, TaskStore / agent-deck-mcp, NoteModel.
- **UI:**
  - a provider badge on chats and agent cards;
  - capability flags that hide controls a provider lacks (rewind, effort, output style …).

## R5: Adapters

Each adapter has a spike first, then a recorded-event test fixture like `subAgentTasksStayShort`. Each runs through
`omarchy agent account exec <provider>`.

- **Grok:** `grok -p --output-format streaming-json --include-partial-messages --permission-mode …`. This is the
  closest to Claude's protocol. Spike: event mapping, permission flow, resume, where sessions are stored.
- **Codex:** `codex app-server` (JSON-RPC with approvals and threads) for live chats, and `codex exec --json` as a
  fallback.
  - Map approval requests to permission cards, and sandbox modes to permission modes.
  - Never pass `--dangerously-bypass-approvals-and-sandbox`.
- **OpenCode:** its headless/server JSON interface (to verify). One adapter would also reach Gemini, Ollama and
  OpenRouter models.

## R6: Several agents on one project (lead + workers)

- **Work board:**
  - `agent-deck-mcp` gains `work_item_add / list / claim / update / submit / review` next to the user tasks.
  - Items are stored per project, with locking (R1.10).
  - Every MCP instance knows its agent and vendor.
- **Lead:**
  - You choose the lead (any vendor) and which agents may work.
  - The lead splits the goal into items with acceptance criteria and file scopes.
- **Workers:**
  - Each worker runs in its own git worktree and branch, reusing the existing worktree flow, and claims one item at
    a time.
  - File scopes act as soft locks; an overlapping claim needs the lead's OK.
- **Hand-off:**
  - A worker submits a summary and its diff.
  - The lead, or you, reviews it in Changed files for that worktree and merges.
  - No agent merges its own work.
- **Safety:**
  - Every worker's permission prompts come to the one window.
  - Per-vendor budgets (tokens/turns) and a stop-all button.
  - Each agent runs under its own provider account and never sees another's credentials.
- **UI:**
  - a board pane (items × state × agent) and vendor lanes in Agents;
  - usage per vendor in the status bar, from `omarchy agent usage <provider> --json`.

## R7: Optional features

These are off by default and live in a Preferences sheet. They are useful for some people, without cluttering the
default:

- **Layout:** pane presets (focus, chat-only, review), hide panes, compact density, font size.
- **Activity line:** playful words on/off and their interval. Custom words already work via `spinnerVerbs`.
- **Prompt suggestions:** on/off, and whether Enter on an empty box sends the suggestion.
- **Notifications:** per event (finished, waiting for permission, sub-agent done), sound, only when the window isn't
  focused.
- **Keys:** an editable keymap file; optional Vim-style list navigation.
- **Diff:** side by side or unified, word-level highlights, an external diff tool.
- **Editor:** the "open in editor" command (default `xdg-open`; e.g. nvim in foot, Zed, VS Code).
- **Permission presets per project:** e.g. "read-only review", "docs only".
- **Templates:** saved prompt snippets, a per-project start prompt.
- **Theme:** follows Omarchy by default, with an optional accent override.
- **Status bar:** choose the items (context, usage, branch, version, cost).
- **Export:** a chat to Markdown; a chat summary into Next steps.
- **Voice commands:** beyond dictation into text fields, which already works through Omarchy's dictation:
  - spoken actions for cards and lists ("allow", "deny", "next file", "open", "stop");
  - matched against the actions the focused pane offers, with a visible confirmation before anything runs;
  - built on the same Voxtype transcript.
- **Bar widget:** a tiny opt-in Omarchy bar widget showing running agents and open tasks. It ships inside the AUR
  package and is turned on with `omarchy plugin enable`.
