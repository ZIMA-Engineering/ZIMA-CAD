# Cylindrical slot ZIMA Fillet and preview repair

## Report and scope

The reported `FILLET.prtz` contains a capsule-shaped through-slot in a hollow
cylinder. Its four-edge outer route failed in ZIMA Fillet although OCCT Fillet
accepted it. The lightweight preview also omitted its curved ends. Verification
used an isolated copy; the private original and robot library are not committed.
No document format, placement solver or user-visible text changed in this fix.

## Cause and implementation

- A normal section of the two cylindrical supports has more than one solution.
  Both end solves reused the middle station, allowing one cap to converge to the
  opposite end of the semicircle. Each solve now starts from its own closest
  station on the exact, bounded source curve.
- Adjacent normal-section wedges overlapped at the common curved support.
  Joined support bands now share an exact cylinder/plane boundary at the authored
  vertex. Their envelope retains the analytic contact curves and refined UV
  curves. The closed subtractive cylinder route reuses the established support
  patch replacement path, avoiding a second tangent Boolean intersection that
  could duplicate seams. Existing validity and manifold checks remain active.
- Regular exact-boundary sections no longer construct an unused Boolean cell.
  This removes an additional failure source without changing the selected
  envelope or the limiting construction for collapsed sections.
- The preview's middle seed now uses the actual middle source station and both
  support normals. A semicircle's chord midpoint lies on its support axis and
  cannot identify the correct solution branch.

This remains the ZIMA support-driven algorithm. It does not delegate the feature
to OCCT's Fillet builder or relax the geometric tolerances.

## Verification

Windows Release, OCCT 8.0.1. Local evidence is under
`build/verification/cylindrical-slot-fillet-1209/`.

- A public synthetic fixture covers radii 0.2, 1 and 3 mm, merge tolerances
  1e-7 and 1e-6 mm, and both route orders/directions: **12 cases passed**.
  Every case checks exact BRep/pcurve validity, one solid, two adjacent faces
  per edge, ancestry of every selected edge, at least eight tangent seams,
  seven normal samples per seam, removed material, no material outside the
  original solid, input preservation and order-independent volume.
- Tangent normal error was below 7.6e-8 rad in that matrix. Adaptive volume
  integration at 1e-10 was necessary: fixed quadrature initially reported an
  apparent order difference on equivalent trimmed domains. The adaptive
  forward/reverse difference was below 1.9e-6 mm3. The acceptance tolerance
  remains 1e-4 mm3.
- The reported native model passes R=0.2, 1 and 3 mm, including native save/reopen,
  four owned Fillet faces and eight tangent seams. The largest measured contact
  angle was below 4.3e-6 degrees. All four preview members survive; their largest
  deviation from calculated boundaries is below 5.5e-8 mm before and after
  reopening (`reported-final-*.log`).
- The full existing native Fillet suite passed in 153.692 s, including the new
  matrix, oversized corners, toroidal runouts, tangent bosses, cylindrical ribs,
  oblique routes, mixed material operations and the existing curved-support and
  terminal cases (`full-native-final.log`). The full edge-treatment command suite
  passed in 34.507 s (`full-commands-final.log`). These are measured suite times,
  not a general speedup claim; the suites ran concurrently.
- Private-desktop GUI checks passed: complete preview and source node labels,
  published geometry equality, Cancel and no material calculation during draft
  preview. The final preview run took 6.173 s. Screenshots of preview and the
  calculated result were inspected.
- The GUI edit run passed in 15.404 s: ordinary rounded-face selection and Tree
  synchronization, double-click dimension inspection, three successive radii
  (0.6, 1.4, 1 mm), draft without calculation, Undo/Redo, native reopening,
  unchanged OK without calculation/transaction, and Cancel restoration.
  Evidence: `build/verification/fillet-slot-edit-1209/` and
  `build/verification/fillet-slot-preview-final-1209/`.
- Localization review found no changed UI strings. All five catalogs passed
  validation (6,035 keys, 5,568 source translation calls).

## Limits and follow-up

This finite matrix does not certify every curved support combination. The
separate existing positive-residual toroidal investigation remains outside this
repair. Linux execution is unverified. These checks do not constitute release
acceptance for the pending pulley/format work.

Two mistakenly unfiltered startup invocations also ran the broad startup suite
and encountered a separate failure in its Assembly plane-Flip check. A debugger
localized the unchecked empty row access to `verify_component_references`;
`build/verification/startup-debug-1209/workspace.log` retains the evidence. That
test used selection changes to enter references even though the established
contract consumes one `itemClicked` event. Its fixture now sends actual Tree
mouse clicks, follows the shared right-click candidate cycle for the Z axis,
and checks the pending row before accessing it. Translation-only grips are
correctly absent when no translation freedom remains. Direct bounded dragging
uses the existing distance mate with limits, rather than assigning limits to
coaxiality. The passive higher Assembly has no editable origin row while its
child is active; the owning Assembly origin shortcut is exercised by clicking.

The complete focused component-reference GUI check subsequently passed in
22.021 s (`build/verification/component-reference-owner-1209/results.json`).
It covers repeated plane reversal with geometric checks, origin shortcuts,
axis picking, constrained movement, 1 mm bounded direct dragging, Undo and
Escape restoration, changed-source invalidation, nested activation/insertion,
source tabs, origin visibility and STEP import tabs. No production solver,
placement or selection behavior changed for this test repair. The focused
Fillet checks above remain separate evidence; full release gates are pending.
