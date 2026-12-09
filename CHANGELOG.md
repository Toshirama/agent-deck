# Changelog

## Unreleased

- **Tasks and notes per project:**
  - they live in `<repo>/.agent-deck/` (git-excluded locally), or centrally outside a repo;
  - a new chat starts empty with its own list;
  - agents attach a chat with `project_attach`, which you confirm in a card;
  - the chip next to the panel titles switches project by hand, or detaches the chat;
  - sessions get `AGENT_DECK_CHAT` so the MCP server finds their chat;
  - terminal sessions keep working by their folder.

## 0.2.0 (2026-11-21)

First public release.

- **Window:** chats by project; Tasks for you (with the `agent-deck-mcp` server); Next steps notes per chat; live
  chat with permission, plan and question cards; Agents in role lanes with their background commands; Changed files
  with diffs and undo; status bar with usage.
- **Chat:**
  - Claude's prompt suggestions (Tab);
  - the spinner's playful words alternating with the real activity;
  - rewind and fork;
  - `@` files, `!command`, image paste;
  - a dictation button for Omarchy's dictation (Voxtype).
- **Security hardening** (see SECURITY.md):
  - agent text is plain text;
  - Markdown is sanitised and links are guarded;
  - settings files are never clobbered;
  - no bypass mode from transcripts;
  - safe git;
  - development switches are compiled out of release builds;
  - argument-list terminal actions;
  - a locked task file.
- Packaged as `agent-deck-qt`, because the AUR's `agent-deck` is an unrelated project.
