# Connect an external assistant to ZIMA-CAD

Use the native `zima-cad-cli` executable as a local MCP server. The external
client starts one CAD workspace and exchanges JSON-RPC messages over standard
input and output. No HTTP port, Python runtime, login or API key is required by
the server. The client controls its own model and network connections.

For the active desktop tabs, dictation and 3D pointing, use the
[AI console](AI_CONSOLE.md). A standalone session cannot see unsaved desktop
edits. Save and close a desktop document before opening it independently.
Normal document reservations still apply. The optional [live bridge](#connecting-to-a-live-desktop)
uses the desktop session directly.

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

## Using the modelling tools

In standalone and live sessions, follow `nextCursor` on `tools/list` by passing
`{"cursor":"model"}`. The first page keeps the three original tools. Modern
clients include the current workspace ID in every modelling tool call.
Use `cad_context` with `{"detail":"compact"}` or `{"detail":"detailed"}` for
model information. Inspect the returned revision before editing.

Start with a private trial of a new Part in a writable scratch project.
The following object is the argument to `cad_dry_run`. Send the same arguments
to `cad_batch` only if you want to keep the result.

```json
{
  "commands": [
    {"command":"new","arguments":{"type":"part","name":"Sample"}},
    {"id":"s","command":"sketch.create","arguments":{"plane":"XY","name":"Profile"}},
    {"command":"sketch.circle.create","arguments":{"sketch":"$s.sketch","center":[0,0],"radius_mm":50}},
    {"id":"f","command":"feature.create","arguments":{"sketch":"$s.sketch"}}
  ],
  "expect":{"valid":true,"solid_count":1,"bounding_box_mm":[100,100,50]}
}
```

- A batch uses one active document. Steps can reuse prior results by ID.
  Supply `expected_revision` to guard an existing document. Batches default
  to atomic rollback. Keep the defaults unless a partial edit is intended.
  Use `cad_command` separately to open, save, export or navigate. Check
  `committed`, including on failure. Reduce the page size on large queries.
- `cad_script` adds a bounded JSON program to this mechanism. Use `set`,
  `repeat`, `if`, `call`, `assert` and expressions such as
  `{"$math":["cos","$angle"]}` (radians). Limits include 256 CAD operations,
  2,048 instructions and a 120,000 ms maximum timeout checked between steps.
  A single native calculation can overrun its time budget.
- `cad_checkpoint`, `cad_checkpoint_list`, `cad_restore` and
  `cad_checkpoint_delete` manage named in-memory states. Restore needs the
  same writable document and editing context. Use `cad_delta` with a
  `checkpoint` or `since_revision` for a summary of tracked changes.
  These records expire with the session. Save important work explicitly.
- `cad_topology` measures the exact calculated Part. A `fragment` identifies
  one current result piece. A split can produce two fragments sharing the same
  `native_reference`. Use the latter for original-source bindings. If it is
  null, stop and request a different reference. A command that works on a
  particular input edge still requires that exact edge. Query again after any
  edit. Use `scope: "original"` for the native reference catalogue.
- `cad_validate` checks the calculated Part. Request `level: "deep"` for
  additional self-intersection analysis. `cad_dependencies` takes an object
  ID. `cad_diagnose` trials a command privately and can probe a failing
  fillet. Review the trial before submitting any correction. `cad_snapshot`
  returns PNG image blocks for inspection. Its pixels carry no reference IDs.
- `cad_parametric_test` tests Part dimensions or Family Table instances on
  private copies. For the sample above use
  `{"parameters":{"parameter:side0_length":[28,43,50]}}`.
  Supply `combination_mode: "zip"` for aligned rows or use the default
  Cartesian product. For an open generic use `{"instances":["6205-2RS"]}`
  or omit both inputs for all rows, up to 256 trials. Compare `passed`,
  `tested` and `requested`. Check `stable_references` and
  `missing_originals` per case. The test checks the Part's dependency
  graph and original identities. It cannot certify downstream Drawings or
  Assembly clearances. Pagination limits the returned cases only.
- `cad_components` distinguishes occurrences by `instance_path` and supports
  coordinate conversion. After build 2026122301, clients can pass
  `{"collisions":true,"limit":12,"offset":0}` to check the active Assembly's
  last calculated state. Regenerate explicitly first if required. The only other
  options in this mode are `limit` (1–100) and `offset` (zero-based). Each call
  checks the full Assembly and pages both `items` and `unavailable`. Check
  `complete` before using `total` to conclude that an Assembly is clear.
  Each overlap has `first` and `second` instance paths and `volume_mm3`.
  Solid welds use `weld:<id>`, prefixed by the parent path and ` / ` when nested.
  Failed pairs appear together in `unavailable`. Touching faces are excluded.
  This query measures static interference only.
- `cad_catalog` searches the configured factory
  library. Try `{"kind":"bearing","bore_mm":25,"outside_mm":52,"width_mm":15}`.
  Select an exact Family Table row before use.

[Recorded requests and responses](verification/20261223-mcp-samples.json)
and [verification scope](development/20261223-mcp.md) show how to reproduce
the examples.

## Connecting to a live desktop

The live bridge is off by default. Give one trusted desktop and one CLI a
fresh shared random secret (32 to 256 bytes) in `ZIMA_CAD_MCP_LIVE_TOKEN`.
Set `ZIMA_CAD_MCP_LIVE=1` for the desktop before launching it. Keep the secret
out of arguments, saved project files, logs and other processes. Run the
client with `--mcp --mcp-live`. Omit `--mcp-document`. This connection
uses the active desktop workspace, including unsaved edits and the desktop
selection. Start with `cad_context`. The `model` page exposes the same 16
modelling tools as the standalone server. Private trials and atomic edits
in the visible desktop operate on an existing active document. Use
`cad_command` to create or open a document first. Partial commits and
`new` inside a live batch are rejected. Only the completed edit is published
as a single Undo step. Named checkpoints and tracked revision summaries belong
to the current connection. Disconnecting releases them.

The bridge permits writes only with the desktop's working-directory access,
`--mcp-write` and the same explicit working directory. Review mode stays
read-only on this bridge. A busy desktop can reject a request. Refresh context
after changing tabs. If a connection drops during a command, inspect the
document before deciding whether to repeat it. Stop the desktop and clear
the environment settings to disable the listener.

For a write-enabled live connection, the AI setting **Show AI modelling steps
in the active document** selects the desktop or a separate CLI process at the
first tool call. With the option off, use `cad_context` to discover the private
directory and document IDs. Save the result explicitly before disconnecting.
The desktop can open the saved file separately after disconnect. Read-only
clients still inspect the desktop. Standalone MCP keeps its own workspace.
See [background modelling](AI_CONSOLE.md#background-modelling).

## Recovering a desktop calculation

The visible desktop also provides `cad_job_start`, `cad_job_status` and
`cad_job_cancel`. Choose a fresh lowercase UUID on the client and keep it
before submitting. For example, submit these arguments to `cad_job_start`
to inspect the last calculated Assembly.

```json
{
  "job_id": "f40b2ff8-194c-431c-bc4b-daada3197daa",
  "tool": "cad_components",
  "arguments": {"collisions": true}
}
```

Poll `cad_job_status` with that `job_id`. After a transport failure, connect
to the same running desktop and working directory with the same permissions,
read `cad_context` and poll again. Modern clients must include the newly
returned `workspace` alongside `job_id`. Retrying the identical start returns
the existing status. Reusing the ID with a different request fails.

- Jobs run on a private native copy. A status request publishes a finished
  atomic edit once, after checking the original document identities, input
  generations, context and permissions. If these changed, inspect the current
  model before submitting a fresh request. The desktop never saves an edit
  implicitly.
- Check `state` for `running`, `cancelling`, `completed`, `failed` or
  `cancelled`. Inspect the terminal `result`, including its `ok` field.
  PNGs appear as MCP image blocks. Progress includes elapsed time and step
  counts for multi-command work. Cancellation discards unpublished changes.
  A running kernel call can finish before cancellation takes effect.
- One pending job is allowed at a time. Poll a cancelled job through its
  terminal state. The desktop retains eight results and remembers up to
  4096 submitted IDs until the endpoint closes. An expired ID cannot replay
  a command. These results do not survive a desktop restart.
- Jobs accept model calculations, trials, batches and scripts. Use direct
  calls for checkpoints, deltas and individual `cad_command` operations.
  The separate CLI worker and standalone mode have their own process lifetime
  and do not provide this recovery interface.

See the [shared CAD command guide](CAD_COMMAND_LINE.md) and
[Windows verification](verification/20261213-mcp-drawings-guides.md).
