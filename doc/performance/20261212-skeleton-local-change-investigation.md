# Skeleton: separating changed and unchanged geometry

## Fixture and acceptance target

The requested operation is the Sketch point-to-line dimension
`01a16eab5e0e7ef0929da8eb636220b9`, 25 -> 20 mm, owned by
`01a16eab5e0e7ef0929da8eb63621a10` (history index 8, displayed as
`Tažení 001`). The read-only user Skeleton has SHA-256
`749e60969581a0b9697c0c0274f4ae4223874f00a4234e6456c6e309a2b42a16`.
Experiments use its isolated copy in
`build/verification/skeleton-hang-1211/skeleton-input.prtz`.

The accepted development build before this investigation completes the actual
GUI confirmation in 27.9245 s. Native successive edits 25 -> 20 -> 25 -> 20
take 26.99, 28.13 and 28.90 s. These results do not meet the user's single-digit
target. The earlier multi-minute corruption/recovery defect is a separate,
fixed issue; its private-topology and exact p-curve safeguards must remain.

## Actual change scope

The dimension does not change the whole model. The first eight history outputs
are reused, including four earlier Fillets. However, the edited feature joins
the previously separate material into one solid. The final result is one solid
with 1,176 faces, not a collection of disconnected solids that can simply be
omitted from subsequent Boolean operations.

Comparing complete resolved operation fingerprints before/after the edit found
unchanged requests at indices 13-17, 19, 22-25 and 27-33. This is not sufficient
evidence for skipping those operations: a Mirror also consumes its source's
actual current operand, and a Fillet consumes the changed input edges. For
example, copies 22-24 consume the changed Loft at index 21; copies 27-29 consume
the changed cut at index 26. The fourth later copy is not independent just
because its transform and source ID stayed constant.

One control run took 27.5056 s. Instrumented cumulative phases included 5.85 s
in additive Booleans, 6.12 s in provenance-preserving unification, 3.37 s in
history output publication and 2.07 s in other body Boolean work. The native
operation used 26 material operations and 13 prepared-prefix calls.

## Rejected or unaccepted experiments

All trials used the shared Release C++ implementation, Windows x64, Qt 6.11.0
and OCCT 8.0.1. Product source was restored after the rejected trials; none of
these switches is enabled in the installed application.

| Trial | Native edit time | Finding |
| --- | ---: | --- |
| In-place unification of an already private input | 27.0623 s | Exact ordered output passed; no substantial benefit. |
| Oriented Boolean bounding boxes | 27.0982 s | Exact ordered output passed; no substantial benefit. |
| Same build, ordinary control | 27.5056 s | Exact ordered output passed. |
| Incremental shared Add batching | 28.2764 s | 19 material operations but 28 prefix calls; changed stable edge identities and tessellation. Rejected. |

The batching failure is not only enumeration order. Canonical comparison,
preserving exact coordinates, winding and reference records, found different
intersection-edge keys. A close volume and a valid solid cannot establish
equivalent editable CAD references.

Separate diagnostic validation of the 26 archived boundaries took 3.618 s
with the complete native analyzer. An exact per-face cache required 0.840 s
for keys, 0.862 s for uncached faces and 2.112 s for the still-required native
solid/shell checks. Its total was worse than the complete analyzer. No
validation checks or precision were removed.

Evidence is recorded in `private-geometry-trials-1212.json`,
`shared-batch-results-1212.json`, `validation-reuse-original-1212.log` and
`validation-split-1212.log` under the fixture's verification directory.

## Local Origin output demand

A feature's own authored Origin planes are resolved before its material
result. Their use must not require publication of the preceding complete
material boundary. A candidate removes only the three local XY/XZ/YZ Origin
plane identities from material output demand. References to another feature, another
occurrence, or actual material topology retain the existing demand path. The
shared placement solver and persisted reference definitions are unchanged.

An initial broader diagnostic took 26.2845 s, followed by a 27.1545 s control.
Both passed strict ordered definitions, complete mesh/reference packets,
native B-Rep validity and volume checks. The final product change is narrower:
only the three exact local Origin plane keys are excluded from material demand.

The final 25 -> 20 -> 25 -> 20 sequence takes 26.1720, 27.7975 and 28.3099 s.
Each edit performs 26 material operations and 13 prefix calculations and passes
strict ordered definition, complete mesh/reference, native validity and volume
comparison against the corresponding control state. One later underconstrained
Sketch already moves slightly during repeated ordinary regeneration; comparison
uses corresponding successive states, not an assumed reversible free parameter.
The experiment does not constrain or otherwise change the user's Sketch.

The first edit prepares 76 result meshes instead of 85 in the control. Total
history packet preparation decreases from 3.3702 to 2.8636 s, including meshing
from 1.4230 to 1.0074 s. This is a small reduction in unnecessary publication;
it does not eliminate the downstream material operations.

All eleven focused native regression executables pass. The extended placement
input regression covers references to the feature's own and another feature's
Origin, locked/unlocked Sketch chains and successive edits, with exact output
comparison, constrained drag rejection, Undo/Redo and native save/reopen. An
additional matrix covers XY, XZ and YZ, own/other Origin and three successive
placement offsets (18 cases). It verifies the actual plane equations, stable
reference identities, complete material bounds and volume, and whether the
preceding material boundary is demanded. The shared placement solver is unchanged.

The isolated Windows GUI scenario passes actual dimension editing, return from
Sketch to Properties, confirmation, Undo/Redo and native save/reopen.
Confirmation takes 27.0205 s; the complete scenario takes 100.737 s. Peak working
set is 9.01 GB and sampled private memory is 11.34 GB. This run does not establish
a memory reduction. The single-digit-second target remains unmet.

Evidence under `build/verification/skeleton-hang-1211`:

- `origin-plane-source-1212.json`: source hashes and staged-source equality.
- `native-origin-plane-results-1212.json`: eleven native executable results.
- `origin-plane-results-1212.json`: repeated edits and exact comparisons.
- `origin-plane-publication-phases-1212.json`: output preparation counts/timings.

The GUI record is
`build/verification/skeleton-origin-plane-gui-1212/results.json`.
Tested GUI SHA-256:
`7a966ce8fe199bc247482bd0a7c1df8c11ba7840a5b4481dd12d23ac8586b983`.
Tested CLI SHA-256:
`8bedf3c12b2a555c42117cddabeb8c27987d9a31c446d050e5090177a88058e2`.

Both executables are installed in the two existing local development runtime
directories after verifying that no ZIMA-CAD process was running. Their previous
identical copies are retained once per executable under
`build/verification/before-origin-plane-1212`. Installed hashes and CLI startup
pass; the root `zima-cad.bat` is unchanged. Deployment evidence is
`build/verification/skeleton-hang-1211/origin-plane-deployment-1212.json`.
This is a verified development working snapshot, not a committed or published
release. The original user Skeleton still has the hash recorded above.

## Whole-lifecycle investigation after the last-feature report

The user reported that editing the last Extrusion is also slow, explicit
Regenerate takes about 40 seconds, and the original Loft cannot be highlighted
in the View. These observations invalidate treating the early Sketch edit's
Boolean timings as a complete explanation. The investigation now separates
opening Properties, draft edits, confirmation, regeneration and native reopen.
The subsequent clean-document test below verifies original Loft selection.

The installed GUI was tested on a private Windows desktop without sending
input to the user's application. On the original isolated Skeleton, the last
Extrusion (`01a17f2bf9b9709ab44c97c366e0b77d`, history index 31) opens in
1.568 seconds. Four draft dimension edits take 0.447-0.464 seconds each.
Changing its first Sketch dimension from -365 to -364 and confirming takes
35.408 seconds, including 34.972 seconds in settled calculation. Undo/Redo and
the saved dimension values pass. This does not establish that the saved file
remains editable after opening it again.

The log initially accepts 31 unchanged operation fingerprints. Missing
disposable reference-coverage evidence at boundaries 11, 14, 18, 21, 26 and 31
then requests shorter prefixes. Those requests lose the optional continuation
archive held by the final packet; the first request replays operations 0-10.
This is scheduling/recovery work, not a changed early Sketch definition.

A second GUI run uses the first run's current-format saved file. It fails
while opening Properties with `Materialized history boundary has no geometry`,
after approximately 20.15 seconds of Body-history calculation. The original
input's native version is 60; the resaved copy is version 61. Both retain the
same document identity and 34 history entries. Merely saving with the current
version does not resolve the problem; invalid legacy IDs have not been proven.

A new four-box regression with one face-placement reference reproduces the
same missing-geometry failure without any converted document, Fillet or Loft.
The requested rollback scene was incorrectly allowed to publish only a narrow
reference packet. The candidate explicitly requests a complete terminal body
for rollback materialization and supplies available previous boundaries for
validated reuse. It does not change the placement solver, format or reference
identity. A separate narrow candidate retains the optional continuation when
recovering a shorter reference-output prefix; all existing archive validation
remains in force. Further validation exposed a separate legacy ownership defect,
described below; intermediate speed measurements were not accepted as correct.

Evidence:

- `build/verification/skeleton-last-feature-before-1212/results.json`
- `build/verification/skeleton-last-feature-before-1212/workspace.log`
- `build/verification/skeleton-last-feature-resaved-1212/results.json`
- `build/verification/skeleton-last-feature-resaved-1212/workspace.log`
- `build/verification/skeleton-hang-1211/rollback-baseline-test-1212.log`
- `build/verification/skeleton-hang-1211/legacy-current-format-comparison-1212.json`

## Incomplete legacy continuation and clean-document verification

The older isolated input has intermediate packets containing a BRep but no
face bindings. Some optional continuation frames rely on those packets rather
than carrying their own complete native topology. Restoring one of those frames
previously accepted the material shape without its authored ownership. The last
Extrusion test then produced 24,972 unowned triangles and only five owner groups;
the original Loft had no selectable faces. Recalculating the same definitions
from scratch restored all 34 owner groups and the Loft's 699 triangles.
This establishes an incomplete derived-cache defect, not invalid authored IDs.

The continuation reader now verifies that every restored shape face has a
topology binding before publishing it as live input. Incomplete optional caches
are rejected and ordinary authored calculation rebuilds them. Complete caches
still reuse their validated prefix. A three-box regression reproduces the lost
ownership before the fix and checks all owners, exact volume, full-cache reuse
and incomplete-cache rejection afterward. The native format and authored
reference identities are unchanged. Current saves still follow the existing
final-first policy; this fix does not add persisted per-step history archives.

Two additional lifecycle fixes retain freshly completed physical analysis across
unchanged regeneration and avoid copying an identical Body history repeatedly
when its exact reference packet already proves the requested coverage. The
physical-analysis regression verifies one integration on first analysis, none
on unchanged repetition, and a fresh integration with exact mass and inertia
after a geometry change. It also checks unchanged reference identity and revision.

At the user's request, a new document was built from the **current** project
file, which differs from the older investigation input. Current source SHA-256:
`47911bfe585bd41dd90c1bf6a695b9f1bfdd518c217ca9d20978fc1fbac715e7`.
The ordinary `DocumentCopyIdentity` path assigns a new document ID and rebases
self references. The valid authored feature IDs remain stable. Comparison of all
non-cache persisted fields, after rebasing the document ID, finds only the
intended document-name change. No authored dimension, constraint or history
definition was changed to obtain this clean baseline.

The new document was calculated with **no prior calculated boundaries**, checked
with `BRepCheck_Analyzer`, completed with exact physical analysis, saved and
loaded again. It contains 34 history entries and 34 visible owner groups, zero
unowned triangles, no calculation errors, and the original 25 mm dimension.
Geometry calculation took 43.086 s and physical analysis 27.986 s. These are
one-time full rebuild measurements, not interactive edit timings.

The real `MeshView` mouse test offers and confirms the **original Loft**, not a
mirror. It publishes the same 24 authored preview edges (420 GPU vertices),
shows azure strokes without filled selected faces, and performs zero geometry
calculations or document revisions. This isolated viewport test does not verify
the complete application's Tree synchronization or Loft double-click behavior.

Two application GUI scenarios on private Windows desktops use fresh copies of
the clean document. Both exercise repeated pending dimension edits, actual OK,
two explicit regenerations, Undo/Redo and native save/reopen:

| Complete user operation | Early Sketch 25 -> 20 mm | Last Extrusion -365 -> -364 mm |
| --- | ---: | ---: |
| Open Properties | 0.991 s | 1.201 s |
| Confirm changed definition | 28.512 s | 18.339 s |
| First Regenerate after edit | 21.018 s | 22.365 s |
| Repeat unchanged Regenerate | 2.050 s | 2.252 s |

Both regeneration runs perform zero material operations. The first performs one
exact physical-properties integration; the repeat performs none. Both saved
edited results pass exact solid validity, retain all 34 owner groups, and have
no unowned triangles or calculation errors. Clean native
data therefore repairs selection integrity but does **not** solve interactive
recalculation cost. The single-digit edit target remains unmet. Earlier 17-18 s
last-feature measurements on the legacy input are not accepted as correctness
evidence because those runs lost prefix ownership.

Tested GUI SHA-256:
`a87174a928b95ecf60e71a3c4df6b4f472036541346bf0fff9674133551a7a09`.
Evidence:

- `build/verification/skeleton-hang-1211/clean-skeleton-result-1212.json`
- `build/verification/skeleton-hang-1211/clean-definition-comparison-1212.json`
- `build/verification/skeleton-hang-1211/identity-original-inspect-1212.json`
- `build/verification/skeleton-hang-1211/identity-fresh-current-1212.json`
- `build/verification/skeleton-clean-loft-pick-1212/workspace.log`
- `build/verification/skeleton-clean-25-to-20-1212/results.json`
- `build/verification/skeleton-clean-last-extrusion-1212/results.json`

The clean copy was published as `ZE0176-0101-0000_SKELETON_CLEAN.prtz` beside the
original project file, retaining the 25 mm starting value. Its SHA-256 is
`72f47ff38432ff2b33dcad08920eeafd7b6217fa3394fbf807a52e3f6c19c575`.
The original's hash remains unchanged. Measurements and edits ran on private
verification copies. Publication evidence is
`build/verification/skeleton-hang-1211/clean-publication-1212.json`.

All five final native suites pass: history deletion/continuation, model
calculation, projection history, physical properties and edited placement input.
The latter includes the previous multi-plane reference/offset regression matrix.
The new GUI coverage is limited to the two stated existing driving dimensions,
successive pending edits, confirmation, regeneration and Undo/Redo/save/reopen.
It does not establish a new exhaustive Sketcher dimension-kind/drag matrix;
the constraint solver itself was not changed. The installed-runtime check
additionally opens the clean copy, repeats pending last-Extrusion dimension
edits and cancels without changing the document.

The verified GUI and CLI were installed in both existing local development
runtime directories after confirming that no application process was running.
Previous executables remain under `build/verification/before-clean-skeleton-1212`.
The normal root `zima-cad.bat` is unchanged. The installed GUI contract and CLI
startup command pass. CLI SHA-256:
`5f278e92e370e3ef220452599db0bbf7922fb62b46ceff8c5cf0c51a6ad40445`.
The CLI post-link deployment encountered locked Qt DLLs during native tests;
the existing Core, Gui and OpenGL DLL hashes match the pinned Qt SDK exactly.
No dependency version was changed. Additional evidence:

- `build/verification/skeleton-hang-1211/clean-native-results-1212.json`
- `build/verification/skeleton-hang-1211/identity-clean-after-25-to-20-1212.json`
- `build/verification/skeleton-hang-1211/identity-clean-after-last-extrusion-1212.json`
- `build/verification/skeleton-hang-1211/clean-fix-source-1212.json`
- `build/verification/skeleton-hang-1211/clean-deployment-1212.json`
- `build/verification/skeleton-hang-1211/clean-installed-cli-1212.json`
- `build/verification/skeleton-clean-installed-1212/results.json`

This remains a verified development working snapshot, not a committed or
published Windows release. Linux execution has not been performed.

## Earlier kernel-level bottleneck

The measured cost is now dominated by rebuilding and unifying a common Body,
including untouched regions, for successive operations. A larger improvement
requires proving which actual topology and intersection results remain valid,
then reusing those results while preserving the complete reference ancestry.
Unchanged operation parameters, close volume, spatially similar tessellation
or fewer history calls are insufficient validity guards. No local-topology
reuse algorithm is claimed to be implemented by the Origin-demand change.

Localization review: no application-visible text was added or changed. All
development prose and diagnostic assertions are English. Linux execution has
not been performed. No new release or speed claim for large Assemblies follows
from this Skeleton investigation.

## Direct dimension confirmation and the actual history cursor

The user's subsequent reproduction identified a different entry point: direct
confirmation of the displayed Sketch dimension, not the earlier Properties
preview path. On the immutable clean fixture, 25 to 20 mm took 82.288 s and
105 material operations. Moving Insert here before Tažení 001 still took
101.464 s and 105 operations because the cursor only selected the displayed
boundary. Inline parameter confirmation also lacked its owning edit boundary.

Supplying that boundary through the existing dependency-owner mapping reduced
the native commit to 27.036 s / 26 operations and actual GUI confirmation to
37.178 s / 26 operations. This is measured scheduling improvement, not the
requested single-digit full-model result.

After the user's explicit format approval, Part payload 85 / native outer 62
can retain the entire authored history with a validated exact calculated prefix.
For the supported single material Body path, calculation projects only that
prefix and publishes its resolved definitions back without deleting the tail.
The detailed scope, exclusions and verification are recorded in
[History cursor as a calculation boundary](../design/20261212-history-cursor-calculation.md).

| Operation | Measured time | Material operations |
| --- | ---: | ---: |
| Actual GUI Tree drag before Tažení 001 | 2.017 s | prefix preparation |
| Actual GUI dimension confirmation 25 to 20 behind that cursor | 0.326 s | 0 |
| Native deferred dimension commit | 0.045 s | 0 |
| Cold forward to the end after partial native reopening with 20 mm | 34.894 s | 26 |
| Forward to the end without any dimension change, first pass | 37.331 s | 27 |
| Backward and forward again, still no dimension change | 41.088 s | 26 |

The unchanged forward measurements use the same process and kernel sequentially,
with no simultaneous geometry benchmark. Setup and backward cursor movement are
excluded from forward times. All 34 boundaries are restored without calculation
errors. These results identify a separate remaining cost: discarded/deferred
history is evaluated again even when its authored inputs have not changed.
Retaining reusable future results with explicit input, topology and reference
validity is a next optimization, not an implemented claim. Mere operation names,
unchanged feature parameters or similar tessellation do not prove that reuse is
valid after an upstream change.

Evidence: `build/verification/history-cursor-format-1212/unchanged-boundary.*`,
`build/verification/skeleton-cursor-inline2-1212`, and
`build/verification/skeleton-hang-1211/history-cursor-roundtrip-1212.*`.
Final native edited-placement, model-calculation and history-deletion suites
also pass after guarding unsupported global-definition projections. New source
adds no localized UI text; the five merged catalogs and production translation
call coverage pass. Linux remains unverified.

The local GUI and CLI plus six verified start templates are installed in the
existing development paths; previous files and their hashes are retained under
`build/verification/history-cursor-format-1212/before-install`. The root launcher
is unchanged. This is a development snapshot, not a committed release. The
deployment record is `build/verification/history-cursor-format-1212/deployment.json`.

The installed GUI was tested again through actual Tree drag, displayed dimension
confirmation, Undo/Redo and native save/reopen: all pass. This run measures
2.021 s for rollback and 0.287 s / zero material operations for confirmation.
Its complete verification harness takes 65.341 s including opening, saving and
exact physical analysis; that total is not the dimension interaction latency.
The installed CLI `documents` startup command also passes. Evidence is
`build/verification/skeleton-cursor-installed-1212` and
`build/verification/history-cursor-format-1212/installed-cli.json`.
GUI SHA-256: `ecc4e0610b7168e5e5ec58fbc80666a862d4e28e9ca0f5740b8b4e0c617f843d`.
CLI SHA-256: `18139003bd4eaa960b65e7b9d322e3b82e81dc7b3bdb98f5663ceda983fdca4d`.
