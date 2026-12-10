# Visible placement references

## Requested scope

The user explicitly requested this experiment for container placement (including
Sketch) and component placement/insertion. It does not change ordinary whole
component selection. Hiding a foreground component must expose the next visible
support. Wire mode offers curves, points and datum helpers, without material
face interiors. Sheet attachment entry retains its existing specialized policy.

## Implementation

- A command-scoped query is reset whenever the selection contract changes.
- Selection filters gate primitive families before intersection/candidate work.
- The existing triangle BVH is traversed near-first. An opaque hit shortens the
  query; covered regions never enter the triangle intersection loop. Dense
  regions acquire a small immutable fine tree lazily. Changed source vertices
  invalidate those trees. A separate complete triangle tree was tested and
  rejected because it increased opening cost without improving query time.
- Only current displayed surface fragments supply face candidates. Original
  untrimmed reference skins are neither occluders nor replacement hit targets.
- Edge/point visibility is checked at the actual primitive position, not at a
  nearby cursor's depth. Equal projected rays reuse their depth within a query.
  The search stops at the first proven blocker before the tested support.
  Nearby queries reuse blocking triangles through bounded projected cells;
  each rejection still requires a ray/triangle intersection. Cell misses,
  capacity limits and perspective-plane crossings fall back to the full BVH.
  This cache lives only for one candidate query.
- Original material vertices are not drawn overlays, even when their stored
  reference packet defaults to `always_visible`. Only their current display
  copies participate. Original material wires likewise do not supply a second,
  untrimmed hit target. Explicit command layers and datum helpers are retained.
- A preferred first face needs only the hit's existing CAD identity. It does not
  prepare generic ownership or original-support metadata. Edge/point alternatives
  are deferred until cycling or rejection of every eligible visible face.
- Candidate-parent deduplication uses indexed identity membership instead of a
  growing linear scan; output order and ordinary selection behavior are retained.
- Fill alpha uses the renderer's inherited material batches. Wire occlusion
  follows the separate material depth pass. Explicit overlay wires and permanent
  datum markers retain their overlay presentation; Wire/Hidden Edges retain
  their drawn rear strokes. Plain Shaded omits undrawn material wires.
- Camera, filter, display mode, style and scene changes cannot retain an old
  visibility result. Cached BVHs/metadata still follow their existing geometry
  publication lifetime.

No reference-solving equations, saved formats, authored geometry, animation,
highlight generator or Undo transactions are changed. Localization review: this
change adds no user-visible strings.

## Verification status

Native fixtures cover repeated overlapping occurrences, nearest face identity,
primitive filters, Wire, plain Shaded, transparency, hide/reveal, stale original
skins, silhouette-adjacent edges, perspective and explicit overlay wires.
The shared View fixture covers mouse hover/RMB/LMB, rejected foreground,
orthographic/perspective display/filter combinations, command exit and scene
replacement. Existing ordinary candidate ordering tests remain enabled.

An initial optimized-build sample on 512 overlapping occurrences measured
prepared full reference queries at 6.692 ms before, 0.088 ms with visible-only
selection, and 0.0036 ms with the face-only query. This deliberately occlusion-heavy
fixture is not a user-visible whole-command timing or a general speedup promise.
The first native, offscreen and Windows desktop mouse tests passed.

## Representative Assembly investigation

The isolated ZE0064 Assembly contains 1,228,282 display triangles, 198,737
display edges and 131,111 points. The comparison uses 28 material-hit positions
in a 1400 x 950 View at DPR 1.5. Each filter has three measured queries per
position after preparation. These are complete ordered View queries, excluding
painting and command-specific exact validation.

The initial witness-cache implementation improved Faces from 12.36 ms median /
27.98 ms p95 to 0.324 / 0.539 ms. All kinds regressed in median from 14.58 to
27.11 ms, despite removing covered candidates. A heavily coincident location
still took approximately 4.85 seconds (previously 20.99 seconds). This version
is **not accepted as a completed performance improvement**.

Replacing original-support membership scans and skipping unused parent offers
alone did not materially improve these results (`visible-reference-assembly-
membership.log`). The retained changes above remove that regression. The final
same-binary comparison below includes the shared deduplication improvement in
both columns; the switch changes only visible reference selection.

| Filter | Previous median / p95 / max (ms) | Visible median / p95 / max (ms) |
| --- | --- | --- |
| All | 12.0676 / 25.1547 / 533.747 | 12.0506 / 21.1626 / 130.366 |
| Faces | 11.3080 / 22.9153 / 394.753 | 0.1300 / 0.2098 / 0.2420 |
| Curves | 11.7282 / 24.7814 / 536.610 | 3.9054 / 9.7203 / 107.228 |
| Points | 11.3864 / 23.2296 / 437.084 | 8.6531 / 10.8716 / 49.5312 |

Evidence: `visible-reference-current-comparison.log/.json`, PASS, 59.08 s
including loading and all comparisons. First frame was 30.20 s. Median All
improvement is negligible; do not claim a uniform speedup. The complete visible
cycle still has a 130 ms worst measured sample. This is separate from preferred
first-face hover and from final command validation/rendering.

## Actual command checks

- `visible-reference-face-direct-sketch.log/.json`: Windows desktop, PASS,
  54.33 s including opening. Feature Sketch creation, exact selected plane,
  first-offer/full-cycle agreement, mouse rectangle creation, OK, Undo and Redo.
  First hover was 183.24 ms including event/render settling (105.42 ms dispatch),
  versus 333 ms / 256 ms before removing generic first-face preparation. These
  are consecutive samples, not a statistically controlled whole-command ratio.
  Subsequent hover dispatches were approximately 20–30 ms. No body calculation,
  material publication or mesh upload occurred during those command steps.
- `visible-reference-filters-cancel.log/.json`: Windows desktop, PASS, 51.12 s
  including opening. All/Faces/Points/Curves/Axes/Planes/Origins preserve the
  eligible identities and command contract. Repeated clear/replacement retains
  the exact source. Cancel restores the camera and material packet, with
  1.39 ms dispatch / 233.28 ms including window/render settling and no material
  calculation or upload. The private Assembly fixture was not saved.
- `visible-reference-component.log/.json`: Windows desktop, PASS, 88.55 s.
  Three target/source Origin-reference pairs, exact placement error below
  4e-14 mm, retained/restored scene identity and Cancel, without material
  calculation. This exercises Tree Origin entry, not large-Assembly mouse
  selection of a component's material face; the shared View matrix covers the
  latter candidate policy separately.
- Native and shared View tests include shared-ray near/far supports, deferred
  RMB/LMB, rejected foreground, 4,096 distinct coincident point identities,
  stale original material, and indexed-versus-linear queries after a source
  change. `visible-reference-face-direct-contracts.log`: 2/2 PASS, 2.56 s.
- Eight established command-layer, annotation, surface placement, feature
  selection, filter, external-face, owned-profile and translation GUI contracts
  pass in `visible-reference-regression-ui.log` (117.69 s).
- Active nested Part: `visible-reference-active-part-screen-ray.log/.json`, PASS,
  49.22 s. The former fixture targeted a covered large triangle and failed to
  find an eligible face under the new policy. The revised fixture independently
  searches ordinary ray hits using the actual orthographic screen ray (including
  its near clip, not just the nominal eye). It skips 30 covered triangles before
  timing the command. Creation/OK/Undo/Redo pass with the same exact plane and
  material packet. First hover dispatch is 4.84 ms at this different visible
  target; do not compare it as a ratio to the root-Assembly target above.
- Standalone Part: `visible-reference-standalone.log/.json`, PASS, 45.80 s
  including the initial Assembly load and opening the Part source. All filters,
  clear/replacement and Cancel pass. Cancel dispatch is 1.17 ms / 211.35 ms with
  settling. This existing Part path republishes its reference presentation on
  clear/replacement and Cancel (one reference rebuild); it performs no body
  calculation or GPU mesh upload. Do not generalize the Assembly's zero
  publication counts to standalone Parts.

Windows and Linux share the implementation; Linux has not been run for this
change. No Sketch solver or dimension/drag behavior was changed; the
rectangle command check above is not a full Sketcher editability matrix.

Evidence: `build/verification/visible-reference-*.log`. No release or local user
launcher has been updated from this experiment.
