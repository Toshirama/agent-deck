# Security

## Reporting a problem

Please report security problems privately, through GitHub's
[private vulnerability reporting](../../security/advisories/new) for this repository, not in a public issue. Include
the agent-deck and Claude Code versions (status bar) and, if you can, the records or steps that trigger it.

## Trust model

- agent-deck runs the `claude` CLI as you, with your rights, in the project folder you chose. Whatever Claude Code may
  do in a terminal, it may do here. **The permission cards are the safety boundary**: a tool runs only after you
  allow it, unless your permission mode or rules say otherwise.
- agent-deck never reads your Claude credentials and has no network access or listener of its own. Login and all
  traffic to Anthropic are handled by the CLI.
- The CLI gets your environment on purpose, so an `ANTHROPIC_API_KEY` you set yourself is used the same way as in a
  terminal.
- `agent-deck-mcp` speaks MCP over stdio only, to the session that started it.
- Agent output is untrusted: replies, tool inputs, file names and transcripts can be influenced by prompt injection
  from anything an agent reads. agent-deck should show them as text, never act on them by itself.

## Hardening

A read-only audit in November 2026 led to these protections (roadmap phase
[R1](docs/ROADMAP.md#r1-security-hardening-done)):

- **Agent text is plain text.** Every text in the UI states its format, and a test enforces that. Only replies and
  plans render Markdown, and that Markdown is cleaned first: raw HTML is escaped, and images become plain links, so
  nothing is fetched just by showing a reply.
- **Links:** web links show their real address and ask before opening. `file://` links open only inside the project.
  Every other scheme is blocked.
- **Settings files:** one that doesn't parse is never overwritten.
- **Permission mode:** chats reopened from disk never start in `bypassPermissions`, even if their transcript says so.
- **git** runs with repository config that could start programs switched off (`core.fsmonitor`, hooks, external diff,
  textconv).
- **Development switches** (`AGENT_DECK_*`) are compiled out of the package build.
- **Terminal actions** run as argument lists, never as shell text. Notifications escape markup.
- **Paths taken from transcripts** must be plain names. Background-command output is read only from the CLI's own
  folder.
- **The task file** is locked during changes. Logs never contain prompt or file content.
