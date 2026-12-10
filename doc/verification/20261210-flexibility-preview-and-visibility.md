# Flexibility Properties preview, layout and Point visibility

Date: 2026-12-10

## Behavior and lifecycle

The requested Try action uses the pending Flexibility definition with the same
prepared native evaluator and purple View control as the existing saved-definition
preview. It does not insert a definition or an Undo transaction. Ending the test,
changing a pending value, returning to reference entry, Cancel and dialog closure
retire the disposable deformation and restore the nominal scene. OK remains the
only definition commit. The controller checks the source generation and editing
context; unrelated geometry is retained in the preview packet.

Try currently supports a Part opened in its own tab, matching the existing
preview scope. An activated Part inside an Assembly has a disabled Try action
with a localized explanation. Assembly mechanism playback is unchanged.

Upper form rows remain anchored, numeric controls retain a compact width, and
the lower region table receives additional height without changing row heights.
The role column is sized from its localized combo-box contents. End preview
uses the existing `dialog-cancel` resource, replacing an unavailable icon name.

Standalone construction Points, including both spring attachments, now obey
the Points display category for their markers, labels and ordinary picking.
Explicit point-reference entry and independent inspection can still expose
them without changing that category switch. The shared helper is used by
painting and picking. The change is limited to the exact `point` semantic key;
active Sketch points, axis endpoints and the purple preview grip retain their
separate presentation contracts.

No native format, geometry equation, protected container-placement solver or
persisted selection identity changes. All new/changed UI text is translated in
Czech, English, German, French and Russian.

## Leaf teaching example

`SPRING-LEAF-RIGID-ENDS.prtz` now references the exact XZ origin plane, so it bends
through the leaf thickness. The native maintenance tool changes only the
Flexibility definition and checks all other serialized authored data unchanged.
The generator uses the same plane. All five guide descriptions and generated
pages explain it.

The native check covers 6,480 vertices at both signed limits, their midpoint
and zero. Independent equations check the deformation, and every vertex retains
its world Y coordinate within `1e-8 mm`. Save/reopen and cold explicit regeneration
retain the definition and material: volume `7840 mm^3`, density
`0.00000785 kg/mm^3`, physical mass `0.061544 kg` and the published mass parameter.

The corrected file SHA-256 is
`df9f6d33f9635a4d1ab88b76bbf56bffae77908e2db9f480486470188632960d`.
The original is retained locally in the verification directory. No open user
document is replaced in memory.

## Development verification

- Native example repair, persisted reopening and cold regeneration:
  `build/verification/leaf-example-xz-1210.log`, passed.
- Actual corrected library Part in the GUI:
  `build/verification/flexibility-xz-library-ui2-1210/results.json`, passed in
  `5.538 s`. Three mouse-driven sweeps reach the authored limit, match the
  native oracle, restore the nominal shape with Escape and retain GPU buffers.
  The deformed sample capture was inspected. Endpoint-based Sketch entry and
  Cancel retain native data. The leaf fixture projects signed angular samples
  across the one-degree manual increment instead of assuming fixed pixel
  offsets always change the angle. This changes test input, not motion behavior.
- Windows GUI matrix on an isolated desktop:
  `build/verification/flexibility-ui-verified-1210/results.json`, passed in
  `53.655 s`, executable SHA-256
  `1986c8218178213994cad0815b3c17ec24d0eb964c7d0aa2f8df29ca2b86d888`.
  Covers all five languages, creation and editing, pending axial/leaf preview,
  actual control dragging, native-coordinate oracle, ending/restarting the test,
  edited-limit invalidation, Cancel, unchanged numeric confirmation, ordinary
  preview exit, reference replacement, independent inspection, Family bounds,
  Undo/Redo, save/reopen, failed confirmation and repeated flexible mechanisms.
  Hidden attachment entry uses actual View clicks and the ordinary candidate
  cycle when solid endpoints overlap the datum Point. Inspection retains the
  unchecked Points action. Pixel comparisons verify that hiding attachments is
  equivalent to removing their display markers, including labels, and that
  showing Points restores the original pixels.
- Resizing checks fixed upper-row placement, numeric width, fixed row heights,
  a growing lower viewport and untruncated localized role choices. A Czech
  capture was visually inspected; light/dark transitions are exercised.
- Localization catalogs: `6046` merged keys and `5581` source calls, all five
  languages passed (`flexibility-ui-final-localization-1210.json`).
- The established `www/build.py` and `www/check.py` pass: `952` HTML pages,
  `27452` local references and `2279` exact public/runtime files. The manifest
  also refreshes the three spring-model hashes left stale by the previous
  native factory conversion; their bytes are not converted by the site builder.

These are focused development checks, not signed-package acceptance or a
physical force/stress analysis. The final immutable Windows package must run
its release gates, the expanded Flexibility matrix and the corrected library
example. Linux execution and nested-Part Try interaction remain unverified;
the latter is intentionally unavailable rather than a second preview path.
