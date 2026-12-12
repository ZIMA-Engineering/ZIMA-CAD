# History cursor as a calculation boundary

## Confirmed defect

The active Body cursor currently selects a visible retained boundary, but
`BodyHistoryGraph::compile` still emits all authored operations. Direct dimension
confirmation also omitted the owning feature's edit boundary. On the immutable
clean Skeleton, changing 25 to 20 mm calculated 105 operations in 82.288 seconds;
with the cursor before the owning feature it still calculated 105 operations
in 101.464 seconds. These are native commit timings, excluding GUI refresh.

The separate inline scheduling fix supplies the owning feature through the
existing dependency-owner map. Its native comparison takes 27.036 seconds and
26 operations. An actual GUI confirmation takes 37.178 seconds and 26 operations.
Neither result establishes the requested single-digit target.

## Required behavior

- The cursor selects actual calculated history, including reference preparation.
  Future definitions remain authored but do not participate in material or
  reference evaluation while rolled back.
- Editing a definition strictly after the cursor changes that definition and
  its own Sketch constraints only. An unchanged visible prefix requires no
  solid calculation.
- Editing before the cursor recalculates only affected geometry up to the
  cursor. Moving forward evaluates newly exposed steps in dependency order.
- Moving backward reuses the exact valid input where available. It must not
  replay later features merely to obtain an earlier display packet.
- Future Fillets, Chamfers and dependent profiles retain authored reference
  identities and last valid frames. Temporary rollback is not source deletion.
  Real loss of an edge after forward evaluation remains an explicit unresolved
  reference, never an automatic substitution of another edge.
- Independent Body context and Assembly occurrence ownership remain intact.
  Explicit Regenerate respects the selected calculation boundary.

## Approved native persistence boundary

The current Part writer requires a calculated result for every authored
operation and checks every prefix fingerprint. The reader enforces the same
count. It is unsafe to label an old final body or empty placeholders as a newly
calculated result. Discarding all calculated data would lose the displayed
rollback state on ordinary native reopening.

The user approved this scope on 2026-12-12. Part payload version 85 (outer native
version 62) adds `calculated_scope` alongside the complete authored history and
the exact calculated packet. A partial packet records its operation count and
last owner; a complete or absent packet uses null. The reader validates the
scope, count, owner and every evaluated prefix fingerprint. Native extensions
and authored IDs are unchanged. Assembly and Drawing formats do not change as
part of this implementation.

Use explicit conversion from the currently supported
versions: existing complete caches receive the complete scope; absent caches
remain absent. Older supported documents retain their authored cursor and
definitions. Do not reinterpret a complete saved result as a partial one.
Opening never overwrites a file; saving writes the new version.

## Affected assets and verification

- Regenerate both Part, Skeleton and part-based Tool start templates in
  `config/templates`. Verify new-document creation and active Body commands.
- Audit factory Part-based library assets for nonterminal cursors; recalculate
  and convert affected assets with the native implementation. End-of-history
  assets use the explicit complete-scope conversion without geometry changes.
- Test immutable released version-9 fixtures and subsequent supported versions,
  full and partial caches, no cache, source dependencies and native round trips.
- Test zero, middle and terminal cursors; successive forward/backward movement;
  edits before/at/after the cursor; unchanged prefix operation counts; exact
  geometry, side/reference identities, Undo/Redo and save/reopen.
- Include real Fillet/Chamfer dependencies, missing-reference repair, multiple
  Bodies and independent passive context. Check real Tree cursor movement and
  direct dimension confirmation in the GUI.
- Reproduce the clean Skeleton's actual 25-to-20 inline edit before Tažení001,
  then restore the cursor to the end and compare the final exact geometry with
  an ordinary complete calculation.

The inline scheduling fix is independent of this persistence extension. Neither
change modifies the protected placement solver.

## Implemented development scope

The first calculation projection supports one ordinary material Body, including
the measured Skeleton. A private calculation document contains only the prefix;
the live document keeps all future definitions, references and last valid frames.
Cursor movement publishes the actual prefix packet. A deferred parameter edit
with an identical validated prefix commits metadata without material evaluation.
Explicit Regenerate follows the same scope and an unchanged result creates no
Undo step. Advancing evaluates the exposed history in its existing dependency
order. Calculation does not use display triangles as reference definitions.

Multiple Bodies, Body booleans, derived/linked/scaled Bodies, construction
definitions, Body properties, removed-reference states, relations, sections,
saved measurements, flexibility and generated Sheet/compound ownership retain
the established complete-document path. They need a separately verified scope
projection; this development build does not claim general rollback support for
those configurations. In particular global relation outputs must not be lost
when a private prefix is published, nor may deferred analysis references be
resolved against missing future geometry. The projection deliberately declines
those configurations instead of silently publishing incomplete metadata.

## Verification completed on Windows

- Native regression suites: edited placement input, model calculation, history
  deletion, format contracts, modeled threads and pulley conversion pass.
- Cursor zero/middle/end, repeated deferred edits, edits before the cursor,
  regeneration, Undo/Redo, save/reopen, Save As and malformed scope rejection
  pass in native fixtures. ZIMA and OCCT Fillets retain independently compared
  volume, exact curve/surface references, oriented mesh corners and stable IDs
  after forward evaluation. Indexed versus unindexed mesh storage is compared
  by actual triangle corners, not byte packing.
- The real GUI Tree drag before Tažení 001 takes 2.017 s. Actual displayed
  dimension confirmation 25 to 20 mm takes 0.326 s and zero material operations.
  GUI Undo/Redo and save/reopen pass. The native confirmation takes 0.045 s.
- Cold forward evaluation after partial native reopening takes 34.894 s,
  evaluates 26 operations and restores all 34 boundaries without errors.
  This is not a single-digit full regeneration result.
- All six mm/in Part, Skeleton and Tool start templates were converted with
  the native implementation. Actual GUI new-document creation, active Body
  command availability, unit selection and save/reopen pass for all three types
  in both units.
- Factory inventory has 1,577 Part-based assets and no nonterminal Body cursors.
  All 1,561 supported non-Tool assets in the readback run pass native roundtrip;
  source hashes are unchanged. Tool templates were tested separately. Thirteen
  outer-version-58 website assets precede supported version 9 and were excluded,
  rather than silently converted. Factory complete-cache assets need no geometry
  regeneration for the new null/full scope.
- Localization review finds no changed application-visible strings. Static
  INI-plus-JSON catalog validation passes all five languages: 6,136 source
  messages, 979 named messages and 5,747 production translation calls.

Evidence resides under `build/verification/history-cursor-format-1212`,
`build/verification/skeleton-cursor-inline2-1212`,
`build/verification/cursor-start-templates-{mm,in}-1212` and
`build/verification/skeleton-hang-1211/history-cursor-roundtrip-1212.*`.
The tests do not establish exhaustive Sketcher drag/dimension coverage, missing
edge repair, Chamfers, the excluded multi-Body/global-definition configurations,
or an independent full fresh-geometry comparison of the entire changed Skeleton.
Those remain explicitly open; no Sketcher solving or placement equations changed.
Linux execution has not been performed. This is a local development milestone,
not an accepted release package.
