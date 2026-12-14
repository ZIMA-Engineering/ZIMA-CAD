# Pro/ENGINEER Neutral reader for ZIMA-CAD

Design proposal and development results, 2026-12-14. The first target is a
Part exported by a legacy Pro/ENGINEER installation. See the [development
probe](#first-development-probe-and-verification-2026-12-14) for the subset
implemented and tested. Native document formats remain unchanged.

## Native import and Wildfire checks, 2026-12-14

The shared C++ import now reads numbered and unnumbered files directly. The
older probe results below describe the initial feasibility experiment. The
application uses the same reader and exact OCCT builder, without a STEP hop.
Frozen transfer stores shape and topology in the existing native container.
Part imports can also request [editable recovery](../IMPORT_COMMANDS.md).
Neither requires the original Neutral archive after saving. Assembly
transfers retain saved geometry. Mates, materials and appearances remain
outside this subset.

### Inferred native history for simple Parts

An ordered Protrusion with six planar supports can define a rectangular
profile. Coaxial cylindrical faces owned by each circular Cut define
a candidate through opening. A constant Round can select a unique straight
corner edge of the preceding native result. The reader checks the dimension
values for each feature separately, including lengths, positions and radii,
and requires complete face accounting. Datum planes and the coordinate
system are reference information. The sketch and end conditions are
inferred, even when the shape is exact. The same final volume, centroid
and two-way solid checks apply as in [FreeCAD recovery](20261214-freecad-import.md).
An unsupported candidate leaves no partial history.

The Windows Wildfire 3 example `01.neu.1` produced three editable material
features and two sketches. The volume was 46390.575343 mm³. The optional
`zima_cpp_import_model_contract_tests --check-neutral-profile <path>` probe
exercised Undo and Redo, reopening, three successive edits of the profile,
depth, opening and round, and checked analytical volumes and the stable
corner reference. This test does not imply support for arbitrary cuts,
spline shells or the original Pro/E sketch constraints.

The supported Part subset consists of a single closed solid with planar and
cylindrical faces, straight edges and circular arcs. Units may be millimetres
or inches. Faces and edges use their source identifiers. Shared vertices use
the lowest incident source edge identifier and its directed endpoint.
The reader rejects unsupported surfaces, quilts and open shells. A second
sample with hundreds of spline surfaces and free boundaries was rejected.

### Single-protrusion plates and additional Wildfire exports

For a single protrusion owning all final faces, the reader also recognizes
a rectangular plate with one to 64 circular through holes and optional
quarter-circle corner rounds. The two caps and four straight sides must
establish an orthogonal frame. Each bore is identified by its own closed
cap loop. Arc centers, radii, sweeps and the extrusion direction come from
the analytic records. The depth must have dimension evidence. Other linked
values must agree with the resulting profile. The native sketch uses
independent position, diameter and corner radius dimensions. Equal radii,
a regular grid or other repeated geometry do not prove a pattern relation.
The material comparison above still gates publication.

Four isolated Wildfire 3.0 M090 Part copies were exported via J-Link.
Separate sessions recomputed volume and area and exported reference STEP
solids. The reference export requested solids only. It can omit surface
quilts, so a valid reference STEP does not establish a complete transfer.

| Part | Neutral inventory | Result on Windows |
| --- | --- | --- |
| Plate | 28 faces, 78 edges, one protrusion | One editable extrusion, 33 sketch dimensions, 5 constraints. Volume 388962.832456 mm³ |
| Bent bracket | 32 faces, 82 edges, bend and sheet cuts | Frozen solid, 116072.355411 mm³. No sheet history |
| Machined part | 113 faces, 301 edges, 30 feature records, 61 dimensions | Four quilts, 16 free sides, cones and splines. Solid import declined |
| Imported component | 1385 faces, 3738 edges, no dimensions | Four quilts, 328 free sides and unsupported surfaces. Solid import declined |

The first two volumes agreed with ZIMA-CAD's reference STEP imports within
0.000001 mm³ and with the Wildfire mass-property calculation within 0.01 mm³.
Neither comparison validates material assignment. Only the plate's depth
and bore diameter were linked to the protrusion. Its other sketch dimensions
are inferred.

Run `zima_cpp_import_model_contract_tests --check-neutral-plate <path>` with
the local 200 × 200 × 10 mm plate, nine Ø12 holes and four R10 corners.
The test exercised reopening, three successive edits of width, height,
depth, a corner radius, bore position and diameter, a locked-center drag,
rejection of zero diameter, analytical volumes, Undo and Redo. Reordering
the two cap IDs or the two dimension indices preserved recovery in separate
CLI runs. A contradictory depth or diameter yielded the frozen original.
General Qt interaction tests covered dimension editing, entry and equal
corner dragging. Interactive dragging and reference or unlocked dimensions
on this particular imported plate were not verified. No UI text, solver,
placement or file format changed. Linux was not tested.

### Wildfire assembly transfer

Wildfire assembly export generates sibling files as described by
[PTC](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/About_Part_and_Assembly_Neutral_Files.html).
Keep exactly one revision of each referenced member in the export directory.
Lookup uses the exported name, including any assembly suffix, ignoring ASCII
case. The reader does not follow paths in member records. Missing, ambiguous,
cyclic, suppressed or non-rigid members fail the transaction. Member translations
are scaled in the parent units. Each distinct child definition is imported once.
Direct insertion omits only the wrapper of the root assembly.

Windows verification used an isolated 60 × 40 × 20 mm model with a 10 mm
through cut and one vertical R3 round. The CLI imported, undid, redid, regenerated
and saved a Part and an Assembly, then reopened and regenerated both with the
source directory moved away. The Part retained 44 topology keys and a volume
of 46,390.575343 mm³. One inch-based parent and one inch-based subassembly
instanced the same millimetre Part three times. The recorded relative placements
were Rx 90° at (0, 0, 304.8) mm and Rz 90° at (254, 127, 25.4) mm. Both insertion
modes gave 139,171.726028 mm³. Separate missing-member, duplicate-revision,
cyclic, wrong-target and open-surface runs failed without writing native files.

## What we can learn from a Neutral file

The first deliverable should be a read-only inventory. For each file it should
explain which geometry, feature records, dimensions and component references can
be understood, and which records prevent a faithful conversion. A part can have
accurate geometry and still lack the definitions needed to edit its features.
Report geometric transfer and editable reconstruction separately.

| Evidence | What it establishes | What remains to check |
| --- | --- | --- |
| [PTC Pro/INTERFACE for Wildfire 2.0, PDF pages 156–175, archived copy](https://www.datajett.com/Cadd/ProE/Wildfire_Help/interface.pdf#page=156) | Legacy entity layouts, analytic geometry, spline data, edge directions, feature references and assembly frames | Field variants, indexing, encoding and export behavior of each actual writer |
| Structural inspection of one Wildfire 3.0 Part | A text NEUTRAL header, a Part root, millimetres, relative accuracy, a quilt, feature records, dimensions and explicit edge geometry | Whether other exports from this installation encode a native feature definition in sufficient detail |
| [PTC Creo Part and Assembly Neutral files](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/About_Part_and_Assembly_Neutral_Files.html) and [exchange coverage](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/About_Export_to_Neutral_Format.html) | The modern format family supports component files, geometry, identifiers and optional metadata | Legacy support for any specific modern field, multi-body organization or annotation |

The observed legacy Part declares eight feature entries and one dimension.
The principal geometry is an import feature. Its quilt declares 708 surface
records and the Part declares 2,047 edges. The following counts are a
read-only inventory of record headers. They say nothing about the validity
of the reconstructed geometry.

| Family | Surface records | Initial decoding question |
| --- | ---: | --- |
| Spline surface | 366 | Which grid index varies first and how are derivatives scaled? |
| Circular cylinder | 165 | Does a trim cross the angular seam or use it twice? |
| Plane | 95 | Which closed loops remove material? |
| Ruled surface | 45 | Do the two generating curves run in corresponding directions? |
| Tabulated cylinder | 33 | Which local frame supplies the extrusion direction? |
| Torus | 4 | How are the two angular intervals unwrapped? |

This file is suitable for a later trimming exercise. Native extrusion semantics
remain unproven. The stored mass-property revision differs from the
Part revision, so its zero volume cannot establish whether the model is closed.
Keep customer files, identifying metadata and derived geometry outside Git.

## Worked example from a purpose-built Wildfire 3.0 M090 export

The second example contains all three operations in a single Part export.
The source application shows two extrusions followed by a round. A read-only
inspection of the text shows three datum records, a coordinate system and the
following three feature records. There are seven dimension entries. The feature
field is `dim_index` here, with zero-based positions into that list. Preserve
each symbolic name separately. Do not interpret the digits in a name as the
array position.

| Source tree | Neutral record | Dimension indices and values in mm | Associated surfaces |
| --- | --- | --- | --- |
| Extrude 1 | Protrusion | 0–2 → d133 = 20, d134 = 60, d135 = 40 | Six planes |
| Extrude 2 | Cut | 3–5 → d137 = 10, d138 = 18, d139 = 13 | Two half-cylinders of radius 5 |
| Round 1 | Round | 6 → d140 = 3 | One quarter-cylinder of radius 3 |

The diameter and positions agree with the specified circular cut. The second
feature should remain a cut candidate even though its final shape looks like a
drilled hole. Neither the order of the three dimensions nor the apparent passage
through both faces establishes a reusable termination rule. The observed fields
do not establish the original sketch constraints. A later comparison of a cut
through all material with a fixed-depth cut of equal final shape should isolate
the evidence available for that distinction.

This file adds four requirements for the proposed reader.

1. Look for Part-level surfaces as well as surfaces within quilts. Here the
   Part lists nine surfaces and 21 edges directly. The first planar face lists
   its two-edge circular loop before its five-edge perimeter. Identify containment
   from the contours and orientation independently of list order.
2. Keep the two adjacent half-cylinders distinct for stable references. They
   share an axis, with angular domains from 0 to π and π to 2π. All 21 edges
   have a curve on each side in this example. The exact trimmed surfaces take
   priority over display triangles.
3. Preserve source coordinates. In the example, mapping the proposed block
   coordinates (x,y,z) to the observed frame gives (−y,z,−x). The height follows
   positive Y. The circular cut axis passes through (−13,20,−18) mm. The round
   axis passes through X = −37 and Z = −57 mm. Its local origin lies outside
   the trimmed span. Evaluate the given axial range before measuring the edge.
4. The mass revision 3436 precedes the Part revision 3482. The recorded volume
   is about 47,057.52 mm³, while the specified through cut and round imply
   46,390.58 mm³ by the formula in stage C below. Treat the stored number as
   stale. Compute properties from the finished geometry in a future import and
   compare them to the analytical prediction.

These initial observations use the source tree and serialized text. The
following verification compares reconstructed geometry independently.

## First development probe and verification, 2026-12-14

The [test-only adapter](../../cpp/modules/interchange/proe_neutral) implements a
subset of this proposal. With `ZIMA_BUILD_TESTS=ON`, build `zima_neu_probe` and
`zima_cpp_proe_neutral_tests`. Run the following commands with the probe on PATH.

```text
zima_neu_probe sample.neu.1
zima_neu_probe sample.neu.1 sample.step
ctest --test-dir <build> -R ^zima_cpp_proe_neutral_tests$ --no-tests=error --output-on-failure
```

The first invocation emits a JSON inventory without building geometry. The
second builds an analytic solid, writes STEP to memory and reads it back.
It checks validity, solid count, volume (0.02 mm³) and bounds (0.000001 mm)
before publishing a new file. An existing output is refused. A failure returns
a nonzero exit code and a diagnostic identifier. Neither invocation starts
Pro/ENGINEER. STEP is an optional verification path for the prototype.

The reader accepts text `#UGC:2 NEUTRAL 972` Parts up to 64 MiB with at most
one million indexed rows. It indexes nesting, reads the supported fields and
checks the lengths and numeric values of decoded arrays. It preserves feature
labels, indices, source surface IDs, tolerances and revision evidence. The
inventory counts unmatched edge uses separately from missing sides (-1).
An absent final face can be a datum or an older feature reference. Geometry
construction rejects unrecognized fields on the checked Part, face, loop,
edge and analytic geometry records. The probe does not decode every metadata
field, approximate UV samples or spline grid. It does not validate these
skipped payloads, infer units from a file name or repair a broken shell.

The current solid builder accepts millimetre Parts with planar and cylindrical
faces trimmed by shared 3D lines and circular arcs. Loop incidence pairs
endpoints by source identity. The builder checks their agreement within
0.0000001 mm. It verifies analytic frames within 0.000000001 in direction
components and derives cylindrical pcurves from axial lines and coaxial arcs.
It requires a closed shell, a valid OCCT solid and an exterior infinite point.
Unsupported cases include full-circle edges, seam reuse, quilts, free-form
surfaces and assemblies. The checks are specific to this subset. They do
not establish global self-intersection coverage for arbitrary models.

### Windows verification

The installed Wildfire 3.0 M090 J-Link API opened isolated copies of the saved
test Part in separate noninteractive sessions. One exported a second Neutral
file. The other calculated current mass properties before exporting Neutral
and a reference STEP. No source Part was saved. The original, the second export
and the measured export have matching feature IDs, dimension links and values.
The third reports mass revision 3482 equal to its model revision. This confirms
that the earlier mass discrepancy was stale data.

| Check | Result |
| --- | --- |
| Three Neutral solids | Each has 9 faces, 11 loops, 21 shared edges and 42 uses, all matched |
| Calculated volume | 46,390.575343 mm³ from the analytical formula and each reconstruction, 46,390.575615 mm³ in Wildfire after recalculation |
| Surface area | 9,241.623845 mm² from the geometry and Wildfire |
| STEP comparison | 105 point classifications per model on each of the three converted files and the independent PTC STEP, all passed |
| Native Part | ZIMA-CAD CLI imported STEP, performed Undo, Redo, Regenerate and Save. A copy reopened and regenerated with the source STEP unavailable. Volume was 46,390.575343 mm³ and the import retained 44 topology entries |
| Legacy quilt | 708 surfaces, 715 loops, 2,047 edges, 3,812 referenced sides and 282 absent sides. All absent sides had null UV curves. Conversion was refused without producing a STEP |
| Synthetic test | Annulus with shared half-cylinders, opposite cap loop orders, 27 section checks, malformed data and unsupported families passed |
| Localization | No application text changed. The development probe uses JSON identifiers. The existing translations contract passed |

The independent checks measured the cylinder radii and axes. At Y = 0.01,
10 and 19.99 mm they classified points at the hole and round radii and
0.001 mm to either side, including the two tangent limits of the round.
The check also sampled the bore centre and removed corner at each height.
The full inventory process including startup and JSON output took a median
31.4 ms for the 70,231-byte Part and 79.1 ms for the 10,490,085-byte quilt
over five warm runs per file on the Windows development machine. These figures
exclude solid construction and GUI loading.

The native check produced one ordinary imported body. It did not transfer
editable sketches, feature history, material or persistent Pro/E identity.
There is no File Manager or application import action in this change. Linux,
other writer versions and general production solids remain unverified. Only
the synthetic fixture is in the repository.

## Read the source without creating a document

1. Recognize `.neu` and numeric revisions such as `.neu.1` case-insensitively.
   Keep the exact selected revision. Validate the product marker and the root
   before choosing a decoder. Preserve the writer, raw header tokens and object
   revision separately from the filename suffix. Never infer the writer from
   that suffix or treat every file named NEU as Pro/ENGINEER data.
2. Follow the [legacy text and entity layout](https://www.datajett.com/Cadd/ProE/Wildfire_Help/interface.pdf#page=170).
   Stream records with nesting level, field, optional value and source location.
   Preserve repeated fields in order. Distinguish an aggregate, a pointed-to
   record, a null pointer and an empty array. Track dimensions, explicit lengths
   and bounded run-length values such as `3*0.`. Wrapped numeric rows can omit
   the field name. Accept them only inside an unfinished numeric array.
3. Treat header and feature comments as evidence. Preserve raw label bytes until
   the source encoding is known. A localized comment cannot select the modeling
   operation on its own. Parse numbers independent of the desktop locale.
   Bound depth, array products, expanded values, dependencies and memory before
   allocation. Reject truncation, non-finite numbers and conflicting definitions.
4. Index entities by source definition, entity kind and source identifier.
   Distinguish array indices from identifiers. Resolve forward references after
   indexing, and retain every use of a shared edge. Record unknown fields with
   their parent and location. An unknown geometry or placement field blocks
   conversion of the affected object. Optional descriptive fields may be
   reported without blocking geometry.
5. Resolve length units before building geometry. Scale positions, linear
   dimensions, radii and translations consistently into mm. Preserve directions,
   angles and parameter domains in their own conventions. A relative accuracy
   is dimensionless. Record its basis before deriving a tolerance in mm.
   Neither display mesh deflection nor a guessed sewing tolerance belongs in
   this decision.

The inventory should include unresolved references, surfaces by type, loops,
edge uses, unit evidence and component dependencies. It should also distinguish
stale mass data, open quilts, faceted input and candidate solids. No command
should launch Pro/ENGINEER or run a project script merely to inspect a file.

## Reconstruct geometry and topology

Start with lines, circular arcs, planes and cylinders. Interpret each frame in
its original sense. Verify its norms, orthogonality and handedness before use.
For an origin O and basis e1, e2, e3 the first two surface evaluators are

```text
Plane       S(u,v) = O + u e1 + v e2
Cylinder    S(u,v) = O + R (cos(u) e1 + sin(u) e2) + v e3
```

Here u on the cylinder is angular. Validate the local directions and parameter
domains against [PTC's plane](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__Plane_Data_Format.html)
and [cylinder](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__Cylinder_Data_Format.html)
definitions. Preserve the parameter seam and the face orientation independently.

Build a shared 3D edge once. Each use retains the surface ID, loop order,
traversal direction and the matching parameter-space curve, including its flip.
Follow the [PTC trimmed surface model](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/About_Trimmed_Surfaces_Data_Format.html).
The rectangular UV range bounds the support. Closed contours define the material
region and holes. Distinguish a free boundary from a seam with two uses on one
face. A missing second surface on a sheet requires explicit evidence for that
boundary convention.

For every use, compare the 3D curve C with the surface evaluated on its own
2D trim p. Account for direction and parameter range through the mapping f.

```text
residual(t) = norm(C(t) - S(p(f(t))))
```

Check endpoints, span boundaries and interiors with a bounded error assessment.
Record the worst residual, source edge, face and parameter. Verify loop closure
in 3D and on the correct periodic UV branch. Use paired UV samples as checks.
A sampled polyline cannot replace a missing exact trim. When no exact trim is
available, require a verified reconstruction against the original edge and
surface or report the face as unresolved. Never close a gap by increasing the
tolerance until sewing succeeds.

For later free-form support keep three representations separate.

- [Interpolating splines](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__Spline_Data_Format.html)
  use parameter stations, positions and tangents. For derivatives with respect
  to a native parameter, a cubic span of width h has Bézier poles P0,
  P0 + h D0 / 3, P1 − h D1 / 3, P1. Confirm the tangent convention and scaling
  with unequal parameter intervals before adopting this conversion.
- [Spline surfaces](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__Spline_Surface_Data_Format.html)
  need both parameter arrays, the grid order, first derivatives in both
  directions, mixed derivatives and periodicity. In a unit bicubic patch the
  derivative scale factors are Δu, Δv and Δu Δv respectively. Verify positions
  and derivatives on both sides of each patch boundary.
- [Rational B-splines](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__NURBS_Data_Format.html)
  use poles, degree, knots and weights. Confirm the actual homogeneous coordinate
  convention. Keep repeated knots, rational weights and valid parameter limits.

For the remaining surface families let F map a local point to the surface
frame in Part coordinates. Apply that transform once. For the [ruled surface](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__Ruled_Surface_Data_Format.html),
evaluate F of the linear blend of the two generating curves at the same
normalized parameter. For a [tabulated cylinder](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__Tabulated_Cylinder_Data_Format.html),
evaluate F of the generating curve displaced by v along local Z. For a
[torus](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/Example__Torus_Data_Format.html),
use major radius plus minor radius times cos(v) as the distance to the axis
and minor radius times sin(v) as the axial height. Preserve both angular seams.

A solid requires valid topology, oriented closed shells and consistent shared
boundaries. Retain an open quilt as a surface result only where the destination
can represent one faithfully. A preview or a successful tessellation alone
provides no evidence of solid validity.

## Decide what is editable

Use the [legacy feature and dimension records](https://www.datajett.com/Cadd/ProE/Wildfire_Help/interface.pdf#page=173)
to associate dimensions and surviving topology with each operation. Compare
successive exports of the same model. Keep source feature identity separate
from the current face list because later operations may split or remove faces.

| Candidate | Required evidence before making a native feature |
| --- | --- |
| Extrusion | Support frame, oriented closed profile, sketch relations and dimensions, material side, operation and end conditions |
| Hole | Axis and placement references, size, direction, termination and feature semantics |
| Round | Original selected edges or chain, tangent propagation, radius definition and selected side |

Translate only definitions with verified meaning. A cylindrical face can result
from a hole, a revolve or a cut. A displayed diameter alone cannot choose among
them. For incomplete history, report the exact geometric result and missing
definitions separately. An explicit geometry-only import may be proposed.
Never apply a native feature a second time to a final shape that already includes
its result. A mixed history requires a proven intermediate shape and ordering.

## Assemble definitions and occurrences

Use the [legacy member layout](https://www.datajett.com/Cadd/ProE/Wildfire_Help/interface.pdf#page=175)
to resolve children in the selected export set. Keep explicit revisions. If
several files fit an unversioned reference, report ambiguity before conversion.
Detect missing members, cycles and paths escaping the export set. Decode each
unique definition once and keep a separate occurrence per placement.

Establish the basis convention on a non-symmetric fixture. For basis columns
expressed in the parent frame, transform a local point with

```text
p_parent = origin + x e1 + y e2 + z e3
T_world_child = T_world_parent T_parent_child
```

Convert the origin in parent units and the local coordinates in child units.
Require a supported rigid frame. Preserve the immediate parent of every instance.
A measured transform gives a position. Only explicit, independently verified
mate definitions justify creating assembly constraints.

## Integration boundaries

- Follow the [native import scope](20261210-native-cad-import-scope.md). Keep
  the Pro/ENGINEER reader, version rules and fixtures in a separate adapter
  shared by Windows and Linux. Map decoded definitions to existing ZIMA-CAD
  operations in a separate translation stage. Keep foreign grammar out of the
  modeling core. Avoid an intermediate tessellation or mandatory STEP round trip.
- Keep the existing File Manager action for opening files externally in Pro/E.
  Offer native import as an explicit action. Use one reader for Files and
  File / Import. Review all UI and diagnostic text in every supported language.
- Reuse the transaction boundaries in
  [Part import](../../cpp/modules/workspace/src/import_operations.cpp) and
  [Assembly import](../../cpp/modules/workspace/src/assembly_import_operations.cpp).
  Parse, resolve and validate privately. Recheck the target identity, generation,
  active Body and inputs before publishing. Cancel or failure must leave the
  document, working directory and existing files unchanged.
- The [STEP adapter](../../cpp/modules/interchange/src/step_model.cpp) stores
  source-specific topology and frozen geometry. Check whether the native result
  can preserve Neutral identity through regeneration without a STEP dependency.
  Do not label NEU as STEP or add a required sidecar. Agree any new persisted
  contract and conversion plan before implementation. Native documents must
  remain usable after the export folder is removed.
- Measure total time to the first usable view, peak memory, parsed definitions,
  edge evaluations and tessellations. Time reading, resolution, kernel work,
  publication and first draw separately. Cache by verified inputs. Release
  temporary text and geometry as soon as possible. Check cancellation between
  bounded batches. Changing display deflection must preserve geometry and IDs.

## Proposed verification order

This is the original test plan. Only the cases in the verification record
above have been exercised.

1. Start with the combined example above. If ownership or edit intent remains
   ambiguous, export the evolving model into three separate directories.
   Preserve the original names and every companion file.
   Record the exact writer release, units, accuracy mode, coordinate system
   and export options. Keep the originals read-only. Use isolated copies.
2. Compare the three inventories. Locate the new feature, dimension references
   and changed faces at each step. Record missing data before implementing any
   semantic mapping. The following dimensions give one reproducible example.

| Stage | Model in mm | Independent expected volume in mm³ |
| --- | --- | --- |
| A | Block from (0,0,0) to (60,40,20) | 48 000 |
| B | A with a through hole of diameter 10 along Z at (18,13) | 48 000 − 500π |
| C | B with a single R3 round along the full vertical outer edge at (60,40) | 48 000 − 500π − 180(1 − π/4) |

3. For these synthetic analytic fixtures, initially require position and trim
   errors at most 0.000001 mm, angular errors at most 0.00000001 rad and volume
   errors at most 0.02 mm³. These are proposed limits for the simple examples
   only. Report failure if source rounding precludes them and review the export
   precision separately. Keep the kernel and document tolerances unchanged.
   Verify extents and sections as well as volume. Check the hole centre, axis,
   radius, seam and inner loops. Check both tangent transitions on the round.
   Repeat with a blind hole and with a circular cut through the same block.
   Matching final geometry must not hide a different feature definition.
4. Use a second fixture containing two copies of B, one in a subassembly.
   For a +90° rotation about Z followed by a translation of (100,10,5), the
   hole centre at (18,13,0) maps to (87,28,5). A parent +90° rotation about X
   followed by (0,0,200) maps that point to (87,−5,228). Check reuse, hierarchy,
   handedness and missing-member behavior.
5. Add open surfaces, periodic seams, a trimmed spline, unequal knot intervals,
   an inch model and malformed arrays. Reserve the large legacy quilt for the
   final geometry exercise. Compare source sections and trim residuals against
   independent references. Set explicit numeric acceptance thresholds per fixture
   in advance. Use a separate STEP export as a geometric cross-check. Determine
   feature intent from the authored model in the source application.
6. For every translated feature, exercise successive parameter edits, dependent
   regeneration, reference identity, save/reopen, Undo/Redo and loss of source
   files. Apply the full Sketcher verification matrix to any constructed Sketch.
   Record unsupported cases, runtime and memory separately for each platform.
