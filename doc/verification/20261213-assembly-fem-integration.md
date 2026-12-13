# Assembly FEM integration verification — 2026-12-13

## Implementation and source isolation

The Assembly study now integrates source resolution, shared condition editing,
T4/T10 linear static calculation, explicit bonded interfaces, result probing and
native persistence. See the [scope and limits](../development/20261212-assembly-fem-selection-scope.md).
This record supplements the committed meshing and solver foundation checks.

Verification used an isolated FEM-only checkout over `c3d353046`; unrelated
transmission drafts and user configuration/library edits were excluded. MSVC
Release builds use Qt 6.11.0, OCCT 8.0.1 and the pinned Gmsh 4.15.2 build. The fresh
`C:/zcb/v9/fem/verified` build records the compiler's actual localized include
prefix. An earlier experimental build had missing Ninja dependency records and
stale ABI objects; its results were discarded, and the complete application and
native targets were rebuilt in this fresh directory.

## Executed checks

- Seven current native targets passed: Assembly FEM definition, storage,
  operations, sources, calculation adapter, FEM conditions and FEM material.
  The operations/source/condition targets passed again after extending closed
  source generation guards and cut/derived-output rejection.
- Native storage covers the immutable version-9 Assembly fixture, explicit
  42/56 -> 44/58 conversion, malformed-version/field rejection, study and bond
  identity, last valid frames, native save/reopen, Undo/Redo and atomic failure.
- Source/operation checks cover whole Parts, individual final Bodies, consumed
  Boolean inputs, repeated/nested occurrence paths, source/material changes,
  suppression, stale sources, Cancel/unchanged commits, failed confirmation and
  changed closed-file stamps between acknowledgements. Actual native Assembly
  cut and mirrored results without Body mapping are rejected without CAD replay
  or fallback to the uncut source. Pattern exclusion was traced through the same
  mapping requirement, not exercised as a separate authored Pattern fixture.
- The complete Assembly GUI contract passed in 10.04 seconds. Actual mouse
  interactions exercise View/Tree source selection, RMB candidate cycling,
  required bond endpoints, exact cap references, independent inspection,
  reference removal, resizing, Cancel, unchanged OK and middle-button behavior.
  It also checks native reopen and Undo/Redo.
- A two-material bonded Assembly with 2 mm axial segments, E = 1,000 / 2,000 MPa,
  zero Poisson ratio and 10 MPa loading produced 0.03 mm displacement and 10 MPa
  stress through the actual T10 GUI mesh/solve path. That tiny fixture took
  460 ms for mesh/solve and performed no CAD body calculation. Changing an open,
  unsaved source modulus to 2,000 MPa retained its mesh and changed displacement
  to 0.02 mm after solving. These are fixture timings, not production benchmarks.
- Measurement points retain one Body domain. A translated/rotated nested study
  preserves its parent Assembly context, correct result span/frame, source-eye
  frame, probe ownership and GPU mesh reuse at four deformation scales.
- Actual dialogs passed cs/en/de/fr/ru localization. Live Light -> Dark -> Light
  preserves the editor, document revision and CAD calculation count; both theme
  screenshots were visually inspected. Static localization validation passed
  6,155 merged keys and 5,699 production translation calls.
- Existing Part FEM GUI passed in 90.41 seconds, including mechanical and thermal
  operations, pressure, Origin entry, nested result display, animation and MP4
  export. This checks the existing Part path after shared integration changes.
- New Document from converted mm/in templates passed in all five languages
  (64.18 / 45.49 seconds), including active editable context and normal commands.

The first expanded GUI test attempted picking before the 850 ms standard-view
animation ended. Its wait was corrected to reach the final frame. A stale test
session reference after reopening the fixture was also corrected. Neither failed
run was accepted as product verification. Final detailed stdout and log/screenshot
SHA-256 values are recorded in the accompanying evidence JSON. Local logs are
under `build/fem-assembly-1212`; screenshots are in the verification checkout's
`Projects/test` directory.

## Templates, factory assets and protected project

Only the Assembly format changes. Both tracked Assembly templates were converted
using the changed native load/save implementation with exact serialized roundtrip
comparison and unchanged source bytes, then used by the GUI checks above. The
immutable v9 fixture retains SHA-256
`bce579c339d86eb65d470961239d38977a5e82fc93d17b987c40630e31a9510e`.
Factory Part/Drawing data and their formats remain unchanged; full packaged
factory loading remains a release gate.

The historical protected-project path in AGENTS.md is absent. The actual native
project was found under `02-BUSINESS/02-PROJECTS/01-ACTIVE_PROJECTS/`
`ZE-BP202607-TOYOTA-B1/02-CAD`. All five native files (about 55.2 MB) were inventoried
and copied with SHA-256 verification before conversion. Its two Assembly files
were converted and reopened on isolated copies with unchanged definitions and
original bytes. Both contain zero components, so they do not supply a meaningful
Assembly dependency/modeling regression. The three Parts were backed up and
left unchanged; no Part format conversion is involved. Authored dependency and
reference behavior is checked by the native/GUI fixtures above. No protected
original was replaced. Inventory and copies are retained locally under
`build/fem-assembly-1212/protected-project-*`.

## Remaining limits

Linux execution was not performed. Assembly-owned cut and derived Mirror/Pattern
outputs remain unavailable until their result mapping preserves authored Body
identity. Nonlinear/frictional contact, dynamics and Assembly thermal analysis
are outside this implementation. Release acceptance additionally requires an
immutable committed source, required native/GUI gates, packaged factory checks,
archive/signature verification, public download verification and local launcher
promotion; this integration record alone does not claim release publication.
