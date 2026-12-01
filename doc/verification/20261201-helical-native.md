# Native cylindrical helical gear acceptance

## Implementation and scope

Windows Release, MSVC 14.51, Qt 6.11 and OCCT 8.0.1. The existing cylindrical
gear command now accepts a signed helix angle and normal-system inputs. Its
owned blank, tooth-space cut and ordinary circular Pattern remain native history
objects. The cut uses a bounded screw surface about the actual gear Origin,
including translated/rotated placement and both independent axial widths.
The shared placement solver and generic Twist were not modified. Existing
native gear fields already store these inputs; no new native schema field,
required sidecar or template conversion was introduced.

The normal pressure angle and helix angle are read-only dimensions in their
actual local planes. Direct dimension editing remains limited to gear widths.
The pair helper assumes compatible normal geometry, parallel axes and opposite
hands, and changes only the first gear's profile shift. Its algebra is not a
certificate of interference-free operation for every entered pair.

## Checks and evidence

- The independent screw-surface gate passes 48 rational-curve cases, including
  six multi-interval cases, both signs, three scales and transformed axes.
  Position bounds and endpoint derivatives are checked against analytic motion.
- Six native 14-tooth fixtures exercise +/-25 degrees, widths `(7,3)` and
  `(0,10)` mm, and both hands at a translated/rotated Origin. Each produces one
  valid solid, the independently established volume and exact axial limits.
  Native save/reopen and cold regeneration preserve face/edge reference keys,
  authored history and frames. Normal-angle/helix witnesses satisfy independent
  dot-product equations and remain read-only.
- The final research source passes the fixed-center 14/15-tooth pinions against
  the same 40-tooth wheel at 61 mm. Both loaded flanks, 181 phases, five axial
  heights, actual BRep intersections, deliberate interference controls and STEP
  roundtrips are covered. See [the numerical record](20261201-helical-solid-research.md).
- The actual GUI gate passes creation, preview without material calculation,
  fixed-center correction, unchanged OK without calculation, hand/width edits,
  Undo/Redo, regeneration and native persistence. Its existing spur selection,
  placement, width manipulation and Drawing Show/Erase checks also pass.
  `helical-preview.png` and `helical-result.png` were visually inspected.
- Translation coverage, labels and validation pass in all five languages.
  Bending catalogue/editor checks and New Document factory-template checks pass.
  The earlier nine-fixture spur geometry gate passed in 89.81 seconds; compound
  history, Parameters/Relations and drawing contracts also pass.

Final acceptance logs are under `build/helical-20261201`: `surface-test.log`,
`native-tests.log`, `final-gates.log`, `acceptance.log` and
`pair-production-source.log`. Earlier failed test runs remain available. The
failure oracle initially looked for a kernel error in the source-reference map;
the actual cut owns it in `calculation_errors`. The Undo oracle also initially
compared the monotonic dimension-identifier registry, which the shared Undo
contract intentionally retains. These test corrections do not change production
error handling or Undo behavior. The corrected native gate passed in 101.56
seconds; translations passed in 22.54 seconds and compound contracts, including
the excessive-preview guard, in 24.60 seconds. The final GUI rerun passed in
103.80 seconds; all four final gates passed in 252.53 seconds. Concurrent research means these
are observed runtimes, not a serial speedup comparison.

## Limits and protected data

An extreme 8-tooth, 45-degree wheel with widths `(200,100)` mm still fails OCCT
intersection. It must remain an unresolved cut, never accepted as valid gear
material. The regression checks private first failure, cached second unchanged
confirmation, persistence, Undo/Redo and repeatable rejection on regeneration.
The final rerun of this error-lifecycle check passed, including reopening the
stored kernel error and rejecting the same geometry on cold regeneration.

A preview exceeding two million estimated display points reports a capacity
error before narrowing the sample count or allocating large arrays. It does not
reduce preview spacing or change native geometric precision. The new capacity
regression is included in the compound gate.

The user's settings, custom bending catalogue, engineering index and SHAFT file
retain their recorded hashes. The protected Toyota project was not modified.
Linux execution remains unverified. The finite geometry checks are not a
manufacturing-grade certification or a claim about competing CAD products.
Signed packaging, all 1,255 factory native loads, 34 packaged GUI cases and
public-download/updater checks subsequently passed for 2026120101; see
[public acceptance](20261201-windows-0101-public.md). That record also documents
the user's later authorized cleanup of two local trial bending tools.
