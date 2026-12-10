# Shared Assembly source geometry and occurrence transforms

Status: implementation in progress, 2026-12-06. No release binary is promoted.

## Bounded parallel native source reads

Hydration now reads at most four independent closed Parts concurrently, without
reading ahead across a subassembly traversal. Live-source resolution, read-byte
capture, ordered result consumption and ownership callbacks stay on the caller.
Only private native parsing and component-source preparation run on workers;
no model regeneration, precision change or native format change is involved.
The diagnostic `ZIMA_NATIVE_SOURCE_READ_THREADS=1` runs the same path serially.
Source timing totals are sums across workers, not wall-clock critical paths.

The new native matrix proves identical complete scenes and authored definitions
with one/four readers, shared repeated sources, nested ownership, missing files,
unsaved open-source precedence over corrupt disk data, callback thread/order,
deterministic first error and native read-capture invalidation. Assembly,
Workspace and import contracts pass (3.30 s total; `native-read-contracts.log`).

The same Release executable was measured in four/one/four order on the large
fixture. SHA-256: `512b8e2775cf949420caf7d0fb773cc00ed52891dc0d8183041f0fc670aa0a1a`.
Logs: `assembly-read-four-20261206-v1`, `assembly-read-one-20261206-v1`,
`assembly-read-four-20261206-v2` under `build/verification`.

| Complete operation | Four readers, first | One reader | Four readers, repeat |
| --- | ---: | ---: | ---: |
| Open to first usable frame | 30.660 s | 34.945 s | 27.342 s |
| Reopen saved Assembly | 29.371 s | 35.311 s | 30.347 s |
| Save attached Sketch | 2.127 s | 1.942 s | 1.985 s |
| Save unchanged | 0.184 s | 0.175 s | 0.156 s |
| Source hydration on reopen | 12.132 s | 16.739 s | 12.429 s |

All three full GUI workflows pass exact Sketch/reference, material, Undo/Redo
and native reopen assertions. Save performs no geometry evaluation, reference
rebuild or GPU upload. Reopening improves by 14–17% in this small repeated
sample; it is not a cold-disk or cross-machine guarantee. The first serial open
may overlap the preceding verifier's final process retirement; use the isolated
reopen comparisons for the main conclusion. Linux execution remains pending.

## Complete Save and reopening comparison

The serial GUI runs `assembly-save-baseline-20261206-v1` and
`assembly-save-current-20261206-v1` both pass. Each uses its own disposable root
file, creates a Sketch attached to an actual visible face, checks Undo/Redo,
saves twice, closes, reopens and compares the authored Sketch/reference and
unchanged material. Measurements include presentation/event processing.

| Complete operation | Baseline | Current |
| --- | ---: | ---: |
| Open to first usable frame | 38.333 s | 32.575 s |
| Open Sketch feature Properties | 0.864 s | 0.774 s |
| Save after the attached Sketch | 2.334 s | 2.020 s |
| Save unchanged | 0.182 s | 0.180 s |
| Reopen saved Assembly | 40.518 s | 35.566 s |

Both saved files contain 24,168 bytes (5,602 bytes before the added definition).
Both Save operations report zero history evaluations, reference rebuilds, scene
publications and GPU mesh uploads. The current executable SHA-256 is
`f80a905aede3e7bb362541c2fc8a2a3db716b796b795c6fd5e49b9e99de7f684`.
Baseline hash and machine/fixture are recorded below. This pair demonstrates
correct complete Save/reopen behavior, not a stable opening speedup: the earlier
pair had the opposite timing order. Cache/scheduling variance and remaining
redundant presentation preparation require further measurement.

## Approved scope

The user approved using immutable Part geometry with occurrence transforms to
improve complete Assembly opening, saving, feature/Sketch placement and component
insertion/placement. Own Assembly sketches, datums and historical subtractive
results retain their ownership. Source revisions remain authoritative; changed
source data invalidate reuse. Ordinary whole-component selection is unchanged.
Coincident faces retain separate occurrence identities and the ordinary RMB
candidate cycle. Hiding a foreground occurrence reveals the next visible source.

The native Assembly file already stores ordinary components as native-source
references and placements. It does not duplicate their material geometry.
Therefore this work must measure preparation before Save, not promise another
reduction in ordinary Assembly file size. No native format change is introduced.

## Existing cost and first implementation boundary

`BodySnapshot` already shares immutable source data. Its composed-scene form
retains child snapshots and local references without a flattened component scene.
However, most initial source hydration and insertion callers used the eager
default. The default now retains the composed form. Existing eager construction
remains an explicit comparison/consumer option; output contracts are unchanged.
The original Assembly native matrix passes, including added assertions that
hidden/suppressed publication and ordinary Save do not flatten source geometry.

`ReferenceInstanceIndex` retains source-local reference packets and one native
lookup per distinct packet. Repeated occurrences contain paths and placement
chains. Selection copies and transforms only the requested supports, using the
existing occurrence transformation and analytic-surface conversion. Original
operation order is retained to permit bitwise comparisons with a flat oracle.
Synthetic midpoints are derived after transformation through the existing exact
curve implementation. This index replaces the temporary full-Assembly carrier
inside selected native reference preparation. Command/View integration and a
fully instanced render packet are subsequent work, not completed by this change.

The renderer still consumes a flat display packet. No claim is made that all
transformed display copies or GPU uploads have already been eliminated. Retain
useful source-local acceleration data; removing all caches would repeat work.

## Baseline and required checks

Private evidence: `build/verification/instance-scene-baseline-feature.log/.json`
and `instance-scene-baseline-component.log/.json`. Windows Release, real desktop,
ZE0064 private fixture, 1,228,282 display triangles, serial runs, profile output
enabled. Feature run first usable Assembly frame: 31,847.3 ms. Component insertion
ready: 6,366.5 ms; Cancel: 502.997 ms. These are baseline observations, not speedup
claims. Both complete verification runs pass. Changed/unchanged native Save and
reopen are measured separately using the existing disposable Sketch-Save fixture.

The new source-index matrix compares complete selected native geometry with an
independent full scene: nested and repeated Parts, coincident occurrences,
rotated/translating placements, hidden/suppressed occurrences, changed sources
and immutable older snapshots. A representative native probe measures source
load, index preparation, selected supports, full-scene oracle and native Save.
The source-index matrix and the existing Assembly, Workspace, viewer and route
contracts pass (4/4, 5.57 s). The representative native probe passes complete
serialized reference and saved-definition comparisons: 446 shared sources,
1,820 instance records, 48 selected supports; index preparation 4.087 ms,
selection 29.952 ms, full-scene oracle 8,181.8 ms and its selection 63.763 ms.
Native definition-only Save was 11.303 ms / 5,713 bytes. This is not the complete
application Save with physical analysis, dependency handling and screenshots.
Evidence: `build/verification/instance-scene-native-latest.log` and
`instance-scene-native-profile.log`.

The first application run with deferred snapshots passes real face reference
entry and Cancel, but does NOT establish an end-to-end speedup. Opening to the
first usable frame took 39,556.7 ms versus the 31,847.3 ms baseline. Native source
reading fell from 22,771.6 to 19,085.4 ms, while deferred flattening still occurs
in presentation, and annotation preparation also took longer. Feature opening
was 682–783 ms, Cancel 259 ms with no geometry calculation or GPU mesh upload.
Keep the local development launcher on the previously verified binary. The
remaining flat display and command reference consumers need integration before
this can be promoted as the requested Assembly performance improvement.

The visible picker previously required exactly equal floating-point ray depths
to retain two coincident faces. Different triangulations can differ by a few
rounding units. The candidate uses an explicit display-depth tie of the greater
of 1e-9 model units and 64 double rounding units at the ray's coordinate/depth
scale, converted to ray parameter units. It preserves exact CAD geometry and
solver tolerances. Added native and actual mouse tests cover coincident faces,
a separate rear layer, RMB cycling, LMB confirmation, hiding and both projections.
The new native and actual mouse checks pass in the four-target run above.
The additional mixed-candidate order check also passes with the viewer and
route gates (2/2, 2.47 s): face-only and mixed cycling retain the same tie order.
Evidence: `build/verification/assembly-visibility-pattern-sketch-checks.log`.

No UI text or translation keys change. Existing error text is reused. Linux has
not been executed. Complete opening/Save/placement timings and all affected
regression checks are required before promotion.
