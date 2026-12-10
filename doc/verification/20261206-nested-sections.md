# Nested Assembly Sections and presentation groups

Status: focused native/GUI tests pass; dependent checks found follow-up work.

## Scope and lifecycle

Each Assembly occurrence exposes Sections, Mechanisms and Assembly groups in
that order. Sections populate on expansion from the current open source or the
saved source cache. Expanding one occurrence does not expand another occurrence
of the same source, activate an editing document or calculate material.
Mechanisms remain the existing empty future-mode placeholder.

Section edits belong to the active Assembly source. An inactive occurrence's
Section menu offers activation; it cannot edit through its parent. A pending
Section edit captures both source revision/generation and the exact occurrence
path. Switching to another occurrence of the same source invalidates that draft.
This extends the command's ownership guard, not the shared placement solver or
the native file format.

Section geometry and Sketch equations stay in source-local coordinates. The
existing Assembly scene override places the local display into the exact active
occurrence while retaining passive top-level context. Component picking strips
only that occurrence prefix. The active source's cut applies to that occurrence;
its other occurrences retain their ordinary passive display. Returning to the
root restores its own Section presentation. A committed source definition is
shared when editing that source through another occurrence.

Creation and editing use the existing Section Properties and private Sketch
draft. Cancel discards that draft; changed OK uses one ordinary source-document
transaction. The normal parent Assembly and source Part material stay unchanged.
The source Section is saved in its existing native Assembly file.

An empty `sections_for_assembly` result now returns before preparing the complete
occurrence snapshot and component-name table. No consumer existed for that work.
This has not yet been measured as an end-to-end speedup.

## Verification matrix

Native extension in `section_property_command_tests.cpp`: nested source
creation, rejection after switching to a repeated occurrence, unchanged OK,
source/parent ownership, native save/reopen and Undo/Redo.

GUI extension of `assembly_modes_ui_verification.cpp`, through
`nested_sections_ui_verification.inc`, in all five languages:

- Two occurrences of one source; the first translated and rotated by 90 degrees.
- Lazy expansion, group ordering/localization, zero material calculations.
- Creation Cancel, existing Properties, exact source/occurrence ownership.
- Independent mapping `(x,y,z) -> (100-y,30+x,12+z)` for preview and Sketch points.
- Three successive actual mouse drags, local Undo/Redo, unchanged passive copy.
- Sketch finish followed by Properties Cancel, with no source revision change.
- Section OK, half-box clipping equation, source save/reopen and Undo/Redo.

Existing Section native/GUI suites remain required for dimensions, constraints,
external references, drawing output and ordinary Part/root Assembly behavior.
Those suites are separate from the new repeated-occurrence host checks. Do not
claim exhaustive nested Sketch dimension coverage from the free-point test.
Localization reuses existing keys except one occurrence-ownership error, supplied
in Czech, English, German, French and Russian. Linux execution is unverified.

No new binary has been installed or published for this change.

## First Windows results and remaining work

`nested-section-focused-v1.log` passes 4/4 in 39.10 s: native Section ownership
0.22 s, five-language GUI 22.89 s, expanded downstream material 11.50 s and its
GUI 4.46 s. Candidate GUI SHA-256:
`a5bd66e95f993dce0006a6de97bbf988732a8d3362290ed5d705a474f225f313`.
The focused GUI includes actual context-menu owner activation and rejects an
unrelated rename action. Native checks also retain the existing rejection of
nested-Part Section authoring.

Visual inspection found that the second toolbar availability path still
disabled Section creation after saving. That path is corrected; new assertions
cover command availability after Cancel, Undo and Redo and full material after
Undo. Improved captures expand both source groups and frame actual material.
These additions are not verified yet. The initial snapshots did not frame the
group contents sufficiently and are not accepted as final visual evidence.

The enhanced five-language GUI gate subsequently passes in 27.13 s
(`nested-section-ui-v2.log`). It verifies toolbar availability after Cancel,
Undo and Redo and complete material restoration. The new captures show both
occurrences and their source groups. Inspection exposed a further visual defect:
reference validation cleared a valid active Section's green background. The
repair restores it only for valid references, preserving error highlighting;
its additional assertion is pending.

The dependent ordinary Section GUI test still expected a fixed 800-pixel height,
contradicting the accepted shared content-fitting change. Its replacement checks
parent bounds and the absence of unnecessary content scrolling. That assertion
and the remainder of the ordinary Section GUI suite still need to pass.

The ordinary Section GUI now passes in 34.25 s (`section-existing-v3.log`),
including expanded/collapsed numeric placement, Sketch edits and constraints,
references, dimension editing, Undo/Redo, Drawing hatching/PDF and repeated
Assembly components. FORM definition/command/geometry, profile centerlines,
translation coverage and the other native Section gates pass in
`nested-section-dependent-v1.log`. That batch has two failures and is not an
overall pass: the old height assertion, and stale Drawing camera expectations.

The native Section trace test expected the pre-2026-12-04 Top/Left/Right signs.
`git blame` identifies camera alignment commit `46e34e9e07`; production camera
and Section math are unchanged here. Diagnostics show scale 0.5 endpoints
(-9.5, 9.5), exactly the required 2.5 mm half-width plus 7 mm paper margin in
the established +X Top frame. The test now uses that explicit frame, +Y for
Left and -Y for Right. Its quarter-box skin assertion likewise uses x<=0,
y>=0 from the independent +X then +Y cutting path. The corrected native gate
still needs to complete; no tolerance was relaxed.

## Final focused Windows results

`nested-section-final-v5.log` passes all three gates in 59.75 s: native Section
geometry 0.30 s, ordinary Section GUI 32.16 s and five-language Assembly modes
27.24 s. The active valid Tree state assertion passes. English and Russian final
captures were inspected in addition to the earlier Czech/German/French views.

The numeric host matrix adds Distance, DistanceX, DistanceY and Angle, both
endpoint orders and three successive inline edits per case (24 edits). It checks
the independent local equation, stable point identity, private preview ownership,
unchanged passive material and Cancel restoration. The initial test incorrectly
treated projected X/Y input as a signed solver value: the established UI displays
a magnitude and preserves the existing sign on positive entry. The corrected
oracle checks both magnitude and selected sign; production dimension semantics
are unchanged. `nested-section-dimensions-v9.log` passes the complete extended
five-language GUI gate in 29.77 s. The new host matrix covers unlocked driving
linear/angular dimensions and free-point dragging; locked/reference/external
support and fully constrained cases are covered by existing ordinary suites,
not claimed as exhaustive combinations in a nested Section host.
