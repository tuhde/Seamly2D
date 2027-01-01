# MCP server (optional)

Seamly2D can run a small local [Model Context Protocol](https://modelcontextprotocol.io) (MCP) server, so that an
MCP client (an AI assistant or a script) can inspect and draw in the pattern that is open in the window. Every change
shows up on the canvas at once and is one step on the undo stack, named `MCP: ...`.

The feature is **opt-in at build time and at run time**.

## Build

```
qmake CONFIG+=with_mcp Seamly2D.pro
make
make check      # also runs the MCP tests (TST_McpApp needs a display: xvfb-run make check)
```

Without `CONFIG+=with_mcp` nothing of this is compiled or linked.

## Use

1. **View > MCP server...**, tick "Allow MCP clients to connect", press OK.
2. Copy the client configuration from the dialog into your MCP client. It is a plain HTTP endpoint,
   `http://127.0.0.1:<port>/mcp`, with the header `Authorization: Bearer <token>`.
3. Create a pattern with a draft block in Seamly2D (or open one). The client then draws in it.

Safety:

- Off by default; nothing listens until you switch it on.
- Listens on `127.0.0.1` only and rejects requests with a foreign `Host` or `Origin` header (DNS rebinding).
- Every request needs the token. It is created once and saved in the Seamly2D settings; **New token** replaces it.
- Nothing is sent anywhere by Seamly2D. The client sees only what the tools return.

## Tools (phase 1)

| Tool | What it does |
|---|---|
| `get_pattern_info` | unit, file, unsaved changes, draft blocks, measurement file |
| `list_objects` | objects of the active draft block (filters: element, type, name, ids) |
| `list_variables` | custom variables and measurements with their values |
| `add_point` | point of type `endLine` or `alongLine` (lengths and angles may be formulas) |
| `add_line` | line between two existing points |
| `undo`, `redo` | steps on the undo stack |

Lengths are in the pattern unit; angles are in degrees (0 = right, 90 = up, 180 = left, 270 = down; y grows
downwards). Invalid input (unknown id, bad formula, name already used) is refused before anything changes.

## For developers

- `src/libs/vmcp`: protocol library (JSON-RPC 2.0 over HTTP, tool registry). Depends on Qt core and network only.
- `src/app/seamly2d/mcp`: `PatternEditor` (the tools), `McpIntegration` (server, settings, menu entry), `McpDialog`.
  They use only the application's public interface; `MainWindow` and the core tool classes do not know about them.
  The one hook is the creation of `McpIntegration` in `main.cpp` under `WITH_MCP`.
- Tests: `src/test/McpTest`. `TST_McpServer` tests the library without a GUI. `TST_McpApp` starts the real program
  with a small pattern and calls every tool over HTTP.
- Test hooks (environment variables): `SEAMLY_MCP=1` starts the server regardless of the setting, `SEAMLY_MCP_PORT`
  and `SEAMLY_MCP_TOKEN` fix port and token.

## Claude extras (feature/ai-integration only)

`McpPanel` ("MCP Config and Log"), the optional `AgentShellPanel` (needs QTermWidget) and `ClaudeExtras`, which adds
them to the main window, are Claude-specific and not part of the core. The user guide, the Claude Desktop bundle and
the design notes are in <https://github.com/tuhde/Seamly2D-AI>.

### Command line agents

The View menu has one entry per supported agent (so far Claude Code), greyed out while the agent is not installed. It
opens the agent in the shell panel or, with "Open agents in a terminal window" ticked or without QTermWidget, in a
terminal of the desktop (`$TERMINAL`, then the desktop's own, then `x-terminal-emulator`). Seamly2D passes its MCP
server to the agent; the user's configuration of the agent is not changed.

To add an agent, implement `Agent` (`agent.h`) and add it to `agents::all()`.

### Saved shell sessions

These are for Claude Code in the shell panel only.


With "Save session with pattern" ticked, the shell keeps a copy of the Claude Code transcript next to the pattern
(`shirt.claude.jsonl` for `shirt.sm2d`) and resumes it when the shell opens again, also on another computer. It is off
until ticked; a session file that is already there turns it on for that pattern.

- The transcript is plain text and holds everything the session read, including measurements and file paths. Anyone who
  can read the pattern folder, or its repository, can read it. A resumed transcript is also input to Claude: do not
  resume one from a source you do not trust.
- Saving starts with the first save of a new pattern and follows "Save as". When the pattern is closed and another one
  opened in the same window, the running session is not saved any more; "New session" starts one for the new pattern.
- Continuing on two computers before syncing overwrites one copy or causes a sync conflict.
- The transcript format belongs to Claude Code and may change between its releases.
