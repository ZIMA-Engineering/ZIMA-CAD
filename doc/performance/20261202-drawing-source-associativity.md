# Drawing source associativity review

## Reproduced defect and correction

An unsaved calculated Part changed from 20 to 30 mm. Explicit Drawing Regenerate
updated its direct Part view, while a view of an already open subassembly kept
the earlier 20 mm geometry and measurement. The private projection workspace
copied the open Assembly's existing occurrence snapshots without first sharing
the current calculated Part data.

DrawingProjection now refreshes source sharing in its private workspace before
reading an Assembly source. It performs this once for the loaded workspace and
invalidates that guard when another native source is loaded. It preserves live
source sessions and their Undo histories; it does not solve mates, regenerate
Assembly-owned operations, or calculate Part material. Projection caches still
require unchanged live generations and native dependency bytes.

Sheet-scale changes that need new section hatching now use the same prepared
DrawingProjection source reader in both the GUI and command host. This avoids
reading stale Assembly occurrence packets through a separate path. Source
preparation remains lazy and is shared by repeated views in the operation.

## Verification

`drawing_associative_assembly_tests.inc` uses one native Part, two distinct
occurrences in a subassembly, a translated parent Assembly and three Drawing
views. Five associative dimensions retain their original curve references and
occurrence paths through three unsaved size changes (30, 14 and 40 mm), source
Undo/Redo, Drawing Undo/Redo, component relocation, native save/reopen and
regeneration with all sources closed. The on-disk Part deliberately remains at
20 mm during the unsaved-edit checks. Every refresh checks unchanged live source
revisions and zero body calculations. Analytical dimension values are checked
independently of rendering.

A follow-up checks both witness origins, not only the dimension value: moving
the second occurrence by (23, 7) mm updates exactly that occurrence in both
Assembly views. The direct Part and the other occurrence remain fixed. These
coordinates survive source relocation Undo/Redo, native Drawing reopen and
closed-source regeneration. The extended native suite passed in 1.02 s
(`build/drawing-associative-witness-gate.log`).

The native Drawing view suite passed in 1.01 s. Its ten small-fixture refreshes
took 3.81–7.25 ms for three views and five dimensions; these are synthetic fixture
observations, not a large-Assembly performance claim.

The actual Drawing Regenerate action is tested for direct Part and nested
Assembly sources in `drawing_clearance_ui.inc`. Each context performs three
source resizes, checks occurrence identity and exact paper clearance, drags the
updated dimension, verifies Undo/Redo, saves and reopens. Both passed in 5.65 s.
Additional dimension commands (9.29 s), model annotations (1.47 s) and Drawing
contracts (2.20 s) passed in the same Windows gate.

The follow-up gate passed all six checks in 67.63 s: native Drawing view and
sheet commands, actual Drawing clearance manipulation, Assembly source refresh,
refresh scope and CAM Body display. Sheet checks include preserved paper hatch
pitch, independent view scale, unchanged source revisions, atomic failure when
a source is unavailable and Undo without reopening that unavailable source.
Evidence: `build/assembly-style-drawing-gates.log`.

Evidence: `build/drawing-associative-assembly-gate.log`,
`build/drawing-associative-gui-gates.log` and the corresponding build logs.
The initial regression failed at the nested view with expected 30 mm and actual
20 mm before the production fix.

Localization review: no user-visible strings changed. Native formats and the
right-to-left sheet/title-block anchoring convention are unchanged. Linux and
the packaged Windows runtime remain unverified. This matrix does not claim
exhaustive coverage of arbitrary source topology replacement, every annotation
kind, or large real-project Drawing refresh latency.
