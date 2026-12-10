# Native mechanism definitions — 2026-12-07

Status: native lifecycle, copy-conversion, GUI/template and command-host checks
passed. Coordinated local delivery and installed-runtime checks passed. This is a checkpoint, not a
completed mechanism authoring or playback feature. Windows only; Linux has not
been run. The public Windows 2026120701 release remains unchanged.

## Approved scope and implementation

The user explicitly approved mechanism definitions in `.asmz`, stable placement
row IDs, both start Assembly templates, backups and conversion verification on
copies, including the protected Toyota project. Original replacement is not
authorized. The C++ Assembly schema changes from 52 to 53; the native extension
and outer container envelope remain unchanged. The Part format does not change.

Definitions own stable joint IDs, an authored/last-valid planar frame, immediate
component membership, explicit grounding releases, native support pairs or
bindings to authoritative placement rows, limits, branch triangles and one drive.
Rows are identified by owning Assembly, occurrence and row ID, never display
index. Evaluated poses and time are not persisted. Ordinary placement equations
are unchanged. Structural validation permits a lost external binding to remain
stored for repair; actual reference resolution and motion rejection still belong
to the forthcoming adapter. A structurally valid definition is not proof of a
solvable mechanism.

## Native checks

`zima_cpp_planar_mechanism_native_tests` passed with four authored source Parts,
720 transient poses and unchanged construction placements, identities, source
snapshot sharing, revision and Undo history, with zero per-frame body calculations.
The definition lifecycle covers insertion, save/reopen, Undo/Redo, row reordering,
loss of a bound row, retained construction data, explicit repair, atomic invalid
edits, document-copy remapping and rejection of schema 52 by the current loader.
Fixture and log: `build/verification/planar-mechanism-native-schema53-1207-v2/`
and `build/verification/mechanism-schema-native-1207-b.log`.

The final rebuilt Assembly contract passed the native source/sharing,
selection/input, occurrence transform, ordinary placement and persistence checks
against staged schema-53 templates. Three intentional duplicate geometric test rows
now receive separate identities, as required for genuinely separate rows. No
placement assertion was removed. The rebuilt component property command test
passed explicit row identity, support replacement, duplicate supports, ordering,
atomic rejection of unknown/repeated IDs, unchanged get/set and Undo/Redo.
Logs are in `build/verification/mechanism-schema53-1207/`:
`component-property-1207-b.log` and `assembly-contract-final.log`.

## Copy-only conversion and inventory

`zima_convert_assembly_52` is an explicit offline tool, excluded from the product
loader. It accepts schema 52 only, rejects an existing output, adds row IDs and an
empty mechanism list, rebases relative dependencies for the independent copy and
validates the new native document. No runtime legacy fallback was added.

Thirteen verified Assembly/template backups are recorded in the local
`.local-backups/20261207-assembly-mechanism-format/manifest.json`. Conversion
succeeded for the one current user Assembly and both start templates. For all
three, exact native packet comparison passed after excluding only the added
schema fields and equivalent dependency path rebasing. Native reopening and
scene preparation succeeded with no missing source and zero body calculations.
The other ten inputs are older: five schema 51 and five schema 49. They were
rejected without output or original modification. Toyota is schema 49; its
historical recovery remains separate and has not been declared converted.

The dependency inventory contains 94 unique existing source files, including
five nested Assemblies already covered by the Assembly inventory. Source paths,
byte sizes and hashes are retained locally. Assembly originals were hashed before
and after verification. Source Parts are unchanged and were not claimed as newly
converted or duplicated backups. Local evidence:

- `build/verification/mechanism-schema-copy-verification-1207.json`
- `build/verification/mechanism-source-dependency-inventory-1207.json`
- `build/verification/mechanism-schema-conversions-1207.json`

Both converted templates and the other tracked factory template/format files are
staged under `build/verification/mechanism-schema53-1207/config/`, then delivered
together with the schema-53 GUI and CLI after verification. Both tracked root
Assembly templates now match the staged writer output. The previous GUI, CLI
and templates are preserved in the local delivery backup.

Both Assembly templates were subsequently rewritten by the rebuilt native
`zima_refresh_start_templates --rewrite-native-asset` writer and reopened with
exact serialized equality. The normal GUI New Document test passed separately
for millimetres and inches in cs/en/de/fr/ru, including active editable context,
normal command availability, naming and localized options. Logs:
`build/verification/mechanism-new-document-mm-1207.log` and
`build/verification/mechanism-new-document-in-1207.log`.

The runtime translation contract passed against the current catalogs, including
all three added diagnostics; all five catalogs and formatting placeholders passed.
Log: `build/verification/mechanism-localization-1207.log`.

## Remaining verification

Actual mechanism GUI creation/Cancel, resolved-reference motion, instance
rendering and picking are not implemented by this checkpoint.

## Coordinated local delivery

The GUI, CLI and both mm/in Assembly templates were installed together under
the unchanged root `zima-cad.bat` entry point. All 224 candidate runtime DLLs
matched the installed runtime; no DLL replacement was needed. Original files
were copied and hash-verified before replacement. The user's config and launcher
hashes remained unchanged. Receipt and recoverable prior files:
`build/verification/postrelease-input-native-delivery-20261207/`.

The installed GUI's normal New Document tests passed for mm (57.284 s) and in
(57.692 s), each in cs/en/de/fr/ru, including active first editable context and
normal commands. Installed startup/guidance passed in 9.552 s; the installed CLI
also executed successfully. The protected project documents remain unchanged.
This is a local development checkpoint, not a new public release.
