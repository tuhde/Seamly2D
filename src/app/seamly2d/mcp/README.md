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

## Layout tools

| Tool | What it does |
|---|---|
| `create_layout` | autoplacer layout on the chosen paper; replacing one needs `replace` and the user's consent |
| `get_layout` | sheets, piece positions, locks, overlaps, used length, tray |
| `edit_layout` | move, rotate, mirror, lock, unlock, move to a sheet or the tray |
| `arrange_layout` | arrange all or unlocked, align, distribute, add/remove sheets, keep grain, layout undo/redo |
| `save_layout` | writes the `.sm2dlayout` file, after the user allowed it |
| `export_layout` | `mode: "edited"` exports the layout as changed; the other modes arrange anew |

The layout tools switch the window to Layout mode; `show_mode` switches back before drawing. Positions are the center
of a piece's bounding box from the top left of its sheet; angles are clockwise.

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

`McpPanel` ("MCP Config and Log"), the optional `ClaudeShellPanel` (needs QTermWidget) and `ClaudeExtras`, which adds
them to the main window, are Claude-specific and not part of the core. The user guide, the Claude Desktop bundle and
the design notes are in <https://github.com/tuhde/Seamly2D-AI>.
