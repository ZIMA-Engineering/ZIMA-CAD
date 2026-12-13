# Connect an external assistant to ZIMA-CAD

Use the native `zima-cad-cli` executable as a local MCP server. The external
client starts one CAD workspace and exchanges JSON-RPC messages over standard
input and output. No HTTP port, Python runtime, login or API key is required by
the server. The client controls its own model and network connections.

For the active desktop tabs, dictation and 3D pointing, use the
[AI console](AI_CONSOLE.md). The external process cannot see unsaved desktop
edits or pick objects in the viewer. Save and close a desktop document before
opening it in another process. Normal document reservations still apply.

## Start with a read-only document

In the client's stdio server settings, set the program to the absolute path of
`zima-cad-cli.exe` on Windows or `zima-cad-cli` on Linux. Pass separate arguments.
This example uses the common `mcpServers` configuration shape. Replace the
paths with your actual installation and an existing project file.

```json
{
  "mcpServers": {
    "zima-cad": {
      "command": "C:/CAD/zima-cad-cli.exe",
      "args": [
        "--mcp",
        "--working-directory", "D:/Projects/Fan",
        "--mcp-document", "Fan.asmz"
      ]
    }
  }
}
```

With a development build, add `"--config", "C:/src/ZIMA-CAD/config/config.ini"`
to the argument array. Installed builds discover the portable configuration
from the executable. The project's `config.ini` supplies local overrides.
Without `--mcp-document` the workspace starts empty.

Ask the client to list tools, read the CAD context and describe the open
documents. Expect `cadAccess` to be `read-only`. File names, parameters, paths,
selection metadata and returned geometry may be visible to the client and the
provider it uses. Use a project you are permitted to share.

## Allow changes for one project

Only for a trusted client, add `"--mcp-write"` alongside an explicit
`"--working-directory", "D:/Projects/Fan"`. Restart the server. Check
`cad_context` for `working-directory` and the expected path. There is no inline
confirmation in this mode. To revoke access, remove the switch and restart.
The desktop permission setting controls the desktop assistant separately.

- Both adapters use the shared command catalogue, AI command allowlist and
  write check at the CAD host. Commands cannot grant themselves permission.
- Edits and exports must stay under the selected folder. Base configuration,
  configured resource directories, factory catalogues and read-only File
  Manager sources remain protected. An external document may be inspected.
  Save a copy inside an unprotected project and open that copy to edit it.
- Closing stdin ends the process. Unsaved changes are lost. Explicit saves
  and exports already completed remain on disk. A disconnected client should
  inspect the project before repeating a command.
- This policy governs CAD commands. It does not sandbox other tools that a
  client may independently offer, such as a shell.

## Protocol and tool calls

The server implements local [stdio](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio).
Send one UTF-8 message per line, at most 64 KiB. Diagnostics use stderr. Requests
run sequentially. Notifications do not produce replies. There are no resource,
prompt, subscription or remote-execution endpoints.

- [Handshake clients](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle)
  use `initialize`, then `notifications/initialized`. The server negotiates
  2025-11-25, 2025-06-18, 2025-03-26 or 2024-11-05.
- With [2026-07-28 discovery](https://modelcontextprotocol.io/specification/2026-07-28/server/discover),
  send the version and client metadata on each request. Read `workspace` from
  `cad_context` and include it in each `cad_command` argument object. This handle
  identifies the launched workspace and expires with the process.
- `tools/list` supplies the exact schemas. Call `cad_context` with `{}`.
  Use `cad_help` with `{"search":"new","offset":0}` to discover the command
  syntax. Continue with `nextOffset` until it is null.
- In an empty writable project, call `cad_command` with
  `{"command":"new","arguments":{"type":"part","name":"Sample"},"reason":"Start a sample Part"}`
  and then `{"command":"save","arguments":{},"reason":"Save the sample"}`.
  Include the workspace field for modern requests. Confirm the returned path
  because project naming rules can change the file name.
- Read `isError` and the JSON in the text content. Modern calls also return
  `structuredContent`. An unsupported command or denied action is a tool error.
  Malformed requests and unknown tool names are JSON-RPC errors.

See the [shared CAD command guide](CAD_COMMAND_LINE.md) and
[Windows verification](verification/20261213-mcp-drawings-guides.md).
