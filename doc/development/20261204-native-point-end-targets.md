# Native vertex targets for linear Up To

Status: implemented and verified on Windows for the native and actual GUI
matrices below. The private test executable includes the change; the user's
normal executable and launcher have not been replaced. Linux remains unverified.

## Existing behavior and requested extension

The persisted `EndTargetKind::Point` already represents one point target with an
owner, semantic key and occurrence path. Authored Sketch endpoints and datum
points are supported. The dialog already excludes mixing a point with face
targets. Previously, body vertices were not admitted by the command filter and
the document-side point resolver searched only authored Sketch/datum data.

Workspace target preparation already finds the selected original vertex in the
current calculated reference packet. This is sufficient for selection feedback,
but its cached position cannot define a later material calculation after an
upstream source edit. Resolve the exact native original vertex at that history
boundary, preserving identity rather than freezing its former coordinates.

For unit sweep direction `d`, profile origin `o` and native target point `p`, the
limiting plane is `(x - p) dot d = 0`. Its axial distance is `(p - o) dot d`.
Existing side, symmetry, correction and validity rules still apply. The selected
point need not lie on the sweep axis. This extension does not authorize angular
point targets or new material features in Assemblies.

## Implementation boundary

- Append transient `native_point` / `target_is_point` flags to kernel limit
  requests. Keep the existing persisted point definition; do not introduce a
  document schema, required cache file or inferred face/vertex type.
- Include the new flags in fingerprints only when true, preserving fingerprints
  of existing unrelated operations. Resolve a point only when explicitly typed
  as one; a missing face must never fall back to a similarly named vertex.
- Retain exact original operand vertices and derive the plane with
  `BRep_Tool::Pnt`. Never use display tessellation or stored fallback coordinates
  as the material definition. Missing or ambiguous native identity fails.
- Across Bodies, transfer the exact selected vertex through the same owning
  Body frames as face targets and include its actual source in dependency
  invalidation. Retain the required original ancestry across incremental reuse.
  If a cached prefix lacks it, replay the needed authored history rather than
  substituting a result-topology point or a stale coordinate.
- The direct Add batch currently does not establish this new original-vertex
  retention contract. New native-point consumers and their required producers
  use the ordinary exact history path until batching is separately verified.
  Existing commands with no native-point limits keep their established path.
- Wire Part generation for ordinary, reverse and ordered Feature limits, then
  admit original body vertices through the existing common candidate filter.
  Preserve single-point/face exclusion, the active occurrence, source ownership
  and existing external-reference policy. Do not change shared placement.
- Retain the complete preceding input boundary of a native-point consumer
  during explicit calculation, using the existing output-retention policy.
  Opening unchanged Properties consumes this real input without replaying the
  source. This is derived data in the existing native cache, not a new schema.

## Verification gates

The first kernel matrix deliberately supplies incorrect cached coordinates and
requires the current native point to define the cap. Cover same/cross-Body
references, both sweep directions, symmetry, multiple source edits, incremental
and cold calculation, identity stability and missing-reference rejection.

Before completion, extend coverage to ordered Feature limits, independent two
sides, transformed Bodies, valid original vertices on modified input geometry,
native save/reopen and Undo/Redo. Verify unchanged existing plane/face and authored
point targets. Exercise actual GUI hover/click, target exclusivity, OK/reopen,
source edits and Cancel, including the owning Part inside an Assembly. Record
unverified cases explicitly. Review all user-visible labels/errors in the five
catalogs and measure unchanged command opening/closing where affected.

## Verification record

- `build/native-point-part-checks.log`: 36 native Part combinations passed
  (same/cross-Body, both directions, one side, symmetry, two independent sides,
  corrections 0/+1/-1). Each includes source lengths 7/9/6/8, analytical volume,
  Undo/Redo, explicit regeneration, native save/reopen and an uncached kernel
  rebuild. Same-Body cases assert a complete retained rollback input. Invalid
  vertex replacements leave the definition, revision and calculated cache
  unchanged. Corrected limits retain the existing ordered-kernel error route;
  simple targets retain the preparation-time missing-reference error route.
- `build/native-point-all-limit-checks.log`: the existing full extrusion-limit
  contract passed, including eight new same/cross-Body point cases, exact
  inclined/cylindrical face limits, Thin offsets, corrections and identity.
  New point cases deliberately use false cached coordinates and reject a
  missing vertex rather than calculating from those coordinates.
- `build/native-point-existing-point-checks.log`: existing authored point tests
  passed: 18 result/direction/extent combinations, two unified Feature cases,
  and six endpoint/datum/Point-container cases, with edits and native reopen.
- `build/native-point-expanded-kernel-checks.log`: all eight initial kernel
  cases plus 12 rotated cross-Body cases (45/90 degrees, both directions,
  corrections 0/+1/-1) passed through repeated Body moves and uncached rebuilds.
  Zero resulting length is explicitly rejected. Original vertices remain
  referenceable after later cuts remove them from result topology. Frozen STEP
  source vertices pass same/cross-Body placement edits and fresh regeneration
  after deleting the test's source STEP file; native archives remain sufficient.
- `build/native-point-full-profile-checks.log`: the complete native profile
  command suite passed after the output-retention fix, including existing
  solid/Thin/cut ownership, dimensions, locks, atomic errors and Undo/Redo.
- The first corrected-Feature case exposed an infinite-plane bounding envelope.
  Point-derived planes now seed the same finite support patch convention used
  for datum planes; the exact infinite planar support is extended downstream.
  Native point half-space prechecks defer to the current calculated operand,
  because the stored position cannot validate a changed source.
- `build/native-point-retention-gui-form_point_end_native.out.log`: four actual
  GUI variants passed in `build/verification/tab-2eda6c8d`: datum Point,
  Feature Point, native body vertex, and that vertex in a rotated active Part
  with another passive occurrence of the same source. The common picker rejects
  passive occurrence vertices. Actual clicks persist the exact selected point,
  disable face entry and keep the Part reference local. Cancel, OK, save,
  Undo/Redo and unchanged reopening/OK all pass.
- GUI instrumentation found an initially deferred preceding body causing
  calculation on unchanged opening. The existing output-retention policy now
  retains that boundary during the explicit commit. Final opening/unchanged OK
  counts are zero kernel evaluations and zero document transactions. Small
  fixture opening times are 117.268/126.968/124.114/126.077 ms; close times are
  40.0353/39.9267/38.2896/42.5843 ms. These are complete interaction observations
  with a framebuffer barrier, not large-Assembly measurements or A/B speedups.
- No schema or persisted format change. No new UI strings: existing Point/Face
  translations and existing errors are reused. The five-language translation
  contract passed (`build/native-point-localization-checks.log`). Linux,
  imported-vertex GUI selection and GUI source-edit/drag variants were not run;
  imported/source-edit behavior is covered by the native matrices above.
