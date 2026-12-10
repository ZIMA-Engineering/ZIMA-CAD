# Sketch roles and Drawing annotation selection

Status: verified changes and explicit limits, Windows, 2026-12-02; release scope
clarified on 2026-12-04. This record does not certify the complete release.
Linux execution remains unverified.

## Sketch role contract

The context actions use the distinct short names Profile, Construction and
Centerline in all five languages. Construction is purple dashed geometry;
Centerline is green dash-dot geometry in the active Sketcher. Ordinary Profile
curves retain their continuous stroke. Model/Drawing axis colours are unchanged.
Selected and hovered geometry retains the established interaction presentation.
The menu shows the destination stroke icon and supports one atomic conversion
of a rectangular View selection. A menu callback may refresh the scene, so its
candidate must not be a reference into the replaced selection storage.

| Check | Result and scope |
| --- | --- |
| Native role combinations | 144 passed: three roles on each support, both orders, four rotations, ordinary and virtual corner paths. Mixed roles reject atomically. Batch changes evaluate the final roles of both supports. |
| Existing native curve Fillet matrix | 400 passed in 12.63 s: five curve families, order, rotation and reflection, radius/diameter driving and reference dimensions, locked/unlocked edits, repeated centre drags, fixed geometry, coordinate dimensions, Equal Radius, deletion and native persistence. See the executable assertions for applicable per-case combinations. |
| Active and passive line presentation | Passed in both Light and Dark: ordinary, hovered, confirmed and explicit preview strokes; native segment/circle/arc/ellipse/elliptical arc/spline presentation. |
| Translation and dialog rules | Passed Czech, English, German, French and Russian, including distinct role labels, available icons and the mixed-role Fillet rejection dialog in both selection orders. |
| Batch mouse context actions | Passed six native curve families, retained View selection, one GUI Undo/Redo transaction, single-curve role actions, finite 3D display and persisted visibility. |

Evidence: `build/fillet-role-matrix.log`, `build/fillet-full-matrix.log`,
`build/sketch-roles-focused-gates.log`, `build/drawing-box-sweep-roles-gates.log`.
The first batch GUI attempt lost its View selection; rebuilding candidates from
their stable references after the scene refresh corrected that defect. A later
test incorrectly invoked console Undo while Sketch editing was active; that
entry point intentionally rejects conflicting editing. The corrected test uses
the real enabled Sketch Undo/Redo actions and passes without changing the product
history rules.

The later GUI selection check passed in 7.95 s
(`build/component-filter-cached-paths-gates.log`). Actual Ctrl selection in both
the View and Tree converts a mixed segment/circle/spline group to Construction,
retains all three selected identities, leaves an unselected Arc as Profile, and
verifies Undo/Redo.

Deferred by the user's December 4 release decision: ordinary Fillet provenance
and restoration after a support's role changes, including their persistence and
dimension/drag matrix. For this release an ordinary Fillet remains an independent
native arc with its own role; changing a support's role neither removes the arc
nor restores the trimmed supports. Mixed-role creation remains rejected. The
derived corner-radius operation retains its separate role-consistency behavior.
Existing standalone arcs must not acquire inferred provenance.

The ordinary `fillet_sketch_curves` dependency trace identifies the restoration
scope: Segment endpoint IDs and their H/V constraints; Arc endpoint IDs/angles;
elliptical Arc endpoint IDs/parameters; exact B-spline control IDs, degree, knots,
weights and interpolation mode; and endpoint-bearing Distance/X/Y dimensions.
The command retains old independently referenced points, creates native contact
points and the child Arc, and adds two tangencies. A restoration must preserve
independent later edits instead of restoring a whole historical Sketch snapshot.
Further design must explicitly resolve repeated Fillets on one support, edits
to the trimmed support after creation, deletion/retargeting of its dimensions,
and contacts independently referenced by later geometry. This trace is not an
implementation or a passed restoration test; the persistence extension remains
pending.

## Drawing rectangle selection

The canvas reuses prepared annotation hit paths. Left-to-right rectangles contain
the complete annotation; right-to-left rectangles select intersecting annotations.
Ctrl adds to the annotation selection. Escape cancels the pending rectangle while
preserving the preceding selection. Views remain individually selectable and
cannot join a mixed annotation group. A selected View retains its drag operation;
an empty area inside an unselected View can start the annotation rectangle.
Clicking that area without dragging still selects the individual View.

The focused Windows GUI test passed six mixed entities (two texts, one manual
dimension, one symbol, one model axis and one model construction annotation),
containing/crossing directions, Ctrl, Escape, batch Delete, single Undo/Redo,
native save/reopen and pan/zoom. Both Views retained identity and position. Model
annotations were hidden without deleting their source identities. Selection did
not change the document revision; the complete check invoked no body calculation.

The existing broad Drawing UI test also passed after its former mixed text/View
expectation was updated to the requested exclusive View selection contract.
It still verifies the actual text context menu and preserves the View on Delete.
Combined time: 15.92 s. Evidence: `build/drawing-box-final-gates.log`.
This change adds no user-visible strings or native format fields.

## Sweep checks

The focused oblique profile-frame/mouse circle test and derived rounded-path
station preservation test passed in 8.13 s. Profiles are no longer discarded
merely because their station is a calculated corner endpoint absent from the raw
authored path point list; ownership is checked against the exact route instead.
An invalid pending route retains its owned profile definitions for repair.

The broader Sweep test exposed a use-after-delete in its own verification code:
it queried `isVisible()` on a Properties dialog after flushing deferred deletion.
The crash return address was independently decoded to that QWidget call. A
`QPointer` now guards the test's dialog lifetime; the complete Sweep UI rerun
passed in 24.70 s (`build/sweep-pointer-gate.log`). This is
not evidence that the earlier user-reported intermittent Sketch jump has been
reproduced or fixed. That jump remains unreproduced in the focused tests.
