# Drawing, File Manager, guides and MCP verification — 2026-12-13

## Windows development build

The native verification used the local MSVC Release configuration. A separate
GUI executable in the same runtime directory allowed the existing desktop
session to remain open. The drawing harness and CLI ran as independent
processes. After rebuilding the normal development target, both File Manager
tests and the documentation UI test passed again. The open session prevented
deployment from replacing eight Qt DLLs. SHA-256 checks matched all eight to
the configured Qt SDK. Linux and signed packages were not tested in this run.

## File Manager and guides

- The Files menu on a native Part offers Open first. The workspace test invokes
  the action, checks the existing document identity and tab count, and returns
  to the retained Files view. File Manager controls and workspace tests passed.
- Native capture fixtures produced the tree header, AI console and Assembly
  FEM dialog in cs, en, de, fr and ru. The nine new mechanics articles use
  toolbar captures in the corresponding language. The capture switch
  `ZIMA_CAPTURE_GUIDE_DIALOGS` takes an absolute output directory.
- `www/build.py` and `www/check.py` verified 14 overviews, 164 command guides,
  1,012 HTML pages and 29,237 internal references. A second generation changed
  no files. The documentation, updates, Assembly FEM, spline and translation
  contracts passed. These checks cover registered pages and keys. They do
  not establish that every toolbar command has an individual article.

## Drawing sheet format

The original popup test reached the A3 row but the Part decoder rejected the
embedded factory definition. The exception message was overwritten on refresh.
The released start Drawings had a frame and title block with cache-free Part
payload 81. Standalone Parts remain restricted to published v9 and later.

The generator `zima_refresh_start_templates --create-start-drawings` ran in a
separate directory with the two current factory files. All five outputs
reopened. Comparing parsed sheets showed identical content outside the two
embedded definitions. Their differences were confined to version, empty
flexibility, null calculated scope and the corresponding fingerprint.

- The original Czech template and the refreshed one both passed the native
  popup click on A3. The sheet changed from 210 × 297 to 420 × 297 mm with
  the A3 frame, unchanged title block, a matching canvas ratio and one Undo
  operation. Save, reopen and Redo passed.
- `zima_cpp_native_documents_tests` exercises all five locales and checks the
  two original factory payloads, a nonmatching payload and strict standalone
  Part loading. `zima_cpp_drawing_command_tests` covers the format matrix and
  rejection of unavailable or ambiguous variants. The separate
  `zima_cpp_drawing_format_ui_contract` is registered in CTest.
- The full Drawing UI test changed an unsaved Assembly parameter referenced
  by a title block on a sheet with no views. Switching tabs kept the last
  published value. Explicit Regenerate updated the title field without
  creating a Drawing edit. Both Drawing UI contracts passed.

## Repository review

The tracked source scan found local user paths in 125 factory reference
Drawings and two Part test fixtures. An inspected Drawing included the path
in both the designation and the source reference. The review left these
files intact pending dependency checks. The Windows 2026121301 public ZIP
digest matched the [release record](20261213-windows-1301-public.md).

## MCP integration

- `zima_mcp_stdio` runs the CLI as a subprocess with an isolated Unicode
  project. It checks JSON-RPC framing, malformed/oversize input, startup,
  discovery, missing workspace identity, errors, shutdown and write boundaries.
  Both ordinary CLI process tests and the AI permission contract passed.
- Python MCP SDK 1.30.0, installed only in the verification directory, negotiated
  2025-11-25 and listed all three CAD tools. The client queried the actual
  command schema, created a Part, created a twisted sheet, regenerated, saved
  and reopened in a separate read-only process. The host refused attempts to
  save in read-only mode or save outside the project. The native test also
  rejects a write into a disabled read-only catalogue inside the project.
- Direct JSON-RPC exercised 2026-07-28 discovery, per-request version metadata
  and a workspace handle. An unknown version returned -32022 and the process
  answered a subsequent ping. Mixed CLI modes, an invalid startup document
  and write access without an explicit working directory were rejected.
- This scope covers the shared command host. It does not expose a live desktop
  session or guarantee command coverage for every graphical operation.
