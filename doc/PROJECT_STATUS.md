# Current project status

Release and branch status reviewed on 2026-12-30. Capability descriptions below
retain their earlier finite verification, including the 2026-11-23 Render/FEM
review. Dated proposals and historical release records remain evidence for their
original scope; they are not the current feature backlog.

## Windows release and subsequent development, 2026-12-30

The signed Windows [2026123002](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026123002)
at `938fb5d1f` includes the large-assembly shutdown fix. Later changes on
`main` include [assembly navigation](verification/20261230-large-assembly.md),
local component copies, circular frame dimensions, [folder startup](FILE_MANAGER.md)
and [press brake studies](PRESS_BRAKE.md) with front loading on Prototype
1000. The development launcher remains `zima-cad.bat`. The prototype
models geometry only. See the [roadmap](../ROADMAP.md) for open checks.

## Windows development build, 2026-12-28

Windows build 2026122802 includes contextual Part and Assembly tools, [simulation diagnostics](development/20261228-simulations.md), [dependent profile reversal](verification/20261228-dependent-extrusions.md), [screw flight generation](development/20261228-screw-flight.md) and [component inputs](RELATIONS.md#component-inputs). Assembly Mirror and Pattern can follow a [frame as one source](verification/20261228-frame-sources.md). Assemblies saved with this build require support for format 69 (payload 83). Flexible route constraints remain experimental.
[Optional CAD converters](development/20261228-cad-interchange.md) and [IFC coordination](../tools/ifc/README.md) require external tools. The [roadmap](../ROADMAP.md) tracks remaining integration and verification.

## Earlier release boundary

Signed Windows [2026121101](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121101)
was published at
`2026-12-12T01:20:31Z` from immutable source `d8f228ae7cac47c7bc724fd8da1cd38b91003ef3`.
It includes five gear families, real threads, component Parameters, console
streaming and measured editing improvements. The original Skeleton stall is
not claimed definitively fixed. See [release notes](releases/2026121101.md),
[public acceptance](verification/20261212-windows-1101-public.md) and
[development evidence](development/20261211-stabilization-and-mechanics.md).

`main` is the normal development and push branch. Release tags and portable
packages retain the complete source of their exact immutable commit. Native
Linux execution remains a separate host requirement.

**Render is implemented and released.** Part scenes combine calculated Bodies,
cameras and lights, with background snapshot calculation, a separate gallery
tab, multiple explicitly retained images inside `.prtz` and JPEG/PNG export.
The release also repairs circular Offset tangency, virtual arc/Offset rounding,
Hole rollback after a failed predecessor and Holes axis endpoints/layout. See
[Render usage](RENDER.md), [release notes](releases/2026112301.md) and the
[finite Sketcher matrix](SKETCHER_OFFSET_FOLLOWUP_20261123.md).

**Basic FEM is implemented and released, not merely planned.** It includes
linear-elastic static and steady-state thermal analyses, volume meshing,
restraints, forces, pressure, surface heat power, ambient convection, colored
results, deformation animation and placed measurement points. See
[FEM status and verified limits](FEM_STATUS.md). Optional thermal expansion
calculates heating-induced displacement and stress; measurement points show
temperature and displacement together. Combined thermal-mechanical analysis
also includes force and pressure; distance measurements report the original and
deformed separation of two measurement points. Sketcher now preserves editable
double circular tangency through Trim and repeated point dragging.

### Earlier release context (reviewed 2026-11-12)

The following dated context describes the earlier 2026111104 release and its
then-current follow-ups; it is not the latest release boundary or FEM backlog.

The release reorganizes Sheet Profile Properties without
changing its parameters: Sketch is beside the work-plane selector, thickness is
anchored above the side editor, irrelevant extent-only controls are hidden, and
dynamic Up To content uses a bounded scroll area. The New Document dialog keeps
its complete duplicate-file error above the actions. Shared middle-button OK is
queued until event dispatch completes so a successful command can safely rebuild
the watched View; Drawing Dimension keeps its creation-finish state through that
queued action. Nineteen focused Windows suites pass, including all five catalogs
and 630 dialog/language/size combinations. The release retains ordered
multi-target Sheet Profile extents, generated Bend end corrections, Line Bend
and the associative Sheet from Body workflow from the preceding releases.
Native Part format remains 52; all 1,058 repository-owned Part-based assets
remain current. Exact circle, ellipse, spline and mixed analytic target
boundaries remain planned rather than claimed. See the
[finite verification](verification/20261111-properties-layout-and-confirmation.md).

The current post-release candidate keeps the associative Sheet-from-Body marker
after complete release, protects bound generated children from independent
editing/deletion, releases the selected generated branch with all dependent
children, and makes original source features reachable for hover and driving
dimension edits. STEP/IGES import and export now preserve body and exact face
colors; binary STL import/export supports the Magics color extension and accepts
VisCAM/SolidView facet colors. STL import is available through the same Part,
Assembly, GUI and command transaction path. These changes do not alter the native
Part format or the shared OCCT 8.0.1 pin. Windows publication and native Linux
verification remain separate acceptance gates until recorded by a release.

Cross-Body Surfaces-from-solid now keeps the source solid as an independent
physical result and maps the extracted zero-mass skin exactly through distinct
source and destination Body placements. Source suppression retains the live
dependent surface; source deletion retains the last valid surface and reports
its missing link. Original source features remain reachable through hover, and
surface Fillet inspection uses the complete authored wire in the correct Body
frame. Save/reopen and Undo/Redo cover the linked and retained states.

The unpublished 2026110901 and 2026110902 source tags were superseded by published
Windows release [2026111001](releases/2026111001.md). It completes shared Feature-like
Sheet Profile extents, active-Body and manually shown/copy Origin references in
Sketcher, independent Pattern/Mirror topology and connected logical Fillet rails.
It advances native Part format to 50 and regenerates all affected repository
assets. The batch also includes Sweep Properties rollback ordering,
relation-preserving Trim, direct projected-view placement and faster Drawing
display with distinct thin strokes. Its final Windows matrix is recorded in
[the 2026-11-10 verification](verification/20261110-sheet-profile-width-and-part-format-50.md).
The clean committed-source candidate and signed archive passed Windows smoke;
all three public assets match their GitHub digests and fresh anonymous downloads.
The production updater also verified the public signature and reported the build
as current. See the
[publication evidence](verification/20261110-windows-1001-publication.json).

Windows and Linux use the same C++ modeling implementation and pin OCCT 8.0.1.
The protected container-placement, geometry-side, reference-identity and
precision contracts remain authoritative. The
[measured performance/gate](performance/20261028-background-analysis-and-history-cache.md)
records both the released improvements and the unresolved late-history Solid
Fillet cost. Production parallel history batching remains disabled until exact
topology/reference equivalence is proved.

## Available implementation

"Implemented" means the documented command and native workflow exist. It does
not imply universal geometric convergence, every proposed extension, or a new
Linux verification. The linked guides give supported cases and finite checks.

| Area | Implemented scope | Details |
| --- | --- | --- |
| Family Table | Part/Assembly variant editor, stable dimension/presence bindings, shared parent file and linked members, shared edits, Assembly insertion/Replace, Drawing variant selection, persistence and Undo/Redo | [Family Table](FAMILY_TABLE.md) |
| Sketcher | Points, segments, circles/arcs, ellipses, splines, profiles, constraints and dimensions, dragging, Trim, native offsets, exact external references, native text and symbols | [Sketcher](SKETCHER.md), [text](verification/20261019-sketch-text-anchor.md), [symbols](SYMBOLS_USER_GUIDE.md) |
| Part Features | One Feature interface for Point, Axis, Plane, Sketch and Extrusion/Revolution; independent sides, Solid/Thin/Surface results, draft and existing extent targets | [Feature](UNIFIED_FEATURE_TYPES.md) |
| Bodies and history | Multiple Bodies, activation, history editing, Booleans, linked Body derivation, stable source references and transactional edits | [Bodies](MULTIBODY_AND_BOOLEANS.md), [derivation](BODY_DERIVATION.md) |
| Sweeps and paths | Ordered 3D Curves, 2D/3D Sweeps, multiple profile stations/Loft, Thin modes and Helical Sweep | [3D](3D_CURVE_AND_SWEEP.md), [2D](SWEEP_2D.md), [helical](HELICAL_SWEEP.md) |
| Edge and hole tools | Fillet, equal-distance/two-distance/distance-angle Chamfer, Shell, drilled channels, Hole/Opening, shaft threads and Drill Point | [Edge treatments](EDGE_TREATMENT_COMMANDS.md), [Holes](HOLES.md), [openings](THREADED_OPENING.md) |
| Copies and transformations | Part/Assembly Mirror and linear/circular Pattern, independent Save As with associated Drawings, mirrored-Part workflows | [Mirror/Pattern](MIRROR_AND_PATTERN.md), [copies](DOCUMENT_COPY.md) |
| Surfaces | Profile surface results, General Surface, Fill, Sewing, Intersection, Trim and Surfaces from solid | [Surface tools](NETWORK_SURFACE.md) |
| Sheet Metal | Flat, Bend, revolved/twisted sheet and transitions, cuts, FORM definitions, independent Unbend/Bend Back and intervening edits for supported material regions | [Sheet Metal](SHEET_METAL.md), [state operations](SHEET_STATE_DEVELOPMENT.md) |
| Solid state changes | Straightening and Restore shape for supported original geometry | [Solid straightening](SOLID_STRAIGHTENING.md) |
| Assemblies | Part/subassembly insertion, exact nested activation, mates and placement, source editing, reference geometry, editing existing cuts, occurrence identities and explicit dependency regeneration; new material profiles belong to Parts | [Assembly references](ASSEMBLY_REFERENCES.md), [activation](COMPONENT_ACTIVATION_COMMANDS.md) |
| Drawings | Sheets and views, projected/section/detail workflows in their documented scope, associative dimensions/chains, Show/Erase, frames/title blocks, BOM regions/balloons, symbols, PDF/DXF/image output | [Drawings](DRAWINGS.md), [manual](USER_MANUAL.md) |
| Engineering data | Parameters, Relations, materials, units, physical properties and measurements, native engineering tables and fastener libraries | [Relations](RELATIONS.md), [properties](PHYSICAL_PROPERTIES.md), [library status](FASTENER_REMAINING_WORK.md) |
| FEM | Part FEM Bodies, volume meshing, restraints/forces/pressure, linear-elastic statics, steady-state thermal conduction with surface heat power and ambient convection, displacement/von Mises/temperature color maps, static deformation animation, placed measurement points, combined thermal-mechanical loads and distance measurements | [Released scope, verification and limits](FEM_STATUS.md) |
| Exchange and automation | STEP/IGES/STL/DXF import/export, STEP/IGES body and face colors, binary STL color extensions, shared GUI/CLI commands and context-aware AI console | [Import](IMPORT_COMMANDS.md), [export](EXPORT_COMMANDS.md), [AI console](AI_CONSOLE.md) |
| User interface | Czech, English, German, French and Russian; light/dark themes, internal Properties and native file management | [Manual](USER_MANUAL.md), [localization](LOCALIZATION.md), [File Manager](FILE_MANAGER.md) |
| Distribution | Native Windows portable releases, version-owned runtime/resources/source and authenticated updater; Linux has separate native-host acceptance | [Distribution](NATIVE_DISTRIBUTION.md), [updates](UPDATES.md), [Linux](LINUX_RELEASE_HANDOFF.md) |

Family Table is therefore an existing feature, not a future implementation task.

Current Sketcher includes the signed Intersection reference/contour, associative
curve/Sketch-plane points, view-relative H/V, rounded Mirror and junction work
described by the linked verification records. Six old standalone primitives
remain removed; current Part modeling uses the unified Feature and profile
workflows. Historical acceptance details remain in their immutable release
records rather than being repeated here.

## Current correction batch

The published 2601 Skeleton work is deliberately narrow. A pure last-Feature
thickness edit can reuse an exact 25-operation prefix and unchanged local
reference state. Placement, profile-frame, external-document, multi-Body,
Boolean, Section and downstream-reference cases keep the complete resolution
path. The final GUI test passed two edits, draft isolation, Undo/Redo and native
save/reopen. The warm confirmation is 4.627 seconds, so the desired one-second
confirmation target is not claimed. See the
[measured limits](performance/20261026-skeleton-history-edit.md).

Published `2026102602` adds direct Flat-to-Flat attachment on every
outer perimeter edge, numbered Flat/Bend/Pattern defaults, sheet and cylindrical
face selection independent of axis endpoint-marker visibility, and parent-driven
Mirror/Pattern construction axes and endpoints. Focused native/UI contracts and
read-only copies of the reported Skeleton and sheet Part pass on Windows. The
release changes no native format, container-placement contract, calculation
precision or shared OCCT 8.0.1 pin. Native Linux acceptance is not claimed. See
the [release record](releases/2026102602.md).

Published `2026102603` retains the exact 25-of-26 Skeleton history-prefix reuse
and adds compact final-result cache reconstruction plus in-place cache expansion.
On the protected 51,025,383-byte copy, accepted samples observed
18.206--18.464 s old-cache load, 15.975--16.237 s save and 13.204--13.579 s
rewritten-cache reopen. Complete authored definitions and every calculated
history packet match. No precision was reduced and the authored native format
version did not change. The candidate also contains the Sketcher, unit-entry,
naming, sheet-conversion and export changes listed in its
[release record](releases/2026102603.md). Windows publication acceptance passed;
native Linux verification remains pending on the Linux host.

The 2502 source tag was not published as a GitHub release. Its changes are
superseded by published 2601; the historical
[2502 record](releases/2026102502.md) remains the finite junction/selection
evidence. Published 2501 and every older signed release remain immutable.

## Still unfinished or planned

| Work | Current boundary / next step |
| --- | --- |
| Render | Part Render Bodies, cameras/lights, background snapshot calculation, separate gallery tab, explicitly retained native images and JPEG/PNG export are implemented. See [usage](RENDER.md) and [finite acceptance](verification/20261123-render-and-hole-properties.md); released in Windows 2026112301. |
| CAM | See [CAM Body](CAM_BODY_DESIGN.md) for setup, tool and NC playback coverage. [Press brake studies](PRESS_BRAKE.md) support selected profiles and boxes. Additional handling paths and machine-specific validation remain open. |
| Delivered FEM extension | Windows 2026112205 adds combined heating/force/pressure and distance measurements between two points. Optional pure thermal expansion remains available. Measurement points report temperature and displacement together. |
| Skeleton interaction | New Feature opening measures 0.280--0.353 s, Default Origin 0.272--0.280 s and the representative Sketch move about 6 ms. The 32-operation Skeleton opens in about 7.4 s; cold explicit regeneration measures about 68.9 s after physical analysis leaves the critical path, while exact Save adds about 30 s. A late Solid Fillet edit/Undo/Redo succeeds, but its dependent suffix remains about 26 s. Production parallel batching and immediate Escape cancellation remain gated on exact identity and cooperative OCCT cancellation. |
| Remaining fasteners | Cast wing-nut studies and toothed/fan washers remain unfinished. Preserve source-dimension discrepancies and private user edits. Two-part locking nuts are excluded. See [library queue](FASTENER_REMAINING_WORK.md). |
| Sketch intersection references | Native source/branch association and editor commands are implemented in the documented finite scope. Arbitrary curved arrangements and the native Linux matrix remain unverified. See [editor verification](verification/20261022-sketch-intersection-editor.md). |
| Sketch Projection Feature | Requested as another Feature type consuming a Sketch; associative 3D result, direction, clipping and ambiguous intersections still need design. |
| File Manager directory prototypes | Discuss ordinary/linked metadata types and configurable prototype `0000-index` folders before implementation. |
| Direct mesh/Surface editing | Design ideas: independent meshes, point groups, primitives, subdivision, deformation, optional explicit point-to-model bindings and conversion to suitable shells/solids. No implemented Blender-style mesh editor is claimed. |
| Further FEM scope | Basic static and steady-state thermal workflows are implemented. Contact, plasticity, actual dynamics, transient heating, remote radiation and additional boundary/material models remain separate work. Finite Windows checks do not establish universal solver convergence or native Linux acceptance. See [FEM limits](FEM_STATUS.md). |
| Voice and pointer context | Requested speech input and lightweight semantic mouse context for AI; design and integration pending. |
| Further modeling extensions | Dedicated spring/pipe workflows, additional pattern variants and individual unsupported surface/solid cases remain scoped follow-ups, not missing foundations. |
| Continuing verification | Real-project geometry/reference recovery, larger Assemblies, solver edge cases, production Drawing workflows and a later comprehensive Undo/Redo audit. Undo/Redo itself is implemented. |
| Linux | Each new change/release requires native build and GUI/package verification on the Linux host. Windows results do not establish that acceptance. |

Newly reported product defects retain priority over speculative extensions.
Native Sketch offsets already exist; STEP-derived offsets remain outside the
requested scope.

## Maintaining this index

User-selected interoperability bookmarks are retained in
[External resources](EXTERNAL_RESOURCES.md). Active design proposals must state
whether their command already exists, is implemented but unreleased, or is only
planned. Verification records preserve finite evidence and known limits; release
records preserve immutable package/publication acceptance. Do not copy a dated
"pending" statement into this index after a later release has completed it.

Update this page, the root README and the corresponding active roadmap entry
when a capability changes status. Link implementation/verification evidence and
state release/platform limits. Preserve historical release records as history;
do not rewrite their original acceptance results into current promises. Search
engines and generated summaries can retain older snapshots and need not update
immediately after a Git push.
