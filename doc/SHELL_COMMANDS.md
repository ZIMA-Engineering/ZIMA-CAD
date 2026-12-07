# Shell commands

`shell.create/get/set` manages current native Shell. GUI Properties and CLI share
`workspace::commit_shell`, thickness, original face identities, kernel calculation,
and one Undo step.

## Inputs and example

Shell removes material **inward**. Selected faces open the shell; an empty list
creates a closed hollow body. A calculated Body may contain several disconnected
solids. With selected opening faces, Shell hollows each solid owning an opening
and retains the other solids unchanged. An empty opening list hollows all input
solids. Multiple openings on one solid and consecutive Shell features use the
same connected-solid algorithm. All selected solids succeed together or the
operation is rejected without a partial commit. OCCT geometric requirements are
unchanged. Zero-thickness **Surfaces from solid** retains its separate one-solid
input contract.

```json
{"command":"shell.faces","arguments":{}}
{"command":"shell.create","arguments":{"thickness_mm":2,"faces":[{"owner":"SOURCE-ID","key":"FACE-KEY"}]}}
{"command":"shell.get","arguments":{"container":"SHELL-ID"}}
{"command":"shell.faces","arguments":{"container":"SHELL-ID"}}
{"command":"shell.set","arguments":{"container":"SHELL-ID","thickness_mm":1}}
{"command":"shell.set","arguments":{"container":"SHELL-ID","faces":[{"owner":"SOURCE-ID","key":"FACE-KEY"}]}}
```

`shell.faces` returns unique identities of the actual input body. Without `container`,
it reads the active Body's history-cursor boundary; with it, input **before** that
Shell. Editing therefore offers faces already opened in the final result. Other
Bodies/later containers are excluded. Identity is `owner`/`key` with empty
`instance_path`; face numbering is only for browsing.

Optional filters: `owner`, `offset` (0–100000000), `limit` (1–5000, default 500),
`document`. Results contain `items`, `total`, `offset`, `limit`, `has_more`, document ID,
optional container ID, and revision. This list is meaningful only for the operation
input, not general placement references.

Boundary reads borrow persisted results without copying full triangulation. Queries
invoke no OCCT, regeneration, or history changes.

## Parameters and commit

- `thickness_mm`: JSON number 0.001–1000000 mm, default 1. Actual calculation rejects
  excessive thickness producing impossible geometry.
- `faces`: complete replacement opening list, optional at creation; omitted during
  editing preserves the list. Empty arrays close all openings while retaining the
  cavity. At most 10000 unique references.
- `name`: optional nonempty name. Mutation `document` must match active Part; editing
  requires the owning Body active.
- `container`: required stable ID for get/set; set also requires a parameter.
  `get` includes feature/Body IDs, locks, and revision.

References contain `owner`, `key`, and optional empty `instance_path`, without substitute
analytic geometry. Faces are validated against calculated input; missing, foreign,
duplicate, or later references leave no partial mutation. Calculation also rejects
ambiguous identities.

Thickness lock uses GUI key `thickness`. Identical patches change neither revision
nor cache. OK calculates/commits; Cancel discards. Existing Properties supports removing
opening faces. Shell exposes neither independent placement nor a new solver.

## Native data and verification

### Surfaces from solid

`surface_shell.create/set` is the zero-volume surface extraction command. It
accepts `faces`, `name` and `document`, with `container` required for set. There
is no `thickness_mm` argument. Use the existing `shell.faces` input query and
`shell.get` property query; get reports thickness zero for this distinct mode.
Ordinary `shell.create/set` still requires positive thickness and cannot convert
between the two command types.

```json
{"command":"surface_shell.create","arguments":{"faces":[{"owner":"SOURCE-ID","key":"FACE-KEY"}]}}
{"command":"surface_shell.create","arguments":{"source_body":"SOURCE-BODY-ID","faces":[{"owner":"SOURCE-ID","key":"FACE-KEY"}]}}
{"command":"surface_shell.set","arguments":{"container":"SURFACE-SHELL-ID","faces":[{"owner":"SOURCE-ID","key":"FACE-KEY"}]}}
```

The exact selected input solid faces are retained without offsets. At least one
face must be selected; the material volume becomes zero. Use `shell.faces` to
enumerate the faces and pass all of them to extract the complete skin. A
native child key retains each face/edge/point's original owner and key. Unrelated
surfaces retain their owners. An unchanged set creates neither calculation nor
Undo entry. Zero remains the native Shell thickness discriminator. Surface
extraction persists `retained_faces`; thick Shell still persists `removed_faces`.
The definition extension requires an explicit offline conversion of affected
assets. No required sidecar or legacy loading branch is introduced.

An empty destination Body may retain a one-way dependency on a preceding source
Body. The source solid remains an independent physical result; the extracted
skin has zero mass. Source and destination Body placements are independent.
Every source point is transformed from source-local coordinates through the
Part frame into destination-local coordinates, so its displayed world position
remains exactly coincident with the source even when either Body is translated
or rotated. Placement-only changes use rigid transforms and do not require an
OCCT shape calculation. A source-shape edit explicitly regenerates the surface.

Suppressing the source Body removes only its physical result while retaining
the calculated dependency input and the active extracted surface. Deleting the
source removes the reference, reports the unresolved dependency and preserves
the surface's last valid BRep and frame for inspection and repair. Save/reopen
and Undo/Redo retain this state; Undo restores both the source link and live
regeneration. Ordinary hover through the extracted surface can reach the
original source feature. A downstream surface Fillet uses the destination-local
input and applies the destination placement exactly once to its complete
authored preview wire.

Shell format, document extensions, and start-template structure are unchanged.
Parameters/identities remain in `.prtz`, with no required sidecars.

Models compare hollow boxes and opening combinations with independent wall volumes.
They also cover cylinders/spheres, source changes, history boundaries, Body separation,
empty inputs, invalid references/dimensions, locks, atomic errors, Undo/Redo, saving,
and fresh calculation. Actual CLI/GUI adds creation/editing, OK/Cancel, and opening-face removal.

### Spherical-input defect

New geometry tests and actual CLI reproduced identity collisions for a closed spherical
Shell. Sphere intentionally does not persist OCCT seams/poles as ZIMA edges/points,
but Shell derived identities for them from one adjacent face, producing identical keys.

Shell calculation now recognizes these helper elements of smooth spherical surfaces
and creates no new entities for them. It preserves previous references and still
checks actual faces/edges/vertices for completeness/uniqueness. This is not a general
exception for other singularities, such as cone apexes. Other Booleans are unchanged.
Shell derived-calculation fingerprints have a new version; displaying saved documents
does not trigger regeneration.

First related run passed **10/12** (65.00 s): model tests found the sphere defect;
a process fixture incorrectly converted a Unicode path through the system code page.
Process preparation now passes UTF-8 like other CLI tests. GUI Shell creation/editing
already passed. Logs: `build/shell-command-full-build.log`,
`build/shell-command-related-tests.log`, `build/shell-sphere-probe.log`.

After repair, complete model test passed **1/1** (0.75 s):
`build/shell-command-curved-build.log`, `build/shell-command-curved-tests.log`.
It covers two hollow-sphere radii, exact volume/face identities after saving, Shell
after two vertical fillets with independent volume. At that checkpoint,
disconnected solids were rejected; the current multi-solid behavior above
supersedes that restriction. Added open-hemisphere test passed **1/1** (0.78 s):
`build/shell-command-rim-build.log`, `build/shell-command-rim-tests.log`.
Volume matches R10/R9 hemisphere difference, and both actual circular rims remain
referenceable. Production code was unchanged between these runs.

Final build of both programs/all tests passed. Full suite **98/98** succeeded
(463.81 s), without reruns: `build/shell-command-final-build.log`,
`build/shell-command-full-tests.log`. Coverage includes corrected actual CLI in an
accented directory, GUI creation/editing, geometry, body history, Assemblies, drawings,
Sketcher, translations, and native saving. Catalog: **187 commands**. Fillet/Chamfer
is next at this stage; overall coverage still has open rows.
