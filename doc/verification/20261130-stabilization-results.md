# Post-release stabilization and Mirror symmetry axes

Windows Release verification on 2026-11-30, after public Windows 2026113005.
This implements the [bounded stabilization plan](20261130-stabilization-plan.md)
and [Drawing Mirror-axis request](../DRAWING_MIRROR_SYMMETRY_AXES.md).
The published 2026113005 archive and immutable tag are unchanged.

## Mirror annotation contract

The native test `zima_cpp_mirror_annotation_tests` checks:

- Eighteen combinations of signed plane normals and view scales. Every
  displayed endpoint satisfies the independently checked projected plane
  equation. Axis extent uses the existing model envelope.
- The explicit `1e-8` edge-on angular threshold, including cases on both sides
  of the tolerance. Face-on and oblique planes are unavailable; returning to
  an eligible view recovers the same identity and remembered presentation.
- Source-plane movement, native annotation serialization, saved visibility and
  paper handles. A missing occurrence does not rebind to another occurrence.
- In-Body and whole-Body Mirrors with a translated, rotated owning Body;
  source edits, Undo/Redo, Part save/reopen, suppressed/hidden sources and
  invalid reference state. The assertions compare plane normals and signed
  distances, not an arbitrary tangential point chosen on the same plane.
- Repeated rotated Part occurrences, Assembly-owned component Mirrors and
  nested Assembly transforms, with exact source/owner/occurrence identities.
- No solid calculation or document mutation during annotation queries.

`verify_mirror_axis_ui`, included in the full Show/Erase GUI contract, uses
real Qt mouse events on a native Mirror fixture. It checks View picking,
Show/Erase preview and Cancel, unchanged OK, visibility Undo/Redo, screen and
print rendering, PDF creation, native Drawing save/reopen, five translated
labels and live Light/Dark/Light changes. Source revisions and solid-calculation
counts remain unchanged. Czech dark and English light captures were inspected.
The final full Show/Erase GUI rerun, including the live-theme contrast checks,
passed in 16.35 seconds.

The new plane packet is transient. Existing Axis persistence, projection,
picking, finite extent and printing are reused. There is no native format,
start-template, factory-model or shared-placement contract change.

## Sketch test investigation

The pre-existing failure recorded in
[the bend-note verification](20261130-bend-note-leaders.md) was reproduced before
editing. The test read the saved Part/Assembly while Sketch Properties still
owned a private draft, then incorrectly expected Text OK to have published that
draft. Product behavior was correct; no Sketcher product code was changed.

The test now inspects the active editable draft, explicitly verifies that Save
does not publish it, confirms the owning Sketch Properties, saves and reopens
the committed document. The complete GUI test passed in 61.12 seconds:

- Part and Assembly text OK/Cancel, text orientation/alignment, private
  Undo/Redo, three successive symbol drags and three successive text drags.
- Anchor identity and contour translation, retained reference images,
  View/Tree symbol explosion and Undo/Redo, native commit/save/reopen.
- Twenty-one annotation-dimension cases: symbol/text X, Y and distance;
  reference, unlocked driving and locked driving; fully constrained text.
  Each applicable driving case uses successive values 55, 65 and 45, with
  repeated real mouse dragging and independent geometric checks.
- Pending text in a newly owned Extrusion Sketch is discarded by parent Cancel.

This is the affected annotation matrix, not exhaustive Sketcher coverage.
Reversed selection orders, external support contact sides, trimming and a
fully constrained symbol matrix were not added or claimed by this test-only
correction. No solver, incidence, external-reference or dragging implementation
changed.

## Bounded stabilization evidence

All 25 tests in the native/GUI batch passed in 350.16 seconds. It covers
bending tools, drawing annotations,
Mirror planes, all five translation catalogs, mechanical features and their
Properties, derived-copy queries/commands/GUI, Assembly ownership/presentation,
source refresh and context references. The separate mechanical-copy fixture passed
in 4.59 seconds and exercises all six
Pattern/Mirror by Keyway/Spline/Groove View and Tree combinations on an isolated
copy of the previously supplied SHAFT; the production original is untouched.

The batch includes `mech_{keyway,groove,spline}_tests` and their GUI contracts,
`derived_copy_{command,query}_tests`, both derived-copy GUI contracts,
`assembly_contract_tests`, Assembly refresh/presentation/modes/history-cursor
GUI contracts, `context_reference_{transaction,refresh,geometry}_tests`,
`bending_tools_tests` and its GUI contract, `translations_contract`,
`drawing_annotation_command_tests`, the native Mirror matrix and both Show/Erase
contracts (all names have the `zima_cpp_` prefix). Mechanical tests include
existing-solid references, last-valid-frame retention and reference repair;
Assembly tests include nested immediate-owner activation, unchanged source
packets, explicit regeneration and selection/tab display without solid
recalculation. No product changes in these workstreams were required.

Unchanged sheet-metal behavior also retains the release evidence in
[Windows 3005 acceptance](20261130-windows-3005-public.md): the 15 mandatory sheet
gates, catalogue/manual/per-bend data, exact cylindrical measurement, note
leaders/shelves and factory-model checks. These are reused results, not a claim
that all 1,255 library assets were reloaded during this stabilization round.

Ten preparation-plus-projection samples on each small native Mirror fixture
measured 0.337/0.357/0.417 ms (min/median/max) for in-Body and
0.357/0.385/0.538 ms for whole-Body annotations, with zero solid calculations.
These are fixture observations, not a general speedup claim or a large-Assembly
benchmark. The full native Mirror matrix took 0.28 seconds.

Local logs are under `build/stabilization-20261130/`; screenshots are
`build/mirror-axis-<language>-<theme>.png`, with direct canvas captures in
`build/mirror-axis-canvas-<language>-<theme>.png`. Live-theme verification also
checks rendered contrast at the Mirror axis, after the OpenGL repaint.
All five protected-input hashes (personal settings, bending catalogue,
library index, development launcher and original SHAFT) remain unchanged.
No native Linux execution was performed.
The implementation remains shared C++ with no new platform branches.

## Next work

The agreed next workstream is [gear modeling](../GEAR_MODELING_ROADMAP.md),
beginning with research and spur gears. No gear or Assembly-mechanism code is
part of this change.
