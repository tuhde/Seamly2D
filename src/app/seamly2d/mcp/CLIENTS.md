# Connecting MCP clients to Seamly2D

Seamly2D's MCP server is a plain local HTTP endpoint:

- URL: `http://127.0.0.1:47800/mcp` (47800 unless you chose another port in **View > MCP server...**)
- Header: `Authorization: Bearer <token>` (the token is shown in the same dialog)
- Transport: MCP "Streamable HTTP" (POST with JSON replies). No stdio, no SSE stream, no OAuth.

Any MCP client that can reach a remote HTTP server with a fixed header can use it. The recipes below follow each
vendor's documentation. **Status "not tested"** means the recipe has not been tried against Seamly2D yet; see
`Verified` at the end of each section.

Before you start:

1. Start Seamly2D, open or create a pattern **with a draft block** (the tools draw in the active draft block).
2. **View > MCP server...**, tick "Allow MCP clients to connect", press OK.
3. Keep the token out of files you commit. Where a client can read it from an environment variable, do that:

```
export SEAMLY2D_MCP_TOKEN='<token from the dialog>'
```

(This name is only used by the client recipes below. `SEAMLY_MCP_TOKEN` is a different variable: a test hook
that forces the *server's* token.)

After connecting, ask the assistant something small, for example: *"Which draft blocks does the open pattern have?"*
(`get_pattern_info`), then *"Add a point 10 cm to the right of A."* (`add_point`). Ctrl+Z in Seamly2D undoes it.

---

## Claude Code (CLI)

```
claude mcp add --transport http seamly2d http://127.0.0.1:47800/mcp \
  --header "Authorization: Bearer $SEAMLY2D_MCP_TOKEN"
```

Check with `claude mcp list` or `/mcp` inside a session. Add `--scope user` to make it available in every project,
`--scope project` to write it to the project's `.mcp.json`. In a shared `.mcp.json` use an environment reference
instead of the token:

```json
{
  "mcpServers": {
    "seamly2d": {
      "type": "http",
      "url": "http://127.0.0.1:47800/mcp",
      "headers": { "Authorization": "Bearer ${SEAMLY2D_MCP_TOKEN}" }
    }
  }
}
```

Reported problems: a few GitHub issues describe Claude Code ignoring a configured header in some setups. If the
server shows as failed, run `claude mcp get seamly2d` and check the token.

Verified: not tested in this version.

## Cursor

`~/.cursor/mcp.json` (all projects) or `.cursor/mcp.json` (one project):

```json
{
  "mcpServers": {
    "seamly2d": {
      "url": "http://127.0.0.1:47800/mcp",
      "headers": { "Authorization": "Bearer ${env:SEAMLY2D_MCP_TOKEN}" }
    }
  }
}
```

Start Cursor from a shell where the variable is set, or write the token directly into the file. Forum reports
mention headers being ignored by the Cursor CLI and failures under Remote-SSH; the desktop editor with a local
`mcp.json` is the documented path.

Verified: not tested.

## VS Code with GitHub Copilot

`.vscode/mcp.json` (workspace) or the user profile's `mcp.json`. VS Code uses the key `servers`, not `mcpServers`,
and can ask for the token once instead of storing it:

```json
{
  "servers": {
    "seamly2d": {
      "type": "http",
      "url": "http://127.0.0.1:47800/mcp",
      "headers": { "Authorization": "Bearer ${input:seamly2d-token}" }
    }
  },
  "inputs": [
    { "type": "promptString", "id": "seamly2d-token", "description": "Seamly2D MCP token", "password": true }
  ]
}
```

Open the file's "Start" code lens, then use Agent mode in the Copilot chat. The **Copilot CLI** has its own file
(`~/.copilot/mcp-config.json`) with the key `mcpServers`; it does not read `.vscode/mcp.json`.

Verified: not tested.

## Gemini CLI

`~/.gemini/settings.json` (or `.gemini/settings.json` in a project). Gemini CLI uses `httpUrl` for Streamable HTTP;
`url` would mean the old SSE transport.

```json
{
  "mcpServers": {
    "seamly2d": {
      "httpUrl": "http://127.0.0.1:47800/mcp",
      "headers": { "Authorization": "Bearer <token>" }
    }
  }
}
```

Run `/mcp` inside Gemini CLI to see whether the server and its tools are registered. One GitHub issue reports a
bearer token in `headers` not connecting for one server; if that happens here, check the token first.

Verified: not tested.

## OpenAI Codex CLI

`~/.codex/config.toml`:

```toml
[mcp_servers.seamly2d]
url = "http://127.0.0.1:47800/mcp"
bearer_token_env_var = "SEAMLY2D_MCP_TOKEN"
```

or `codex mcp add seamly2d --url http://127.0.0.1:47800/mcp --bearer-token-env-var SEAMLY2D_MCP_TOKEN`.
Codex reads the token from the environment variable, so the secret stays out of the file. Older Codex versions
needed an experimental flag for Streamable HTTP; current documentation does not mention it.

Verified: not tested.

## Claude Desktop (needs a bridge)

Claude Desktop starts local programs and talks to them over stdin/stdout; it cannot connect to a local HTTP server
by itself, and its "custom connectors" are remote ones that cannot reach `127.0.0.1`. A stdio-to-HTTP bridge such as
[`mcp-remote`](https://github.com/geelen/mcp-remote) closes the gap. In `claude_desktop_config.json`
(Settings > Developer > Edit Config), then restart Claude Desktop:

```json
{
  "mcpServers": {
    "seamly2d": {
      "command": "npx",
      "args": ["mcp-remote", "http://127.0.0.1:47800/mcp", "--allow-http",
               "--header", "Authorization:${AUTH_HEADER}"],
      "env": { "AUTH_HEADER": "Bearer <token>" }
    }
  }
}
```

The header value is passed through `env` because a space inside an argument (`Bearer <token>`) is mangled by
Claude Desktop on Windows. Requires Node.js (`npx`).

Verified: not tested.

---

## Other clients

Cline, Continue, Windsurf, Zed and other editors support MCP servers over HTTP in their own settings files. If
the client lets you set a URL and a header, use the URL and header above. Clients that only support stdio can use
the same bridge as Claude Desktop. Clients that only support OAuth cannot connect (see below).

## What cannot connect

- **Web chat assistants** (claude.ai, ChatGPT and similar): they run in the vendor's cloud and cannot reach your
  computer's `127.0.0.1`. The server also rejects browser `Origin` headers on purpose.
- **Clients that require OAuth** for remote servers: the server uses a static token.
- **Clients that need an SSE stream** (the old "HTTP+SSE" transport): the server answers `GET` with 405.

## Troubleshooting

- `401`/"unauthorized": the token differs. **New token** in the dialog replaces it; update the client.
- Connection refused: the server is off (tick the box in the dialog) or uses another port (the dialog shows it; if
  the saved port is taken, the dialog shows the error).
- "The pattern has no draft block yet": create one in Seamly2D first.
- A tool says "busy" or hangs: a dialog in Seamly2D may be waiting behind another window.
