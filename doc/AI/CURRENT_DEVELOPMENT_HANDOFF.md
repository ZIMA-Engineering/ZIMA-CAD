# Current Development Handoff

Date: 2026-12-07

## Spatial transmission core checkpoint (2026-12-07)

The next screw/nut step now has a directly evaluated C++ calculation core with
explicit spatial bearings/guides, unwrapped constant-ratio couplings, handedness,
coaxial support checks, coordinate stops and atomic pose publication. It shares
the existing proper rigid-transform representation. It is not yet a persisted
Assembly definition or a user-visible screw command; those integrations remain
next. No format/placement-solver changes were made by this checkpoint.

The native matrix passed 20,544 screw poses across 32 handedness/axis/frame/input
cases, plus moving carriers, ratio cycles, reordered joints, exact reset/cancel,
limits and rejection cases. The existing planar regression passed unchanged.
See `doc/verification/20261207-transmission-core.md`; build/test `-b` logs passed.
Core-only timing is not a GUI responsiveness claim. The installed GUI remains
the verified planar editor below, with no executable replacement in this step.

The user asked what they can try and requested opening the example. The installed
GUI was started with the verified schema-54 copy at
`build/verification/assembly-render-schema54-1207/mechanism-copy/linkage.asmz`;
its window title confirmed the document. Leave this interactive user instance
alone. Do not overwrite its executable or run focus-stealing GUI tests while the
user is trying the mechanism. Computer Use could not initialize (kernel-assets
path error); the user received the exact menu/Prepare motion instructions.

## Planar mechanism authoring installed and verified (2026-12-07)

The next agreed step, shared component/reference selection and explicit
mechanism-only adoption/release, is implemented. **Define planar mechanism**
creates/edits existing native planar definitions; Tree rows reopen Properties
and offer deletion. Immediate owner, source grounding, original placement rows,
solution branch identities and construction geometry remain separate from motion.
No native format or protected placement-solver change was made.

The final candidate is
`build/cpp-windows-release/command-audit-runtime/zima-cad-cpp.exe`, SHA-256
`04979bcd2dd4cdc24aefa525e677b47fa91b3e996a3feadf33bc7dab69d91e38`.
Build `mechanism-definition-build-1207-d.log` completed. GUI authoring and existing
manual regression passed in `manual-mechanism-workspace-1207-definition-b`
(100.651 s) and all five translation catalogs/coverage passed (24.307 s).
Native planar core and CAD adapter regressions passed. All five native dialog
captures were inspected; two localized command guides and 15 exact native images
are included. Website checks passed 942 pages and 27,247 local references.

The local delivery is recorded in
`build/verification/postrelease-mechanism-definition-delivery-20261207/receipt.json`;
its final status is `installed-and-verified`. It preserves the previous GUI;
the installed application passed the same full GUI matrix in 101.303 s and all
224 runtime DLLs matched. The normal BAT, CLI, user configuration, templates and originals remain
unchanged. See `doc/verification/20261207-mechanism-definition-editor.md` for the
precise matrix and explicit gaps. Do not treat all mechanisms as completed.

Next work remains the screw/nut relation and the agreed gear/belt/chain couplings,
native coordinate/phase mapping of adopted limits, connected-curve cam contact,
general spatial/manual robot motion and drive/player. Part Variable preparation
is future scoped work. The reported H-sweep deformation remains explicitly
deferred. The public Windows release must wait for the agreed release scope;
no push or release has been performed here.

## Active continuation: Assembly Render and remaining mechanisms (2026-12-07)

The user asked to complete the agreed list plus Assembly Render, then prepare
the next Windows release on GitHub. This is authorization for that later release,
subject to the existing committed-source and packaging gates, not evidence that
the list is complete. The subsequent instruction explicitly defers the reported
`EQWEQE.prtz` H-sweep deformation to a later release. Preserve its verified backup;
the general closed-tangent-contour H-Curve/H-Sweep implementation remains a
separate verified capability.

Assembly Render is **installed and verified locally**, not published.
It reuses the Part Render settings, object properties, renderer and gallery.
Named scenes/cameras/lights/images are Assembly-owned native metadata; the
current internal Assembly schema is 54 with a required `renders` array.
Immediate source-occurrence selection and exact complete paths distinguish
repeated/nested material appearances. Camera placement uses the shared solver,
and explicit regeneration preserves the last valid frame after reference loss.
No required sidecar or alternate placement solver was introduced.

Native Render document/operation/image tests passed in
`build/verification/assembly-render-1207-native-a/results.json` (0.162/0.170/0.876 s).
They cover Assembly metadata, repeated instances, exact camera placement,
hidden/missing sources, retained frames, persistence, stale edits, deletion and
image Undo/Redo, plus existing Part/image regressions. These are small fixtures,
not large-Assembly responsiveness measurements.

Builds completed through `assembly-render-gui-build-1207-f.log`. Render GUI
checks passed in `assembly-render-1207-gui-b` and `-gui-c`; the latter includes
active nested ownership and gallery return. Both regenerated start templates
passed actual New Document checks in all five languages and are now tracked
source changes. Five-language catalogs, actual dialog captures and website
generation/link/inventory checks passed. The root launcher and user configuration
remain unchanged. Earlier compile errors and a test publication-timer race are
documented in `doc/verification/20261207-assembly-render.md`.

The root Assembly material-layer bypass, explicit regeneration Render commit
condition and nested appearance freshness findings are now addressed in source.
The GUI gate now checks selected material in View, independent inspection,
resizing, clear/re-entry, gallery Undo/Redo, appearance invalidation and retained
textured pixels against independently composed occurrence transforms.
Assembly camera/light creation, whole-Origin placement, unchanged OK/Cancel,
actual Undo/Redo, nested active ownership and retained Render-group collapse
also passed. `assembly-render-schema54-1207/native-results.json` records exact
copy-only conversion of both templates and the manual mechanism example, with
current native reopen and zero OCCT calls. Do not rerun its preparation script
over existing evidence. Originals including Toyota remain unchanged. The updated
mechanism example is `build/verification/assembly-render-schema54-1207/mechanism-copy/linkage.asmz`.

Assembly-mode/manual-control regression passed in
`manual-mechanism-workspace-1207-assembly-render-b/results.json` (83.195 s),
including 15 actual root/nested/limited-slider cases in five languages.
Local delivery receipt: `build/verification/postrelease-assembly-render-delivery-20261207/receipt.json`.
GUI SHA-256: `90bae6ccdd5b9849b40951eb4f05a8f7b740ae1d96d6d789d277bfc806ed97ca`;
CLI: `1259b7add2c7d229f625ae0d9c83f3e81cd7fb35ded2209f9c1e3c98a87babe1`.
Installed Render GUI smoke passed in 36.385 s; all 224 runtime DLLs matched.
This supersedes the older local delivery hashes below. Linux, large-Assembly
latency and the public release remain unverified/unpublished.

Component-selection planar mechanism authoring and explicit mechanism-only
release of adopted rows are now verified above. Resume with the screw/nut relation.
Existing manual planar control is delivered; authoring screw/gear/belt/chain
couplings, general spatial/manual robot control, the connected-curve cam and
drive/player remain separate outstanding implementation steps. Part flexibility
is approved future preparation with H-spring and leaf types, Body ownership,
limits, final trimmed regions and rigid hooks; do not describe it as delivered.
Keep the detailed ownership, equations and acceptance scope in
`doc/ASSEMBLY_MECHANISMS.md`. No original production Assembly replacement is
authorized by the release request.

## Manual mechanism workspace delivered locally (2026-12-07)

The Mechanisms application now opens **Manual mechanism control** for existing
native planar definitions. Prepare explicitly, drag the purple View grip, reset
with Construction position and close to restore construction. Light-green guides,
native limits, nested occurrence ownership and passive repeated sources are
preserved. The current drive must have one grounded support. The shared internal
dialog, Escape, middle-button double-click OK, Cancel, resizing, source replacement
and reprepare passed for 15 root/nested/slider cases in all five languages; five
unsupported-drive cases and empty-definition feedback also passed. All catalogs
and coverage passed. Native construction/history, source vertices and material
calculation counts remain unchanged during manual interaction.

See `doc/verification/20261207-manual-mechanism-workspace.md`. Final workspace
measurement: 795 event-to-frame samples, per-case p50 33.28–33.67 ms and p95
52.91–56.75 ms including event processing and synchronous frame readback; 720
synchronous input-handler samples measured p50 0.0583–0.0774 ms. This is small
fixture evidence, not OS presentation or large-Assembly latency. No speedup is
claimed. Actual Light/Dark UI captures were visually inspected.

The GUI is installed at the root BAT's unchanged target with SHA-256
`91597493e336bc464f4331dc851c7187a33fe87ff8b0aae07ad193b0bbc2c303`.
Delivery receipt: `build/verification/postrelease-manual-mechanism-delivery-20261207/receipt.json`.
Installed GUI smoke passed; 224 runtime DLLs matched. Verified backup exists.
CLI, configuration, templates, launcher and private user models are unchanged.
No native format change, release or push was performed. Windows is verified;
Linux and representative large-Assembly measurements remain outstanding.

The next unfinished implementation is definition/relation authoring: select
members, show adopted rows, explicitly Use/Release/Restore for this mechanism,
then add supported connections. Screw/gear/belt/chain couplings and flexible Part
deformation are not implemented by this manual command. The sample native file
`build/verification/manual-mechanism-workspace-1207-f/work/manual-motion/linkage.asmz`
can exercise the installed command before authoring is available.

## Production View motion checkpoint (2026-12-07)

The production MeshView now moves real material from retained occurrence geometry,
including transparency, silhouettes, textures, embedded surface images and passive
context. Control drags publish exact transient rigid deltas; ending manual mode
restores construction presentation and ordinary selection. The final Windows
build and 410 independent raster comparisons, actual mouse/cancellation matrix,
ordinary source-wire regression and five-language catalogs all passed. See
`doc/verification/20261207-production-motion-view.md` for scope and measured costs.
At that checkpoint no installed runtime or native format changed. Workspace
integration has since been delivered above; authoring and coupling relations
remain incomplete.

## Pointer input and View control checkpoint (2026-12-07)

The user accepted the simple mechanism workflow and delegated detailed decisions.
`PlanarMotionInput` now converts the ordinary View's rays into unwrapped angular
or directed slider input, handles drive limits and exact drag-start cancellation,
and rejects stale source preparation. `MeshView` has separate light-green guide /
purple-control callbacks, tested with real mouse/key/window events in both camera
projections, two control palettes and interrupted-gesture cases. The native
4,608-pose pointer matrix, existing 2,304-pose adapter, planar core, ordinary source
wire GPU regression and five-language catalogs passed. See
`doc/verification/20261207-motion-input-controls.md` for exact scope and timings.

At that checkpoint this was not a delivered manual mechanism command: the View
control harness changed the native mechanism poses and grip, while its ordinary
material scene remained at construction. Production rendering is now connected
above; the workspace command is still required. Preserve appearance, transparent ordering,
silhouettes, clipping, passive context and common selection. No GUI/CLI install,
format/template change, user-model write or release was performed. No build/test
process is left running.

## Current steering: manual controls and simple relation entry

The user explicitly requested continuing manual mechanism controls in the existing
View. The first planar command is now delivered as described above. They
subsequently requested a screw/nut relation and a simple Add relation flow for
two selected members (screws, gears, belt pulleys, chain sprockets), with explicit
mechanism-only releases of adopted Assembly rows. The proposed flow and screw
lead/phase contract are recorded in `doc/ASSEMBLY_MECHANISMS.md`.
An interactive conversation-only screw/nut proposal demonstrates releases,
shared-style reference fields, preparation and motion. It is not application code
or evidence that screw kinematics or its relation editor exist.
No additional native format change was made. Existing format authorization still
applies within its recorded scope; protect original user models and templates.

## Native motion scene bridge checkpoint (2026-12-07)

`zima_assembly_motion_view` now connects exact prepared motion to retained current
component `BodySnapshot` packets and shared GPU matrices. Native nested leaf
identity, nonidentity child/ancestor frames, passive repeated sources and source
invalidation are covered. The 2,304-pose native matrix and 384 independently
expected CAD-to-GPU frames passed, including limits, unchanged repaint and Reset.
Only 192 matrix bytes are transferred per moving four-bar frame; no material
calculation, source vertex reupload or native transaction occurs. These are small
library/harness checks, not production GUI latency evidence. See
`doc/verification/20261207-native-motion-scene.md` for measurements and limitations.
No native format or installed executable changed. Next integrate the production
View's appearance, helper layers, silhouettes, clipping and common selection list,
then the manual command/authoring flow. Preserve exact source/occurrence identity
and measure complete interactions on representative Assembly copies.

## Rigid presentation prototype checkpoint (2026-12-07)

Shared `kernel::RigidTransform`, immutable `RigidScene` source/BVH instances and
`RigidSceneGpuInstances` matrix batching are implemented and verified. They are
not connected to the production MeshView/command flow. No format change or GUI
delivery occurred. The installed tangent checkpoint remains current.
The 5,400-ray matrix, 24 native raster comparisons, 18 synthetic GPU benchmarks,
native motion adapter, ordinary picking/source-wire GPU regressions and five-
language translation contract passed. See
`doc/verification/20261207-rigid-motion-presentation-prototype.md`.
Actual native source snapshots/occurrence frames are connected above; next preserve all
appearance, silhouettes, overlays, clipping and the single shared selection list
in the production motion display. Measure real pointer-to-presented-frame costs
before claiming responsiveness. No build/test process is left running.

## Native motion adapter checkpoint (2026-12-07)

`zima_assembly_mechanisms` now prepares exact native reference/row bindings and
publishes transient rigid deltas for immediate components. The 2,304-pose matrix,
slider, nested ownership, source invalidation, limits and ordinary-constraint
guards passed. It is an independently tested library, not linked to the GUI yet.
The installed application remains the verified tangent checkpoint below.
See `doc/verification/20261207-native-planar-motion-adapter.md` for exact phase
conventions and deliberately unsupported retained/limited placement rows.
Next: measured transform-based renderer/picking, then authoring controls. Do not
claim native timings as GUI latency or silently drop placement limits.

## Verified contour-H checkpoint (2026-12-07)

The verified contour checkpoint generalizes H-Curve/H-Sweep to one closed tangent
contour (ellipse, rounded rectangle and closed spline), keeps the redundant
circle selector removed, and adds shared direction icons/text to Revolution
and Revolved Sheet. Native storage is unchanged. See
`doc/verification/20261207-helical-base-contours.md` for exact scope and gaps.
All nine native/GUI gates, a repeated contour matrix, 72 layout cases and the
five-language guide checks passed. The installed GUI repeated the four H cases;
GUI/CLI backups and hashes are in
`build/verification/postrelease-helical-native-delivery-20261207/receipt.json`.

Verification found a shared rational-spline endpoint span bug, an OCCT integration
span omission for rounded-base pipes, and missing retained H editing input.
Those fixes passed the final Windows rebuild and focused regression checks.
Preserve the user's running application, local configuration and production files.

The user confirmed the mechanism skeleton: joint points/axes, rigid links,
prismatic guides and pitch circles with angular markers. Native gear parameters
can supply pitch circles/axes/tooth counts, but connecting two gears remains an
explicit authored action. The next mechanism stage is still the exact planar
linkage/slider display and authoring progression; gear coupling follows.
The confirmed design and its persistence/ownership boundaries are in
`doc/ASSEMBLY_MECHANISMS.md`.

The user requested Assembly tangent mates for sphere/plane and cylinder/plane.
Implementation now passes 144 native edited poses, source changes, four/five DOF,
identity, persistence, conflicts and Undo/Redo, plus the command and translation
suites. The four-case actual tangent GUI lifecycle, six localized/theme runs and
both mm/in template New Document checks passed. The normal local launcher now
uses the tangent checkpoint; its installed GUI repeated all four cases, and all
224 DLLs matched. Verified EXE backups and hashes are in
`build/verification/postrelease-tangent-native-delivery-20261207/receipt.json`.
The launcher, user configuration, templates and private models were unchanged. See
`doc/verification/20261207-assembly-sphere-plane-tangency.md` for current evidence.
The ordinary sphere-centre and cylinder-coaxial GUI gates still pass.

The broader mechanism discussion remains recorded: authored Sketch/spatial
skeletons, a guided point on a connected cam curve as the first cam case, explicit
preparation then incremental manual motion, a player using the same input, and
released construction angles retained as initial pose plus limits. Use
light-green helper geometry and purple controls. Reuse existing exact
Sketch/connected-route references; they are not restricted to straight segments.

The user approved preparation of Body-bound Part flexibility as future work,
with exactly two initial types: axial H-spring display deformation and planar
leaf bending. A Part-only Flexibility group below Renders lists definitions;
the Assembly Mechanism consumes their controls. Target selected features within
one Body; fixed and moving hooks remain rigid. Editable From/To limits and
independent states of repeated occurrences are required. The user explicitly
accepted axial wire flattening and a significantly simplified motion mesh for
responsiveness. Preserve native construction geometry and measure real
pointer-to-presented-frame cost. The concrete mapping and acceptance plan are
in `doc/ASSEMBLY_MECHANISMS.md`.

Latest refinement: allow multiple selected features of that one Body and select
a whole spring easily. Prepare the region from the final trimmed/Boolean result,
including end caps and downstream trim faces, so cuts follow the deformed spring.
Keep rigid hooks separate, resolve stable ancestry and shared boundaries once,
and invalidate preparation on source/history edits. Do not restore an untrimmed
H-sweep or recompute a cut on every frame. Native face overrides are a secondary
selection/repair option. The added trimmed-spring matrix is still future work.

The user explicitly approved the corresponding `.prtz` definitions and `.asmz`
mechanism-binding format changes, retaining extensions. Do not reask the same
permission. Inventory/backups, factory/template updates and verified isolated
conversion including Toyota remain mandatory before future persistence delivery.
This preparation has not changed either native format or implemented flexibility.

## Previous verified development checkpoint (2026-12-07)

Windows 2026120701 is already public and immutable. The subsequent Sketcher
confirmation, semantic icons and unified feedback change is committed as
`731e803b8`. Focused Windows UI/editing, external-reference, activity and FEM
checks passed; see `doc/verification/20261207-sketch-confirmation-status.md`.
That development GUI was installed at the unchanged `zima-cad.bat`
target. Its installed-runtime guidance check passed in 7.363 seconds; it has since been
superseded by the coordinated input/native checkpoint below. The
previous EXE and installation receipt are preserved under
`build/verification/postrelease-sketch-ui-delivery-20261207/`. All 224 DLLs
carried by the tested GUI runtime matched the installed runtime. Launcher,
user settings, CLI and updater were unchanged by delivery. This is a local
development update, not another public release.

The spring guide source and configurable dimension-style follow-ups are recorded
below. Neither a complete spring tutorial nor dimension-style implementation is
claimed. The agreed mechanisms stage has started with the shared planar
calculation core below; PDF viewing remains recorded backlog.

## First planar mechanism core (2026-12-07)

`zima_mechanisms` now solves simultaneous revolute/prismatic equations with an
analytic Jacobian and column-pivoted Householder QR. Independent four-bar,
slider-crank, slotted-lever, branch, limit, failure and reset tests passed. The
four-bar matrix includes 17,292 poses; native isolation adds four real Parts,
Assembly reopening and 720 transient poses with unchanged construction,
shared source snapshots, revision and Undo state and no body calculations.
See `doc/verification/20261207-planar-mechanism-core.md` for measured scope.
No GUI mechanism authoring, motion renderer or persisted mechanism is claimed.

The user explicitly approved the concrete native integration scope in
`doc/ASSEMBLY_MECHANISMS.md`: mechanism definitions inside `.asmz`, stable
placement-reference row IDs, both Assembly templates, verified backups and
explicit conversion checks on copies including Toyota. Preserve ordinary
placement semantics. Do not overwrite protected project originals. Continue
with the approved native contract and its regression checks, then the actual
transform-based View/authoring integration; general robot dragging remains later.

## Native mechanism definition checkpoint delivered (2026-12-07)

The approved schema-53 definition storage and stable placement-row IDs are
implemented and delivered locally. Native lifecycle, copy-conversion, rebuilt
Assembly and component-command checks passed. Both mm/in templates were rewritten
by the new native writer and passed normal GUI New Document in all five languages. Both
Assembly templates, GUI and CLI were then delivered together. Installed New
Document tests passed again for both unit systems in all five languages; startup
guidance passed too. The launcher and user config remained unchanged. Exact scope, local
backup/inventory receipts and remaining gates are in
`doc/verification/20261207-mechanism-native-definitions.md`. Mechanism authoring,
reference resolution and transform-based playback remain subsequent work.

## Input and presentation checkpoint (2026-12-07)

Full Windows GUI checks now pass for startup guidance, General Surface, Loft,
Surface Trim and Sections; numeric/unit/lock/expression, Drawing and five-language
translation checks also passed. See `doc/verification/20261207-input-consistency.md`
for exact logs, matrices, timings, deliberately preserved command differences
and the pre-existing Helical cap-plane verification failure.

- Startup Vladimír is anchored at the upper left and explains working-directory,
  New File and Open File setup. Both themes, five languages and closing the last
  tab passed; elapsed completion feedback no longer overwrites idle guidance.
- Owned Surface/Loft Sketch Properties publishes exact authored point/curve
  references. Actual point/edge placement, source immutability and subsequent
  Sketch external-reference/outline persistence now pass. The projection fixture
  explicitly restores XY after testing automatic placement plane selection.
  The protected shared placement solver is unchanged.
- Decimal input refines below one displayed unit down to display precision.
  Unit conversion and special increments stay unchanged. Native and GUI tests
  cover signs, boundaries, zero, off-grid ranges, 0--12 decimals, locks and
  wheel/keyboard/arrows; the independent Loft matrix covers 96 dimension states,
  144 edits and 108 drags plus persistence and Undo/Redo.
- Language flags, theme sun/moon and shared azure rotation icons are implemented.
  Flags/theme popups were visually inspected in both themes. Rotational values
  and handedness are unchanged; linear left/right choices remain linear.
- The shared reference-field adapter is used for Helical initial point, Surface
  Trim retained region, Drawing Detail source and Section component locator.
  Each preserves its own removal/replacement/read-only/inspection semantics.
  Correspondence ordering remains a separately documented multi-point workflow.
- After discussing the redundant base-circle field, the user explicitly asked
  to remove it. It is now absent in source; a sole nonconstruction base circle
  is taken from the Sketch automatically, including after redrawing. Existing
  valid identities are retained; ambiguous circles are not chosen arbitrarily.
  The initial-point field remains. Final Windows build, actual GUI input,
  automatic-circle lifecycle, units and all five language checks passed; the
  wider pre-existing cap-plane test failure remains explicitly recorded.

These are local development changes. Public release 2026120701 remains immutable.
Native mechanism GUI authoring, reference resolution and transform-only motion
rendering remain separate subsequent work, not a finished feature here.

## Latest user sequencing (2026-12-07)

Complete and publish the verified Windows repair release, then immediately start
the first mechanism implementation stage described in `doc/ASSEMBLY_MECHANISMS.md`:
a planar four-bar, revolute joints, a grounded link, one driven input and separate
construction/motion states with transform-only rigid motion. The user explicitly
confirmed this sequencing. Further large Toyota STEP Cut/physical-analysis/Save
optimization is deferred: it is an exceptional workload, and 31.934 s Cut / 89.042 s
first Save remain documented limitations rather than a finished speed target.
Historical protected Toyota recovery remains separate; no original replacement
is approved by the general release instruction.
The user also explicitly requires manual dragging of a multi-joint robot arm,
with a weighted preference among valid poses. This is not a request only for
scripted playback. The mechanism design now records hard joint/limit/closure
constraints, continuity from the previous accepted pose and secondary normalized
joint-movement weights; a concrete numerical solver is still to be verified.
Preferred default: movement resistance increases with joint-chain distance from
the grabbed member. Nearby effective joints adapt most readily, with smooth
handoff to other feasible joints at limits/singular configurations. Use kinematic
graph distance, normalized coordinates and a simultaneous constrained solve;
do not infer a joint hierarchy from screen distance or sequentially break links.
The user authorizes independent example creation for the mechanism tests after
publication, beginning with a four-bar and then a multi-joint dragging example.

## Post-release diameter/radius text dragging in all views (2026-12-07)

The five supplied UI screenshots for the Bend layout, diameter/radius dimensions,
toolbar popup direction and Sketcher header are preserved locally under
`.local-backups/20261207-post-release-ui-reports/`, with byte counts and verified
source/copy SHA-256 values in `manifest.json`. These private screenshots are not
release assets. The H-sweep model and image have their separate backup below.

After completing the Windows release, investigate and fix the reported older
Drawing defect: the diameter dimension text cannot be dragged inside the circle
to the middle of its dimension line, between its arrows. The supplied screenshot
shows dimension `d2`, diameter 38.86, in `EQWEQE.drwz`, with its text outside.
Screenshot: `codex-clipboard-5b328141-006d-4cdb-bba8-582b900bee8b.png`.
The user reports the same problem with the shown radius dimension `d4` in
`codex-clipboard-4c885c1d-2a75-456b-ac47-d444fd41c182.png`. Include both diameter
and radius presentations and dragging text between outside and inside positions.
The user also reports the problem in Sketcher and requests checking the 3D View.
Scope therefore covers Drawings, Sketcher and model-view dimension inspection.
Text movement must preserve the measured/driving value, constraints, source
references and authored geometry. Follow the mandatory Sketcher dimension/edit/
drag matrix where that implementation is affected, including actual mouse use.
The user's latest instruction is to record this request only for now and continue
the Windows release; do not start its implementation before publication.
Reproduce actual mouse dragging on an isolated drawing; preserve diameter value,
source references and ordinary selection. Verify inside/outside text placement,
orientation, view scale, save/reopen, Undo/Redo and PDF/vector export. The current
Windows candidate remains unchanged. Implementation and verification are pending;
this documentation-only note introduces no user-visible text.

## Post-release reported H-sweep deformation (2026-12-07)

The user reports a collapsed/deformed H-sweep near the end of the helix in
`EQWEQE.prtz` and explicitly requests preserving the case for later diagnosis.
The saved original was found in
`C:/Users/vladi/Prace/ZIMA-Engineering/03-CAD/01-ACTIVE_PROJECTS/ZE-CAD/`.
Its byte-identical copy and the supplied screenshot
`codex-clipboard-6601e829-66aa-4f58-a2fc-d87790d05cb5.png` are retained locally at
`.local-backups/20261207-reported-h-sweep-EQWEQE/`, with file sizes and SHA-256
values in `manifest.json`. Source hashes were unchanged before and after copying.
Do not modify the original. Reproduction, native solid validation and separation
of a geometry defect from a presentation defect are pending after publication;
the screenshot alone does not establish a cause. No product change was made.

## Post-release toolbar dropdown direction (2026-12-07)

The user requests that the Basic views and Selection / All toolbar dropdowns
open downward immediately below their fields. Do not shift the popup upward
to align its currently selected row with the field. The screenshot
`codex-clipboard-e707842c-5b18-4a4e-8d5a-3a9ab12b9c46.png` shows the Basic views
popup extending above the toolbar. Preserve icons, selection, keyboard behavior
and localization; verify the popup position across selected items, DPI/scaling
and application window sizes. This is recorded for work after the current
Windows release; no implementation change has been made.

## Post-release placement picking through occlusion (2026-12-07)

The user reports a regression in right-button candidate cycling during placement:
cycling currently offers objects at the visible hit, but no longer offers occluded
faces of a visible feature under the cursor. Restore access to those exact faces
for component placement in Assemblies, feature placement in Assemblies and feature
placement in Parts. Occluded faces of visible features are distinct from hidden
or suppressed objects; preserve existing visibility and ownership contracts.
Reproduce actual right-click cycling and left-click confirmation in all three
contexts, preserving reference identity, wire-only inspection, Cancel, save/reopen
and Undo/Redo. Measure candidate discovery and reference confirmation on a large
Assembly while preserving geometric correctness. No cause has been established.
The user explicitly requests recording this for future work; do not modify the
current Windows candidate or the protected shared placement contract now.

## Post-release website tab from the application wordmark (2026-12-07)

The user requests that clicking the `ZIMA-CAD` wordmark at the top right open
`https://zima-cad.org` in a new application web tab. Reuse the established browser
tab-opening path and preserve existing document tabs and editing state. Provide
the existing clickable-link affordance and localize any added tooltip/accessibility
text in all five languages. This is a future-work note only; implementation and
verification remain pending after the current Windows release.

## Post-release Assembly render command and Tree group (2026-12-07)

The user reports the missing Create render command in Assemblies and requests
a top-level Renders group immediately below Sections in the Assembly Tree,
consistent with Parts. Inspect and reuse the existing Part rendering command,
properties and saved-render workflow. Preserve Assembly occurrence transforms,
visibility, materials and textures. Verify creation, later editing/opening,
save/reopen and Undo/Redo as applicable, and localize new controls in all five
languages. This is recorded for future work after the current Windows release;
no implementation or verification has been performed yet.

## Post-release render compatibility with embedded textures (2026-12-07)

Separately, the user requests checking whether the renderer supports the newly
added embedded material/surface textures. Inspect the render input path before
claiming support. Compare rendered Parts and repeated/nested Assembly occurrences
against the 3D View for texture presence, assignment, UV orientation and scale,
including transformed occurrences and embedded-image persistence after reopen.
Account for intentional lighting differences when comparing appearance. Reuse
the existing texture data and mapping; preserve native embedded ownership and
avoid required external image dependencies. Record any missing renderer support
and implement the necessary focused integration after the current Windows
release. No compatibility result is established by this note.

## Post-release localized Sketcher Tree heading and icon (2026-12-07)

The user requests reviewing the plain `SKETCHER` heading above the editing Tree:
localize it and prepend the existing shared Sketch icon. Use the established
Sketcher term in each catalog (Czech `Skicář`) across cs/en/de/fr/ru, consistent
with the rest of the application. Verify readability, alignment and icon contrast
in Light and Dark themes, including a live language/theme change. This is a
presentation-only follow-up after the current release; preserve Sketcher state
and editing behavior. Screenshot: `codex-clipboard-4f774ba0-1fa3-420e-986a-170ffe36b902.png`.
The user subsequently requested and explicitly approved moving the existing Sketcher OK and Cancel
actions from the right tool panel into this same Tree header, directly after
the Sketcher title. Agreed layout: shared Sketch icon and localized title on
the left, OK/checkmark and Cancel/cross on the right. Keep both actions accessible
when the Tree narrows and translated labels grow. Preserve commit/discard
semantics, keyboard handling and middle-button confirmation; do not introduce
an extra transaction or independent confirmation path. Scope is the Sketcher
header, not a global relocation of all Properties actions. Review the compact
layout together with the localized heading after publication.
Native implementation is complete after publication: the Tree header
and View controls reuse the existing QAction objects. Windows GUI
checks passed in all five languages and both themes. Verification is
tracked in `doc/verification/20261207-sketch-confirmation-status.md`.

## Post-release optional Sketcher confirmation overlay (2026-12-07)

In addition to the agreed Tree header actions, the user proposes prominent OK
and Cancel controls inside the Sketcher View. The Tree actions
must remain available regardless of this overlay's visibility. The user clarified
that this must be transparent graphics integrated into the View, not a window,
framed control box or floating panel. Their reference was another application's
transparent triangular corner graphic; use that as a functional reference, not
as a detailed design to copy. Explore an original ZIMA-CAD corner motif with
clear separate hit areas, a green confirmation check and red cancellation cross,
consistent with the shared style and both themes. Preserve readable/accessible
action names even if the primary presentation uses graphical symbols.
The user explicitly authorizes creating a visual proposal after completing the
release, to review its appearance before integration. They confirm a large,
clearly legible checkmark and X as the primary controls on a transparent
background. Keep this proposal/review step distinct from finished implementation.
The first proposal compared otherwise identical upper-right and lower-right
positions, initially preferring the lower-right corner. After reviewing it,
the user explicitly approved the check/cross size and colors and requested
trying the upper-right corner as the preferred position. Preserve those approved
visual properties and adequate edge spacing and clearance from existing controls.
Make the overlay optional through a persisted user-configuration preference.
Use the same existing confirmation/cancellation actions as the Tree, including
enabled states, commit/discard behavior and keyboard/middle-button handling;
duplicate presentation must not create duplicate callbacks or transactions.
Keep it confined to active Sketcher editing and avoid obscuring important view
controls or swallowing model navigation outside the buttons. Review narrow
views, DPI, five-language labels and Light/Dark appearance. This remains a
development change after the immutable published release. The native overlay
and persisted setting have been implemented, verified and installed locally.

A conversation-only visual proposal is now prepared after publication of
Windows 2026120701. It compares `Nahoře vpravo` and `Dole vpravo`, now
showing the upper-right variant first, with transparent large check/cross actions and
the Tree header actions retained. Shared preview options cover Light/Dark,
symbol size, labels and overlay visibility. The preview also illustrates the
requested yellow dimension and green constraint icons. Browser checks cover
both variants and themes at outer widths 1024, 736 and 320 px, confirmation
feedback, Tree cancellation and hiding the overlay while retaining Tree actions.
These are mockup checks only, not validation of native Sketcher behavior.
Review feedback approves the constraint link icon and check/cross appearance;
the revised dimension icon must depict a yellow dimension line with two arrows
and extension lines, rather than a ruler. The revised proposal also removes the
bottom status strip and routes its simulated feedback through the existing
Vladimir message location inside the View. This proposal preceded the native
implementation now verified. Native controls and their setting are
localized in all five catalogs.

## Post-release semantic Sketcher dimension and constraint icons (2026-12-07)

The user requests yellow dimension-command icons and green constraint-command
icons in Sketcher, so the two groups are easy to distinguish and correspond to
their View annotations. Reuse shared icon generators and existing semantic
palette colors. Verify Light/Dark themes, live theme changes and normal, hovered,
pressed and disabled states. Preserve action behavior, translated labels/tooltips
and ordinary selection-state ownership; this is a scoped presentation change.
The user approves the green link-shaped constraint icon shown in the proposal.
The dimension icon must visually represent a yellow engineering dimension:
dimension line, two arrowheads and extension lines, not a ruler pictogram.
Native dimension/constraint artwork and semantic palette colors are implemented;
the recorded theme/DPI and interaction checks passed.

## Post-release unified status and progress presentation (2026-12-07)

The user approves removing the bottom status/progress strip to recover model
View space. Ordinary status, guidance and errors must use the existing Vladimir
message presentation; long-running operation progress uses the existing central
progress presentation. The user explicitly confirms that any information found
only in the old strip must be transferred to Vladimir rather than discarded.
Before removing native controls, trace all status/progress publishers and verify
that errors and operation completion remain visible, with cancellation and
overlapping-operation behavior preserved. Localize any changed visible messages
in all five languages and verify both themes. This is a requested follow-up;
the native implementation is now verified and installed locally. During native review the
user explicitly rejected the percentage bar and requested only counting seconds.
The final central presentation therefore contains only localized elapsed seconds,
without a bar, phase text or spinner. Completion messages and elapsed seconds
move to Vladimir. Keep the hidden status publisher's diagnostic unchanged.
The update-available link retains its Settings action.

## Follow-up configurable dimension terminators (2026-12-07)

The user requests selectable dimension marker styles for mechanical and
construction use. Offer three explicit visual choices: closed triangular arrow,
open two-arm arrow and oblique slash tick. Users choose their preferred styles;
do not force a construction preset. A dedicated dimensioning section in Global
Settings should show recognizable previews and marker sizes. Distinguish linear
and chain dimensions from angular, diameter and radius dimensions. A chain
dimension uses one tick at a shared segment boundary, not two overlapping ticks.
Keep the diameter/radius symbols and measured values independent of terminators.

Initial research on 2026-12-07:

- The [Czech standards catalogue](https://csnonline.agentura-cas.cz/Detailnormy.aspx?k=70625)
  lists CSN 01 3420 for construction general-arrangement drawings. Its public
  preview does not expose all dimensioning clauses.
- [ISO 129-1:2018](https://www.iso.org/standard/64007.html), with
  [Amendment 1:2020](https://www.iso.org/standard/75971.html), covers general
  dimension presentation. [ISO 7519:2025](https://www.iso.org/standard/89718.html)
  is the current international construction-drawing edition; do not describe
  the withdrawn 2024 edition as current or assume an identical Czech adoption date.
- [VSB construction teaching material, section 1.8.8](https://otto.vsb.cz/~acad/studijni-materialy/ps1esf/pravidla-tvorby-vykresu.html)
  distinguishes oblique ticks for lengths from arrows for planar angles and
  radius/diameter dimensions on circular arcs. It describes right-leaning
  45-degree ticks in the reading direction. This is teaching evidence, not
  verification of every clause of the current standards.
- [Autodesk's terminator reference](https://help.autodesk.com/cloudhelp/2026/ENU/AutoCAD-LT-MAC/files/GUID-6E09DCCA-313F-4FF4-BB1B-F41B512B9CC9.htm)
  documents closed, open and oblique/architectural markers. Its
  [dimension-line extension reference](https://help.autodesk.com/cloudhelp/2024/ENU/AutoCAD-Core/files/GUID-8EA3CEFF-F842-4EFD-B7D8-3D9BA6AFBBCF.htm)
  also distinguishes line extension beyond ticks. Plan this geometry explicitly,
  rather than replacing an arrow polygon without reviewing line endings.

Implementation has not started. Trace the common annotation layout and both
interactive and PDF/print/DXF output before editing. The Drawing renderer also
uses the arrow helper for section traces; a dimension setting must not silently
change unrelated arrows. Preserve measured geometry, picking, text placement,
reference identity and Undo/Redo. Agree any native persistence change separately:
global defaults versus document-owned portable appearance remains a design
decision. Verify chain boundaries, short segments, rotations, zoom-independent
paper sizes and all dimension kinds; localize new controls in all five languages.
No claim of full standards compliance has been established from public previews.

## Spring example preserved for guides (2026-12-07)

At the user's request, the saved `SPRING.prtz` from the local `ZE-CAD-01`
project was copied without modification to
`www/0300-documentation/work-examples/03-SPRING/SPRING.prtz`.
The 5,232,455-byte source and copy have SHA-256
`6a568aa286efc3c55a598fcb7f39185238b76ea4fb046f32797d76d8c163a0f7`;
the source hash was rechecked after copying. The supplied screenshot shows a
variable-coil spring with `H-tažení 01` and `Tažení 01` in the Body history.
It is a guide source, not a newly validated spring-design tutorial.

The original screenshot and provenance manifest are retained privately in
`.local-backups/20261207-spring-guide-source/`. The full desktop screenshot
contains chat and must not become a public guide image. Before adding the
example to guide navigation, verify its editable construction on a copy and
prepare the instructions and clean application screenshots in cs/en/de/fr/ru.
No guide navigation, published website or original user model was changed.

## Follow-up integrated PDF viewer (2026-12-07)

The user proposes a simple internal PDF viewer: opening a PDF, especially an
exported ZIMA-CAD Drawing, from the application File Manager should open a new
application tab. Keep a Tree on the left and the PDF in the central area.
The user's subsequent refinement places Print in the Tree header, in the same
position as Sketcher OK/Cancel, so the first viewer needs no right command panel.
Initial scope is viewing, page
navigation, zoom/fit and printing. Reuse an established PDF rendering/printing
engine rather than inventing a PDF format implementation. The user specifically
suggests Poppler; its existing Qt 6 binding is a candidate
(https://poppler.freedesktop.org/api/qt6/). Select an existing engine after checking
needed capabilities, dependency packaging and license compatibility. Do not change system
file associations as part of this internal navigation feature.
Later Tree extensions may expose embedded PDF layers and annotations and allow
visibility changes when the document actually contains those structures; do not
infer authored layers from an arbitrary flattened export. Localize controls in
all five languages and verify both themes, multipage documents and print output.
This is recorded follow-up work; implementation has not started. The currently
approved Sketcher/status work and agreed mechanisms plan remain active.

## Next-release Bend dialog layout (2026-12-07)

The user requests moving the existing Bend Properties `Symmetric` checkbox
from the right of the two extent fields to its own left-aligned row immediately
above the `Side 1` / `Side 2` labels. It controls both sides and should read as
their shared setting. This is explicitly assigned to the next release, after
the current Windows candidate; implementation and GUI verification are pending.
Keep the existing symmetry behavior and localized labels. Verify creation/edit,
checked/unchecked states, resizing, both themes and all five UI languages.
The supplied screenshot is `codex-clipboard-9395ff20-5988-475e-9b80-b909f0a38b17.png`.
This documentation-only update adds no user-visible text.

## Next-release external Sketch selection through a solid (2026-12-07)

The user requests selecting a solid in a feature's external Sketch input when
its authored source Sketch is hidden. First inspect whether the existing picker
already resolves that selection to the source Sketch; if not, extend the shared
linked-Sketch entry path after the current Windows release. The user clarified
that selection takes the complete source Sketch, exactly as direct Sketch
selection does, without a new partial-curve selection workflow. Reuse the authored
Sketch definition and its existing reference/detachment contract, not geometry
reconstructed from tessellated or calculated solid boundaries. Keep source and
occurrence identity explicit. Resolve the selected feature's authored source;
imported solids without an authored Sketch cannot supply such a reference.
Verify actual View selection, source
updates, detach/Cancel, save/reopen and Undo/Redo in Part and Assembly contexts.
Implementation and verification remain pending. This note adds no UI text.

## Published Windows 2026120701 acceptance

The verified Windows release is public at
https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120701
since `2026-12-07T10:40:15Z`. Immutable source/tag identity is
`c49e1e139f0d06d0f155809969dd3e87e0a76316`. All required native, signed-package, 22-case GUI,
anonymous download/signature and current/previous updater checks passed.
The normal root `zima-cad.bat` launches the accepted binaries, with previous
executables backed up and personal configuration preserved. See
`doc/verification/20261207-windows-0701-public.md` and its JSON evidence.
The source tag remains immutable; this acceptance documentation is a later commit.
All future-work notes above remain pending. The next implementation stage is
the authorized independent planar four-bar mechanism example, using the existing
mechanism design and separate construction/motion transforms.

### Earlier release verification checkpoint (superseded by publication)

The candidate and signed archive from `fb751b2d46aeeb61b9445d982848522ed9c0d5ba`
have completed packaging smoke, all 17 Sheet gates, 1,705 factory native loads,
29 additional gates and two final kernel gates. Attempt 06 was interrupted only
by its disk guard during extraction; attempt 07 verified and completed the same
archive. The signed archive is still local and **must not be published**: the
final packaged GUI matrix stopped at the reference-repair Cancel check.

That check exposed lost authored frame metadata in retained Assembly annotation
layers. Corrective commit `c49e1e139f0d06d0f155809969dd3e87e0a76316` passes the complete
repair-guide GUI, scene annotation pixels/choices/restoration, eight valid and
unresolved rotated frame cases with native save/reopen, and repeated nested
source edit/Undo/Redo frame/reference checks. See
`doc/verification/20261207-assembly-annotation-frames.md`. All 22 local GUI cases
now pass. A theme-dependent Sweep framebuffer verifier was corrected to check
the actual foreground in light/dark themes, with an outside-circle negative
control; no Sketcher product behavior changed. The 309-source Assembly workflow
also passes with unchanged source hashes: reference confirmation 0.168 s, changed
Save 2.440 s, unchanged Save 0.206 s and reopen 30.350 s. Saves do not evaluate
history or republish/upload material. Final clean package/public acceptance
remains pending, with both annotation contracts added to 31 additional gates.
The clean replacement candidate at that commit passed all 17 Sheet, three FEM,
one toolbar, two Spline and three Gear gates. Attempt 08 was stopped by the disk
reserve guard during extraction, after its complete ZIP had been created.
Attempt 09 revalidated every archived member and restored 9,826 incomplete or
missing extraction members; full package/native-reader/GUI/FEM smoke passed.
The accepted unsigned archive SHA-256 is
`57f75ec924c623c88cf70cbd835a707617befed1e89845abfd339539aef0d4f7`.
All 31 additional clean gates passed in 404.573 s and both dependent kernel gates
passed in 4.883 s, with the exact clean GUI/CLI hashes. Signing produced archive
SHA-256 `8a2d09ae783e3123231c969b3f2741e8ced9582b66a1c2b2979daafb435d9e26`,
but its temporary validation extraction exhausted disk space. The complete ZIP,
manifest and signature were retained; no signed acceptance receipt was issued.
`build/release-0701/finish-signed-archive.py` verifies publisher and installed-build
signatures, exact candidate correspondence, source/runtime inventories, every
member SHA-256, CRC and safe paths, then reuses one extraction for full signed
package smoke and all 22 GUI cases. All checks passed: signed package smoke
took 505.318 s and the 22 GUI cases totalled 490.724 s; packaged hashes are unchanged.
Public upload/download/updater acceptance remains pending at this checkpoint.
The published release is still 2026120401. The 2026120701 tag now identifies
c49e1e1 and is pushed; the source commit is pushed to the development branch.
The user saved and closed the normal application, and the fully verified GUI,
CLI and updater were installed under the stable root BAT before public upload
finished. Previous EXEs are backed up, all 350 stage/local DLLs match, and personal
configuration, BAT and Qt configuration are preserved. Evidence is in
`build/verification/accepted-local-delivery-0701/manifest.json`; public verification
was explicitly pending at local delivery. Two identical
superseded unsigned fb751 ZIP copies were removed after digest verification;
the signed archive, receipts and source remain retained. Two old extraction
directories were subsequently removed manually by the user after signed-archive
comparison and verified backup of differing test/configuration files; automatic
recursive deletion was rejected as `blocked by policy`. No previously rejected
deletion target was retried. Further lossless compression preserved every file's
bytes and modification time: receipt 09 records 868,488,408 bytes saved, and
receipt 10 records another 370,468,056 bytes across 491 completed staging/test
files. Actual recovered allocation is distinct from concurrent changes in total
free disk space.

### Earlier candidate checkpoint (superseded by the frame correction above)

Clean attempt 05 at `41e28babd7bb28ebdabcee50cec1fb772c03a25a` supersedes
the functional results below: all 17 Sheet gates pass (1428.96 s), all three
FEM gates pass (101.63 s), the toolbar GUI gate passes (15.18 s), both Spline
gates pass (60.96 s), and all three Gear gates pass (124.17 s). The clean
GUI/CLI report that commit with `source_modified: false`. Packaging then stops
before archive creation on stale website-output hashes for already converted
native guide examples. The generated inventory has now been refreshed; all
12 native example hashes match their earlier verified conversion receipt.
The five native Surface from Solid guide screenshots have also been visually
reviewed and their capture-manifest hashes refreshed without changing pixels.
Website validation passes all 932 HTML pages, 26,957 local references,
five-language coverage and the exact public/runtime inventory. See
`doc/verification/20261207-release-website-manifests.md`.

No signed package or new GitHub release exists yet. The local unpublished tag
currently points to `41e28bab`; it must follow the committed manifest correction
before the next clean candidate. Additional kernel/reference gates and the
final packaged acceptance still need to run against that candidate. Automatic
approval review rejected deleting the failed attempt's generated directory
`C:/zcb/releases/0701/r/p-k4jofbu3` with reason `blocked by policy`. It is
retained; lossless filesystem compression is being used instead. Do not retry
that deletion through another command, API or move. Attempt 05's receipt is
`build/verification/release-0701-resume-05.json`; its disk guard did not trigger.

### Earlier candidate checkpoint (superseded by attempt 05 above)

The last completed clean-build attempt uses source commit
`c379e17f9bae330e1c6c3a4f9efa9d7cb00c81b9`, pushed to
`origin/codex/sketcher-mechanisms`. The local annotated tag
`ZIMA-CAD-2026120701` points to it; the tag is not yet pushed and the signed
Windows release is not published. A clean detached packaging worktree exists
at `C:/zcb/releases/0701/tree`. The clean Release GUI/CLI and required Sheet
test executables have built in `C:/zcb/releases/0701/r/b`; the fresh CLI reports
version `2026120701`, commit `c379e17f9bae330e1c6c3a4f9efa9d7cb00c81b9`,
`source_modified: false`, MSVC 19.51.36248, Qt 6.11.0 and OCCT 8.0.1.
The initial `606cb168` build passed 16 of 17 mandatory Sheet tests and stopped
packaging on the drafted-box correction operation count. The corrective change
computes the Bend path anchor in the authored local plane, removing a spurious
world-coordinate cancellation residual without rounding geometry. Its 720 frame
cases, focused drafted-box geometry/persistence matrix and 36 attachment cases
pass; see `doc/verification/20261207-bend-local-anchor.md`. The clean `c379e17f`
pipeline now passes all 17 Sheet gates (1426.79 s), all three FEM gates
(100.55 s), and the Sketch toolbar GUI gate. It stopped before packaging on
the native stepped-spline runout gate: incremental and cold regeneration have
equal volume but different original-reference sets. The Spline GUI gate passes.
All 29 additional gates passed (398.67 s), as did all three Gear gates
(128.69 s) on that build. The corrective single-Add scheduling change now passes
the complete native Spline suite, including a strengthened face/edge/point/axis
identity assertion, and both direct-batch treatment and boundary-union suites;
see `doc/verification/20261207-single-add-reference-identity.md`. The next clean
candidate must use that corrective commit and rerun release acceptance. Attempt
04's disk guard did not stop the process. Candidate, signed-package and publication acceptance remain
pending; no new archive exists. The verified development GUI/CLI below are
installed at the ordinary root `zima-cad.bat` target with prior executables
backed up under `build/verification/local-delivery-2026120701-v1`.
Their build identity remains the pre-commit development identity, not a clean
release build. Personal configuration and the root launcher are unchanged.

Before refreshing the stage, exact Git-archive comparison verified all 15,932
tracked files at `c379e17f` unchanged. The 287 generated test files were retained
outside the source under `C:/zcb/releases/0701/r/test-artifacts-c379e17f`, with
all SHA-256 hashes preserved. This includes `build`, `Projects` and the generated
unsaved-document screenshot, not user project data. Receipts:
`release-0701-stage-audit-c379.json`, `release-0701-retained-tests-c379.json`.

Disk preparation retained every original Git object: nine bounded loose-object
packs were verified before removing their redundant loose copies, followed by
a passing full Git integrity check. Lossless NTFS compression of 7,172 retained
files recovered 4,201,066,702 allocated bytes with unchanged SHA-256 and timestamps.
The clean obsolete `lazy-body-evaluation` worktree was removed through Git after
verifying its exact tracked inventory and reachable commit; the dirty
`ordered-feature-limits` worktree was retained. The clean packaging checkout is
sparse, while its separate exported build source remains complete. Evidence is
under `build/verification/` in `git-loose-batches-0701/receipt.json`,
`compressed-retained-copies-0701.json`, `retired-lazy-worktree-0701.json` and
`sparse-packaging-tree-0701.json`. The owned packaging process is guarded against
free disk space falling below 2 GB. Automatic review rejected removing the old
local signed 0101 ZIP; it remains untouched. Do not retry that deletion through
another API. The user already removed the extracted 0401 package, so the planned
previous-version updater check uses the intact 0101 installation and records that
actual version explicitly; its updater implementation matches 0401.

`VERSION` is `2026120701`. The current CLI and first GUI candidate were built
successfully; their hashes are in
`build/verification/release-2026120701-runtime-identity-v1.json`.
After the final Assembly-only appearance guard, the current GUI SHA-256 is
`4ae4f69b5e99b387955e566defacd8078bae99c1dcd964ba08aa721a1212015b`;
the CLI remains `b8b117ec773f2ad99cc8f0048a75573f718aa782e9f7fdbe45b2f28a6251c47b`.
Both report build `2026120701`; identity receipt v2 records their complete metadata.
The final demanded-boundary/cached-sheet-tool fix passes all 14 native gates
in `required-boundary-tool-reuse-gates-v4.log` (128.09 s), including the
common-parent warm/cold equivalence and complete Twisted Sheet suite.
The separate fixture gate also passes (2.36 s). The wider checks mentioned as
pending below are superseded by these results.

The representative Assembly was prepared as 309 current-format native files
in `assembly-performance-current-v2/ZE-CAD-01`, retaining all original hashes.
An independent decoded-payload comparison passes for all 20 Assemblies after
normalizing only the approved format/default fields. Preparation required an
offline-converter correction for the existing compressed v2 storage envelope;
the runtime reader was not changed.

`assembly-save-2026120701-v2` passes the actual GUI Sketch/Undo/Redo/Save/reopen
workflow (92.02 s total). Changed Save is 2.30324 s, unchanged Save 0.181507 s,
and reopen 28.8981 s. Save performs no geometry calculation, source refresh,
material publication or GPU mesh upload. The saved Assembly is 24,168 bytes;
all 309 source files remain unchanged. These are warm local measurements, not
a cold-start comparison or a claim that opening takes two seconds.

The large texture GUI gate exposed material republishing on Appearance
Undo/Redo. The diagnostic run measures 8.45/8.87 s in the scene stage, with no
geometry calculation (`texture-large-profile-v1`). A command-owned proof for
the latest in-Assembly Part appearance transaction now passes verification:
exact revision pair, every open source generation, immutable calculated
allocation, active context and View publication must still match. Any unrelated
edit/publication retains the ordinary history refresh. The GUI test now covers
three successive Undo/Redo pairs, per-action publication counters, intervening
Body visibility and native texture persistence. The large fixture loads only
reference metadata while preparing its wrapper, avoiding a second hydrated
copy of the performance model. Build `appearance-history-retention-build-v1`
passes; the small GUI gate passes in 7.73 s and large gate `texture-large-v2`
passes in 76.04 s. Complete Undo/Redo samples are 739/737, 822/767 and 742/762 ms,
with zero material publications/GPU mesh uploads and no OCCT work. Source hashes
remain unchanged. Both dialog-theme screenshots were visually reviewed.
A subsequent guard explicitly limits reuse to Assembly display; build v2 passes.
All six current Bend/Appearance native/GUI gates pass in
`release-bend-appearance-gates-v1` (111.43 s), including the texture scene,
attachment, arc Bend and downstream material contracts.

Final-kernel factory regression passes all 1,705 assets in 1,279.6 s
(`post-batch-factory-inventory.json`, output `post-batch-factory-v1`).
Every asset passes native readback with converter SHA-256
`b2a9802107a1d25e11d4a8dbdf76c30abac0d2c4951c29a78144431ccd951d0b`.
This is a non-installing regression of the already installed library. The 142
Drawings include five blank start templates and 137 reference Drawings. The
post-kernel reference-Drawing gate passes all 137 in 190.57 s, including 783
Drawing dimensions, 30 model dimensions, explicit regeneration, Save As and
native reopen. All source hashes remain unchanged. Evidence:
`post-batch-drawing-gates-v1/verification-summary.json`.
Twisted Sheet cache publication v4 is refreshed and installed with unchanged
authored history, compared old geometry, exact native readback and a retained
backup. New fixture SHA-256 is
`2b061a0fd277853e7a52ed0c7eed9b85fb3f56a0c0ce4cf89a783745022f7c5c`;
`required-boundary-tool-reuse-fixture-v5.log` passes (2.30 s).
Actual Toyota Workspace regeneration/save/close passes on isolated current-format
copies (`verify-toyota-workspace-v2.py`): Skeleton 116.43 s and Assembly 103.79 s.
The initial driver tried preparing the Assembly before its Skeleton had a saved
calculated result; that fixture-ordering error was corrected without product edits.
Independent Assembly payload comparison differs only in the approved version
51 to 52; identities, placements and references are unchanged. Skeleton authored
history differs after Save only in 16 equivalent support-plane snapshots, with
maximum plane offset error 6.83e-13 mm and normal error 9.48e-16. Its exact cached
shape/compound and mesh bytes match the previously sampled recovery candidate;
its physical values are not bitwise equal after Workspace Save. Historical shape
equivalence still fails and remains unapproved. Current reference diagnostics are
in `toyota-recovery-20261207/workspace-v2/skeleton-contracts.json`; do not conflate
their compact reference counts with the earlier unpruned diagnostic.
The current GUI opening gate also passes (49.97 s process / 44.82 s first frame,
66,409 triangles, NVIDIA presented frame). Current and protected source hashes
remain unchanged; receipt is `workspace-v2/gui-opening/receipt.json`. Historical
recovery remains unapproved and is deferred separately from the Windows release.
Toyota still requires exact geometry/reference equivalence before any original
replacement. Preserve private backups and user work: never stage all untracked
files. A clean release worktree is required for packaging the selected commit.
The old `C:/zcb/releases/r0401/s` source stage is incomplete and is not eligible
for verified build reuse. Prepared build/sign scripts use a new clean tree and
stage below `C:/zcb/releases/0701`. No gate is bypassed. The explicit staging
plan excludes private backups, unrelated documents and 22 untracked manufacturer
downloads; factory `config.ini` is a separately reviewed candidate, never the
personal working settings. The package-tool tests pass (16 tests, two Linux-only
skips). The protected signing key is located by the prior release script; only
its path was inspected, and no private material was read or exported.

The post-format stock audit verifies all 450 installed native hashes against
their successful conversion outputs and all original thumbnail hashes/links.
Exactly 450 stale file-modification timestamps were refreshed in metadata;
no other indexed values, native models or SVG/image bytes changed. Category
and stock metadata checks and four table-import tests pass.

The read-only old-publication audit verifies 24,582 files (3,449,953,782 bytes)
under `pub0401/ZIMA-CAD/source/2026120401` and `windows/2026120401` against the
preserved signed ZIP SHA-256
`f9561af7bcd81d989eb05d2338914a62e09b431f5e5702e18ffad984e3334ad8`.
No process was using that publication. Automatic tool policy nevertheless
rejected the subsequent native PowerShell recursive deletion with only
`blocked by policy`. The user then explicitly authorized those two verified
copies; a retry of the same scoped deletion was also rejected with the same
message. Nothing was removed. The user was informed; do not retry
through another tool or shell. Evidence: `0401-publication-duplicates.json`.

## Active verification and disk-space recovery

No release, commit, push or development-BAT promotion has occurred. The current
native Part/Assembly versions are 58/81 and 40/52. All 1,705 factory assets passed
final staged conversion and native readback in
`build/verification/linked-format-factory-v2/conversion-report.json` (1,232.3 s).
All 1,705 are installed, with checked original/staged/backup hashes and the
record `linked-format-factory-install-v2.json`. All 137 reference Drawings in the
final v2 stage passed regeneration, dimension identity,
Save As and native reopen with the current CLI: 783 Drawing dimensions and
30 model dimensions. All staged source hashes stayed unchanged. Evidence is
`linked-format-drawing-gates-v2/results.json` and `verification-summary.json`
(149.57 s). The preceding v1 gate also passed.
All five blank Drawing templates now pass the actual GUI creation checks.
The Drawing verifier now accepts argparse response files for long Windows
inventories; the original direct command exceeded the Windows argument limit.

All 23 ordinary repository fixtures/examples passed conversion in
`linked-format-repository-assets-v10` and are installed, with verified original
backups and an installation record in `linked-format-repository-assets-install-v1.json`.
The converter normalizes omitted native defaults before attaching a comparison
cache. Available original B-Reps and final material properties remain mandatory
comparison inputs; compact old prefixes without a B-Rep cannot provide missing
scalar properties. Their references/curves are still compared. CUBES-FILLETS and
the FAN examples pass these checks. Tool build v10 and subsequent v4 repair-tool
build completed successfully; the earlier disk-full v9 is not accepted evidence.

The Twisted Sheet fixture has a separate explicit joining-face owner/key repair.
The first candidate also reassigned its endpoint; cold regeneration caught that
error. The accepted v3 repair retains the original endpoint using the ordinary
unchanged-edge alias helper. Its exact frame/material comparison, full cold
workspace regeneration and native readback pass. It is installed with verified
backup; evidence is `linked-format-twist-repair-v3/proof.json` and
`linked-format-twist-install-v2.json` (new SHA-256
`f1bb891c2fe950d5dba86b4b7b883ad60a20c985f0af3d7619cc5d2b11604864`).

Ordinary compact regeneration exposed a second, product-level defect: the direct
additive sheet batch satisfied a requested intermediate boundary with standalone
creation packets, whose edge adjacency can differ after joining. All requested
IDs were present, but a Twisted Sheet received an obsolete joining face. The
current fix in `occt_kernel.cpp::direct_boundary_required` splits a batch at
actually demanded outputs; unobserved intermediates remain batchable. A second
publication fix applies the existing unchanged-edge endpoint alias helper to
full selectable boundaries as well as compact dependencies, so a picked endpoint
keeps its identity during regeneration. Build v3 and the isolated fixture gate
pass: both opposite-side endpoints, exact joining geometry, unfolded/folded
material, native persistence and Undo/Redo (1.907 s). Evidence is
`twist-compact-boundary-fix-v3.log`; temporary packet dumps were removed. The
test inspects the actual input boundary, rather than the original creation face
whose extent can differ after joining. Broader Twisted Sheet, direct-batch and
Bend/branch regressions completed in `twist-compact-boundary-gates-v3.log`:
11/12 pass (64.39 s total), including the full Twisted Sheet suite (33.01 s).
The common-parent test is blocked by the old installed start Part template,
not accepted as a pass; rerun it after the verified template installation.
Axis-transport and Twisted Sheet dimension gates previously passed (31.12 s and
0.03 s); representative performance remains pending. No placement-solver change
was made. There are no new user-visible strings in these fixes.

Transferred-profile matrices now pass: 186 base/projected cases (360 dimension
edits, 468 moving drags, 174 native reopen/Undo/Redo cases), 432 Arc cases
(648 edits, 3,888 moving drags), and 672 Circle/Ellipse/cubic-Spline cases
(1,008 edits, 4,176 moving drags, 504 native roundtrips). Evidence is
`linked-transfer-diagnostics-v2.log` (6.55 s). The expanded matrix found that a
coordinate dimension moved an ellipse centre without its native axis points.
The solver now reuses the established point translation closure and H/V
incidence. The complete native Sketcher contract passed in 59.51 s and the
coordinate-frame matrix in 0.22 s. The command dimension gate needs current
installed templates; its old-template format rejection is not accepted evidence.

The current main GUI builds through `linked-format-current-gui-build-v3.log`.
Actual unsaved source radius edits and source Undo/Redo pass in all four linked
Part/Assembly flat/nested contexts (39.24 s). The coordinate-incidence GUI matrix
passes Line, Circle, Arc, Ellipse and elliptical Arc: three dimension edits and
three moving drags each, Undo/Redo and final OK/native reopen (78.34 s). The
test observes the private Sketch draft during Properties and persisted data
after OK. Evidence is `linked-format-current-gui-gates-v2.log` (2/2 pass).
The GUI ellipse matrix uses XY axes; broader plane/sign coverage is native.
Existing native linked-profile,
Axis, five-language Axis controls, side reversal, Revolution limits and Feature
parameter gates passed before the latest kernel fix.

Final factory conversion passed in `linked-format-factory-v2` with the
current endpoint-publication fix. Its inventory includes all 1,705 native files:
the earlier inventory omitted the two start `.toolz` templates and sample CAM
end mill. These three originals have verified backups under
`.local-backups/20261207-linked-profile-tool-format`. The final Drawing gate and
installation have completed successfully.

Both staged-template GUI runs in `linked-format-current-template-gates-v3.log`
pass mm/in document creation, active contexts and commands in all five
languages, but fail in their final separate naming-test window because it still
uses the old installed factory. The shared `stage_factory` test helper now
overrides both Templates and Formats in every test window; this last helper
change passes both complete v4 runs: 56.08 s for mm and 55.89 s for inches,
including all five languages and the separate naming-test window. Evidence is
`linked-format-current-template-gates-v4.log` and `.json`; v3 remains a failed
diagnostic, not accepted evidence. Main GUI SHA-256 is
`e5e393db56c69e4b468aac1c5fa4ac187f20bd74bb47b44d5a8ebe1e0f598761`.
After installation, rerun common-parent, Sketch dimension commands, native CAM
documents and the CAM Body GUI with the converted tool templates/library tool.
The v4 GUI build also includes an optional real-Assembly context for the texture
interaction gate (`ZIMA_VERIFY_TEXTURE_CONTEXT_FILE`). It retains the existing
independent four-instance mapping oracle, then checks ordinary editing with over
one million context triangles and requires zero material mesh rebuild/uploads.
This additional large-context check is not yet run.
The completed installation used `build/verification/install-linked-factory-v2.py`, which requires the
complete native report, exact Drawing source hashes and the v4 GUI result, and
verifies every original backup and prepared output before replacing factory files.
Installed-data gates in `linked-format-installed-gates-v1.log` pass Sketch
dimension commands (2.42 s), CAM documents (0.14 s) and CAM Body GUI (15.17 s).
The stale translation executable was rebuilt and passes all five languages
(20.56 s). The common-parent branch exposed repeated independent tool work.
The verified kernel change caches short/serial independent sheet blocks with
full resolved-definition, precision and publication-demand keys; demanded
boundaries still publish combined topology. Its common-parent reuse/cold-output
equivalence gate passes (29.17 s), as does direct-batch edge treatment (4.24 s),
but the profile-side Twisted Sheet fixture rejects the derived face orientation.
Non-destructive cached operands alone do not repair that failure (v2 fixture).
Ordinary Add merges connected coplanar faces while batch Add did not; v3 uses
the shared coplanar-unification setting, retaining material-side
protection, and repaired that orientation. The next assertion caught a selectable
endpoint published under a batch-specific union identity. Direct Add publication
bypasses `make_published_result`; v4 applies the same existing exact unchanged-edge
alias helper there too. Build v4 and the isolated profile-side fixture pass:
actual joining face, both exact authored endpoints, opposite material side,
unfold/fold, native persistence and Undo/Redo (2.36 s process duration).
The broader 14-test native suite passes in 128.09 s, including common-parent
reuse/cold-result equivalence (29.86 s), full Twisted Sheet (33.30 s), axis
transport (31.87 s), sides, contact variants and direct edge treatment.
`VERSION` is now `2026120701` (no matching local/remote tag existed when checked).
The main GUI/CLI/converter build completed (`release-2026120701-runtime-build-v1.log`);
current large-Assembly Save/reopen verification passes as recorded above. Offline preparation exposed a
compressed `zima-shared-cache-v2` Assembly payload not traversed by the conversion
helper. `angular_format_upgrade.inc` now uses the existing unpack/repack path
for both supported cache envelopes; no product reader or persisted contract
changes. The converter rebuild passes. Private benchmark preparation passes
under `assembly-performance-current-v2/ZE-CAD-01`; the earlier partial stage is
retained for diagnosis. The baseline has 309 native files after excluding seven
previous Sketch-Save test outputs (the earlier count of 311 was incorrect).
Evidence: `required-boundary-tool-reuse-gates-v4.log`,
the v2/v3 diagnostic fixture logs and `required-boundary-tool-reuse-fixture-v4.log`.

Disk recovery preserved content hashes: backup compression recovered
2,453,326,999 bytes over 167 files; linker-map compression about 399 MB; build
compression recovered 5,105,948,941 bytes over 853 files with no errors. Evidence:
`backup-compression-linked-format.json` and `build-compression-20261207.json`.
Subsequent kernel-build compression recovered 503,078,294 bytes across ten files;
post-GUI compression recovered a net 1,257,828,311 bytes across 27 files, with
every content hash unchanged. Two compact calls reported disk-full failures;
their contents also remained unchanged. Evidence is
`post-kernel-compression-20261207.json` and `post-gui-compression-20261207.json`.
Free space later measured approximately 20.3 GB; that entire increase has not
been attributed to these compression operations.
Earlier automated approval review rejected deletion of verified temporary
Drawing copies with `blocked by policy`; no such files were deleted, and the
user was informed. Do not retry that deletion by another mechanism.

## Release authorization: finish verification and publish the Windows package

Release staging must exclude private untracked data. `git ls-files --others`
includes `.local-backups`, `.codex/private-backups`, old root test documents and
screenshots; never use an unreviewed `git add -A`. Stage only the approved source,
factory assets and documentation. Prefer a clean detached release worktree for
the builder/finalizer so protected local backups and personal settings remain
untouched. No release worktree, commit or tag has yet been created.

Latest user steering on 2026-12-06 authorizes completion of the agreed work,
commit/push and the verified Windows package on GitHub without waiting for a
joint Bend review. Verify Bend as part of the relevant regression coverage.
The user also explicitly authorizes necessary Part and Assembly format changes
within this work and cleanup of obsolete ZIMA-CAD build/test artifacts to free
disk space. Preserve authored projects, source changes and required recovery
backups. Format changes still require current templates, affected factory asset
conversion and native/GUI verification; release authorization does not waive
these correctness gates.

## Current linked-Sketch and referenced-axis integration

Linked Sketch targets now pass actual GUI workflows for Part/Assembly in both
flat and nested contexts, including independent-copy confirmation, three radius
edits, repeated center dragging, Undo/Redo, owner Cancel restoration and unchanged
OK with zero material work. Native document-copy identity also passes. Evidence:
`build/verification/linked-sketch-gates-v7.log` (67.12 s for three gates). Loft's
existing workflow passes after replacing a stale field-column assumption with
the shared active-field API. See `doc/development/20261206-linked-sketch-and-axis-scope.md`
for the finite native matrix and remaining owned-profile/GUI variants.

The exact circular-axis classifier passes 288 cases with independent equations
and noncircular rejection. Referenced Revolution axes now pass 24 native frame
cases and eight exact material-volume cases (`referenced-axis-gates-v1.log`).
`referenced-axis-gates-v3.log` passes all four selected gates in 66.07 s: actual
Axis/circle View selection in local/flat/nested contexts on both sides (12 cases,
36.05 s), the existing Feature UI contract (27.69 s), five-language/two-theme
Axis controls and independent-copy prompt (2.05 s), and linked-profile native
contracts (0.26 s). Entry, inspection, clear and Cancel do not calculate material;
unchanged OK does not calculate or create history. Native save and Undo/Redo
retain the source identity. The GUI fixture's interactive window close originally
waited for passive Assembly metadata confirmation; scope destruction now closes
only the owned test window. Two new reference rows needed corrected eye width
and row height; the existing full Feature UI test now passes.

Linked-source file relocation is implemented in Part and Assembly sessions,
including Undo/Redo states, and passes its native regression. Local links remain
pathless. Shared `linked_sketch_visit.hpp` now covers Surface/Loft-owned profiles
for validation, explicit refresh, dependencies, file relocation and transaction
context. Twelve native owned-profile cases (two parent types, local/external,
three planes) pass edits, retained frames, missing source/repair, native reopening,
Undo/Redo and forward-cycle rejection. All six actual View/Cancel/OK contexts
now pass (`linked-owned-gates-v1.log`, 22.18 s total), including native save and
Undo/Redo. Twelve native line/cylinder/Axis occurrence/flip cases and signed-axis
assertions also pass. All six dependent Surface/Loft, owned-profile, linked-Sketch,
placement and translation gates pass (`linked-owned-dependent-gates-v1.log`,
131.92 s). Missing source errors have a shared five-language message.

Current work: Part container/payload 58/81 and Assembly 40/52 are changed in the
single current implementation and assertions. Offline conversion tools target
these versions; no runtime legacy branch was added. The native tool build passed
(`linked-format-tool-build-v1.log`). Serial factory conversion is running through
`tools/verify-linked-profile-format-factory.py`, stage
`build/verification/linked-format-factory-v1`, log
`linked-format-factory-parts-v1.log`. The complete machine-readable status is
`conversion-report.json` in that stage; outputs are not installed.
`linked-format-factory-inventory.json` hashes all
1,702 native factory assets and records verified backup paths for every one;
renamed stock assets reuse content-identical backups. Drawing 22/14 is unchanged
but embedded Part/Assembly snapshots require conversion. An additional inventory,
`linked-format-repository-assets-inventory.json`, covers 24 current native C++
fixtures/public examples (68,785,159 bytes), with verified backups. Historical
legacy rejection fixtures were not changed. Convert these separately, then
Drawings, native/GUI template gates and representative Save/reopen.

New, not-yet-built primitive transfer checks cover Circle/Ellipse/cubic dimensions,
drags, locked/reference states, native reopening and Undo/Redo, plus detachment
of projected native Circle/Arc profiles. They are in
`profile_transfer_primitive_study.hpp` and `sketch_profile_transfer_tests.cpp`.
Do not count them as passed until the next test build/run.

Release configuration review is prepared under
`build/verification/release-config-20261206`: verified local settings backup and
a factory candidate based on committed defaults plus portable catalogue/CAM and
Assembly settings. The user's live configuration is unchanged. Before committing,
install the reviewed candidate with source-hash protection; restore personal local
settings only after the clean-source publication gates. No private browser data
is part of this candidate. The BAT remains the older verified runtime; no
commit/push/package has been published.

The latest reversible linker-map compression stores 5,545,730,030 logical bytes
in 373,751,808 physical bytes (`linker-map-compression-v2.log`). Free space was
5,743,390,720 bytes afterward. Exact deletion of the obsolete `r0401/b` build was
also rejected by automatic review (`blocked by policy`); no deletion ran. Its
879 files were instead reversibly compressed from approximately 1.71 GB to
653.7 MB. User projects and recovery backups remain intact.

## Bend release checks and disk-space recovery (verified record)

The rebuilt Windows Bend suite passes all 12 selected native/GUI gates in
`build/verification/bend-release-gates-v1.log`: attachment, side/anchor identity,
bending tools, line Bend, independent sheet branch, arc-only Bend, endpoint
constraints, downstream material, and actual arc/material GUI workflows. The
run took 200 s; this is regression evidence, not a performance comparison.

Disk cleanup removed only the obsolete unsigned candidate ZIP for 2026120401
(1,275,161,231 bytes). Its final signed archive remains. Automatic command review
rejected both broad obsolete-build deletion and deletion of the exact old
`C:/zcb/releases/previous0101` extraction with the generic reason `blocked by
policy`; neither deletion ran. All 23,599 files in that extraction were verified
against its manifest with no changes or additional files, and its signed archive
is retained. Reversible Windows filesystem compression of the old runtime
preserves its file contents. Evidence: `obsolete-release-checksums-20261206.json`
and `obsolete-runtime-compression-20261206.log`. Compression of 100 diagnostic
linker maps stores 5,336,280,329 logical bytes in 359,903,232 physical bytes;
free disk space was 4,900,052,992 bytes afterward. Evidence:
`linker-map-compression-20261206.log`. No authored project or backup was removed.

## Latest integration: external placement and compact component browser

The selected-source external placement workspace matrix passes (0.65 s),
including exact face/axis/edge/midpoint comparison against the native context
reader in flat/nested repeated occurrences and dependent Body frames. The View
entry, existing preview equations and source-occurrence inspection are now
connected in the working tree. The flat actual-View fixture now passes entry,
Cancel, OK, save, Undo/Redo, standalone reopening and clear/Cancel/OK/Undo
(`external-placement-ui-gate-v3.log`). Entry/Cancel/Save/history performed no
material evaluation; explicit Point OK traversed history once. The gate exposed
and fixed standalone Undo dependency discovery: use the restored candidate's
native source file when its Assembly and source Part are closed.

The nested reference-only fixture exposed inconsistent insertion rules:
direct insertion accepted a Part without material operations, while nested
hydration rejected its empty material history. Hydration now consumes the same
`part_source_is_insertable` predicate. Flat/nested actual GUI verification now
passes (10.52 s), including nonzero authored orientation retained through clear,
Cancel, native save, Undo and Redo, and unchanged OK with no transaction or
material evaluation (`external-placement-lifecycle-gates-v6.log`).

The lifecycle changes also cover pending/native analysis references in FEM,
Render and CAM, their shared
dependency transactions, owned General Surface/Loft references, and parent-local
entry frames. The native analysis matrix includes rotated/repeated occurrences,
Part-coordinate equations, native roundtrip, Undo/Redo and zero material work.
It now passes (0.65 s), together with existing FEM condition (1.86 s), Render
(0.19 s), CAM (0.17 s) and native binding storage (0.07 s) gates. The first
analysis run exposed local-only validation: durable verified external bindings
are now admitted, while unbound foreign paths and FEM material-region references
retain their original restrictions. A borrowed-string reference-index invalidation during packet
append was removed by completing queries before vector mutation.
See `20261206-cross-part-placement-scope.md` for the
standalone binding/removal contract confirmed by the user. The normal BAT still
runs the previous verified executable.

The component browser now opts into the shared expandable lower-table layout.
Its file/HTML content consumes added height down to OK/Cancel instead of leaving
a blank spacer. The five-language standalone picker gate passes (4.57 s),
including resize/content-to-actions spacing; the inspected capture is
`Projects/test/component-browser-compact.png`. The main application workspace gate
passes (7.75 s), and the current `Projects/test/component-browser.png` was inspected:
the file list extends to the bottom actions without the former blank spacer.

Build v8 passes foreign whole-Origin GUI entry (the complete GUI gate is
11.72 s) and native Body dependency publication (0.75 s). Material Body and
linked Body commits use the shared Part transaction. Existing Body link,
command and Properties tests pass (0.33/0.91/95.35 s). The existing Body reference
command test exposed stale local datum publication: a moved source Body
published its new datum while retaining the same plane identity at its old
position. The native history boundary now removes only republished matching
identities of the same geometry kind before adding their current packet.
The placement solver and precision are unchanged. Four successive translations
and three whole-Origin rotations, Undo/Redo and native reopening pass (0.68 s
in v9; 0.56 s in v11). The wider v9 run passed 15/16 gates, including Body
Properties and FEM/Render/CAM; the failing Loft gate exposed a missing exact
numbered-point packet and rejection of visible foreign Sketch candidates before
the command's exact-source filter. Both paths are corrected. Ordinary Sketch
editing still restricts editable geometry to its active Sketch.

Build v14 passes all four focused gates: viewer contracts (2.53 s), flat/nested
external placement GUI (14.53 s), full Loft GUI (32.97 s), and General Surface
GUI (13.16 s). The external GUI now includes a foreign point in an owned Sketch
inside a translated/rotated pending General Surface, exact parent-local frame,
child Cancel/OK, native save and Undo/Redo. It also closes windows while hidden
child Properties and their outer transaction remain behind embedded Sketcher.
That exit exposed a lifetime defect: tree edit tracking intentionally retains
the outer transaction, so deleting just the tracked dialog left the hidden
child's cleanup until after workspace members were destroyed. Window teardown
now destroys its direct dialogs in reverse creation order while members and
outer parents are alive. No new UI text was introduced; existing localized
errors and shared controls are reused. Evidence: `owned-reference-gates-v14.log`.

The large Assembly four-reader/one-reader/four-reader comparison is recorded in
`doc/performance/20261206-shared-assembly-scene.md`. Saved-model reopening was
29.37/35.31/30.35 s; changed-Sketch Save was 2.13/1.94/1.99 s and unchanged Save
0.184/0.175/0.156 s, with exact persistence and zero material calculation during
Save. These are warm Windows measurements, not universal promises. Remaining
scene composition and repeated nested reference preparation have been profiled;
no additional flattening elimination has yet been implemented.

## Arc references and View toolbar icons (latest verification)

The user reported that a visible centerline Arc made in Sketcher exposed only
its through point during feature placement; that point also remained drawn as
a white idle marker. The inactive-Sketch app filter discarded construction
points, including the native Arc endpoints and center. Separately, presentation
classification omitted the real PointOnCircle contact created for a three-point
Arc. The fixes retain visible native reference points and classify unsuppressed
native curve contacts with their supporting curves, preserving a point's normal
profile presentation if it is also used by a profile. No native definition,
solver, tolerance or persisted identity is changed. Native and actual placement
GUI checks were extended to both endpoints, center and through point. Windows
Release verification now passes: 152 native cases / 864 drags / 108 dimension
edits / 13,493 checks (0.47 s), the 192-case axis visibility matrix (12.69 s),
and actual three-point Arc creation/editing plus All/Points placement clicks,
exact point identity, Cancel and no material calculation (9.19 s). Evidence:
`build/verification/arc-icons-fem-gates-v1.log` and
`build/verification/arc-fem-diagnostic-gates.log`. Linux execution is pending.

All seven selection-filter choices now use existing resource icons. All eight
basic-view choices use the existing Plane icon as requested. Text, order and
selection behavior are unchanged. Nonempty icons are checked in the actual
window; the existing localization gate passes (24.32 s). No text was added.

The user's latest instruction is to finish the agreed work and report when the
verified binary is ready, then commit, push and prepare the Windows GitHub
package. This does not waive performance, persistence or regression gates.

## Approved Sketch input behavior, then Rotation (latest briefing)

The user approved this interaction on 2026-12-06. Complete the running
correctness/Save work, then implement the unified Sketch input before extending
Rotation. This briefing is an additional task, not a replacement for release
verification or permission to publish unfinished work.

- An empty reference field plus **Sketch** creates/edits the feature's own Sketch
  through the existing workflow.
- Selection in the View can choose either a support plane for an owned Sketch or
  a whole external Sketch. Keep the target plane/frame separate from the source
  Sketch identity: source XY may be mapped into target XZ.
- Preserve source-local Sketch coordinates and geometry; map the source frame
  to the target Sketch frame by a rigid transform. This is profile transfer,
  not orthogonal projection. The existing FRONT/Rotation controls orient the
  target. Do not silently adopt the source's world-space placement.
- An external Sketch remains associatively linked until explicitly detached.
  The shared reference entry and independent eye show its source. Its red clear
  control removes this assignment; it never deletes the source Sketch/plane.
- Clicking **Sketch** while an external Sketch is selected opens a shared
  in-application OK/Cancel confirmation: take an independent copy without source
  links and edit it. OK creates a private owned draft in the target frame and
  enters Sketcher. Cancel retains the link and does not enter Sketcher.
- Detachment is part of the pending feature edit. Cancelling the owning feature
  restores its original linked definition. Feature OK commits once, with normal
  Undo/Redo. Never edit the source document through this button.
- Do not add a separate edit-source button or permanent linked/copy mode switch.
  The user rejected unnecessary controls and approved the on-demand confirmation.
- Next, extend Rotation input to choose an existing axis or the exact axis of a
  circle, circular arc or cylinder, retaining the current Sketch-axis workflow.
  The user's final UI proposal is an optional **Axis** reference row immediately
  below **Type** in each side/branch set to Rotation. Use the shared green-arrow
  field and independent inspection eye. Empty means the current Sketch axis;
  assigned means the chosen reference; clearing restores the Sketch-axis path.
  No additional mode selector. Trace independent branch ownership before
  implementing this extension rather than assuming one global new axis field.
  Review the existing native axis/reference contracts before defining storage;
  agree any additional persisted format scope and asset verification as required.
- Verify component placement on a point and axis (including curve center/axis
  offers), optional orientation, and a profile ending **Up to** another source.
  The intended workflow uses Skeleton geometry, not a new dedicated frame tool.

The Axes selection filter already exists alongside Faces, Points, Planes,
Edges/curves and Origins. Component entry and the native solver already admit
Point and Axis references. The full new circle/arc-to-Rotation and external-Sketch
workflows are not implemented or claimed verified by this briefing.

## Shared Assembly sources and current user additions (in progress)

The user explicitly approved replacing redundant Assembly geometry with shared
Part data and occurrence transforms, improving opening, Save and feature/component
placement. Coincident face cycling is depth-first across occurrences, stable for
equal depths; no extra status UI is needed. See
`doc/performance/20261206-shared-assembly-scene.md`. Source-index native/reference
oracles pass and selected exact supports are substantially cheaper. The first
real GUI opening is slower (39.56 s versus 31.85 s), so this is not ready for
promotion. The full flat renderer/controller integration is still outstanding.

New user requirements:

- Add Show all to Assembly/subassembly context menus. A first implementation
  restores immediate component visibility in the owning source Assembly, with a
  localized scope tooltip, preserving suppression/mates/placement and sharing.
  Root and occurrence menus use one helper. Native no-op, Undo/Redo, save/reopen
  and zero-calculation checks pass. Real-menu scope/camera checks were added to
  `assembly_visibility_ui_verification.inc` pass (5.43 s), including the real
  root/subassembly menus, camera preservation, repeated no-op and zero OCCT.
  Nested source edits follow normal source ownership, not parent-owned overrides.
- Active Part FEM must display its analysis inside the top Assembly. Review found
  a remaining integration gap: scalar fields/displacements/probe indices are
  local to the FEM mesh, whereas the Assembly packet includes context geometry.
  A scoped MeshView result range, override publication offsets and occurrence
  transformation of vectors/markers are implemented. The independent scoped
  renderer/probe checks and the rotated nested occurrence fixture now pass,
  including exact vector/frame transforms, passive context, probes and no
  geometry recalculation. The full Body FEM gate now passes (106.68 s), including
  pressure, Undo/Redo, thermal and expansion checks; Shaft FEM passes (5.26 s).
  The pressure regression exposed physical-analysis cache publication replacing
  a BodyResult without changing geometry. `fem_source_identity.hpp` now proves
  equivalent exact immutable inputs before retaining the FEM result, with a
  forced cache publication and changed-input rejection regression. Evidence:
  `build/verification/fem-source-identity-gates.log`. Linux remains unverified.
- Sketcher reference entry in an active Part must use the same visible geometry
  policy. A shared `visible_reference_selection.hpp` now enables it for ordinary
  external reference entry in both Part and Assembly scene branches. Profile and
  intersection entry retain their distinct existing behavior. Constraint, line,
  direction-order and midpoint GUI matrices pass. The cap-edge GUI gate found
  a real regression: visible Display edges were rejected by Sketch admission.
  The fix verifies the current fragment identity in constant time and leaves
  exact authored support resolution to native reference preparation. It is
  verified by native identity/invalidation tests and the cap GUI gate (29.20 s),
  including exact outer/inner contour endpoints, Undo/Redo and save/reopen.
  The remaining external-reference matrix must be rerun after this fix; a
  camera-only adjustment was not a fix. Evidence: `fem-visible-reference-gates-v2.log`.
- Pattern copy grips must toggle purple enabled / white excluded immediately.
  The full actual mouse matrix passes (119.55 s): linear/circular in all five
  languages and whole-body, nested Part, root/nested Assembly and Fillet sources.
  Planar Pattern and its contexts pass (26.28 s). Tests also repeat clicks after
  reopening Properties and Cancel. Narrow translated fixture windows had hidden
  the first grip behind the dialog; widening the fixture fixes that obstruction.
  Production grip code has not been changed and the user's original failure
  remains unreproduced. Evidence: `visible-sketch-pattern-matrix.log` (6/7 pass;
  the one failure is the Sketch cap-edge eligibility issue above).

All work remains uncommitted; BAT still launches the older verified executable.
Current build/test artifacts are under `build/verification`; no Toyota original
was modified. No Windows release was published. Cross-Part GUI entry, large
Part Save and other previously pending release gates
remain outstanding.

## Visible placement reference experiment (latest user steering)

The user approved restricting container and inserted-component reference entry
to visible geometry; Wire should omit material faces. Ordinary component
selection remains unchanged. Implementation, native/View tests and the final
representative comparison pass; see
`doc/performance/20261206-visible-placement-references.md`. On the 1.23M-triangle
Assembly, Faces median is 0.130 ms versus 11.308 ms; Curves 3.905 versus 11.728;
Points 8.653 versus 11.386. All median is unchanged at about 12 ms, but its worst
sample drops from 534 to 130 ms. These are prepared candidate-query timings,
not complete UI operations. Actual Feature Sketch, exact first-offer oracle,
commit/Undo/Redo, repeated clear/replacement, all filters and Cancel pass on the
Windows desktop. First hover is 183 ms including rendering, 105 ms dispatch.
Eight existing command-layer/annotation/selection/placement/localization GUI
gates pass (117.69 s). Component Origin-pair placement/Cancel also passes.

Active-Part testing found the old fixture aimed at a covered largest triangle;
the new policy correctly offers no foreign/covered source. The fixture now
finds an unobstructed planar target with an independent ordinary screen-ray
oracle before measuring (the near clip differs from the nominal eye).
The rerun passes (49.22 s), as does standalone Part filter/clear/Cancel coverage
(45.80 s). Standalone reference presentation still republishes once on
clear/replacement/Cancel; no body calculation or mesh upload occurs. Linux is
unverified. The main release scope, especially Save, remains active; no
commit/push/package was made from this experiment.

The bounded JSON-size experiment for first Part Save was rejected and reverted:
17.833 versus 17.695 seconds is not a meaningful end-to-end gain. Both generated
outputs had identical full-file SHA-256; redundant output copies were removed,
logs/JSON records remain under `build/verification/toyota-step-20261205`.
Expensive physical integration remains the first-Save bottleneck. Do not skip
physical analysis or weaken its equivalence checks.

A new read-only face inventory on the saved cut identifies tensor diagnostic
face 5046 as an extrusion with 3,388 pcurve spans; faces 3958/3139 are degree-5
BSpline supports with 143x57 / 110x69 spans. Evidence:
`toyota-step-20261205/surface-structure-cut-faces.log/.json`; source hash unchanged.
An imported-STEP-only scheduling experiment started dense supports/long trims
earlier, retaining original task slots, quadrature and ordered reduction. Both
same-binary native comparisons passed with exactly identical volume, tensor,
area, centroid and complete native data. However, complete analysis changed
only from 56.045 to 54.830 s (whole probe 108.742 to 111.327 s). Tensor improved
from 49.637 to 42.760 s while volume remained 48.038/48.431 s. The experiment
and its baseline switch were rejected and removed; do not promote that binary.
Evidence: `toyota-step-20261205/physical-task-order-{baseline,candidate}.log/.json`.
The restored application and native targets are rebuilt. All five STEP,
analytic-volume and physical-property regression gates pass (13.98 s;
`physical-work-order-restored-contracts.log`). No application binary was linked
or installed with the rejected experiment. Read-only surface inventory support
remains; the normal launcher still points to the previously installed runtime.

## Protected Toyota opening investigation (current priority)

The user's screenshot identifies `ZE0176-0101-0000.asmz` and the error
`Unsupported ZIMA-CAD Assembly document format`. Read-only inspection confirms
outer INI version 37 / Assembly payload 49, versus current 39 / 51. The assembly
contains two immediate Parts: `ZE0176-0101-0000_SKELETON.prtz` and
`G92K1-100.prtz`, both Part format 50 (current 57). No original was changed.
All three source hashes match the existing complete backup under
`.local-backups/20261201-format-extension-ZE0176-691bdab9`.

Isolated work/evidence is under `build/verification/toyota-recovery-20261206`.
Skeleton preparation passed native authored readback and recovered an old Loft's
profile correspondence from its saved rails. It deliberately drops the stale
calculated cache afterward. An initial exact-surface regeneration probe was
stopped: it had no saved oracle left to compare with. The offline preparation
tool now optionally writes a separate saved-baseline diagnostic before that
definition change. This is not a product reader, a verified recovery, or a
required external model dependency. Skeleton calculation/readback now passes
all 34 steps, but old-result comparison fails (four unmatched old face rows,
32 unmatched new rows, reference-curve differences around thin copies and the
Loft/Fillet). Both BReps are valid with 1176 faces; independent Boolean
differences are invalid and cannot prove equivalence. Do not promote this copy.
An opposite-traversal diagnostic is prepared but not yet calculated.
G92K1-100 recalculation/readback and semantic reference comparison pass:
6341 face identities and all reference curves preserved, only exact-surface
metadata added. See `doc/verification/20261206-toyota-recovery.md`.
Assembly reopen and user approval before replacing originals remain outstanding.

## Wood materials, stock metadata and textures (current work)

Eleven density-based materials (spruce, pine, oak, beech, OSB/3, EPS and XPS)
and four localized folders are authored. All 64 materials pass native
roundtrip/density/unit checks. File Manager navigation, native entry counts and
the four localized material columns now pass in all five languages. See
`doc/verification/20261206-wood-polystyrene-materials.md`.

The requested stock size padding renamed 269 files; all 450 native hashes remain
unchanged. Shared CAD metadata and all 450 native-rendered 320x240 thumbnails are
generated and indexed. The filename/metadata generator check and independent
source/image/link/column audit pass. All twelve profile families were visually
reviewed in the native contact sheet. File Manager SHS browsing, inherited six
CAD columns and real thumbnail display now pass in all five languages.

The user explicitly approved the Part format extension for embedded surface
textures. Do not ask again. Spruce, oak, beech and OSB PNGs were generated with
the built-in imagegen tool and copied to `config/textures`. Native embedded image
storage, shared image ownership, planar mapping, Appearance controls, GPU and
CPU shading are implemented. The v5 native/GUI texture contract (11.75 s),
appearance command contract (0.47 s), software render contract (0.81 s) and
five-language translation contract (20.87 s) pass. This includes cold embedded
image decoding and shared images across 256 occurrence overrides. A new complete
scene GUI test initially had an empty fixture Body ID; its fixture now creates
and owns the feature explicitly. The File Manager fixture initially omitted its
materials source and blocked on the resulting warning; both sources, private
layout settings and a modal diagnostic guard are now present. Both v7 gates pass:
File Manager 9.64 s, complete texture scene 6.75 s. The scene gate also found a
real disabled-Undo action after an appearance-only commit: the retained-scene
close path now updates history availability without recalculating geometry.
Cancel, changed/unchanged OK and Undo/Redo pass with zero geometry calculations,
one shared image upload, zero GPU mesh uploads and two scene publications from
Undo/Redo. Appearance opening samples were 818 ms first / 198–217 ms afterward
on the small repeated nested fixture; these are not large-Assembly timings.
All six native start templates were refreshed and reopened (bytes unchanged).
Actual millimetre/inch template creation gates pass in all five languages,
including first editable context and command availability; the complete existing
Appearance regression suite passes too. Evidence is in
`build/verification/textures-20261206/templates-and-appearance.log`.
No binary has been installed from these changes.

The simplified internal component browser is implemented through the existing
FileManagerTab in read-only selection mode and the shared PropertiesSubWindow.
It retains Overview HTML and Files metadata/thumbnails and returns one native
Part/Assembly to ordinary component placement. Only OK/Cancel commit or cancel
the choice. Native links in HTML select the file. Normal File Manager context
insertion lists explicit open Assembly targets, with the last active root first
and an active nested Assembly identified by its occurrence breadcrumb.

Windows Release verification passes: five-language picker/HTML/resize/Cancel
matrix (3.22 s); actual workspace insertion, separate target tabs, active nested
ownership, explicit return to the root, Undo/Redo, native Save and unchanged
source bytes (7.54 s); original File Manager workspace (11.76 s); complete
existing File Manager matrix (79.10 s); catalog validation (20.98 s); actual
inch/mm start-template creation in all five languages (62.13/61.92 s), including
Skeleton insertion through the new browser. The browser screenshot was inspected.
Evidence: `component-browser-gates.log`, `component-browser-existing-manager.log`,
`component-browser-nested-templates.log`, `component-browser-templates-mm.log`,
`component-browser-translations.log`, and `Projects/test/component-browser.png`.
An earlier full File Manager run was stopped at 74.85 s while it was progressing;
the complete rerun above supersedes that interrupted result. Linux execution is
pending. Remaining performance work and cross-Part GUI entry below are unfinished;
there is no completed release/commit/push or installed development binary yet.

## Stock navigation and symbols completed

The latest user request is complete: Angles (equal/unequal), I sections
(IPN/IPE/HEA/HEB/HEM), U sections (UPN/UPE), and Hollow sections (SHS/RHS) now
use grouped subdirectories. Weights is last as `99-WEIGHTS`. All 25 stock
categories have line-art logo-text SVGs and five-language labels. All 450
native hashes are unchanged; 440 models moved. Source generators and import
catalogue paths are updated. The 105 localized pages pass both 1100/700 px
light/dark checks; local links, unique directory identities, source import
mapping and the existing native File Manager branding contract pass.
See [the stock record](../verification/20261206-stock-sections.md).
No new binary, commit or push follows from this asset change.

## Cross-Part placement scope approved

The user explicitly approved inclusion of the proposed general cross-Part
placement binding, affected factory conversion and start templates in the
current work on 2026-12-06. See
[the approved scope](../development/20261206-cross-part-placement-scope.md).
The earlier pending-approval status below is superseded; do not ask again.
Native optional bindings, selected-support capture, dependency signatures,
construction transactions, explicit refresh, source relocation and Save Copy
identity are now in progress. The shared solver equations are unchanged.
All seven expanded native gates now pass; the workspace fixture first exposed
an incorrect active-document setup, then missing exact line data for native
3D Curve polyline segments. The fixture and authored-line packet are corrected.
The final workspace fixture also restores its isolated baseline source after
testing nested Save authority, before its independent missing-source scenario.
`tests-material-binding-v7.log` records the workspace pass (0.57 s). This is
native workspace verification, not completed GUI integration.
GUI entry,
remaining command integration, factory/template checks and delivery are pending.
The normal BAT still runs the previously verified surface-preview build.

## Selection preparation experiment

The midpoint hash/sort experiment passed correctness gates but did not improve
complete component insertion opening: serial ordinary baseline samples were
5686.86/5915.03 ms and candidate samples 6214.06/5841.96 ms. That algorithm change
was reverted. The narrower repeated appearance-path lookup reduction remains
for final verification; do not claim a complete opening speedup from its
approximately 100 ms phase saving. Logs are under
`build/verification/toyota-step-20261205/insertion-inventory-*`.

## First-Save analysis: incremental-volume discrepancy isolated (diagnostic only)

The same-point full integral matches the changed-face estimate within 3.04e-6
mm3. Moving to the cut solid's own vertex-average integration point accounts for
the previously rejected 0.019186 mm3 difference. This is a real input dependency;
do not promote aggregate subtraction without handling it and independent tensor/
area contracts. Original-archive reanalysis also exposes very small but nonzero
bitwise differences in area/tensor/centroids, fully logged; the existing strict
probe fails and has not been relaxed. No physical production code changed.
See the final section of
[the integration record](../performance/20261206-extrusion-integral-probe.md).
The verified local GUI/CLI below are installed; public release remains pending.

## Projection/Wrap preview inventory follow-up

Current packet inventory skips repeated triangle identity searches and Wrap
reuses its prepared current face list within one preview. Reference-entry
classification avoids repeated key allocations. No geometry, precision, native
format or protected placement change. The full-scene root oracle found and now
passes a separate Assembly placement-dimension publication fix.
One serial ordinary ZE0064 sample changes target confirmation from
739.51/1330.89 ms (Projection/Wrap) to 371.49/516.85 ms; three numeric Wrap edits
change from 1273.96–1563.96 ms to 503.49–528.08 ms. Four native/authored GUI gates
pass; final entry/dimension-regression GUI gates pass in 6.93 s, the nested
complete-scene oracle passes with ten exact work-plane comparisons, and the
translation gate passes in 20.82 s.
See [the surface inventory record](../performance/20261206-surface-preview-inventory.md).
The GUI and CLI are installed through the normal BAT runtime; modeling smoke
passes in 6.26 s and CLI smoke passes. All 224 DLLs match, and launcher/settings
are unchanged. Receipt: `local-delivery-surface-preview/manifest.json` under
`build/verification/toyota-step-20261205`. This includes the verified Bend widths,
downstream rigid material and nested Sections below. No commit/push/public
release has been made. General cross-Part placement follows the
[approved scope](../development/20261206-cross-part-placement-scope.md) and the
implementation status at the top of this handoff.

## Nested Sections: ownership, GUI and numeric host gates pass

Nested Assembly occurrences now expose lazy Sections and Mechanisms groups.
Section authoring belongs to the activated source and captures the exact
occurrence path; repeated occurrences cannot reuse each other's pending edit.
Source-local preview/Sketch geometry is placed through the existing scene
override. The active occurrence is clipped while passive context remains intact.
No native format or shared placement-solver change. The three final native,
ordinary Section GUI and five-language Assembly mode gates pass in 59.75 s
(`nested-section-final-v5.log`). Dependent Section, FORM and translation gates
also pass. A new eight-case numeric dimension host matrix passes with all five
GUI languages in 29.77 s (`nested-section-dimensions-v9.log`); its initial failure
was an incorrect test expectation for displayed unsigned
X/Y magnitudes versus retained signed local differences. Production dimension
semantics have not changed. See
[the nested Section record](../verification/20261206-nested-sections.md).
This change is included in the local build recorded above, not a public release.

## Downstream ordinary material: native and GUI gates pass

The tube -> Bend -> ordinary tube failure has a candidate fix. Ordinary additive
profile material now carries a derived rigid attachment into sheet-state
reconstruction, reusing the existing exact frame mapping. The first native gate
passed in 8.52 s (45/90/135 degrees, three successive lengths, independent BRep
volume/material overlap, original/current identity, warm/cold regeneration,
save/reopen and Undo/Redo). See
`doc/verification/20261206-bend-downstream-material.md`.
The expanded test adds changed K factors and four independent branch contacts;
it passes in 10.95 s, including ordinary Extrusion. The real GUI gate passes in
4.79 s after correcting duplicate current-axis endpoint identities (embedded
Feature Side ancestry was being misread as endpoint type). The unfolded capture
was inspected. Candidate GUI SHA-256 is
`3096dc58b1f2e704460c9c901330eefadf3de0a09d776ddd554988154a5eb0ee`.
The additional ordinary Revolution oracle passes with the expanded native gate
in 11.50 s; the GUI gate passes in 4.46 s (`nested-section-focused-v1.log`).
The 19 mandatory sheet gates pass in 1425.88 s (`bend-rigid-sheet-gates-final.log`).
That run predates the additional Revolution fixture and nested-Section changes.
No native format or shared placement-solver change. The normal BAT/runtime and
user settings remain unchanged. No new commit, push or release has been made.

## Bend widths verified on Windows (not installed)

General-placement Bend now edits Side 1/Side 2 through its existing native
start-profile DistanceX dimensions, with ordinary native symmetry. Edge-owned
attachment widths remain hidden. No format or shared placement-solver change.
Candidate GUI SHA-256:
`c3bc116e9f6eca8e8edc4bddb12c4888f23bb48077ffda0f08c9905dc448e61d`.
Native width/material, real GUI interaction and translation gates pass 3/3 in
55.01 s. The actual GUI checks include six repeated mouse drags, private preview
with zero Body calculation, changed/unchanged confirmation, save and Undo/Redo.
Native coverage includes 360 numeric edits, 216 drags and five independent BRep
volume/persistence/Unbend cases. Five-language light/dark resizing passes 120
Bend-family cases (48.51/47.45 s); all five Bend-language captures were inspected.
See [the width record](../verification/20261206-bend-widths.md).
The requested ordinary downstream tube chain is verified as recorded above.
The normal launcher still uses the installed renderer build below.

## Current renderer follow-up (installed)

Shading-prefix reuse passes exact GPU, native-reference and framebuffer checks
on the representative Assembly. Serial ordinary A/B opening samples are
7.652/7.749 s before and 7.312/7.267 s after (5.33% mean improvement). This does
not complete the insertion-opening performance target. Omitting unused native
smooth-face triangulation adjacency additionally passes 86 rendering-input and
framebuffer cases, four dependent viewer gates and the complete large-Assembly
reference/Cancel oracle. Serial ordinary samples against the same 05:37 baseline
are 7.727/7.553 s before and 6.140/6.074 s after both changes (20.07% mean reduction).
No Cancel speedup is claimed. The candidate is now installed for `zima-cad.bat`:
GUI SHA-256 `fa6630c649718f677ba97e908f767d3b21f647a5309106db8280bfd01868233a`.
All 224 runtime DLLs match, installed GUI smoke passes (7.667 s), launcher/settings
and CLI are unchanged. The preceding GUI is backed up. Receipt:
`build/verification/toyota-step-20261205/local-delivery-render-preparation/manifest.json`.
See [the renderer preparation record](../performance/20261206-component-render-preparation.md).
The final dialog/localization/FORM topology/start-template/surface-source matrix
also passes 5/5 (244.61 s). No new commit, push or release exists.

## Preceding verified local runtime (05:37)

The cached exact extrusion-prefix integration is now enabled normally and
installed together with typed-source native Save. Additional scheduling
experiments were removed because they did not improve end-to-end time. Eight
focused gates pass (26.55 s), followed by the large GUI cut/Save/Undo/Redo/reopen
check: Cut 31.934 s, first Save 89.042 s, subsequent Saves 5.725/7.271 s, reopen
66.218 s. Complete result/reference comparisons pass and the original is intact.
The final screenshot was inspected. All 224 runtime DLL hashes match, installed
GUI smoke passes, and launcher/settings are preserved. GUI SHA-256 is
`8BC0DD70C2DF19B681B6D74BD71D8922ABA053AE3866181DA5959ACD57712584`;
CLI is `7E7964863A44A4F34B15CF8F49E91FD36155A0D6C831774BF050A9AF667B69EC`.
Evidence: `build/verification/toyota-step-20261205/local-delivery-final-prefix/manifest.json`
and [the integration record](../performance/20261206-extrusion-integral-probe.md).
The first PowerShell launcher did not expose a process exit code; the subsequent
Python subprocess waited explicitly and the installed smoke exited 0.
No new public release or commit/push follows these changes. The preceding local
checkpoint is committed as `c4f3bc31a`; Linux remains unverified.

Stock preparation now covers 418 candidate rows across IPE/IPN/UPN/UPE,
HEA/HEB/HEM/T/UA/SHS/RHS. Five contradictory catalogue rows are withheld in
`tools/data/stock-sections.json`; additional missing/misclassified rows have
explicit review notes. All outlines pass independent positive-area and
non-overlapping-corner checks. New hollow models use one centered outer Sketch
and inward thin extrusion. All 418 verified candidates are now installed;
`stock-profiles-20261205/installation.json` records their checked hashes and
the 48 GUI case reports. Together with 32 equal angles this is 450 stock Parts.
All 418 candidates now pass native authoring/regeneration/reopen and 4,868
parameter changes, 1,254 drags, locked rejection and Undo/Redo (`all-models-v3`,
`all-edits-v3`). All 251 hollow candidates also pass independent actual analytic
inner/outer wall and radius checks. The first authoring attempt exposed unsigned
negative-coordinate drivers; the script now preserves their sign. GUI checks
pass all 12 representatives in the strengthened complete matrix (`gui-v7-all`):
48 light/dark and locked/unlocked cases, 1,260 actual mouse drags, numeric edits,
Undo/Redo and reopening.
The UPE mismatch was an axis-projection oracle defect; confirmed picker state
also required explicit fixture reset before independent drags. UPN 320 correctly
rejects an oversized drag that consumes its toe fillet. The new fixture zooms
into each vertex and uses independently valid small signed targets. No product
solver tolerance was changed. The table preparer and shared renderer now
produce seven stock pages, eleven visually inspected diagrams, and 85 passing
page/language layouts in the semi-finished subtree at both 1100 and 700 pixels.
The I/H figures wrap side by side using the existing shared layout. See
[the stock verification record](../verification/20261206-stock-sections.md).

## Immediate release blocker: Assembly Sketch Save

The user accepted the improved interactive Sketch workflow, then reported Save
remaining busy for more than 356 seconds. The root Assembly file grew from
5,602 bytes to 12,342,155,772 bytes because reference-only history inputs copied
ordinary component material recursively into serialized feature data. The user
terminated the application and explicitly discarded the new Sketch; the verified
5,602-byte original was restored. Source Parts were not changed.

The candidate retains input occurrence membership and hydrates ordinary source
snapshots; Assembly-owned material results keep their independent inputs. The
first native check saves 19,062 bytes and preserves the Sketch after reopening.
It also exposed a second bottleneck: physical Save reread closed subassemblies
and their descendants, taking 64–92 seconds despite a 19–43 ms native write.
The follow-up reuses the existing validated hydrated source cache and reads
analysis flags without composing display meshes. All four native Save/body/cut/
reference-feature suites pass. Complete representative CLI Saves take 1.953,
1.607 and 1.780 seconds, including the final save after reopening. The combined
GUI Save/selection/reopen check now passes: first Save with a native reference
dimension 2.661 s, unchanged Save 0.268 s, file 25,321 bytes, close 0.615 s,
reopen/presentation 44.254 s. The verified GUI/CLI were installed into the normal
development runtime at 02:20 on 2026-12-06. The launcher/settings are preserved,
134 adjacent DLL hashes match the candidate, and the installed feature-modeling
GUI smoke passes. GUI hash is `7D87564FEA1D3E766258D53470F3D41E74A63C59C3105E489EC9FCA995B8566A`;
CLI hash is `2620B849B798E66A1CD04AC81319E2587F5D25DE07E18044CC66A5B3E6E81ECD`.
Receipt: `build/verification/sketch-save-20261206/local-delivery/manifest.json`.
No public release or new commit/push exists. See
[the Save investigation](../performance/20261206-assembly-sketch-save.md).

The ordinary View selection candidate now admits unsuppressed Assembly Feature
Sketches and prioritizes their displayed overlay strokes over the component
beneath them. Actual hover/click/Tree/double-click/filter/hide and native-reopen
checks pass before and after reopening. The extended check also exposed hidden
Sketch wires being offered and costly full-scene dimension inspection; the
candidate shares painting visibility in the picker and reuses the native Sketch
dimension overlay (0.313/0.316 s, zero material publications). Separate category
and localization regression checks pass (3/3). The additional active-subassembly
selection check also passes: actual hover/click/Tree/double-click, native reference
dimension, visibility/filter switching and unchanged material/Undo checks. Its
inspection takes 0.329 s with zero material publications/history calculations.
The user approved
continuing Save, selection, command lifecycle/insertion, large STEP cut/Save,
FORM checks, remaining stock families and final regression/package verification.
Mechanisms remain assigned to the next release.
The user also wants another measured performance pass after the current repairs
and release. Treat it as future work, not an expansion of the current release
gate. Measure complete workflows on their machine, including cold hover,
reference entry, command completion and Save; retain routine performance checks
for new commands under the existing performance-by-design rules.

## Overnight continuation and GitHub binary

The next native first-Save candidate avoids materializing repeated immutable
exact-surface and large BRep JSON before packing. It uses a save-local source
registry, fully consumed into the existing native cache format in ordinary
traversal order. The cache byte oracle and STEP/native/transaction/physical-Save
gates pass. The native parity test's pre-conversion definition hash was updated
for the approved Surface-from-Body conversion; its exact physical/reopen checks
are unchanged and pass. The earlier geometry-lookup-only experiment was removed
because it did not demonstrate a useful benefit. The deferred registry reduced
representative native Save to 89.655 s and peak memory to 8.92 GB. Reusing exactly
equal sources at that streaming boundary further reduces it to 60.532 s; 85,740
equivalent source encodings are avoided. Both full outputs are byte-identical to
the 355,868,032-byte input. All five native gates pass, including collision/depth/
UTF-8/nested-token checks. The GUI/CLI build and both small drawn-feature/cut
GUI checks pass. The representative changed-geometry first-Save GUI run also
passes exact references, Undo/Redo/full-result equality and reopening. Cut OK
44.398 s; first Save 522.327 s, including 467.352 s physical integration and
42.269 s native writing. After Undo/Redo, Saves reuse data (7.163/8.380 s).
The local installed runtime is unchanged. The typed immutable-surface follow-up
now builds and passes all five native cache/STEP/document/transaction/Save gates
(21.69 s). Its equality matrix covers 21 variants, 1,871 changed scalar fields
and 288 invalid edits. Representative native Save takes 17.574 s, with the
entire 355,868,032-byte output identical to the input. Whole load/Save/cleanup is
39.041 s, peak working set 8,922,464,256 bytes. This excludes newly required
physical analysis. The follow-up GUI build and both small drawn-feature/cut
checks pass (9.51 s), as do the rebuilt native STEP and Save checks (2.35 s).
The large changed-geometry GUI lifecycle has not been repeated. Evidence:
`build-typed-sources-v2.log`, `native-typed-sources-gates.log`, and
`native-save-typed-sources.log`/`.json` under the Toyota verification directory.
A read-only extrusion volume probe tests an analytical reduction of one
integration dimension. Its first result differs by -8.9119798951 mm3 from the
stored 1,944,825.0482109946 mm3 and is rejected for production. A compiled
diagnostic revision adds integration-by-parts endpoint terms and support-knot
partitions for monotone trim spans. It now completes in 169.958 s including
loading and differs by only 0.0000033304 mm3 (relative 1.71245e-12), but still has
58 uncertified trims, four unconverged intervals and an incomplete error budget.
Nine independent analytic cases now pass, including rational holes, dense knots,
transforms, reversed orientation and repeated located solids. A guarded shared
helper in `extrusion_volume_integral.hpp` also passes those cases. It accepts
monotone Bezier spans of line/spline trims, partitions support knots, retains
endpoint terms and rejects poor numerical convergence. The STEP volume path can use it
only with `ZIMA_CPP_TEST_EXTRUSION_VOLUME`; it is not enabled normally. A second
build adds compensated accumulation and a complete native physical-analysis
comparison. The first large guarded run was stopped at 150.597 s because only
18 simple faces qualified and all expensive split faces remained unchanged.
The first expanded matrix exposed an invalid oracle assumption: the Boolean's
approximated pcurves are not the ideal analytic solid. A separately implemented
nested integral, partitioning actual pcurve/support knots at Gauss orders 24/48,
agrees with the reduction to 6.82e-12/2.67e-12 mm3 on the two annular side faces.
Both Boolean cases retain strict per-face comparisons to that actual-BRep oracle;
four new exactly authored straight/quadratic trims pass independent polynomial
equations in both orientations. The unchanged nine original analytic cases also
pass: 15 cases total (`extrusion-volume-exact-trim-oracle.log`). The large native
physical comparison passes: GK 344.657 s, tensor 50.469 s, full analysis 351.170 s;
volume difference 3.54275107e-6 mm3 (relative 1.82163e-12), exact tensor/area/centroid
and complete packed native geometry unchanged. Only 22/105 extrusions qualify;
70 decline at trim bounds and 13 at non-monotone trims. Normal execution still
uses the original path. A simpler cached-prefix candidate retains F(u)*dv and
reuses complete exact generator-span integrals. It passes the same 15-case
matrix and the large native comparison: all 105 extrusions accepted, volume
47.088 s, concurrent tensor 49.029 s, complete analysis 55.326 s. Volume differs
by 3.33040953e-6 mm3 (relative 1.71244685e-12); tensor/area/centroid and complete
nonphysical packed data are exactly unchanged. Whole probe is 109.078 s including
load and hashes. Evidence: `extrusion-prefix-cache-native-physical.log`/`.json`.
It requires the additional opt-in flag `ZIMA_CPP_TEST_EXTRUSION_PREFIX_CACHE`.
GUI/CLI rebuilding and the 16th non-monotone analytic trim case pass. All five
STEP/analytic/parallel/Save gates pass (12.10 s), followed by both baseline and
opt-in full STEP property suites (8.33 s) and the two small drawn-feature/cut
GUI checks (9.56 s). The large GUI lifecycle passes under both flags in
`gui-cut-prefix-cache`: Cut OK 32.971 s, first Save 88.822 s, Undo/Redo
1.731/1.458 s, subsequent Saves 6.120/6.423 s, final reopen 68.030 s. Complete
result equality, exact references, material removal and unchanged source hash
pass. The screenshot was inspected. The full diagnostic took 607.534 s and
peaked at 29.56 GB including its expanded result hashes. No candidate has been
enabled normally or installed into the root development runtime. See
[the probe record](../performance/20261206-extrusion-integral-probe.md).

The eight-worker imported STEP tensor experiment now passes complete native
data/tensor equality and the same volume tolerance: tensor 37.414 s, volume
48.100 s, full analysis 54.646 s (`prefix-tensor-eight-native-physical.log`).
The next build enabled the cached-prefix path normally and tested independent
extrusion faces on four workers with eight tensor workers on this host.
All eight native/analytic/Save and small GUI gates pass (24.93 s). The native
comparison passes, but complete analysis takes 55.525 s, with no demonstrated
end-to-end improvement over the simpler serial-prefix/four-tensor path. Both
scheduling experiments have therefore been removed from the final source.
The earlier integration-by-parts helper is now test-only. The baseline regression
uses `ZIMA_CPP_TEST_EXTRUSION_GK_BASELINE`; obsolete opt-in flags were removed.
The GUI test's full-result digest now uses
the existing lossless packed native representation instead of expanding every
shared exact source into a huge JSON tree. The packed-oracle large GUI check
passes in `gui-cut-default-prefix`: Cut OK 31.157 s, first Save 86.549 s,
Undo/Redo 1.565/1.581 s, subsequent Saves 5.745/6.551 s, reopen 77.061 s.
Exact references, material removal, full result comparisons and unchanged source
hash pass. The diagnostic took 474.913 s and peaked at 23.76 GB, including
multiple loaded verification copies, not just ordinary Save. This binary still
uses the scheduling experiment. The final simpler source is rebuilding into
the isolated candidate runtime; the installed development runtime is unchanged.
Verify the final build before local delivery. Do not mix builds with measurements.
The corrected transaction build target is
`zima_cpp_document_session_transaction_tests`. The user explicitly confirmed
**"Ano, můžeš spustit"** when asked whether builds and performance tests may
resume. The testing pause is lifted. Run builds and large measurements serially.
See
[the native Save source record](../performance/20261206-native-save-sources.md).

### Cut timing and edge-guide diagnostic

The user clarified that their approximately 28 s ZIMA-CAD result is the cut
after importing with precision 10, not the import duration. Their recollection
of NX is a few seconds. These are user observations, not matched benchmarks.
Source review added profile-only counts/times for existing direct-UV guide
rejection reasons in `occt_kernel.cpp`; rejection predicates and the subsequent
projection calculation remain unchanged. Native incremental calculation took
26.865 s: 1,058 point-residual rejections consumed 7.741 s and 36 degenerate-normal
rejections 0.043 s. The expanded-JSON equivalence diagnostic was stopped after
exceeding 34 GB; it is not a completed gate. The compiled follow-up profiles
edge length, projector preparation, projection and classification separately
and hashes the full packed native result to bound diagnostic memory. Both large
runs now complete: 27.157 s with profiling and 26.652 s without it. Complete
packed boundary hashes match for the original and cut results. Projection takes
5.138 s (32,923 calls), classification 2.869 s (18,700 calls), while projector
preparation costs only 0.012 s. Evidence: `incremental-packed-profile-on.log`
and `incremental-packed-profile-off.log`. A new read-only integral-input delta
probe compares exact supports, transforms, UV bounds and ordered oriented
pcurves instead of full BRep face archives. The purpose is to determine whether
unchanged physical integrals can be reused after a small cut. It finds 5,571
unchanged faces in 6.925 s. The remaining plane/cylinder/sphere/torus integrals
take 12.525 s, but the reconstructed total differs by 0.0191862851 mm3 and is
not accepted. No product incremental physical cache was added.
The subsequent explicit user confirmation permits builds and measurements again.

## FORM dependent operations verification

All six workspace Corner FORM copy cases pass (five Pattern arrangements and
Mirror), including geometry/centroid/drawing checks, unchanged packet reuse,
Save/reopen, regeneration, Undo/Redo, changed Pattern count, Unbend/Bend Back
axis/symbol state, and rejection of disconnected copies. Pattern calculation
takes 1.418–1.804 s and Mirror 1.615 s on the private current fixture. Evidence:
`build/verification/sketch-hover-20261205/form-workspace-copy-chain-v2.log`.
The earlier Mirror failure was a test oracle error: the derived Drawing
`mirror:symmetry` axis does not belong to the result mesh's ordinary axes.
The corrected check independently verifies its endpoints against the actual
persisted Mirror plane and its direction against the Drawing camera. No FORM
product calculation or geometric acceptance tolerance was changed. These six
cases do not establish completion of every remaining FORM/release gate.

The user explicitly requested a Windows binary on GitHub after finishing and
verifying the optimizations, together with the previously authorized commit and
push. This replaces the earlier personal-only publication scope. No new commit,
push or published binary has been made yet. Preserve the normal development BAT
and private browser/configuration and project data during packaging.

The 32 factory equal-angle models now use the English feature name `Extrusion`
instead of `Angle extrusion`, including the generator. Each model was explicitly
regenerated and reopened; dimensions, Sketch, feature parameters apart from the
name, physical properties and centroid-axis identities matched. Original factory
copies, candidates and receipts are in
`build/verification/equal-angles-20261206-names`; user-authored files were not edited.

Reference-entry v6 passed actual large-Assembly mouse/clear/filter/Cancel and
framebuffer checks. See the [reference lifecycle record](../performance/20261205-reference-entry-lifecycle.md).
First cold hover cost 452 ms, including about 171 ms for the full source
index. The owner-group index candidate now passes the exact-packet comparison
and actual root-Assembly run: first cold hover 301 ms, repeated 131–150 ms.
The hidden point-marker pass now takes about
9 ms instead of 27 ms with equivalent presented frames. Twelve imported datum
cases pass unchanged material, native persistence and Undo/Redo checks. The
downstream extrusion independently yields volume 6040 and matches the full
rebuild after normalizing derived storage indices and measurement caches.
The active-Part Feature Sketch path now preserves material arrays and exact
identities through OK, Undo and Redo without republishing the material scene.
Closed authored Sketch reference faces use the annotation layer with the shared
visibility context; full-versus-retained framebuffer and candidate oracles pass.
The subsequent save-status fix gives normal GUI timings of OK 1.795 s,
Undo 0.853 s and Redo 0.937 s. The dirty-marker check formerly flattened
deferred component scenes just to read their physical-analysis flag; it now
uses the existing scene-independent accessor. Native save/persistence tests pass.
At 01:22 on 2026-12-06 the user requested another personal binary. The verified
GUI and newly linked CLI replaced the root development runtime, with byte-checked
backups and preserved BAT/configuration. The receipt is
`build/verification/sketch-hover-20261205/local-delivery-v2/manifest.json`.
GUI SHA-256: `8a2faee664272e0108059bbc9e2572901080967acbea3a183371020874dd706b`.
CLI SHA-256: `88e5a05183d5e03bf140c213a36e37610ed67e6a0401538de79d4408b2d7db58`.
The installed GUI passes drawn Cut, exact placement, Save, Undo/Redo and reopen;
the independent volume is 6000 before and 5284.25 after this drawn fixture's cut.
The four-context reference/filter/clear/Cancel and framebuffer matrix passes.
This is a local modified-source checkpoint, still carrying build ID 2026120501;
it is not a new public release and has not been published to GitHub.

## Immediate priority: complete Sketch lifecycle in ZE0064

On the evening of 2026-12-05 the user confirmed that slow face hover and Sketch
creation occur in ZIMA-CAD, not MitCad. They reported waiting 124 seconds after
Sketch OK in the large ZE0064 Assembly. Prioritize the entire operation: command
opening, initial cold face hover, reference confirmation, editor entry, drawing,
return to Properties, final OK, and the presented interactive Assembly frame.
Measure a representative large viewport as well as native operation counts.
Earlier small-viewport results do not establish that this report is resolved.
Preserve dimensions, exact references, ownership, save/reopen and Undo/Redo.
The user authorized continued overnight work, then the agreed verified commit,
push and personal Windows binary. Other accepted library and repair work remains
pending; mechanisms belong to the following release.

Diagnostics are under `build/verification/sketch-hover-20261205`. A 2800 by 1500
reference-entry run exceeded the test's five-second initial-frame watchdog before
reaching the command. Test-only diagnostics now permit recording a slow frame
and exercising actual initial hover before a candidate query warms the cache.
No product performance claim follows from increasing this diagnostic timeout.

The Feature -> Sketch path reproduced the delay: final OK 107.520 s, including
85.816 s of unnecessary recursive regeneration preparation. The native test also
proved an unintended component-mate solve. The second fix now measures final OK
0.675 s, Undo 0.413 s and Redo 0.514 s, with no material publication, upload or
body calculation. The entry-support extension passed: final OK 0.668 s,
settled editor entry 1.378 s (including the preserved 850 ms animation),
return to Properties 1.703 s, Undo 0.402 s and Redo 0.510 s. Native
reference/mate/source/persistence tests and annotation-cache guards pass.
Actual preview and committed native segment coordinates, ownership and
occurrence identity passed after OK and Redo.
See [the lifecycle record](../performance/20261205-assembly-feature-sketch-lifecycle.md).
The active-subassembly Feature path passed with the complete work-plane and
exact-reference oracles enabled. The active-Part Feature path initially took
17.916 s on final OK: it republished unchanged material and invalidated the
Assembly scene. Explicit changed OK in a Part evaluates its datum history;
the test now distinguishes that from forbidden draft/Cancel calculations and
independently checks that material remains unchanged. The v7 annotation layer
fix reduces final OK to 1.841 s; see the latest notes above. Five native Sketch suites (commands,
dimensions, references, contour dragging and intersection references) passed.
The user subsequently confirmed the 124-second report was directly in the
main Assembly, and requested an immediate updated personal binary before
continuing the remaining optimizations. The root oracle passed. At 23:12 the
personal development binary was installed in the normal local runtime, with
backup/hash checks and installed startup/placement and cut/save/reopen GUI gates.
See the lifecycle record for its hash and exact scope. This is not a public
release or completion of the full backlog. The user also reports instantaneous
hover in Pro/ENGINEER on the same Assembly; continue measuring first and repeated
hover, including presented feedback, separately from final Sketch confirmation.

The isolated STEP import at display deflection 100 completed in 511.971 seconds,
with 38,409 display triangles; its first native Save took 213.760 seconds.
Exact volume integration consumed about 415.772 seconds of import. This is not
an equivalent same-binary A/B comparison with the earlier 0.1 run and does not
prove a total import speedup. It confirms that coarse display tessellation alone
does not address the dominant exact-analysis cost. User originals are untouched.

## Additional engineering-stock library scope (2026-12-05 evening)

Continue the existing repairs and verification before the authorized personal
binary/commit/push. The user also requested native stock profiles with localized
engineering tables, original dimensioned diagrams and verified catalogue sizes.
Use ISO where applicable, otherwise EN, then DIN. Ferona is the explicitly
approved primary catalogue source, starting at
https://online.ferona.cz/vyhledavani/308. Do not invent an ISO equivalent.

- Equal angles: use the user's saved `ZE-CAD/L50X50X5.prtz` as a read-only
  constrained source. Keep its corner origin, enable the extrusion centroid
  centerline, drive dimensions through `a`, `t`, `r1`, derived `r2`, and `L`.
  EN 10056-1 dimensions and EN 10056-2 tolerances apply. The manufacturer
  section-property assumption `r2 = r1 / 2` is nominal, not a guaranteed
  manufacturing radius. Thirty-two complete Ferona rows are being authored.
- Then add unequal angles (UA), with independent leg dimensions, the same
  outside-corner origin as EA, and the longitudinal centroid axis enabled.
- I sections and HEA/HEB/HEM: create the section at its centroid; keep its
  longitudinal centroid axis available for placement.
- U and UE: align the outside back of the web with the Sketch Y axis, center
  the height about the origin, and extend flanges into +X. Keep a separate
  longitudinal centroid axis at the true calculated offset. Confirm each
  catalogue designation (UPN/UPE) against its source.
- Add square and rectangular hollow sections. Each must use one centered
  outer-contour Sketch and the existing inward thin extrusion, preserving
  outside dimensions and checking the resulting inside corner radii.
- Add T sections. The user corrected the proposed origin: symmetry about Y,
  the outside flange edge on X, and the web extending into +Y. Enable the
  separate longitudinal centroid axis at the true calculated offset.
- Use one S235 structural-steel material (7850 kg/m3), not material variants.
  Default model length is 1000 mm and remains editable. Distinguish the model
  length from a supplier's available commercial bar lengths.
- Use English abbreviations EA, IPN/IPE, UPN/UPE, HEA/HEB/HEM, SHS and RHS,
  together with the actual standard, section size and default length in unique
  filenames. Keep authored Tree names English and all browsing/parameter
  labels localized in cs/en/de/fr/ru. No automatic filename changes on edits.

Current angle authoring uses native commands, with independent rounded-section
area, mass and centroid checks; candidates and receipts are under
`build/verification/equal-angles-20261205`. No original user Part is modified.
The additional profile families are requested work, not completed models.

## Earlier interim local delivery authorization

The user now authorizes an interim commit/push and a personal Windows binary,
then continuation of the outstanding work. This supersedes earlier instructions
in the historical notes below to wait for the entire backlog before any commit.
It did not declare the remaining repairs complete. The subsequent GitHub Windows
binary request is recorded at the top of this handoff. Version 2026120501 is
assigned to the local checkpoint; see its
[verification record](../verification/20261205-local-development-checkpoint.md).
Keep the normal root launcher and personal configuration intact. User-added
YASKAWA source models and private backups are not publication input.

Hypoid gears remain explicitly requested: the existing research arithmetic is
not completed product geometry. Preserve the pending solid/contact verification
in `doc/HYPOID_GEAR_RESEARCH.md`, independently of future motion coupling.
After local delivery, prioritize the complete Toyota cut, its first Save and
opening component insertion; the last measurements remain too slow.

## Mechanism briefing recorded for the following release

The user explicitly moved mechanism implementation to the release after the
current repair release and asked to resume the existing repair list. The design
is in [Assembly mechanisms](../ASSEMBLY_MECHANISMS.md), updated 2026-12-05 with
primary-source research and independent analytical equation checks. The agreed
order is lever linkages/joints, crankshaft/rod/piston, cams, then gears. Reuse
subassembly mechanisms through occurrence-specific exposed inputs; preserve
immediate ownership and separate motion state from construction/Drawing state.
Control visibility is independent of activation and motion. The recommendation
is one small rigid-body kinematics evaluator, initially planar, with exact native
references and a later gear coupling rather than per-tooth contact simulation.
The existing ordinary placement dependency solver is not a closed-loop mechanism
solver. No implementation, native-format or protected placement change was made.
The user asked for the simplest workable design, not an immediate dynamics engine.
Do not treat this briefing as completion of the pending current-release repairs.

This file preserves the current development context across Codex restarts. A
new chat must read `AGENTS.md` completely and then read this handoff before
taking any action.

## 2026-12-05 active interaction-performance work

Latest additional user scope (same repair task): make picking-cache granularity
adaptive to geometry size; hide numeric XYZ/rotation/correction editors behind
a default-collapsed disclosure; audit every command window and fit its height
to current content, including expansion/collapse. The user explicitly approved
the shared presentation changes. Placement math, reference entry, authored
values and native persistence remain protected and unchanged.

The six-policy large picking sweep passed a fixed exhaustive candidate oracle.
Occurrence regions of at most 256 triangles reduced the top-level display index
from 84,904 face regions to 5,233 regions; combined display/reference index build
median was 457.49 ms versus 554.498 ms in the same process. Cached query median
was 5.9618 versus 6.2247 ms, p95 8.6921 versus 8.6405 ms. Whole-occurrence regions
gave 13.4531 ms p95, so they were rejected. These are query-only timings excluding
painting. Full insertion/reference/Cancel oracles also passed with the 256
candidate (`component-occurrence-regions-large.log`): open 8,899.7 ms, moving picks
580.428/232.352/251.525 ms, Cancel 450.739 ms; zero Body calculations and exact
identities, maximum coordinate error 3.9968e-14 mm. Opening remains too slow.

Eight-policy sweeps passed on a 40-triangle synthetic Assembly and real leaf
Assemblies with 2,297, 46,160 and 47,360 triangles. Coarse occurrence regions
increased the p95 on the smaller scenes, supporting retaining face regions
there. The first attempted `small` fixture (Assembly 19) contained the entire
large nested model despite only seven immediate components; that redundant
measurement was stopped deliberately, not accepted as a small-scene result.
Use the `small-leaf`, `medium-leaf`, `larger-leaf` and `tiny` sweep logs.

The current `picking.cpp` selects face/64 up to 131,072 triangles
and occurrence/256 above it; existing cache policy is retained between 65,536
and 262,144 triangles to avoid oscillation on small edits. New boundary tests
compare fresh/reused indices with exhaustive picking. The native viewer gate
passed, including 48 comparisons across eight size transitions. Verification overrides
now use `ZIMA_VERIFY_PICKING_OCCURRENCE_REGIONS=0` for face regions (1 for
occurrences). `numeric_placement_toggle.hpp` is shared by container/component
editors and localized in all five catalogs. `PropertiesSubWindow` now schedules
natural-height fitting after content changes, retaining manual resize when the
natural content is unchanged and intentional lower-table viewports. Build and
regression checks are in progress. Static inventory found 90 derived dialog classes
sharing that base (`build/drawing-sheet-20261204/command-dialog-inheritance.json`);
this is not a claim that all 90 GUI variants have been exercised yet.

Build log: `build-adaptive-picking-dialog-height.log`. Numeric disclosure and
height changes are not installed. No commit/push/release.

Latest UI update: the user asked to move Numeric placement into the existing
action row, after quarter-turn Rotation. The later Component-specific request
puts Numeric placement and Default Origin below its reference table, with
only the heading above the table, matching the Container ordering. The same
row is used in all languages, with a heading-row fallback
for placement sections without orientation controls. The application, UI contract
executable and Drawing harness build passed in
`build-numeric-placement-action-row.log`. The user approved the shown action row.

The preceding layout revision passed 720 dialog/language/window-size cases
(48 forms, five languages, 900x650 / 1366x768 / 1920x1080) and all localization
checks: `dialog-height-expanded-matrix.log`, 2/2, 144.59 s. It includes repeated
disclosure, intentional table growth and wrapped submission errors. The shared
height fitter now breaks the scrollbar/wrapping feedback loop before sizing.
First expansion can widen a form and shorten wrapped text; repeated collapse
must restore its settled size. Hidden Sheet Form adapters are not user controls.

The wider UI suite found a real regression: View dimension entry used editor
visibility as an availability guard, so collapsed numeric editors rejected it.
The candidate uses `is_visible_or_collapsed_numeric_editor` in Primitive,
Construction, Sketch, Body and Sweep placement dialogs and the Construction
dimension filter. Disabled/read-only fields, explicit mode-hidden fields,
hidden adapters/pages and closed dialogs remain unavailable. This is a
presentation-only exception; it changes no placement mathematics. The full UI
gate now passes after this fix: `numeric-placement-ui-contract-final.log`,
40.99 s. The preceding failure is retained in `dialog-height-ui-behavior.log`
(the other four gates passed). The final action row also passes all 720 layout
cases and localization: `numeric-placement-layout-localization-final.log`,
2/2 gates, 155.69 s. Actual five-language screenshots and widget bounds are in
`numeric-placement-row-capture/`; Czech Feature and Component captures were
visually checked. Application-dependent placement, compact-window, settings,
symbol, CAM/FEM and Drawing GUI gates ran in
`numeric-placement-dependent-ui-final.log`: ten passed and two failed. FEM
revealed the same visibility guard in `FemConditionDialog`; the corresponding
CAM and Render implementations also needed the shared helper. The compact
window test expected obsolete dark-logo cyan #08C8EE instead of the actual
supplied SVG's #00C8EE; only its assertion was corrected.

Final Component row and those follow-ups pass all seven targeted gates in
`component-controls-below-references-final.log`, 229.85 s: Component layout
(15 language/window cases), translations, actual Component Properties, CAM,
FEM, Render and compact window. The revised Component screenshots are in
`component-controls-below-references/`; the Czech image was visually checked.
No install or publication yet. The broader unchanged layout still has the
720-case acceptance above; do not describe the 15-case rerun as another 720.

Latest performance discussion: the user asked whether a lightweight file-level
representation could help the approximately 170 MB Toyota STEP, including
placing a feature and making an Extrusion cut. The recorded input is G92K1.stp,
175,494,212 bytes, with 284,803 triangles after import. The November 14 product
measurement took 430,090 ms, including 348,261 ms of exact volume/inertia
integration. These are historical measurements, not timings of today's build.
Separate file IO/import, display/picking, exact reference placement and the
actual cut when remeasuring on an isolated copy. A lightweight derived display
representation cannot replace exact source geometry or solve the exact
integration/Boolean bottleneck by itself. No native-format change is authorized
by this discussion; any new persisted contract still needs the required scope
agreement. Preserve the Toyota originals.

The user subsequently explicitly requested testing the current system on that
complex STEP and continuing the repair work. An isolated byte-identical copy
is `build/verification/toyota-step-20261205/G92K1.stp`; source/copy SHA-256 is
`B6C52C167676BC282B9A6A5D0FF11F6FCEF98DEF0BE72850C65A7992B1077411`.
The actual product backend import probe completed successfully, serially,
with `ZIMA_CPP_IMPORT_PROFILE=1` and `ZIMA_CPP_CALC_PROFILE=1`. Output is
`G92K1-current.prtz`, log `import-current.log` in that isolated directory.
Import took 459,138 ms: read 4,753 ms, transfer 10,419 ms, exact topology/archive
22,634 ms, meshing 1,971 ms and volume/inertia 368,735 ms. The result contains
205,818 vertices, 284,803 triangles and 17,216 original edges. Native save took
178,666 ms and produced 355,868,032 bytes. A process sample during save observed
18,297,769,984 bytes peak working set; the final peak was not captured.
This is the backend's full-analysis import, not a GUI editing latency result.
Its source was read while copying/hashing, so this is not a cold-disk sample.
These measurements do not show a speedup over the historical Toyota results.
Investigate serialization allocations separately from exact adaptive analysis.

An optional `ZIMA_VERIFY_IMPORT_DRAWN_CUT` extension has been added to the
existing imported-face/drawn-Feature GUI verification. It records load/open,
Properties and face-confirmation times, draws a rectangle on the selected
support, performs a through cut, checks material removal, exact persisted
references, Undo/Redo definitions and the complete redone result, then reopens
the native file. The first build passed (`build-cut-probe.log`), but both small
drawn-wire and drawn-cut checks stopped at the old assertion that a first face
click necessarily creates a nonzero placement dimension. The probe now explicitly
sets a 2.5 mm reference offset, checks its dimension in the independently rotated
Body frame, and restores zero; it no longer depends on the first offered face
having nonzero default values. The second run exposed its historical October
clicked-point assumption. The November-approved planar contract projects the
Body Origin instead (see Container placement behavior below); the final probe
independently checks that equation and retains the curved-support pick check.
It draws the cut around the actual face hit, since the projected Origin may
lie outside the trimmed face. Both small rotated-Body GUI tests pass in
`small-drawn-cut-gates-v3.log` (2/2, 9.44 s), after `build-cut-probe-v3.log`.
The first real Toyota GUI cut (`toyota-gui-cut.log`) stopped at a dimension
comparison after offset editing, before material creation. Its detailed rerun
(`toyota-gui-cut-diagnostics.log`) found a 4.86555e-7 mm Y difference, exactly
the normal Y component of the requested 2.5 mm offset. Pending numeric inputs
were compared with solved preview output. The new oracle predicts that output
from the pre-edit input through the independent signed plane equation; it does
not loosen the 1e-7 mm tolerance or modify protected placement code. That build
and both small GUI gates passed (`small-drawn-cut-plane-oracle.log`, 9.47 s).
The next Toyota run (`toyota-gui-cut-plane-oracle.log`) exposed the oracle's
omitted `SurfaceGeometry::reversed` side: the expected offset had the opposite
sign. The independent equation now includes the authored face orientation.
Build `build-leaf-serializer.log` also includes the writer optimization below.
It passed both small GUI gates and four dependent native/STEP/save/transaction
gates (`leaf-serializer-dependent-contracts.log`, 6/6, 23.39 s). The real Toyota
GUI cut passed with exit 0 (`toyota-gui-cut-oriented-plane.log`), in the private
`gui` directory. Placement/offset assertions and actual cut OK passed:
complete OK 38,540.2 ms, Boolean 4.229697 s, final packet 26.611941 s
(exact edge packets 17.344948 s, BRep persistence 5.902587 s, meshing 2.001695 s).
The first Save completed: exact volume/inertia 422.644325 s, native save
322,914.605 ms, complete console Save 757,357 ms. The cut's extra history raises
packing cost; do not apply the original-input 24.5% save figure to this operation.
Persisted definitions/references, material removal, full result equality after
Redo and native GUI reopen all passed. Undo took 1,875.45 ms, Redo 1,561.46 ms;
their subsequent saves reused prepared data and took 5,639.64/7,421.1 ms.
GUI reopen took 76,571.6 ms. Final analysis inspection reused the already
completed analysis (0.0088 ms); this is not a second independent integration.
The saved result has volume 1.94483e6 versus original 1.94486e6. Observed peak
working set during first Save was 31,883,472,896 bytes. The original STEP hash
was rechecked unchanged after the run. `toyota-cut.png` was visually inspected;
the cut acceptance relies on the exact geometry and reference checks above.
Candidate hunting, complete JSON digests and GPU-upload checks are instrumentation, not
an uninstrumented full mouse-interaction benchmark. Do not run competing
builds/benchmarks during performance samples.
The new backend `--native-save-performance INPUT OUTPUT`
probe loads and saves a fresh output without regenerating the STEP and rejects
an existing output path. Use it for serial before/after I/O measurements and
compare complete output bytes. Serial baseline save: 176,736 ms, 20.89 GB observed
peak working set. A direct-assignment experiment in `PartDocument::serialized`
was reverted: bundled nlohmann already moves initializer-list temporaries, and
the experiment did not improve memory/time. The current bounded optimization
is in `cache_storage.cpp`: use a Body history fingerprint only as a lookup hint,
then prove all fields equal against the existing lossless DAG before reusing a
complete packet. Six cache/native/transaction/save/small-GUI gates passed
(`native-reuse-functional-gates.log`), plus the ordinary STEP model contract.
Toyota save is 172,620 ms, with 223,725 fewer block encodings, but still 20.89 GB
peak; this is not a substantial overall speedup. Source, baseline and candidate
native files have identical SHA-256
`70F11F7E02F9A9C352F7DF6F449CFA0523A50E7AEB0439B0303F832E4AF22151`.
Native I/O remains a bottleneck. No modeling algorithm or file format changed.
The bounded writer optimization retains one nlohmann serializer and scratch
string per Writer instead of calling `json::dump()` for each scalar's serialized
length. It uses exactly the same serializer/options; the numeric threshold
test compares complete block bytes/order with the independent previous writer,
including signed zero, nonfinite/extreme numbers and 4,096 seeded double bit
patterns. The extended cache contract passed (`leaf-serializer-cache-contract.log`,
9.54 s, during compilation; functional evidence only), with the six dependent
gates above after compilation. Serial Toyota save fell to 133,469 ms
(`native-save-leaf-serializer.log`), versus 176,736 ms baseline and 172,620 ms
with Body reuse alone. Writer traversal fell to 104,314 ms. The full file hash
above is unchanged. Observed peak working set remained 20,886,261,760 bytes.
This is one measured pair on warmed input, about 24.5% less complete save time;
it does not establish a general speedup or solve the memory bottleneck.
The follow-up ownership-only JSON destruction experiment was built and tested,
then reverted: clearing proven duplicate Body descendants before their containers
did not improve the serial original-native save (136,892 ms versus 133,469 ms,
peak 20,886,376,448 bytes). Its cache contract passed and its entire output hash
matched, but extra complexity without measured benefit was not retained.
Logs: `build-owned-release.log`, `owned-release-cache.log`,
`native-save-owned-release.log`. The final writer retains Body-packet equality
reuse and the scalar serializer, with no custom destruction helper.
No Bend implementation was changed; only existing code was read.

Final cache-writer build and all seven native/cache/transaction/save/small GUI
gates pass (`build-final-cache-writer.log`, `final-cache-writer-gates.log`,
30.63 s). The default adaptive picking policy also passed complete large ZE0064
insertion/reference/Cancel checks, with no region overrides:
`component-default-cache-large.log` and the subsequent profiling-disabled
`component-default-cache-large-unprofiled.log`. The latter measured insertion
open 7,146.24 ms, target picks 510.438/227.878/244.803 ms, Cancel 456.659 ms;
exact identities/supports/metadata and coordinate error <=3.9968e-14 mm passed,
with zero Body calculation. Opening remains too slow. The new small timing
breakdown in `MeshView::upload_mesh` measures coordinate classes, topology,
reuse validation and candidate preparation separately under existing command
profiling; no behavior changes. Build `build-adjacency-phases.log` passed, then
the complete large insertion oracle passed in `component-adjacency-phases-large.log`.
The repeatable private runner is `measure-component-insertion.ps1` in the same
Toyota verification directory. GPU/command profiling enables an upload digest;
keep profiled and profiling-disabled timings distinct. Candidate remains
uninstalled. Normal launcher and user project sources remain unchanged.

A subsequent operation-local topology owner-index experiment passed all 66
GPU/framebuffer cases against the independent pre-change executable output,
plus source-wire, rigid translation and normal bounds (3/3, 17.92 s). Five new
long/empty/distinct-owner and reversed-duplicate regression cases remain in
`silhouette_view_benchmark.cpp`. The large Assembly oracle also passed
(`component-topology-owner-index-large.log`), but complete insertion open was
unchanged: 7,866.93 versus 7,868.49 ms. Candidate coordinate/normal preparation
fell from 376.027 to 259.253 ms, insufficient to establish complete-operation
improvement. The owner-index experiment was reverted; final build is in
`build-final-adjacency.log` (passed). Final independent baseline comparison
passes all 66 GPU/frame cases in `topology-final-connectivity.log`; the three
dependent graphics gates also pass in `topology-final-dependent-gates.log`
(17.80 s). Retain only diagnostic phases and the extra
regression cases. No new UI text needs translation. No Bend implementation was
changed during these investigations. Large opening still requires a coherent
native scene/publication improvement, not another triangle simplification.
The large GUI cut is NOT accepted yet. No install or publication.

Latest user additions (not yet complete):

- The user instructed continued work on items 1–7 of the current status list:
  finish Fillet support-join slivers first, then interaction performance,
  English factory Part Tree names, direct STEP/IGES component insertion,
  two-sided Bend widths/downstream Unbend, subassembly Sections/Mechanisms and
  cross-Part references, and the remaining icon/theme/language GUI checks.
  Manufacturer product-content import (item 8) remains deferred. The latest
  instruction authorizes commit, push and a Windows release on GitHub AFTER
  the repairs and remaining list items have been completed and verified.
  Do not publish an incomplete batch. Mechanism development follows that release.
  Global Linux verification has not been newly requested.
  Necessary targeted Windows checks remain in scope. The user reaffirmed that
  fixing Fillet must preserve already working cases.
- Add Assembly component dragging by its purple point to the performance work
  in item 2. Measure complete visible drag interaction and identify repeated
  calculations; preserve Assembly ownership, mates, exact placement, reference
  identity, Cancel and Undo/Redo. The whole-occurrence GPU translation candidate
  passed exact-reference/frame and history checks; the large first-sample run
  improved a 33.95 s gesture to 4.85 s, but ran alongside library verification.
  A subsequent serial run passed complete ordinary-scene/reference oracles:
  first movement 2.587 s, later samples 338/371 ms, release 895 ms,
  complete gesture 4.679 s (`purple-drag-uncontended-final.log`).
  Independent mixed material now updates only the moving triangle/line buffer
  ranges when topology-owner domains are disjoint. Repeated-source material
  retains the ordinary path. Standalone wire owners do not join material
  adjacency domains. Forty ordinary-frame/native-packet/picking comparisons
  in five modes plus retained Undo/Redo passed, and the dependent source-wire
  GPU gate passed (2/2, 11.37 s, `rigid-translation-gpu-final.log`). Actual
  purple-handle GUI tests passed both distinct and repeated native Parts,
  complete ordinary-scene equivalence (1e-8 mm), exact reference identities,
  analytic frames and Undo/Redo (`purple-mixed-independent.log`,
  `purple-mixed-repeated.log`). These are small correctness fixtures, not a
  representative mixed-Assembly speedup claim. Known unused-vertex ownership
  is currently proven only for the last appended occurrence.
  First movement remains above target: profiling the large whole-occurrence
  case measured 704 ms preparation and 1,775 ms retention copying, versus
  133 ms coordinate updates and 23 ms GPU writes (`purple-drag-phases.log`).
  The subsequent compact retention token removes that duplicate whole-scene
  CPU/GPU copy. Original double coordinates already held by the prepared
  translation restore the absolute previous offset; serial/publication guards
  reject stale tokens. A forced helper rescale preserves zoom-dependent datum
  presentation. The final large serial run measured 1,081.45 ms first movement,
  391.608/390.648 ms later movements, 981.567 ms release and 3,268.83 ms total
  (`purple-drag-retention-final.log`). Retention itself took 0.001 ms. Complete
  ordinary-scene/reference-frame oracles passed at 1e-8 mm with exact identities
  and zero Body calculations. Undo/Redo/Undo took 1,118.99/1,123.89/1,141.83 ms:
  coordinate restoration is slower than the earlier full-buffer swap. Continued
  movement, preparation and general mixed/repeated-occurrence performance remain
  unfinished. No format, placement equation or localized UI text changed.
  Five additional actual GUI history guards passed on the independent mixed
  fixture: Cancel, no-motion release, metadata, visibility and camera changes
  (`purple-mixed-guard-{cancel,no-motion,metadata,visibility,camera}.log`). The
  two new independent/repeated GUI CTest registrations now pass together with
  source-wire and translation GPU contracts (4/4, 17.79 s,
  `rigid-translation-retention-contracts.log`). The extended GPU oracle checks
  camera rescaling, a second gesture from a nonzero offset and invalidation by
  replacement geometry. All five GUI guards passed again on the final token
  build (`purple-retention-guard-{cancel,no-motion,metadata,visibility,camera}.log`).
  Changed closed-source geometry invalidated retained history and displayed
  independently verified current geometry (`purple-retention-source-change-local.log`).
  The preceding `purple-retention-source-change.log` used the top-level fixture
  with more occurrences than the two-occurrence oracle expects and failed that
  fixture-count assertion; it is not acceptance evidence. The corrected run
  uses `component-reference.asmz`. Both restore the private source bytes/mtime.
  See `build/drawing-sheet-20261204/assembly-purple-drag-baseline`.
- Adding placement references during Assembly insertion also needs optimization.
  The user additionally asked whether the inserted Part is initially visible
  beside the Assembly. The previous insertion started at the owning Assembly
  origin and could be occluded. A candidate now stages a new component to the
  left of the current projected model bounds, converts the displacement through
  the exact owning occurrence frame and keeps its local orientation. The first
  component in an empty owner and Skeleton insertion retain the existing origin
  behavior. Transient framing preserves the base navigation frame; Cancel must
  restore the actual camera rays unless the user navigated in the meantime.
  Placement solving and the protected shared solver remain unchanged.
  The candidate retains the immutable prepared label input after a moved preview
  instead of rebuilding that input's complete material just to enumerate labels.
  Twelve actual GUI combinations passed: empty/populated owners, root/rotated
  nested owners, orthographic/perspective/Fly navigation, Cancel and subsequent
  user navigation (`component-staging-matrix-accepted.log`). Normal perspective
  framing aims at the separation gap so depth cannot make the inserted material
  overlap the existing model; Fly preserves its existing free camera and Origin
  insertion instead of staging. Root OK, one Undo/Redo transaction and native
  reopen passed. Changed unsaved source geometry invalidated the retained input,
  displayed the current native result on Cancel, and did not write the source
  (`component-staging-source-change.log`). Full material and reference identities
  use the existing 1e-8 mm/exact-ID oracle. Camera slots are exact; rays after a
  changed clipping volume use a one-pixel display tolerance, independently of
  native geometry tolerance. The separate unchanged-volume camera test verifies
  restored rays at 1e-8. The dependent gates now pass: six initial gates plus
  corrected rigid-translation GPU and full component Properties GUI (2/2,
  31.72 s, `component-staging-corrected-gates.log`). The source-invalidation
  Properties oracle now expects one refreshed-material publication, with the
  initial unchanged preview reusing it; bounds, zero calculations and Cancel
  still verify current source geometry. Eighty GPU image/native-packet/picking
  comparisons cover independent, composite-owner and unreferenced stationary
  display material, plus deliberate collision rejection.
  The first large staged run passed full geometry/history but moving target
  picks still took 6.77-7.07 s (`component-staging-large.log`). Unlike the older
  origin-coincident benchmark, these picks actually move the staged Part.
  A more precise rigid guard follows the renderer's composite face-owner prefix
  and complete topology owner. The next large run passed full oracles but fell
  back for unnamed outline wires sharing the stationary empty-owner domain
  (`component-staging-large-rigid-domains.log`, then
  `component-staging-topology-diagnostic.log`). The final candidate proves
  actual segment separation in crossing domains, using the ordinary renderer's
  exact rounding/order and testing both initial and proposed absolute positions.
  Initial or new coincidences reject reuse without mutation. GPU tests cover
  moving wires against stationary faces and the reverse, plus entering/leaving
  coincidences. Four renderer/drag gates passed in 22.82 s
  (`component-topology-segment-gates.log`).
  `component-staging-large-accepted.log` passed full material/reference/Cancel
  oracles: moving targets 540.974/248.594/238.305 ms, Cancel 488.235 ms, zero Body
  calculations, no complete GPU uploads on the picks. Opening remains 12,368.8 ms.
  `component-staging-large-segment-proof.log` failed the original bitwise
  reference-coordinate assertion: small independent reproduction isolated
  double roundoff. The final oracle independently checks all reference vertices,
  samples, spline poles, points and axis origins at the existing 1e-8 mm tolerance,
  then compares every serialized identity, support and metadata field exactly.
  No application arithmetic changed. Maximum observed difference was 3.9968e-14 mm
  in the large accepted run. `component-staging-rigid-history.log` passed actual
  OK, one Undo/Redo transaction and native reopen after incremental previews.
  The next opening profile measured 12,699.7 ms, including 1,840.088 ms rebuilding
  unchanged nested exact references. Ordinary publication now explicitly passes
  its previous immutable snapshot to the existing nested-input equality proof;
  root references are invalidated immediately and prepared afresh. Reuse requires
  the same runtime/document identity and every source snapshot/internal frame.
  `component-nested-reference-large.log` passed full oracles: opening 11,516.1 ms,
  nested reuse 0.171 ms, moving picks 556.402/290.945/261.561 ms and Cancel 627.048 ms.
  No Body calculations or complete GPU uploads on picks; maximum reference
  coordinate error remained 3.9968e-14 mm. Annotation separation remains COW.
  The nested-publication/annotation, full component Properties and five-language
  gates passed 3/3 in 40.39 s (`component-nested-reference-gates.log`). Actual OK,
  one Undo/Redo transaction/native reopen and changed-unsaved-source Cancel passed
  (`component-nested-reference-{history,source-change}.log`).
  A disconnected-prefix silhouette candidate passed full large-scene oracles:
  `component-prefix-adjacency-large.log` opened insertion in 9,890.08 ms, with
  adjacency 1,269.172 ms, moving picks 565.748/228.513/254.081 ms and Cancel
  425.338 ms. All 242 original GPU/framebuffer hashes match; six dependent
  renderer/drag gates passed in 23.15 s. It retains all paired sides and
  reevaluates topology exclusions, coordinates and normals from current data.
  The subsequent prefix-removal/repeated-face extension also passed the full
  242-record comparison and exact GPU/image gates. Repeated faces qualify only
  with disjoint rounded vertex classes across the prefix boundary; shared
  vertices reject reuse. Actual Point Feature Properties passed at 7,646.74 ms
  cold in the constructed fixture, but already used the existing complete
  previous-connectivity cache, so no removed-prefix speedup is claimed.
  The user explicitly reaffirmed incremental cache updates rather than complete
  rebuilding. Current candidate in `picking.cpp` retains a validated spatial
  base tree and builds a bounded supplemental tree. Native plus six dependent
  GPU/drag/Properties/catalogue gates passed. Large insertion passed all oracles
  but measured 10.237 s, so no complete-operation gain is claimed from that run.
  Retaining the already established nested annotation/material prefix counts
  avoids another full nested-packet copy: native edit/Undo/Redo/reader checks
  passed, large insertion 9.505 s, moving picks .588/.247/.288 s, Cancel .573 s.
  Logs: `incremental-picking-dependent-gates.log`, `nested-annotation-reuse-native.log`,
  `component-nested-annotation-reuse-large.log`. No public API or native format change.
  Latest user steering: first locate a face approximately, then perform exact
  picking only there. Preserve the existing outline highlight and references
  to rounded/complex faces. Coarse face-group index work and paired measurement
  are in progress; not yet accepted. A native reference benchmark entry point
  is `ZIMA_VERIFY_ASSEMBLY_PICKING=1` on the existing navigation fixture.
  Candidate not installed; main scene preparation still exceeds the target.
  No commit/push/release yet.
  Baseline reference picks took 11-18 s on the large fixture. Retaining an
  unchanged material scene alone still left 6-14 s. The Assembly module now
  selects exact requested supports through its existing immutable nested-source
  selector, then uses ordinary occurrence/analytic-surface transformations.
  Measurement, solve/state/drag preparation and individual plane/axis/point
  queries share this operation-local preparation; Assembly cuts retain the
  complete source path. No constraint equation or protected placement change.
  Seven native Assembly/component/construction regression suites passed (3.61 s).
  The new exact-plane test checks nested transforms, Flip, projected drag, DOF,
  changed targets and no unnecessary nested-scene materialization. Final large
  GUI reference picks measured 116-157 ms, no base publication/GPU upload;
  opening insertion still takes 15.74 s and Cancel 11.07 s. Complete material,
  exact-reference/midpoint, zero-calculation and Cancel oracles passed in
  `component-insertion-reference-final.log` (Windows, 1,228,282 triangles).
  Follow-up Cancel retention restores the complete immutable native scene and
  GPU buffers only after normal source refresh validates its owner identity,
  generation and revision. It rebinds the original exact-reference preparation
  to the restored publication. Exact material, reference identities, camera and
  history passed on the same large fixture: picks 111–158 ms, opening 13.95 s,
  Cancel 3.92 s, one restored publication and zero GPU uploads
  (`component-insertion-final.log`). Profiling identified another 1.23 s in
  synchronous destruction of the displaced immutable exact-reference packet.
  Retiring that large packet through the existing background-cleanup pattern
  reduced the final measured Cancel to 406.84 ms, with one publication and
  zero GPU uploads (`component-insertion-retirement-final.log`). The complete
  material/reference/camera/history oracles passed; picks took 99–169 ms.
  Opening still takes 14.44 s and remains unfinished. The smaller source-invalidation GUI variant passed:
  an explicitly changed unsaved Part invalidates retained material/references,
  Cancel displays its current exact geometry without recalculation, keeps the
  camera/history and leaves the source file unchanged
  (`component-insertion-source-change-final.log`, Cancel 45.99 ms). Actual
  component View/reference lifecycle tests passed again after background
  retirement (20.99 s, `component-reference-retirement-final.log`). Native insertion preflight uses the existing pure document
  validation instead of discarding a complete scene; four dependent native
  tests passed, with no established opening speedup from that change alone.
  Actual component View selection and the complete translation catalog contract
  passed 2/2 in 40.37 s (`component-reference-and-translations-final.log`).
- The user separately requested the complete command lifecycle for surface,
  sheet and mechanical features in an active Part of a large Assembly. The
  current inventory covers 7 surface, 13 sheet and 8 mechanical commands, but
  opening/preview/Cancel is not proof of creation, OK and later editing. Record
  actual coverage and unsupported contexts before claiming this matrix complete.
- Future trail/player discussion: record and replay CAD procedures, global and
  per-command playback speed, pauses, camera/dialog timing and CAD-only video
  export. Optional separate music for presentations; no bundled music in training
  materials. This discussion does not replace the active repair list or mean
  a recorder has been implemented. Existing FEM video export is a reuse candidate.
- The user approved a separate Manufacturer libraries File Manager source and
  explained its commercial purpose: manufacturers will pay for preparation of
  their product ranges as native ZIMA-CAD parts. Logos and website destinations
  are the catalog foundation; authored native models are the paid deliverable.
  This does not yet authorize contacting manufacturers or publishing an offer.
  As of 2026-12-14, the public starter at `config/lib/05-MANUFACTURERS`
  contains only 19 categories. The earlier two-level import below is now local.
  CAM has moved to `config/lib/04-CAM`.
  The user also approved
  a first-stage import of two directory levels from `06-LIB`, with English
  physical paths and all five localized browsing labels. The new
  `config/lib/04-MANUFACTURERS` catalog contains 21 first-level entries and 72
  second-level entries (470 labels including the root). Product content and
  deeper folders are intentionally deferred by the user. Original directories
  are untouched. The reviewed provenance mapping and deterministic metadata
  generator are `tools/data/manufacturer-library.json` and
  `tools/build-manufacturer-library.py`. Source defaults and catalogs are
  updated; existing settings acquire the new source through the shared
  factory-source registry. Metadata check and exact two-level source coverage
  passed. Actual File Manager source clicking and all 94 directories passed
  in five languages, including proper names, English physical paths and
  Light/Dark/Light (`manufacturer-library-ui.log`). Native portable settings,
  existing-source preservation, GUI portable-source navigation and translation
  contracts passed 3/3 in 22.91 s (`manufacturer-library-contracts.log`). The
  readable Czech GUI capture is `manufacturer-library-cs.png`. Evidence is in
  `build/drawing-sheet-20261204`. Verification was on Windows; Linux was not run.
  The subsequent requested asset import adds all 17 available original logos
  and 33 website destinations from those same source directories. PNG bytes
  and original source hashes are unchanged; exact URL destinations are recorded
  in the manifest, including catalog paths, query strings and configuration
  fragments. ALUPA and INEREZ use SVG presentation frames embedding their
  original transparent PNGs on contrasting backgrounds. Other logos retain
  their original presentation, with logo-only wordmarks and labeled category
  icons. At the user's subsequent request, the 33 entries now open their
  websites directly through immediate redirects, matching the original 06-LIB
  behavior; there is no intermediate page or Open website button. All 165
  localized redirects passed offline browser navigation without a click,
  preserving exact query strings and configuration fragments
  (`manufacturer-direct-links.log`). Earlier logo-page checks are retained in
  `manufacturer-assets-browser.log` but those pages have been superseded.
  HTTP requests were intercepted: remote website availability was not tested. Provenance evidence
  is `manufacturer-assets-provenance.json`; generated-data checks passed.
  User-added YASKAWA `GP4_3D` directories appeared during this work and remain
  untouched. The existing GUI catalog check now verifies the imported manifest
  rather than rejecting new user content below it. Native branding verification
  passed (`manufacturer-library-assets-ui.log`). Native screenshots exposed a
  Qt SVG percentage-size discrepancy in the ALUPA background; presentation
  frames now use explicit pixel extents matching their view boxes. The final
  native catalog/theme run passed with external requests disabled
  (`manufacturer-direct-links-native.log`); visual inspection confirmed the
  complete ALUPA background in `manufacturer-assets-native-dark.png`.
  The user's live FERONA screenshot then exposed a gap in the earlier offline
  checks: Qt rejected local HTML meta-refresh navigation with
  `ERR_NETWORK_ACCESS_DENIED` (-138). The native loopback HTTP fixture reproduced
  that failure. File Manager now starts local-to-HTTP(S) main-frame redirects
  and clicked links as native top-level loads, leaving local remote-subresource
  access disabled. Actual native redirects, clicked links, full query/fragment
  identity, five languages and returning to directory browsing pass; the full
  File Manager UI regression also passes (2/2, 89.77 s,
  `manufacturer-web-regression.log`). A real native load of FERONA passed with
  title `FERONA a.s.` and rendered content (`manufacturer-web-ferona-live.log`,
  `ferona-native-web.png`). No new product UI strings or native format changes.
  Windows main application build and the complete File Manager workspace
  integration contract passed (11.94 s, `manufacturer-web-main-workspace.log`).
  The verified executable is installed at the unchanged development BAT target
  `build/cpp-windows-release/zima-cad-cpp.exe`, with a recoverable prior binary
  and hash receipt in `manufacturer-web-installation.json`. The running user
  application was not terminated by this task; the fix takes effect on its next
  launch. Linux runtime verification remains outstanding.
- Original, byte-identical illustrations from the user's
  `04-MECHANICAL_TABLES/14-TECHNOLOGIE/{11-Prostor pro uziti klicu na 6HR,12-Zahloubeni - operne plochy - diry pro srouby}/0000-index/01.png`
  now appear in the factory Technology Wrenches and Holes pages. The shared
  `remaining-tables.json` source owns all five translated captions. The ten
  localized pages passed offline browser loading, layout, light/dark selection
  and print-header checks; the existing 27 Python table tests passed. Original
  sources are unchanged. Evidence: `build/drawing-sheet-20261204/{wrenches-original-render,holes-original-render,tables-original-images-check}.log`.
  Source SHA256: Wrenches `9fce066bf43c943e7e0df252fbefec382778de819de133b28106f2468c3d83f4`,
  Holes `3ccf5a49330fc612d2b03a592acbf72476856403762d5c38955462574818ce2c`.
- File Manager guide navigation now uses the localized product name in all five
  languages, including Czech `Správce souborů` and Russian `Диспетчер файлов`.
  Shared guide navigation, generated website/runtime copies and manifests were
  rebuilt. Website checks passed 932 HTML pages / 26,957 references and a clean
  deterministic rebuild; File Manager UI and translation contracts passed 2/2
  in 49.02 s. This is a local change, not a website deployment.
- Private `GERGREG.prtz` and `SRAZEN.prtz` snapshots under
  `build/drawing-sheet-20261204/edge-runout-user-20261205` preserve the user's
  reported Fillet terminal slivers (both ends) and Chamfer failure for the same
  selected open route. Explicit ZIMA Chamfer reproduces `requires a straight
  edge`. The complete eight-member chain succeeds; removing three members
  exposed the closed-loop restriction. An open support-strip implementation
  now completes explicit ZIMA A=1 on the private SRAZEN copy (2.75 s initial
  probe). It shares the existing planar-rail terminal builder and introduces no
  format/placement change or OCCT fallback. Full native Chamfer regression
  passed, including the new five-member oblique rounded-prism fixture and the
  closed 17-member support fixture. The draft atlas now handles open strips;
  SRAZEN A=1 preview/native maximum deviation is 1.82e-8 mm before and after
  native save/reopen, with no draft Body calculation. Five A=1 equal/asymmetric/
  angle and FLIP variants pass the same native/persistence checks. End trimming
  now applies only the planar terminal tool's symmetric difference, preserving
  the internal curved-support join (independent angle/FLIP contact oracle).
  The full native Chamfer regression passed after that shared trimming change:
  `open-chamfer-terminal-delta-regression.log`. GUI three-size edits, draft
  without calculation, OK, Undo/Redo, native reopening, unchanged OK and Cancel
  passed; single-click Tree selection and double-click inspection retained the
  document revision. Both ends' Cut/NoCut and explicit choices passed the native
  material-boundary checks in `srazen-chamfer-delta-end-modes.log`.
  The formerly failing A=2/B=3 FLIP case is now corrected: contact at the exact
  inner rim caused SplitShape to omit the common planar support band. Open
  routes sharing one plane now construct that band from the exact selected
  chain, contact chain and end connectors. The private user file passes valid
  native topology, saved side choices and preview/reopen deviation 2.25e-8 mm.
  The updated open fixture passes ten mode/FLIP/reversed-order variants plus
  two hollow-profile cases at the exact three-millimetre inner rim, with
  independent planar and cylindrical equations (`open-chamfer-inner-rim-oracle.log`).
  All five smaller private variants also pass after this final band change.
  Final GUI verification of the inner-rim variant passed in
  `srazen-chamfer-inner-rim-gui-edits.out.log`; the translations contract passed
  in 22.75 s (`chamfer-localization-review.log`). Closed-strip behavior was not changed by the final common-plane
  construction. No new UI strings were introduced: new cap diagnostics remain
  inside the existing localized transition failure boundary.
  Fillet support-join slivers are now corrected for routes sharing an oriented
  planar support. The perpendicular section at a plane/cylinder join extended
  the cylindrical support beyond its authored trim, leaving small material
  flaps at both joins. The cutter now joins exact authored support bands across
  these internal seams and retains normal sections at genuinely open terminals.
  Its swept contact pcurves use the existing precise surface-metric refinement;
  strict exact BRep validation passes without increasing tolerances. Other
  support combinations retain their established construction. The private
  GERGREG result has 24 smooth support seams (maximum 1.21e-6 degrees), no tiny
  flap faces, zero material outside the input and preview/native deviation
  2.05e-14 mm. Closed and open private routes pass R0.6/R1/R1.4 with native
  save/reopen. Actual Windows GUI checks pass three radius edits, OK, Undo/Redo,
  save/reopen, unchanged OK without calculation/transaction, Cancel and ordinary
  selection/inspection. The full Fillet regression passes, including curved,
  cylindrical, toroidal, concave and terminal cases; twelve independent closed
  oblique-route variants check strict topology, smooth seams, native ancestry,
  volume, area and reversed selection. Evidence is in
  `build/drawing-sheet-20261204/{fillet-planar-join-regression,fillet-closed-final-native,fillet-closed-gui,fillet-open-gui}.log`.
  Native command and localization gates pass; the wire gate passes after fixing
  its synthetic cylinder fixture to supply the actual authored axis/radius
  instead of an empty SurfaceGeometry. No new UI strings, native format or
  shared placement changes. Linux runtime verification remains outstanding.
  The earlier rejected 40-free-edge candidate remains only as the diagnostic
  snapshot `fillet-closed-support-bands-rejected.hpp`; do not promote it.
  The user
  emphasized partial-chain weld preparation on rectangular hollow sections as
  the important acceptance case.
- The user accepts approximately two seconds for Wrap when further improvement
  is not reasonable. Ordinary command/reference/activation target remains one
  second, with multi-second delays taking priority. Latest actual root target
  run `1796453208196815800` passed exact reference and unchanged-Cancel checks:
  Wrap selection preparation 2240 ms versus 215858 ms, confirmation 2066 ms,
  numeric preview 1924-2110 ms. Projection confirmation 1137 ms and numeric
  preview 1079-1127 ms. Numeric edits now generate exactly one preview. All
  measured actions published no material scene/GPU/index rebuild or OCCT work.
  Complete scene oracle and other contexts remain pending.
- Opening/Drill Point, Wrapping and Projection dependent gates passed 4/4 in
  94.86 s. Opening icons still need actual light/dark visual verification.
- Raw text library-name staging was rejected by the native history-boundary
  signature check; do not install `library-english-names`. No factory originals
  were modified. Native `tree.rename` now delegates to the existing metadata
  rename transaction and builds. The outdated Assembly fixture now seeds an
  existing authored cut instead of creating prohibited new Assembly material;
  the full metadata command test passed in 2.51 s.
  The normalization utility now uses native rename/save/reopen plus independent
  renamed/unrenamed regeneration comparison. All 1,089 changed factory Parts
  passed; original cached geometry is preserved byte-for-JSON-value. In 394
  Parts current regeneration already differs from the original reference list;
  the renamed and unrenamed current results agree. Do not silently regenerate
  those original cached packets during name installation. The last 12 models
  with Section-owned Sketch names passed after metadata lookup was extended to
  those real Sketches. Part/Assembly rename, unchanged rename, Undo/Redo and
  save/reopen passed in `section-name-metadata-contract.log`. Final source/staged
  hashes and absence of untranslated default names passed for all changed Parts.
  All 1,089 verified models are installed (7,609 native Tree renames), with a
  verified ZIP of the original bytes and `factory-english-tree-installation.json`
  in the evidence directory. Generators use English names/the shared English
  Native settings; their in-library templates are included in this correction.
  The five-language native Tree GUI check passed nine authored rows per language
  in fresh localized windows; the Russian screenshot was visually inspected.
  Evidence: `factory-tree-five-languages.stdout.log` and `factory-tree-*.png`.
  Native evidence: `library-native-english-all.json`, `library-native-sections.log`
  in `build/drawing-sheet-20261204`; staging is `build/names-native`.
- Opening dialog bore/thread termination and Direction choices now reuse the
  palette-aware feature extent/arrow icons. Drill Point no longer creates the
  irrelevant Default Origin/Origin buttons (its input is selected bottom faces).
  The existing creation/editing Origin-policy assertion was updated to match
  this explicit user request. The actual Drill opening/repeated unchanged OK,
  Cancel, reference removal/replacement, changed OK, Undo/Redo and native saved
  volume gate passed. Feature/Opening choice icons and real popups passed all
  five languages in Light/Dark; Czech Light and Russian Dark captures were
  visually inspected. See `feature-opening-icons.log` and the corresponding
  evidence directory. Dependent Feature/Drill GUI gates passed 2/2 in 33.63 s
  (`feature-opening-dependent-gui.log`).
- Factory library Part Tree names must default to English, including engineering
  table models and their authoring generators. The rule is now in AGENTS.md.
  The initial audit found 1,092 library Parts (1,086 in engineering tables), with
  localized default feature names still present. Preserve IDs, geometry,
  Relations and ordinary UI localization. Native staged correction and verification
  and factory installation and the five-language GUI check are complete.
- The user approved an unchecked-by-default STEP/IGES import option named
  "Vložit komponenty přímo do sestavy" (Insert components directly into assembly).
  Insert the imported root's immediate components into the active owning
  Assembly, omitting only the extra wrapper subassembly and retaining the
  import's internal Part/subassembly hierarchy. Preserve placement, identities,
  Undo/Redo and the existing import behavior when disabled. Implementation and
  five-language localization are complete. Native default/direct STEP, nested
  hierarchy, transforms, IGES, one-transaction Undo/Redo and native reopening
  passed (`direct-import-native-final.log`). The actual Windows dialog passed
  Part/Assembly visibility, default off, accept/cancel and five-language labels
  (`direct-import-dialog-windows.log`); Czech/German/Russian captures were viewed.
  Actual main-window File/Import routing now passes STEP and IGES with the
  option off/on, cancelled options, exact placed material, preserved inner
  hierarchy, one-step Undo/Redo and native reopen (6.35 s,
  `direct-import-main-window.log`). The new fixture uses the real file chooser,
  checkbox and OK/Cancel buttons. All five catalogs parse and contain both
  translated direct-import labels. The complete translation contract also passed
  in `component-reference-and-translations-final.log`.
- General-placement Bend width must behave like Extrusion: independently
  dimensioned Side 1 and Side 2 measured from the placement reference, with an
  optional symmetric relationship. Hide those controls for sheet-edge attachment,
  where the edge defines the width. Verify a tube -> Bend -> ordinary tube chain:
  Unbend must move the authored downstream material with its attachment, preserve
  exact geometry/identity and use the real Bend allowance. This is not permission
  to merge independent branches or to change the protected placement solver.
- Subassemblies should expose their own Sections and Mechanisms groups. The user
  accepted lazy population when those groups are expanded, with editing owned by
  the activated subassembly. Preserve exact occurrence identity, existing
  visibility semantics and inexpensive activation. The implementation and current
  verification are recorded in the newest Section status at the top of this file.
- Feature Result, side Type and Termination choices and Swap sides now have icons
  using the existing shared icon path. Native SVG assets add no translated text;
  real controls/popups passed both themes and all five languages as above.
- POKUS Up To subtraction failed because an exact Boolean-created vertex was
  missing from retained original native geometry. The kernel now retains new
  owned vertices at their history boundary. Six native variants, repeated source
  edits and warm/cold/archive regeneration passed. The private user-file copy
  passed regeneration and cold save/reopen, then actual Properties edits, OK,
  Undo/Redo and native value reopen in 3.33 s. Original user files are untouched.
- Actual Assembly Projection/Wrap target entry exposed a real overwritten
  parameter-change callback and a stale inspection-eye pointer in the new test.
  Both are corrected; target timing and complete preview equivalence remain to
  be checked. The earlier targetless opening timings are not target-entry results.

The current working changes are not committed or released. The user authorized
commit, push and a new Windows GitHub release after all requested work is
complete and verified. Preserve the existing published release and the user's
local configuration/library-index edits. No native format change was needed.
The main acceptance data is the private copy of ZE0064-0000-0000.asmz. See the
[interaction audit](../performance/20261204-assembly-interaction-audit.md) for
exact runs, scopes, tolerances and failures; its partial results are not whole-app
acceptance. The benchmark runtime is isolated in
`build/cpp-windows-release/command-audit-runtime` using a CMake runtime-output
override. Restore the normal current local build/launcher layout before delivery.

- Flat Sheet Drawing attachment seams and middle-only Bend axes passed native,
  actual Show/Erase, persistence and all 17 mandatory Sheet branch gates.
- Activation/Tree expansion, exact active-Part ordinary picking, descendant
  Assembly reference filtering, Sketcher filter independence and persistent
  cross-Part Sketch references have targeted native/GUI verification. General
  cross-Part construction/placement references remain unfinished.
- Complete owned-Sketch entry now includes naturally settled camera animation:
  72 measured interactions in the active Part and 72 in standalone Part passed
  below one second. Ten dependent GUI gates passed. Private Sketch/context wires
  passed 720 exact framebuffer/picking cases, including first paint and forced
  GPU rebuilding. Geometry mathematics and ordinary navigation duration remain
  unchanged; Sketch alignment explicitly requests 250 ms.
- Eight Mechanical creation dialogs now retain valid material input instead of
  republishing the whole Assembly. Opening/Cancel are below one second; two Worm
  Wheel coordinate edits still took 1.01/1.10 s. Complete-scene dimension/wire
  oracles passed, including all five Gear variants. Actual cylinder support
  picking for Keyway/Groove/Spline passed all 21 actions below 733 ms, with exact
  native support identity, nonempty preview and unchanged material/documents on
  Cancel. Their independent complete-scene oracles passed 3/3/6 dimensions and
  16/20/144 preview edges. All seven dependent Mechanical GUI gates passed;
  the separate full-application Keyway gate passed in 15.69 s.
- Five additional Surface creation dialogs now retain valid input. Baseline
  openings of 9–12 s fell to 206–250 ms, with Cancel around 200 ms. The private
  native-surface fixture passed actual row clicks and View reference entry,
  cycling, confirmation and inspection: 66 interactions, maximum 413 ms, zero
  material publications/uploads/calculations and exact Cancel restoration.
  The strengthened native-area/eye-state run also passed: 66 interactions,
  maximum 418.361 ms, current exact area 16000 mm2. Its initial assertion failure
  was reading deliberately deferred physical properties; explicit fixture-only
  analysis corrected the test. All ten dependent Mechanical and Surface GUI
  gates passed in 446.70 s.
- Generic Sketch complete-readiness passed in all four contexts. First/repeated
  entry: root 634/723 ms, active Part 476/602 ms, active Assembly 512/647 ms,
  standalone 466/447 ms. The active Assembly and standalone workflows stay
  below one second throughout. Root Properties opening/reopening still has
  1063/1193 ms outliers; two five-gesture dimension-editor sequences are around
  1.05 s. Active-Part confirmation took 1077 ms. The audit keeps these distinct
  from the fully settled entry timings and records the finite rectangle scope.
- Parent 3D Curve tangent/type changes passed independent cubic-derivative and
  identity checks at 421–481 ms. Its first child editor still has a 1.13 s outlier.
- Cold existing Point Feature/Pattern Properties still rebuild the true rollback
  material and take 7–9 s. The audit describes this flattened-scene bottleneck;
  no chunk renderer or unsafe final-body rollback substitute has been implemented.
- Additional Modeling, Assembly projection/wrapping, Mechanical, Surface and
  Sheet command groups are now in the fixture. The remaining groups, supported
  paths, unchanged OK and applicable Sketch dimension/drag matrix still require
  coverage. Do not equate the old 29-action inventory with all application paths.
- Extra Modeling opening/Cancel passed six available commands below 544 ms;
  Straighten/Restore Shape need appropriate source fixtures. Targetless Assembly
  Projection/Wrap opening fell from 4.12/3.23 s to 931/805 ms at root and from
  1.79/1.39 s to 778/686 ms in the active Assembly. Twenty opening/coordinate/Cancel
  actions passed below one second with zero material publication/upload/index
  rebuild/calculation. Native full-input and full-reference frame oracles and
  actual target-picking paths are being verified separately. The user's ordinary
  ZC instance is open; preserve it and its files while using the isolated runtime.
- File Manager Up navigation and all five localization catalogs passed their
  targeted checks. Later performance changes add no UI text. Linux has not been
  verified. No cleanup of user CAD documents or private browser data is authorized
  by these tests.

## 2026-12-04 continuation checkpoint

- Windows 2026120401 is published, downloaded and verified. Immutable source:
  `cdbd8913cc7fd41cabb5b8e2bfb9ff9d56105574`; tag `ZIMA-CAD-2026120401`.
  The branch and tag were pushed. Final acceptance passed all 15 sheet gates,
  FEM/toolbar/Spline/gear gates, 46 additional native/GUI gates, 15 signed-runtime
  GUI cases and all 1,255 factory native document loads. Candidate/signed smoke,
  anonymous downloads, publisher signatures and current/previous updater checks
  passed. The normal root `zima-cad.bat` launches the same clean accepted binary
  as the signed package. Personal settings and library index were preserved.
  See [public acceptance](../verification/20261204-windows-0401-public.md) for
  exact identities, bounded storage recovery, measured limits and the Linux gap.
  The user will now report findings against this version. Record those for the
  next corrective release; do not move or rebuild the published tag.

- During release preflight, all 15 mandatory sheet gates passed (1610.99 s).
  Two stale verifier assumptions were corrected without changing product behavior: FEM
  progress must include the translated elapsed-seconds suffix, and spline Up To
  frames must ignore display triangle indexing. The compound target fixture
  now uses a mathematically equivalent analytic plane parameterization to test
  its ownership guard. FEM native/GUI passed (97.87 s), 51 other preflight
  checks passed, and the corrected complete spline native suite passed (55.78 s).
  Final committed packaging repeated the corrected gates successfully. See the
  [FEM](../verification/20261203-operation-elapsed-time.md) and
  [spline](../verification/20261204-spline-target-regression.md) records.

- The fresh release gate exposed a sheet endpoint alias lost after joining
  branches, with different full/compact boundary behavior. Publication and
  sheet boundary selection now share a same-edge/both-endpoint certification;
  changed or shortened edges cannot recover unrelated points. The complete
  native sheet exchange contract passed in 108.627 s, including eight alias
  guards and attachment identity/frame checks through cold calculation,
  native reopening and Undo/Redo. The final 15 sheet gates and broader release
  checks subsequently passed on the published source.
  See [verification](../verification/20261204-sheet-boundary-endpoint-aliases.md).

- Follow-up after this release: the user proposed retaining projected views on
  their originally selected side of the parent. Current dragging preserves the
  camera/direction but accepts negative distance along the projection axis.
  The agreed design discussion is to stop dragging at the parent-side boundary,
  enforce the same rule for numeric/command edits, and create the opposite view
  explicitly. Ordinary independent views and details retain free placement.
  This is a queued behavior change, not implemented or a gate for this release.

- Follow-up after this release: the user reports that the text of a diameter
  dimension (`Ø...`) cannot be placed in the middle of its dimension line in
  their old binary. Verify the current Drawing diameter placement/drag path,
  centered and offset labels, save/reopen, Undo/Redo and exports. The user
  explicitly deferred this check/fix so it does not delay the current release.

- RELEASE SCOPE OVERRIDE (latest user decision, December 4): publish the completed
  fixes now. Ordinary Sketch Fillets remain independent native arcs; changing a
  support's role does not automatically remove the arc or restore the supports.
  Creating a Fillet from mixed roles remains rejected. The user explicitly
  accepted this behavior instead of adding provenance for this release. Do not
  hold this release for provenance, extended Sheet Revolution, complete Hypoid,
  further performance research or the airplane model. The relevant release
  regressions, local Windows build, commit/push and GitHub Windows publication
  are complete. Deferred work remains separate. No new provenance format is
  authorized or needed by this release-scope decision.

- New user reports: delayed Assembly display after an unsaved Part Hole; missing
  context-menu activation for nested Parts/Assemblies; very slow Ctrl+Z after
  moving a component with its purple origin handle. The observed normal runtime
  was built on December 3 at 10:09. Nested activation now passes the actual View
  and Tree menu checks, including closed intermediate owners and repeated paths;
  see [verification](../development/20261204-nested-activation-menu.md).
  Assembly Undo's dependency reconciliation was rereading all closed native
  sources. Checked cache borrowing passed source-change/missing-source tests and
  paired native measurements: 96–115 seconds became 19–28 milliseconds for this
  phase. A subsequent guarded prepared-scene reuse now makes direct top-level
  purple-handle Undo/Redo ready in 206–255 ms. A paired full-GUI comparison fell
  from a median 8,253.57 to 235.046 ms (35.1 times faster). Exact geometry,
  reference definitions, no Body calculations and no reference-index rebuilding
  passed. Closed-source change, Cancel, no-motion, rename, visibility and camera
  guards also passed. This uses one retained scene/GPU upload and about 3 GB
  additional peak memory in the large fixture; it does not yet accelerate the
  initial 16–17-second drag or general/nested history operations.
  See [scope and timings](../performance/20261204-assembly-history-source-reuse.md).
  The large-Assembly Sketch lifecycle also passed actual View selection, Tree
  synchronization, double-click dimensions and tab return in the current
  candidate. Final Sketch confirmation remains about 5.7 seconds. The corrected
  Part Hole GUI fixture passed: an unsaved Hole appears in every visible
  occurrence of its source Part; Part Undo restores exact Assembly geometry,
  with no Assembly-triggered Body calculation. Ready time is still 13.9 seconds
  after the Hole and 13.35 seconds after its Undo; retained-tab first presentation
  is about 11 ms. Source refresh takes 3–3.8 s and GPU adjacency preparation about
  3.1 s. Logs: `build/assembly-part-update-corrected-part-hole.*.log`.
  Follow-up audit reproduced and fixed stale physical analysis after an unsaved
  descendant edit beneath a closed subassembly: its unchanged file stamp was
  incorrectly used to retain the old volume. New source Undo/Redo/analysis
  checks and the Save-properties suite pass; see
  [verification](../development/20261204-descendant-physical-analysis.md).
- Skeleton Point Up To and exact analytic planar targets passed their native
  and GUI checks; see [scope and gaps](../development/20261204-skeleton-point-end-targets.md).
  This does not complete the temporary ordinary-Part target policy.

- The release was built from committed source and accepted before local delivery
  and publication. The local GUI/CLI match the signed release, with prior binaries
  backed up. The unchanged root `zima-cad.bat` retains its normal development path.
- Native source retention now uses append-only deques, avoiding repeated copies
  of large loaded Part histories during queue growth. Six full-process runs
  measured median first-complete-frame time 35.8171 to 32.1138 seconds (10.34%).
  Native source handoff, exact geometry/reference identity, GUI refresh,
  navigation, tab switching and appearance checks passed. See
  [measured scope](../performance/20261204-native-source-retention.md).
  Subsequent viewer base64 and JSON map-insertion experiments were not retained;
  faster isolated helpers did not establish a useful full-operation benefit.
- Native Body vertices are supported as single Up To point targets, including
  exact authored ancestry and required history input retention. Windows native
  equations, GUI selection, persistence and Undo/Redo checks are recorded in
  [point-target verification](../development/20261204-native-point-end-targets.md).
  Do not substitute cached fallback coordinates for a missing exact vertex.
- Ordinary Sketch Fillet provenance is deferred by the latest release-scope
  decision above. The exact inverse-trim
  probe found nonunique original control coordinates and possible 502,144-fold
  amplification of a spline control edit. Do not restore an old Sketch snapshot
  or blindly invert trimming. See the [scope and protected-project backup](../development/20261203-sketch-fillet-provenance-scope.md).
  A concrete new persisted contract still requires the protected Toyota project
  to be explicitly included in the format-change agreement. No original project
  files have been converted or overwritten.
- The draft hypoid C++ arithmetic now has a native regression target. A pinion
  ratio unsigned-negation defect was fixed; pitch, envelope/derivative, join and
  independent paired-contact checks pass. This remains research arithmetic,
  with no product command or complete-solid acceptance. Bounded tensor-Hermite
  surface patches now reuse the worm's shared helper. Both members pass 109,440
  principal-fixture sample checks, 3,456 scaled fixture checks and 288 joined-pole
  checks; the existing worm and bevel suites pass after extraction. Exact blank
  trimming and complete-solid contact/interference acceptance remain pending. See
  [current results and gaps](../HYPOID_GEAR_RESEARCH.md).
- The reference repair guide is implemented and verified in the scope recorded
  [here](../development/20261203-reference-repair-and-skeleton-scope.md).
  On 2026-12-05 the user superseded the temporary ordinary-Part reference policy
  and authorized persistent cross-Part references, including Sketcher. The new
  implementation removes automatic detachment at GUI finish and CLI batch
  completion, and permits direct reference creation/replacement through the
  existing atomic dependency transaction. The old policy and its historical
  checks remain recorded [here](../development/20261204-temporary-sketch-references.md).
  Current builds, measurements and verification gaps are in the
  [interaction audit](../performance/20261204-assembly-interaction-audit.md).
  Do not treat the historical temporary-policy checks as current acceptance.
  Other embedded owners and general cross-Part placement still need coverage.
  Assembly-owned references to component Parts remain available, with one-way
  dependency checks. No native format or factory asset was changed here.
- Sheet Revolution's new end-profile/correction behavior remains pending under
  the agreed scope below. This was explicitly deferred from the accepted release.
  Further Assembly loading and command-lifecycle optimizations are not exhausted.
  Do not claim that every Assembly operation now meets the one-second target.

## 2026-12-02 additions agreed during the active work

This dated design checkpoint retains the original work sequence. Execution and
publication status is superseded by the December 4 acceptance above; uncompleted
design scope remains deferred as stated there.

- The user reported a missing rotation axis in a bevel gear. The shared gear
  datum producer now adds one exact local-Z axis owned by the gear parent,
  alongside its pitch circle. It uses both authored widths for presentation,
  preserves identity through parameter changes, and participates in the ordinary
  axis picker and placement solver without OCCT. A 90-case datum matrix and a
  bevel GUI axis-pick/persistence regression are added; execution is pending.
- Drawing handedness and the reported Bend attachment/failed-confirmation defects
  take priority. The larger agreed scope remains in progress; commit, push and a
  new Windows GitHub release are authorized after completion and verification.
- The user approved extending Sheet Revolution with an initial profile, its
  rotation-axis definition and derived end profiles. End-profile reference points
  retain the authored initial endpoints' identities transformed by the exact
  axis/angle. They cannot be independently deleted or moved. Signed endpoint
  corrections relative to these points extend or shorten the profile. Repeated
  source/axis/angle edits must preserve corrections and reference identity.
- One-side mode has one end profile; two-side mode has two independently editable
  end profiles. Symmetric mode shares the angular extent and the end corrections.
  Preserve the existing convention that the symmetric angle is applied on each
  side. Use controlled transitions for the corrected ends; do not claim exact
  development for a doubly curved transition. Cylinder/cone boundary corrections
  that preserve the supporting surface should preserve exact development.
- Automatic edge attachment uses one side. Derive the rotation direction from
  the join and axis; lock it when the attachment permits only one valid direction,
  retaining a choice when both are valid. Angle and end corrections stay editable.
  Free placement retains all three extent modes. These Sheet Revolution changes
  are agreed design/implementation scope, not completed or verified behavior.
- The user requested removing the three optional profile-origin/centroid axis
  checkboxes from Sheet Revolution. The rotation axis remains part of its
  definition. The UI-only removal preserves existing stored flags and ordinary
  Extrusion/Revolution controls; validation is pending.
- Sheet Revolution must also offer the same two-endpoint and exact midpoint
  attachment choices as Bend. The selected anchor follows source-edge edits;
  changing the anchor must preserve the attachment direction and material side.
  Reuse the existing shared reference identities and placement contract.

## 2026-12-01 previous handoff

- The post-release Drawing fixes are complete: shaft silhouette dimensioning,
  pitch-circle diameter/radius, cone angles, outline-axis-outline symmetric
  dimensions and removal of false dotted spline-runout silhouettes. The
  symmetric dimension stores its real two outlines and axis, shows the full
  value with one arrow and ends 3 mm beyond the axis. Blank placement after
  outline/axis retains an ordinary half dimension. Third-reference right-click
  cycling preserves the layout. Unchanged dimension Properties preserve exact
  numeric values and create no Undo transaction. All five languages, 13 targeted
  gates, 22 standalone/30 user GUI cases and 142 factory Drawing roundtrips
  passed. See [verification](../verification/20261201-shaft-drawing-dimensions.md)
  for timings, PDF evidence and preservation hashes. Two protected Toyota
  Drawings remain version 21 and are rejected by the existing version-22 reader;
  the user explicitly declined legacy conversion. Originals remain unchanged.
  The current local Windows executable is ready through root `zima-cad.bat`.
  Its embedded identity is base `3f279c3d8` plus modified source; it includes
  these fixes and is distinct from the immutable published 2026120101 archive.
  The requested delivery is commit/push and local binary, followed by a chat
  restart, not another portable release. Directory metadata presets/prototypes
  remain queued for the next task. The disk cleanup succeeded; a chat restart
  is not required for cleanup.
- Windows 2026120101 is committed/pushed at
  `12676ec80bf0a50060cd2074d3f440110d80ca7e`, tagged and
  [published](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120101)
  at `2026-12-01T09:12:33Z`. Candidate/signed smoke, 1,255 factory native loads,
  all 15 sheet gates, FEM/toolbar/Spline/gear gates, 20 additional gates,
  34 packaged GUI cases, anonymous downloads, signatures, archive/member checks
  and current 0101/previous 3006 updater checks passed. See
  [public acceptance](../verification/20261201-windows-0101-public.md).
  The signed ZIP is immutable. A disk-space failure during finalizer extraction
  was recovered by validating the unchanged signed bytes with the committed
  validator and full smoke, then reusing one extraction for GUI/public checks.
- After publishing 2026120101, the difficult-curve `HZRTJRJZW.prtz` case was
  reproduced on an isolated copy. ZIMA now sweeps constant circular/triangular
  sections along individual planar spline rims of right extrusions and trims
  their tangent extensions to planar caps. The original, personal configuration
  and library metadata are unchanged. Existing OCCT definitions retain their
  method; select ZIMA to use the new construction. No format/placement change.
  The local development build includes the fix; the published 0101 archive is
  immutable. See [verification](../verification/20261201-planar-spline-treatments.md)
  for the independent equations, both treatments together, endpoints, GUI,
  native reopening and regression results. This fix is committed and pushed as
  `3f279c3d83686d904bf8b265fbd89c490a33f706`; no new portable package was requested.
  Directory metadata presets/prototypes remain queued next.
- At the user's explicit request, both local test bending tools, `100` for
  0.3 mm steel and `dad` for 3 mm steel, were removed from the local catalogue.
  All five material groups remain. The before/after receipt and recoverable
  catalogue are in `build/release-0101/bending-tools-user-cleanup.json` and
  `bending-tools-before-user-cleanup.json`. This intentional local data change
  is separate from factory release source; do not restore the test tools when
  checking the earlier preservation hash.
- Gear follow-ups are committed in `17877f00c`: side/axial-Section pitch-cylinder
  lines through Show/Erase, practical numeric field steps and gear-only Axis
  reference role preparation aligning local Z to a selected cylinder. Windows
  geometry, compound, drawing dimension/annotation, translations and actual GUI
  gates passed. See [verification](../verification/20261201-gear-pitch-lines-and-placement.md).
  The shared placement solver/control is unchanged. These changes are included
  in the published 2026120101 release and the rebuilt local development EXE.
- The latest Groove report was reproduced: after whole local-Origin placement,
  a 20 mm offset displayed as the Body coordinate 27 mm after OK. Inspection
  lacked the referenced native history Origin; model placement was correct.
  The annotation-only scene fix passed the full Groove GUI gate, including
  translated/rotated Body, repeated mouse offset edits, Undo/Redo, regeneration
  and persistence (57.06 s). See [record](../verification/20261201-groove-local-origin-dimension.md)
  and `build/gear-view-20261201/groove-origin-*`. SHAFT was inspected on an isolated
  copy; do not overwrite the original. Personal settings/catalogue/index hashes
  were unchanged at that acceptance; the later requested trial-tool deletion is
  recorded above. The Groove correction ships in 2026120101.
- Post-release continuation: the requested model-View pitch circle is implemented
  in `a0c32fc83`, using the existing Axes switch, exact rational reference geometry
  and the gear's local XY plane. Creation/edit previews, Part display and Assembly
  snapshots share it; Drawing sources exclude the duplicate 3D presentation.
  Windows geometry/compound/GUI and translation gates passed. See the
  [verification record](../verification/20261201-gear-pitch-circle-view.md).
  The local development EXE was rebuilt and the user was told it is ready through
  the unchanged `zima-cad.bat`. The local EXE now identifies development version
  2026120101 with base commit `075b1698c` and modified source because it was
  compiled before commit. Portable GUI/CLI identify the exact clean release
  commit. Do not equate these build identities. Personal settings/index hashes
  remain preserved; the requested catalogue cleanup is recorded above.
- Editable bending presets are committed and pushed in `075b1698c`: 96 editable
  workshop estimates, three material groups, idempotent explicit import and all
  five UI languages. The user's catalogue remains separate. These presets ship
  in 2026120101; local trial-tool cleanup is recorded above. See
  [verification](../verification/20261201-bending-starter-presets.md).
- Helical product integration passed [Windows native/GUI acceptance](../verification/20261201-helical-native.md)
  for 2026120101 (four final gates, 252.53 s); signed/public acceptance is complete.
  The normal-system pair calculator, signed helix input, bounded screw surfaces,
  ordinary blank/cut/Pattern history and read-only angular dimensions are in the
  published release. No additional native persistence fields were introduced.
  [Research evidence](../verification/20261201-helical-solid-research.md) covers
  complete normal/wide wheels and fixed-center 14/15-tooth pairs. An extreme
  four-turn wheel still fails OCCT intersection and must remain unresolved;
  diagnostic retries did not establish a valid result. The failed-confirmation,
  persistence and Undo/Redo regression passes. Keep the generic Twist unchanged.
- The user requested reusable File Manager directory metadata presets (including
  a "CAD file" example based on the home-directory schema), selection in Directory
  Properties and optional prototypes in New Directory. This is queued after the
  immediate Fillet/Chamfer investigation; see [captured scope](../FILE_MANAGER.md). Do not copy personal
  directory values or files into factory presets without reviewing their content.
- Windows 2026113006 source is committed and pushed at
  `7cdd653278ce8247f77ccb6a0c16cfd23526f017`, with the matching immutable tag.
  The [public Windows release](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026113006)
  is published and verified: signature, anonymous download, both updater checks,
  all 1,255 factory native assets and 34 packaged GUI cases passed. All 15 sheet
  gates and 16 additional release gates passed. See the
  [public acceptance record](../verification/20261201-windows-3006-public.md).
  The release commit adds only packaging-source refresh after application commit
  `c4353bdb8429f1fc2422b778565e6ec40c58c726`. The local launcher has subsequently
  advanced to the development work recorded above. The release tag and archive
  must remain immutable.
- The bounded
  [stabilization round](../verification/20261130-stabilization-plan.md) is complete;
  see [results and coverage limits](../verification/20261130-stabilization-results.md).
  All 25 native/GUI gates, the corrected Sketch annotation matrix and the six-case
  SHAFT Pattern/Mirror View/Tree fixture passed. The local `zima-cad.bat` now
  launches the rebuilt development executable with Mirror symmetry axes.
  The published 2026113005 archive/tag are unchanged. A later
  customer request settled the next major priority as
  [gear modeling](../GEAR_MODELING_ROADMAP.md), after release and agreed follow-ups:
  spur, helical, internal, bevel, worm and hypoid. Mechanisms are deferred. Preserve the
  recorded profile correction, fixed center distance/mating gear and 14/15-tooth
  pinion requirements, plus the editable blank/tooth-space/Pattern history.
- Initial [spur-gear research](../SPUR_GEAR_RESEARCH.md) now includes primary
  sources and a standalone standard-C++20 experiment. Verified: fixed-center
  14/15-tooth pair algebra, five undercut branch intersections with sampled
  cutter-sweep checks, and bounded involute approximation. The user's final
  choice is **one accuracy policy**, not selectable quality variants. Subsequent
  headless evidence covers bounded generated-root/involute curves (634 accepted
  cases in a 756-input matrix), complete solids, both flank directions and the
  fixed-center 14/15 pinions against the same 40-tooth mate. Finite tests are not
  universal manufacturing or standards certification. Native ordinary
  blank/cut/Pattern calculation passed nine tooth-count/width combinations.
  Compound command, Parameters/Relations, actual GUI, Drawing pitch-circle axes,
  persistence/Undo, spatial placement and template/library checks now pass on
  Windows. See [native acceptance](../verification/20261130-spur-gear-native.md)
  for measured results and limits. Signed 2026113006 packaging and publication
  are complete, including resulting-outline previews and Drawing pitch circles.
- The user explicitly approved the spur/helical native-format scope in
  `call_33464d6dbbe344c6b8d6605e6e952d6f`, including the protected Toyota project
  on copies only. Do not request that approval again. All 11 current protected
  native files matched the manifest and recoverable ZIP by SHA-256. Originals
  are unchanged. Existing old-format load limitations must remain explicit.
  The earlier no-GUI restriction was explicitly revoked; GUI testing is allowed.
  See [implementation scope](../SPUR_GEAR_IMPLEMENTATION.md). Keep local XY,
  independent two-sided widths, first flank reference point on +X in XZ,
  ordinary placement correction and no extra axis. Only widths are directly
  editable in the View; other gear inputs belong to Parameters/Relations.
- External spur and helical gears and the editable bending presets are released.
  Internal gears remain a later separate command. The Fillet/Chamfer
  investigation on `HZRTJRJZW.prtz` is the immediate next task in the
  [roadmap](../GEAR_MODELING_ROADMAP.md); its root cause is not yet established.
- The follow-up
  [Mirror symmetry axes through Drawing Show/Erase](../DRAWING_MIRROR_SYMMETRY_AXES.md)
  is implemented for Parts and Assembly occurrences, with native and actual
  GUI verification. Exact source planes produce ordinary persisted Axis
  annotations only in eligible edge-on views; no document format changed.
- Preserve the user's settings, custom bending catalogue, library index and
  production originals. The pre-existing Sketch text test failure was an
  incorrect expectation that Save publishes the private Sketch draft. Only
  the test changed; parent OK/save/reopen and the full annotation drag/dimension
  matrix now pass. The original failure record remains historical evidence.

The remaining sections below are the historical 2026-11-16 checkpoint. Their
commit, worktree and release-status descriptions are historical evidence, not
the current repository state.

## Current state and resume protocol

- Development and verification resumed on 2026-11-14. The worktree remains a
  deliberate uncommitted checkpoint until the remaining manual catalog and
  release gates are complete.
- Do not describe the complete repair/release as finished yet. Automated gates
  listed below pass, but the exact historical edge-treatment catalog still
  requires the user's manual acceptance where the retained source files exist.
- Do not discard, reset, overwrite, or broadly refactor the existing changes.
- Before editing anything in a new chat:
  1. Read `AGENTS.md` completely.
  2. Read this file completely.
  3. Run `git status --short` and `git diff --stat`.
  4. Inspect the diffs separately by workstream and identify which changes form
     a coherent checkpoint and which may be regressions.
  5. Resume with the verification-first protocol below. Preserve working cases
     and make the smallest coherent correction.

## Repository state at the current checkpoint

- Repository: `C:\Users\vladi\Prace\ZIMA-Engineering\00-SOFTWARE\01-ZIMA\ZIMA-CAD`
- Branch: `codex/sketcher-mechanisms`
- HEAD and origin when verification resumed: `bb07d1bdb`
- Normal Windows development launcher: `zima-cad.bat`

The current tracked diff spans the agreed container placement, Sketcher,
Fillet/Chamfer, invalid-history, Line Bend preview, measurement snapshot and
File/Exit workstreams, together with their tests, five localization catalogs
and English verification documentation. Treat its size as a risk signal:
review it by behavior and stage only the coherent product, test, localization
and documentation files. Keep the user's `config/config.ini` changes and all
unrelated local artifacts out of the commit.

## Verification update after resuming

The following checks passed from the current Windows Release build on
2026-11-14. These are automated engineering gates, not a substitute for the
remaining user-directed edge-treatment visual acceptance:

- The complete CMake Release build completed successfully, including all 263
  required compile/link steps.
- The focused placement/history/model group passed 10/10. It covers surface and
  exact-curve placement, reference assignment/removal, command persistence,
  work planes, history deletion, a missing profile with dependent operations,
  and model calculation. One old curve-placement expectation was corrected to
  the approved current rule: Edge/Plane/Point defines local XY in both authored
  reference orders.
- The placement/history GUI group passed 10/10, and the isolated current
  container-frame dialog contract also passed. This includes a generally
  oblique plane, projected Body Origin, whole-Origin entry, frame preview,
  source-plane regeneration, missing-profile scene retention, placed Sketch,
  Sheet Profile, application lifecycle and all five localization catalogs.
- The complete Fillet/Chamfer focused suite passed 11/11. It includes the OCCT
  support and ZIMA planar calculations, ordinary and symmetric preview checks,
  commands/queries, invalid dependent repair and independent verification that
  every preview rail endpoint lies on its terminal section.
- After the current `RADIUS.prtz` Chamfer 01 and Fillet 15 reports, a further
  16/16 focused Windows run passed. It includes both kernel builders, direct
  batch and support cases, split-edge recovery, history recovery, automatic
  missing-reference pruning, all five localization catalogs and ordinary,
  symmetric and selection GUI contracts.
- All 40 Sketcher GUI contracts passed in one uninterrupted serial run
  (1,651.46 seconds). The previously timing-sensitive keypoint-contact case
  passed in that run. The additional mandatory Trim, native junction,
  rectilinear solver and profile-dimension matrix also passed.
- A further 21/21 dependent suite passed for measurements, history recovery,
  Sheet Profile, Sheet exchange, Line Bend, thin-feature wires and the Sketcher
  supporting matrix.
- `git diff --check` reports no whitespace errors.

The normal development launcher `zima-cad.bat` starts the current tested
binary. The File menu now ends with a localized Exit action using the existing
red cancel/cross icon and `Alt+F4`. It deliberately has no duplicate toolbar
button. Dirty Exit/Cancel preservation, clean Exit, icon presence and all five
translations pass in the application lifecycle and localization contracts.

### 2026-11-16 edge-treatment and Sketcher completion candidate

- Open Fillet/Chamfer routes now persist both physical end vertices and an
  independent `Cut` / `No cut` decision at each end. New or changed ends default
  to `No cut`; no generated treatment may tunnel through material to a remote
  face. Purple source-node labels expose the two localized choices by
  double-click. Closed routes have no endpoint selector.
- Automatic cutting uses the complete local planar/curved boundary and resolves
  the retained side independently at both ends. The focused matrix covers
  opposite trim directions, asymmetric pockets, Fillet-to-Fillet contact,
  equal/A x B/A + angle Chamfer parity and a complete circular A x B Chamfer.
- Shaft Thread double-click inspection includes the thread length as well as the
  diameter. Opening A x B Chamfer Properties retains the shaded display mode.
- Circle incidence no longer inserts a redundant duplicate contact. Repeated
  circle-point dragging supports both angular and radial movement when the
  remaining degrees of freedom permit it, and the ordinary Sketch Image command
  is enabled. The required native/external, dimension, drag, Trim, Undo/Redo and
  save/reopen matrix is part of the focused verification set.
- Part native format is now 53 / JSON 77. The separate repository conversion
  calculated, saved and reopened all 1,058 Part-based templates, FORM assets,
  symbols and native fixtures before the verified outputs replaced their source
  copies. Metadata fast reading and exact cross-platform fixture fingerprints
  use the same format. No compatibility loader or sidecar was added.
- The direct OCCT Shell attempt may throw on a valid three-Fillet input. The
  exception is contained so the existing inner-offset Shell fallback runs; the
  Shell identity and general contract regressions pass without changing
  tolerance, side or identity rules.

Before publication, repeat the final full Windows Release link, the focused
edge-treatment/Sketcher/native-format matrix, localization validation and the
committed-source package gates. Keep `config/config.ini` and unrelated untracked
user artifacts outside the commit. Native Linux execution remains a separate
host gate.

Relevant untracked material includes:

- `cpp/app/sketch_parallel_inference_ui_verification.inc` (intended regression
  source; include it in the coherent change)
- `doc/verification/ZIMA_EDGE_TREATMENT_REGRESSION_MATRIX.md`
- `doc/verification/ZIMA_EDGE_TREATMENT_VISUAL_CHECKLIST.md`
- `doc/verification/evidence/`
- `POKUS.prtz`
- `.local-backups/`
- several screenshots, temporary inspection files, and other user artifacts

Preserve all unrelated and untracked user files. The two verification documents
and this handoff are tracked project documentation; local evidence images and
user model files remain outside the commit unless explicitly selected.

## Active workstreams

### 1. ZIMA Fillet and Chamfer terminal and node geometry

This is the main risky and incomplete area.

- A ZIMA Fillet or Chamfer must never leave a protruding sweep, tooth, sliver,
  or untrimmed terminal.
- Extend or sweep only as far as required to determine the relevant
  intersections, then trim the result to the real terminal face or neighboring
  geometry.
- Handle non-right-angle corners, adjacent radii, multiple branches, and
  multiple independently selected edges.
- If a requested solution is geometrically invalid, reject it cleanly and do
  not create malformed geometry.
- Preserve all cases that already work. Do not trade an old working case for a
  new special case.
- Fillet and Chamfer should share the same terminal-decision principles where
  their profiles permit it.
- The final calculation and the azure preview must use the same terminal
  interpretation.

### 2. Azure preview correctness

- The preview must apply the same computation independently to every selected
  edge and to both terminals of every segment.
- A known failure made the first branch correct while another branch extended
  outside the expected circular boundary, as if the terminal calculation had
  only been applied once.
- Do not replace a valid detailed preview with a simplified path merely because
  the radius exceeds a neighboring radius.
- A calculable feature without an azure preview is a defect.
- The preview must not promise geometry that the final calculation cannot
  create, and the final calculation must not silently use a different solution.

Status on 2026-11-14: the current candidate fixes the reproduced
`READIUS2.prtz` Fillet 03 calculation failure. One optional terminal extension
was wholly outside the retained cylindrical Body half-space. An exact empty
intersection is now treated as an absent optional tail; an empty main route
cutter remains a hard error. The retained-side probe also reaches the actual
Fillet cross-section when a long route makes the Body diagonal much larger than
the treatment radius.

A synthetic stacked-cylinder regression recreates the same sequence of two
independent side Fillets followed by connected five-edge R10 and R9 routes. It
requires a valid final Body, complete face lineage for every selected edge and
zero material outside the cylindrical envelope. Clean regeneration now passes
for `RADIUS.prtz`, `READIUS2.prtz` and `RADIUS-03.prtz`.

The current `RADIUS.prtz` Fillet 15 exposed a distinct additive case. Its one
persisted source edge resolves after preceding treatments to a connected
five-member U route (line, arc, line, arc, line). Extending its optional
curved-terminal tails to remote Body caps created the reported tooth beyond the
real route ends. A non-straight additive route now clips its base sweep to the
local curved Body surface but does not add remote tails. A split straight route
retains the established single-edge-equivalent continuation. The regression
sweeps R4, R8, R9, R10, R11, R12, R14 and R18, requires the changed region not
to pass either route end in its terminal direction, and also requires zero
result volume outside the cylindrical Body envelope.

The later saved `RADIUS.prtz` copy used for the 2026-11-14 regression does not
contain Fillet 15, but it exposes the same terminal principle independently in
Fillet 12. Its one straight vertical route ends tangentially on an earlier
cylindrical Fillet surface and has no remote planar cap. Extending one complete
cross-section along that unbounded cylinder created the reported tooth from
Z40 to Z52 even though the selected source edge ends at Z48. A tangent
analytical surface without a real remote cap no longer authorizes an axial
extension. The actual-model regression now requires every vertex of the added
Fillet material to project within the selected edge endpoint interval; the
changed region is exactly bounded by Z40 and Z48.

A disposable full copy of the current user model regenerated Fillet 15 and
opened its rollback preview successfully. A second disposable copy with only
the downstream Fillet 15 removed regenerated current Chamfer 01 in isolation.
Both previews matched their published wires and Cancel was non-mutating. The
original user file remained read-only with SHA-256
`6BC43B1EBF4E6F4E601BF4DFB59ED71D069D354DBCF092538AC6EDB22F80D39D`.

The Properties rollback preview was additionally checked after clean
regeneration for RADIUS Fillets 04, 05, 09, 11, 12, 13 and 14, RADIUS Chamfer
01, READIUS2 Fillet 03 and RADIUS-03 Fillet 01. Every persisted route resolved,
the published transient wire exactly matched the analytical preview, Cancel
left the document revision unchanged, and the ten captured Windows screenshots
showed continuous route rails and terminal sections. This is an automated and
developer visual precheck, not the user-directed manual acceptance gate.

### 3. Snapping and stable identity for ZIMA edge treatments

- Result faces, edges, and endpoints of ZIMA Fillet and Chamfer must be
  selectable and usable as references.
- The OCCT variant already exposes normal topological selection, but ZIMA owns
  separate primitive/result geometry and must publish stable identities for it.
- Preserve dependent operations, regeneration, save/reopen, and Undo/Redo.
- The user observed a cut/reference attached to a ZIMA Fillet that later lost
  identity. Identity must be based on stable owned/result geometry, not a
  transient display fragment.
- Do not violate the repository's geometry-side identity contract.

Status on 2026-11-14: the explicit ZIMA path is covered and passes. The
calculated result publishes selectable owned faces, body edges and both stable
edge endpoints. `zima_cpp_sketch_reference_command_tests` now forces
`calculation_method=zima` and verifies a result-edge Reference, its two endpoint
References, a linked native edge outline, an analytic cylindrical face circle,
radius editing, Undo/Redo and cold native save/reopen. The ordinary viewer
candidate contract accepts persisted `fillet:edge:` and `chamfer:edge:` result
keys while continuing to reject anonymous operational edges.

`zima_cpp_model_calculation_tests` additionally creates a real subtractive Cut
whose placement is driven by a ZIMA Fillet result endpoint. Changing the
Fillet radius preserves the exact authored reference; resizing the source Body
moves the Cut with the regenerated endpoint; Undo/Redo and native save/reopen
retain a valid calculated chain. This uses the stable owned result identity,
not the transient preview fragment, and changes no side or signed-offset
contract.

### 4. Invalid dependency editing crash

Reproduction reported in `RADIUS.prtz`:

1. Use the last three Fillet features.
2. Increase the first Fillet radius until that feature is invalid and confirm.
3. Edit the next dependent Fillet.
4. The application crashed.

Required behavior:

- An invalid red feature and its invalid dependents remain safely editable.
- The user can change the radius, remove or replace references, delete the
  feature, or otherwise repair the history without a crash.
- Do not introduce a compulsory modal chain-repair workflow. The user rejected
  the need for a separate repair panel.
- Preserve the last valid frame after reference loss as required by
  `AGENTS.md`; retained display state does not make an invalid dependency valid.

The dedicated GUI regression now covers the complete repair path. It makes an
upstream ZIMA Fillet invalid, verifies that the last valid Body remains visible,
opens the failed dependent Fillet without another blocking prompt, changes its
radius, removes one reference and cancels without changing the document. It
then deletes the failed dependent, exercises deletion Undo/Redo, repairs the
upstream radius, exercises repair Undo/Redo, saves and reloads the fully
calculated chain. This passes in
`zima_cpp_invalid_dependent_fillet_ui_contract`. A history command that commits
the requested change while another definition remains invalid intentionally
returns the `calculation_errors` diagnostic; the regression verifies the
committed document state instead of misreading that diagnostic as a rejected
delete.

Fillet and Chamfer Properties now prune unresolved treatment references before
presenting or committing the definition. Only exact, descendant, counterpart
or uniquely reconnected edges survive; proximity guesses are deliberately not
used. An absent edge is omitted automatically and the remaining valid routes
are recalculated. Empty routes and stale explicit ends are removed with it, so
an obsolete edge does not block an otherwise valid treatment or require a
manual repair action. The all-missing case remains safely editable against the
cached rollback Body and Cancel preserves the authored definition.

History deletion applies the same repair before deciding whether a dependent
Fillet or Chamfer is unavailable. Deleting an earlier treatment is allowed.
Missing members, their empty routes and aligned endpoint metadata are removed;
if at least one exact route remains, the dependent treatment stays active and
is recalculated. Only a treatment with no usable route remains red and
repairable in history. The command-level regression covers a later Fillet with
one lost and one surviving route, calculation of the survivor, deletion
Undo/Redo and native save/reopen. The GUI deletion contract and the complete
focused edge-treatment suite pass from the same Windows Release build. The GUI
contract now also performs that mixed-route deletion through the real
confirmation window, verifies that the dependent treatment remains a healthy
Tree row, and repeats save/reopen and Undo/Redo on the automatically pruned
definition.

Additional 2026-11-14 verification did not reproduce model disappearance from
a missing profile alone. Both the dedicated `Extrusion` record and the current
general `Feature` extrusion were tested with their Sketch removed before a
dependent Fillet was appended. The valid preceding solid remained in the Body
scene after native reopen and explicit Regenerate; both failed definitions
remained red and repairable; restoring the Sketch, Undo and Redo recovered the
chain. This is now covered by `zima_cpp_history_deletion_tests` and
`zima_cpp_missing_profile_scene_ui_contract`. A user document which still
reproduces disappearance is needed to identify the differing dependency or UI
transition; do not infer that the reported broader defect is disproved.

### 5. Edge-treatment regression catalog

- Store examples with the naming convention `radius-01`, `radius-02`, and so
  on. The user explicitly corrected the earlier inconsistent spelling.
- Existing untracked verification material is listed in the repository-state
  section above. Inspect and reconcile it before adding another catalog.
- A Fillet or Chamfer change must not proceed unless known examples remain
  correct.
- Automated checks are necessary but not sufficient. After they pass, the user
  intends to inspect the examples manually in ZIMA-CAD.
- Do not claim a case is fixed without geometry, preview, and dependent-operation
  evidence.

### 6. Sketcher parallel inference from references

Status on 2026-11-14: implemented and verified from the current Windows
development build.

- Interactive line creation now infers Parallel from suitable oblique native
  and external line references, displays the support in the shared azure
  inference preview, and persists the Parallel constraint on confirmation.
- Exact horizontal or vertical external lines retain the established H/V
  inference instead of creating a redundant pair relation. Broken external
  references are excluded.
- The Image command is immediately below Insert Symbol in an ordinary Sketch.
- `zima_cpp_sketch_parallel_inference_ui_contract` covers native and external
  oblique supports, preview, confirmation, repeated GUI dragging, read-only
  external geometry, H/V precedence, broken references, toolbar order,
  Undo/Redo, and native save/reopen.
- The mandatory supporting matrix passed:
  `zima_cpp_sketch_external_direction_order_ui_contract`,
  `zima_cpp_sketch_trim_fragment_tests`,
  `zima_cpp_trim_native_junction_ui_contract`,
  `zima_cpp_sketch_dimension_entry_ui_contract`,
  `zima_cpp_sketch_mechanism_ui_contract`,
  `zima_cpp_rectilinear_solver_tests`, and
  `zima_cpp_parallel_profile_dimension_ui_contract`. These jointly cover both
  applicable selection orders, native/external references, three orientations,
  driving/reference and locked/unlocked dimensions, repeated value edits and
  drags, underconstrained/fully constrained states, Trim, mouse interaction,
  Undo/Redo, and save/reopen. Contact side is not applicable to a direction-only
  Parallel relation.
- The profile-dimension GUI fixture must be regenerated by its dependent
  rectilinear solver test before an isolated GUI run; a stale pre-format fixture
  correctly fails to open.
- No user-visible text was added or changed. The localization catalogs require
  no update for this work.

### 7. Container placement behavior

Status on 2026-11-14: the specifically approved one-plane behavior is
implemented and its focused regression set passes.

- With exactly one positional planar reference, the container/Sketch origin is
  the orthogonal projection of the owning Body Origin onto that plane. The
  arbitrary face click no longer supplies an unintended in-plane translation.
- The existing solver still supplies FRONT/TOP/work-plane orientation. A second
  orientation-only reference may resolve roll but cannot move the projected
  origin. Replacing the plane recomputes from the Body Origin without drift.
- The focused GUI contract uses generally oblique planes and verifies projected
  point coincidence, one aligned frame axis, orientation-only second reference,
  replacement, OK persistence, Undo/Redo, and native reopen.
- Ordered three-point placement now defines the local XY work plane consistently
  with the dialog: P1 is the origin, P1 to P2 is local +X, and P3 selects the
  positive local +Y half-plane; local +Z is their cross product. This recognizes
  the actual persisted form (P1 positional, P2/P3 orientation-only direction
  references), not only the older three-positional-point shortcut.
- Edge/plane/point station placement also opens its owned Sketch in the solved
  local XY plane containing the edge and plane. The historical explicit FRONT
  rule remains local XZ where no complete XY frame definition is present.
- `zima_cpp_work_plane_contract_tests`, the focused container-frame dialog
  contract, `zima_cpp_sketch_return_frame_ui_contract`, and
  `zima_cpp_work_plane_ui_contract` passed after this correction, including a
  generally oblique plane, source-plane regeneration and native reopen.
- Twelve placement regressions passed, including mesh/surface, curve, face,
  reference assignment/removal, whole-origin preview, work-plane, command, and
  UI contracts. The existing one-shot Origin disarm was already present in the
  released interaction path and `zima_cpp_whole_origin_ui_contract` also passed.
- Curved supports and Thread retain their existing behavior. No user-visible
  text changed, so no localization catalog update is required.
- The complete shared placement contract remains protected. Any broader change
  still requires explicit user approval.

### 8. View-only Fillet and Chamfer node labels

Status on 2026-11-14: implemented and verified in the current Windows
development build.

- Each connected continuous selected path is numbered independently. Every
  distinct source node is labelled in traversal order (`1.1`, `1.2`, `1.3`,
  and so on); the next disconnected path begins at `2.1`. A closed loop's
  shared start/closing node is labelled once as `1.1`. Display samples inside
  a curve do not receive labels. These are source-node identifiers, not labels
  for generated Fillet/Chamfer contacts or the ends of the resulting treatment.
- Generated terminal contacts remain available only to the verification path
  which checks preview trimming; they are deliberately not presented as
  numbered object nodes.
- Do not add a second node table to the Properties GUI. The user explicitly
  decided that labels should exist only in the view because the segment table
  and derived node table are independent structures.
- A future node-solution selector may be activated through these view labels.
- Preserve ordinary wire-only selection and inspection rules while adding any
  view annotations.
- The labels are transient presentation data. OK, Cancel and closing Properties
  clear them; they never enter the native document, calculation or Undo history.
  Unit coverage checks open, disconnected and closed paths, every unique source
  node and exact final treatment contacts separately. The ordinary and
  symmetric Fillet/Chamfer GUI contracts cover the same calculated node list.
  Earlier RADIUS/READIUS2 captures used endpoint-only labels and must be rerun
  against the current all-source-node contract.
- Only numeric identifiers were added. No translatable user-visible text or
  localization catalog changed.

### 9. Line Bend preview and attached Sheet Profile work plane

Status on 2026-11-14: the earlier Line Bend backlog was re-audited and its
focused native and GUI contracts pass from the current Windows development
build.

- A new Line Bend persists the identity of its one ordinary Sketch segment
  only when OK commits the feature. Its live Properties preview now derives
  that identity in a transient feature copy, so the complete bent-sheet azure
  wire appears immediately after the line is drawn and follows a replacement
  line without modifying the document or creating Undo history.
- The existing Line Bend contracts cover the inward Sketch-plane side, true
  bend-axis centre, selectable owned result, chainable new boundaries,
  Unbend/Bend Back, oblique-sheet seam cleanup, angle display, fixed side,
  native reopen, unchanged OK, Cancel and Undo/Redo.
- The generic ordered P1/P2/P3 and Edge/Plane/Point placement frames continue
  to define local XY. An edge-attached Sheet Profile is a command-specific
  cross-section and retains its established local XZ route plane; generic
  automatic work-plane resolution no longer overwrites it.
- `zima_cpp_sheet_exchange_tests`, `zima_cpp_thin_feature_wire_tests`,
  `zima_cpp_line_bend_ui_contract`, `zima_cpp_ui_contract_tests`,
  `zima_cpp_work_plane_contract_tests` and `zima_cpp_sheet_profile_tests`
  passed after the correction.
- No user-visible text or native format changed. Localization catalogs and
  factory native assets require no update for this correction.

### 10. Large STEP import and interactive rotation re-audit

The earlier large-assembly backlog was re-audited on 2026-11-14 against the
current Windows Release build and the read-only 175,494,212-byte G92K1 STEP
fixture. The current product import path still uses one shared
`StepSourceDocument`; the diagnostic `--capture-file` path intentionally performs
a separate inspection transfer and must not be used as the product import-time
measurement.

The real product Part import completed without the historical kernel crash. It
took 430,090 ms and produced 205,818 vertices, 284,803 triangles, 17,216 original
edges and a volume of approximately 1,944,860 mm3. The profiled costs were
4,404 ms for source reading, 9,862 ms for OCCT transfer, 21,759 ms for topology
capture and 348,261 ms for exact volume and inertia. Exact physical-property
integration remains the dominant import cost; no precision or property contract
was reduced. Saving the current-format 303,258,609-byte native Part took
12,849 ms.

The current viewer benchmark then passed its complete connectivity, stable-frame,
hover, confirmation, camera and changed/cleared/restored mesh checks on that
fresh native result. At 1200 x 800 with framebuffer readback, opaque unhighlighted
warm-frame medians were 12.402 ms Wire, 15.400 ms Hidden edges, 13.444 ms No
hidden edges, 12.851 ms Shaded with edges and 12.332 ms Shaded. Transparent
shaded modes measured approximately 35.7-40.7 ms. These measurements establish
current-fixture behavior on this Windows system, not a universal frame-rate
promise. The robust import and ordinary opaque rotation items are implemented;
further exact-import acceleration remains performance work rather than a
functional repair or release blocker.

## Concrete model examples and reported failures

File names below preserve the actual names reported by the user, including the
existing `READIUS2.prtz` typo. Locate model files read-only before assuming an
exact directory.

### `RADIUS.prtz`

- **Fillet 04:** incomplete. At a small radius the azure preview looked good.
  When the value exceeded the side Fillet radius, the preview became simplified
  and the feature failed even where a valid terminal solution should exist.
  It must use correct terminal logic and be completely trimmed.
- **Fillet 05:** produced teeth/jagged leftovers. Eliminate them rather than
  hiding them in the preview.
- **Fillet 09:** previously worked and then regressed. The reported result had
  bad trimming or leftover geometry. This is a mandatory non-regression case.
- **Fillet 11:** worked only for a small radius and could break while still
  smaller than the adjacent radius. It needs a robust transition and should be
  rejected only at a real geometric limit.
- **Fillet 12:** exposed a broader error in terminal/long-transition handling.
- **Fillets 13 and 14:** additional special cases created for the catalog;
  inspect and preserve them.
- **Chamfer 01:** began calculating, but the result with a preceding Fillet was
  not considered correct. When the Chamfer size exceeds the source Fillet/arc,
  discard the obsolete node-arc solution and extend/trim the Chamfer to the
  terminating face, following the Fillet terminal principle.
- The invalid-dependency crash was reproduced among the last three Fillets.

### `READIUS2.prtz`

- Contains multiple independent selected branches/edges.
- **Fillet 03:** preview terminal treatment appeared to run only once. One
  branch was correct while another endpoint extended outside the circle. Each
  selected edge must independently run the same calculation.
- Some features calculated final geometry but had an absent or incorrect azure
  preview.
- Several simpler cases now appeared good. They must remain regression cases,
  not be rewritten casually.

### `RADIUS-03` / `radius-03`

- **Fillet 01:** OCCT handled the case, while the ZIMA method created malformed
  geometry. Preserve it as a teaching and regression example.
- **Tažení 03, line 002:** Sketcher parallel-to-reference inference/constraint
  failed against a Fillet/radius 03 reference.

### `POKUS.prtz`

This local file belongs to earlier Bend-by-line experiments. It is useful
context but is not the primary current edge-treatment fix.

## Agreed geometry decisions

- Prefer a clean, manufacturable terminal that reaches and is trimmed to the
  relevant face over a protruding Fillet or Chamfer sweep.
- Fillet and Chamfer should make compatible terminal decisions.
- Crossing the size of an adjacent/source radius may require a different node
  solution. Do not retain an arc after it has ceased to be geometrically valid.
- Pro/ENGINEER examples demonstrated more than one valid solution: terminating
  at a face, blending into an adjacent Fillet, or extending an existing Fillet.
  ZIMA's preferred automatic result in the discussed cases is generally the
  clean face-trimmed, manufacturable solution.
- Some difficult cases are not solved even by Pro/ENGINEER. Clean rejection is
  acceptable; malformed geometry is not.
- Backward compatibility with legacy native files is not required. Do not add
  hidden compatibility paths or duplicate old/new algorithms.

## Verification and release gates

1. Read `doc/FEATURE_PERFORMANCE_GUIDE.md` before extending a modeling command.
2. Keep one shared C++ geometry implementation for Windows and Linux. Do not
   duplicate algorithms by platform.
3. Run focused geometry/unit tests for each changed terminal rule.
4. Verify all catalog cases, including those that already worked before the
   change.
5. Verify preview and final geometry use the same interpretation.
6. Verify selectable result edges/endpoints, dependent operations, identity,
   invalid-history editing, save/reopen, and Undo/Redo.
7. Run the mandatory Sketcher matrix if Sketcher code is changed.
8. Perform localization review for every change. If no user-visible text was
   changed, record that fact; otherwise update `cs`, `en`, `de`, `fr`, and `ru`.
9. Ask the user for manual ZIMA-CAD inspection only after automated gates pass.
10. Do not commit, push, or publish a Windows package from the current WIP state.

A later Windows release must follow `doc/WINDOWS_RUNTIME_AND_BUILD.md`, use
committed Git data, pass all packaging validation gates, and keep
`zima-cad.bat` as the normal development launcher. No release was completed at
this stop point.

## Earlier backlog that must be re-audited before resuming

These topics were discussed earlier, but their current implementation status is
not established by this handoff. Do not assume they are finished or immediately
active without inspecting code and tests.

- Sheet-metal Bend by line was re-audited on 2026-11-14. Its completed status
  and regression evidence are recorded in active workstream 9 above; retain it
  as a regression gate rather than reimplementing it.
- Planar Surface from Sketch was re-audited on 2026-11-13 and is already
  implemented. The command is first in the Surfaces application, owns its
  Sketch and work plane, exposes the plane offset without extrusion controls,
  and preserves General Surface independently. Its focused GUI contract passed
  from the current development build; retain it as a regression gate rather
  than reimplementing it.
- STEP import of large assemblies and interactive rotation performance was
  re-audited on 2026-11-14. Robust import and ordinary opaque rotation pass on
  the current G92K1 fixture; exact physical-property integration remains the
  dominant import cost. See active workstream 10 above and retain its current
  measured contracts as release regression gates.
- Future FEM Part concept: a derived/updated FEM body, projected sketch,
  load/constraint/temperature containers, mesh generation, calculation, and
  result visualization. This is a concept only and is not authorized for
  implementation as part of the current repairs.

## Deferred OCCT type-alias maintenance

After the current functional repairs and release are complete, replace the
OCCT 8.0.1 deprecated collection aliases and convenience headers used by the
shared C++ implementation with their corresponding `NCollection` types. Keep
this as a separate maintenance change: the aliases currently map to the same
containers and do not cause a geometry or runtime defect, while a broad
mechanical rewrite during Fillet/Chamfer work would make regressions harder to
attribute. Apply one shared Windows/Linux change and run the affected kernel,
persistence and packaging checks before accepting it.

This deferred maintenance changes no user-visible text; no localization catalog
update is required.

## Exact prompt for the next chat

Use this prompt after opening the repository in a new chat:

> Read `AGENTS.md` and `doc/AI/CURRENT_DEVELOPMENT_HANDOFF.md` completely,
> inspect the dirty worktree without discarding anything, and resume from the
> verification-first protocol. Do not build or change code until you have
> identified which WIP changes are coherent and which are regressions.
