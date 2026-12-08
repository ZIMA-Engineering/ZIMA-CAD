# Assembly variant and manipulation continuation — 2026-12-08

Status: work in progress in the isolated Windows candidate runtime. The user
authorized completion, commit, push and a Windows release; no release has been
claimed from these partial checks. The normal development runtime was updated
for user testing at 10:22 local time; the original robot remains unchanged.
Linux verification has not been run.

## Placement input and protected metadata follow-up

The user explicitly requested matching Part/Assembly placement increments and
reported a missing origin grip in Component Properties with two plane mates and
one remaining translation. Part placement coordinate and reference-offset fields
now step by one canonical millimetre/degree, including negative values and zero.
Manual fractional values and alternative display units retain their precision;
dimensionless station fractions retain their previous stepping behavior. This
changes numeric input gestures only, not the protected placement solver.

Component Properties now admits free translations for partially constrained
components. Ordinary bounded driving controls retain their existing eligibility.
Dragging still uses `component_drag_translation`, with the existing solver and
private preview/OK lifecycle. Eligibility additionally queries that same pure
translation projection so an off-origin rotational freedom or locked Cartesian
coordinates cannot expose a dead translation control.

The shared Origin button now uses sentence case (`Počátek` in Czech) in Part and
Assembly. Its existing common translation key is reused; the related selection
guidance was updated in all five languages. No reference-entry behavior changed.

The user chose strict metadata protection: a read-only source or an ancestor's
content lock also forbids metadata changes, with no exception checkbox. The
directory inspector disables labels, logo import, parameters and prototype
loading; native parameter edits, automatic mirrors and project writes also check
the policy. Setting a protected library's child as Home cannot bypass its source
policy. A folder may release its own lock, then be reopened for metadata editing;
that unlock transaction does not save disabled pending fields. Source/inherited
locks cannot be released from a child. Accept rechecks protection to reject a
write if the folder became protected while its editor was open.

Windows candidate checks:

- `placement-fixed-step-ui-1208`: PASS, 14.532 s. Shared placement rows, signed
  keyboard/button steps, mm/in and degree/radian display, fractional values,
  reference-row rebuild, existing DOF/selection/precision contracts.
- `placement-free-point-gui-1208`: PASS, 23.642 s. Actual mouse gestures with
  zero/one/two/three plane mates, active reference entry, repeated signed moves,
  preserved planes/rotation/reference definitions, private previews, Cancel/OK,
  Undo/Redo and native reopen. Existing bounded angular/linear controls also
  passed. The pure-translation eligibility refinement also passed the full
  gesture matrix in `placement-free-point-gui-1208b` (21.980 s).
- `metadata-protection-gui-1208`: PASS, 4.432 s. All five languages; source,
  own-folder and inherited locks, child-as-Home, native mirror/delegate rejection,
  protected labels/logos/parameters/project controls, unlock/Cancel and protection
  changed after opening. Protected file bytes remain unchanged.
- `metadata-origin-localization-1208`: PASS, 23.937 s. Existing translation
  coverage and five-language UI catalogue checks.
- `file-manager-full-protection-1208`: PASS, 108.138 s. Existing File Manager
  sources, native parameters, overview, project detection and independent tabs,
  including the updated strict read-only policy expectations.

The reported negative-angle-limit screenshot had lower `+179` and upper `-179`.
The user confirmed that reversing them to `-179` / `+179` works. Signed inputs
already exist; no limit-order validation change is required.

## Incremental mechanism authoring

Native structural validation now permits definitions with members but no joint,
grounding or drive yet. Populated references, identities and relationships still
undergo their ordinary structural checks. Both planar and spatial preparation
reject incomplete motion inputs without changing construction or revision. This
uses the current serialized fields and introduces no format version or sidecar.

The shared definition editor can save a single anchored member or an undriven
joint, remove the current drive without retaining a dangling identity, and later
complete the mechanism. Four dedicated commands reuse that same private editor:
Fix to Assembly, Add revolute joint, Add sliding joint and Fix parts together.
Joint support entry adds the selected immediate members and advances to the
second exact support. A fixed connection retains the explicitly selected base
and partner. New dedicated definitions use the spatial model. Existing planar
definitions retain their type and reject spatial-only rigid connections.

- `progressive-planar-native-1208` and `progressive-spatial-native-1208`: PASS.
  Staged definitions, immutable preparation rejection, persistence, complete
  preparation, Undo/Redo, invalid drive rejection and the established motion
  equation matrices remain covered.
- `progressive-mechanism-modes-1208d`: PASS, 120.771 s, all five languages and
  Light/Dark/Light. Actual dedicated actions and Tree support selection cover
  anchor-only save, guarded Prepare, unchanged OK, guided slider Cancel, revolute
  and fixed connection creation, implicit member inclusion, explicit base order,
  valid preparation/motion, removal of drive, Undo/Redo and GUI save/native reopen.
  Ordinary component definitions remain unchanged and no material is calculated.
  Existing nested ownership, 15 manual mechanisms and spatial transmission
  authoring also pass. Earlier failed runs remain recorded: one test's command
  menu expectation needed the four new entries, a nonexistent lock icon was
  replaced by available shared icons, and the passive Section context gesture
  now hits the visible row intersection after Qt lays out expanded children.

Independent anchor symbols, component-to-anchor inspection and direct fixed
partner selection remain pending; this is not a claim that the full agreed
mechanism interaction update or the GitHub release is complete.

Final candidate confirmation: `progressive-mechanism-modes-1208e` PASS,
125.090 s, additionally checking every authored joint's Tree icon. The rebuilt
CLI opened the authored native mechanism and listed its documents successfully
(`progressive-mechanism-cli-open-1208.log`). GUI and CLI were frozen with SHA-256
and matching dependency hashes in `placement-metadata-ready-1208`. After the user
saved and closed ZC, both executables were promoted under the unchanged root
`zima-cad.bat` at 11:38:38 local time. Their previous versions are retained in
`dev-runtime-placement-metadata-backup-20261208-113838`. The first promotion
attempt correctly refused while the old process was still finishing shutdown;
no process was killed and copying started only after it exited. No user robot,
source permission or user configuration file was overwritten.

## File Manager working directory and protection explanations

The File Manager's working directory is now remembered across complete process
restarts. The preference is stored in per-user application data, scoped to the
development checkout or stable portable installation root, separately from
project configuration. Explicit startup directories and externally opened native
documents retain precedence. An unavailable remembered directory falls back to
the configured default. Restoring a project also loads that project's overrides.
Only startup and directory changes publish the preference; closing an older
instance cannot overwrite a more recent selection. Verification windows use an
isolated preference directory and ordinary startup-contract windows do not write
the user's preference.

The reported disabled New folder, Move and Delete buttons were caused by the
manufacturer source's configured `readOnly: true`, independently of the folder's
`Directory/PreventRemoval` setting. The existing protection behavior is retained.
Disabled actions now explain the blocking source or ancestor folder and where to
change its setting, localized in all five languages. No user source permissions
were changed and no user files were deleted.

Windows candidate build passes (`file-manager-remember-build-1208.log`). Private
desktop checks pass:

- `file-manager-protection-1208/`: checkbox gestures, source read-only,
  inherited folder protection, unlocking, copy availability and explanations in
  Czech, English, German, French and Russian (3.342 s).
- `file-manager-operations-1208/`: copy, move, recycle and Cancel on disposable
  fixtures (1.129 s).
- `file-manager-localization-1208/`: shared translation coverage and catalog
  checks in all five languages (19.176 s).
- `file-manager-remember-restart-1208/`: actual File Manager directory change,
  independent process restart, Unicode paths, project theme overrides, older
  instance shutdown, missing-directory fallback, explicit launch directory and
  external native document startup (13.130 s).

After the user closed ZC, the verified GUI executable was promoted at 10:57 local
time. Candidate and normal runtime DLL hashes match; the executable copy is also
hash-verified. The preceding GUI is backed up under
`build/verification/dev-runtime-file-manager-backup-20261208-105734/`.
`zima-cad.bat` remains unchanged. This is a local development binary, not a
published release; commit, push and Windows release are still pending.

## CAM library directory numbering

At the user's request, `config/lib/CAM` was renamed to `config/lib/05-CAM`.
The three `[CAM]` directory values in the local configuration, compiled defaults,
factory generator and applicable tests now use the numbered directory. Custom
directory values and unrelated local settings were preserved. The three native
assets have identical SHA-256 values before and after the move; only the library
README was subsequently updated. No UI translation keys or document formats
changed. Historical verification records retain their original paths.

The candidate GUI build passes (`cam-rename-build-1208.log`). The existing portable
settings suite passes, including directory overrides and configuration reopening
(`cam-renamed-settings-1208/`). The native CAM document suite passes 59 assertions
(`cam-renamed-documents-1208.log`), and the package factory-inventory unit check
passes with the new tool path. Actual CAM GUI verification passes all 313 checks
in 13.541 s on a private Windows desktop (`cam-renamed-library-gui-1208/`), including
library selection and the five supported UI languages. Setup editing performs
zero CAD calculations. The same 313 checks pass in the promoted normal development
runtime (`cam-library-user-runtime-1208/`, 13.648 s). These are local checks, not
release acceptance.

## Local user build and revised control eligibility (10:22)

The user explicitly changed the earlier unbounded-angle rule: in ordinary
Assembly mode, a referenced component exposes its purple angular/linear control
only for an unlocked driving dimension with at least one authored bound. Free
coaxial rotation has no ordinary arm. Unreferenced component positioning and
prepared Mechanism controls remain separate. Ordinary nonzero angle dimensions
remain available to Drawings. No user-visible strings changed.

The complete native Assembly contract passes with the revised visibility checks.
`bounded-controls-user-runtime-1208/` passes actual GUI absence without bounds,
angular stops, signed linear motion, one-sided bounds, locks, Properties drafts,
Undo/Redo and persistence. The initial angular sweep now verifies the explicit
180-degree stop instead of expecting unrestricted wrapping. Historical unbounded
GUI checks below describe the previous rule, not current control eligibility.

`robot-user-runtime-mechanism-1208/` passes all three real robot joints, including
the middle joint, 12 gestures, exact reset/cancellation, mode isolation and zero
material calculations. These checks ran concurrently with other gates; timings
are correctness diagnostics, not an isolated performance comparison. The first
`robot-ready-to-try-1208/` invocation accidentally selected the broad console
suite and was terminated; it is not a successful robot gate.

`user-runtime-build-1208.log` records the successful normal GUI/CLI build. The
previous executables and root DLLs are backed up with hashes in
`build/verification/dev-runtime-backup-20261208-101936/`. The normal root
`zima-cad.bat` remains unchanged. The user received an independent, hash-verified
copy with four Parts and a three-joint mechanism at
`build/try-robot-20261208/06VX10.asmz`. Its ordinary placement rows have no newly
invented limits. This directory is now user work: do not overwrite or use it for
mutating regression tests.

## Corner FORM reference gate

The inward corner GUI passes earlier edits but fails definition replacement after
a signed station edit and save/reopen. The final Boolean's native plane boundary
orientations differ from the actual input before FORM; using final references
rejects the original outer-corner pair. A read-only native probe confirms that
the raw preceding Body boundary resolves the same authored references correctly.
The generic rollback helper also supplies final authored-reference metadata, so
merely switching to that helper does not fix this case.

A proposed reuse of complete regeneration reference preparation exposed missing
precalculated coverage during ordinary FORM editing. That experimental production
change was fully reverted before the user build. The ordinary native FORM command
matrix passes again (`form-native-input-reverted-1208.log`). The corner GUI gate
remained open at that point; no shared placement solver change or side relaxation
was made.

The subsequent FORM-only fix reuses `calculated_operation_input` to read the
stored Body boundary before the edited operation. It supplies those exact native
supports to the existing FORM placement resolver, preserving Body-local frames,
source identities and oriented sides. Draft preparation settles only the pending
FORM; explicit OK still owns material calculation and ordinary Undo. Missing
calculated input is rejected without changing the last valid frame. No shared
container-placement solver or persistence contract changed, and there are no
new UI strings.

The complete corner GUI gate now passes, including signed station edits,
save/reopen, definition replacement, creation with actual face picks,
Pattern/Mirror, Unbend/Bend Back, unchanged OK, Cancel and Undo/Redo:
`current-corner-form-boundary-final-gui-1208/` (44.779 s). The native FORM command
matrix also passes (`form-boundary-draft-final-native-1208.log`). Added native
draft checks cover nominal, translated and rotated Body frames for planar and
corner FORM, exact local coordinate/frame equations, reference-side identity,
unavailable input, missing supports, unchanged session/revision and zero material
calculations (`corner-draft-frames-native-1208.log`). The old diagnostic probe was
replaced by these assertions.

The ordinary planar FORM GUI also passes, including exact face picking,
rotation, internal dimension editing, definition replacement, unchanged OK,
Cancel, Undo/Redo, save/reopen and connected-shell thickening:
`planar-form-boundary-final-gui-1208/` (104.883 s). The candidate GUI and CLI were
copied to the normal development runtime at 10:41 after confirming that no normal
ZIMA-CAD process was running and every candidate DLL matched its installed
counterpart. Both executable hashes were verified, and the previous pair was
backed up in `build/verification/dev-runtime-form-cam-backup-20261208-104106/`.
The root launcher and user robot copy remain unchanged. The local build still
reports the previous VERSION with `source_modified: true`; this is not a tagged
release or a published GitHub artifact.

## Family mechanism ownership

`commit_family_assembly` previously copied a member's mechanism list into the
generic construction and rebuilt sibling variants with that list. Each evaluated
variant now retains its own native mechanism list. Newly evaluated variants start
without an implicit copy of the generic mechanism. This uses the existing native
packet representation and changes no schema or required external storage.

The full `zima_cpp_family_table_tests` passed on Windows. The new mechanism case
checks generic/two-member isolation, a closed sibling, shared component rename,
suppression invalidation, exact missing occurrence identity, retained construction
frame, Undo/Redo, save/reopen and restored motion after the component returns.
Existing Part Family, insertion/replacement, drawings and CLI cases also passed.
Evidence: `build/verification/family-mechanisms-native-1208.log`.

## Mechanism helper visibility

The existing controller lifecycle already retires its motion and helper layers
when leaving Mechanisms. No additional rendering bypass was needed. The complete
five-language Assembly mode/manual-control GUI suite passed in a private Windows
desktop: root, nested and slider cases, actual drag, Tree inspection, Light/Dark/
Light, leaving and re-entering the workspace, explicit re-preparation and source
invalidation. Ordinary Assembly has no retained mechanism controls or transient
edges. Evidence: `build/verification/mechanisms-visibility-1208/`; total 103.748 s.

## Angular controls and limits

The independent ordinary annotation and purple arm passed the GUI interaction
suite with Undo/Redo, Properties private draft, Cancel/OK, followers and native
save. The added limit trajectories cross both +180 and -180 while overshooting
bounded +/-90-degree motion and return smoothly from the stop. Cursor unwrapping
prevents jumping from one bound to the other. The unrestricted signed-angle case
still crosses 180 degrees normally. Evidence:
`build/verification/rotation-limits-1208/`; total 7.916 s.

## Numeric Properties baseline on the real robot

The test uses the hash-verified private copy of `GP10/06VX10.asmz` under
`build/verification/robot-joints-fixture-1208/`. Actual angle-field changes and
synchronous frame completion were measured serially before the root-only preview
change. The four successive NAUO3 edits took 1274.86, 1237.18, 1199.73 and
1200.08 ms. NAUO4 took 1057.87, 963.72, 1034.71 and 1103.14 ms. NAUO2 nonzero
edits were rejected by follower constraints in 47.74–54.62 ms; its unchanged zero
scene still took 981.10 ms. Rejection timings are not successful-preview timings.
No live revision or material calculation changed. Cancel preserved construction.
Evidence: `build/verification/robot-properties-baseline-1208/`.

The root-only preview passed on all three movable robot members. The test checks
the exact edited-root angle, stationary followers, unchanged live revision and
Cancel restoration. NAUO2 can preview its private rotation even though its current
follower constraints correctly prevent committing that pose. Evidence:
`build/verification/robot-properties-root-preview-1208/`; total 42.542 s with
profiling enabled. Numeric updates remain around 1.3 s: full scene/reference
publication and GPU upload still dominate. No speedup is claimed.

## Bounded translation control

The existing purple origin point also drives an unlocked PlaneCoincident offset
with at least one authored bound. Fully constrained unbounded/locked offsets do
not acquire a motion control. Ordinary free translation retains its previous
constraint projection. The pointer offset is projected onto the exact target
normal, clamped and passed through the existing root solver; committed release
still validates followers. Properties stores both position and offsets privately.

The actual GUI suite passed signed stroke, lateral rejection, both stops, zero,
private Properties/OK/Escape, Undo/Redo, locked/unbounded rejection and native
reopening. Pointer target checks allow 0.005 mm for float camera projection;
native accepted position/offset equations remain checked at 1e-8 mm and Escape,
Cancel ownership and committed values use exact equality. Zero's observed pointer
roundoff was 2.594e-6 mm. Evidence: `build/verification/bounded-grip6-1208/`;
10.949 s. The expanded run also passed single-ended bounds, opposite plane
sides, grounded components and Properties Cancel in 15.546 s. Evidence:
`build/verification/bounded-grip-matrix-1208/`.

An intermittent new-test crash was traced to an active QTreeWidgetItemIterator
while Properties rebuilt/reparented its tree. The test now releases the iterator
before opening Properties, matching the existing angular and robot tests.
Debugger evidence: `build/verification/bounded-grip-debug4-1208/`. Two earlier
negative checks also incorrectly retained optional CLI limits by omitting them;
they now explicitly send null through the documented component.set contract.

## Spatial calculation and flexibility preparation

The shared transmission evaluator now permits explicitly enabled independent
joint groups and explicit rigid attachments. The original single-input mode
still rejects unidentified extra freedoms. Selecting another group's coordinate
retains all other coordinates and their construction phases. The same prepared
forest and original coupling residual checks evaluate both modes; rejected input
is atomic and reset restores exact construction frames.

`zima_cpp_transmission_mechanism_tests` passed 1,280 articulated actions with
independent off-origin, nonparallel rotary axes, reversed axes, tilted global
frames, a rigid attached tool, a slider, limits, coupled subgroups and checkpoints.
Markers are checked against separate axis-specific analytic equations. Existing
32 screw cases/20,544 poses, ratio/carrier and invalid-topology checks also passed.
Measured core-only 20,000 screw moves allocated nothing; p50/p95 were 0.2 us.
This does not measure GUI latency or native Assembly preparation. Evidence:
`build/verification/articulated-core-1208.log`.

The separate H-spring axial map and circular leaf-bending evaluator passed native
equation, Jacobian normal, signed/tiny angle, fixed/moving interface, range,
independent-instance and exact reset checks. Prepared motion allocated nothing;
100,000 samples over 120 frames averaged 0.778159 ms in the core-only benchmark.
Evidence: `build/verification/flexibility-core-1208.log`. Final Body region mapping,
Part authoring, native document integration and occurrence bindings are still in
progress; these core checks do not establish finished Part flexibility.

## Format-change safeguard

The user explicitly approved Part/Assembly format changes and included Part
flexibility in this delivery. Before any schema edit, 1,859 native files and
previously inventoried dependencies were copied and SHA-256 verified, totaling
3,240,884,694 bytes. The local recoverable manifest is
`.local-backups/20261208-flexibility-format/manifest.json`; it includes factory
assets, ZE-CAD and the protected Toyota project. No original project replacement
is authorized by this backup or by copy-only conversion. Part storage now uses
schema 82/envelope 59 with required native flexibility definitions. Assembly
storage now uses schema 56/envelope 42 for explicit planar/spatial mechanisms,
fixed connections, native coordinate bindings, transmission couplings and
occurrence-owned flexible Part inputs.
Factory and template conversion is in progress;
the new runtime is not ready for publication.

`zima_cpp_flexibility_definition_tests` passed strict native mm/in save/reopen,
local reference identity and retained missing references, metadata fingerprint
stability, Undo/Redo, copy namespaces and atomic invalid-commit rejection.
Session construction, replacement and both commit paths validate the definition
before publishing state. Old or incomplete schemas are rejected; there is no
product-loader migration branch. Evidence:
`build/verification/flexibility-native-storage-1208.log`.

## Native spatial Assembly adapter

`PreparedSpatialMotion` resolves the native bearing axes, including cylinder
faces, into the shared spatial transmission evaluator. It preserves construction
frames and explicitly adopted coordinate phase/direction/limits. Fixed connections
retain the original relative frame. Preparation rejects unreleased construction
equations unless their invariance is proved for the joint; no follower plane is
silently deleted. Source generation changes invalidate prepared motion.

The first native run passed 216 articulated states / 648 coordinate updates,
independent off-origin Z/Y axes and a slider, fixed attached tool, independent
analytic marker equations, exact checkpoint/reset, atomic limits, adopted angle
limits, explicit release, reference/source loss, Undo/Redo and native 55/41
save/reopen. No native construction write or material calculation occurred during
motion. The subsequent run also passed initial coordinate residual validation,
all 16 support-order combinations, and 18 spatial camera-ray gestures with tilted
display frames, stop overshoot/reversal, invalid rays and exact Cancel. Evidence:
`build/verification/spatial-adapter-native-final-1208.log`. Coupled input stop
intersection and real GP10 native/GUI tests subsequently passed as recorded below.

### Coupled stops and real GP10 verification

`coupled-stops-core-1208.log` and `spatial-coupled-input-1208.log` pass signed
ratio/phase conversion and the intersection of every linked coordinate's stops.
Camera-ray input reaches a coupled stop on overshoot and reverses immediately;
four ratio-sign/input combinations passed, alongside 216 articulated states,
648 updates, 16 support orders and 18 tilted-ray gestures. The planar pointer
regression retained all 4,608 cases (`shared-motion-input-final-1208.log`).

The private converted GP10 passed independent Rodrigues marker equations for
all three available joints: 60 updates and 720 marker checks, exact Reset,
unchanged construction mates/nominal placement, and native save/reopen.
Evidence: `robot-spatial-native-1208.log`. The private fixture explicitly releases
the additional global construction planes on NAUO3/NAUO4 in its mechanism;
ordinary Assembly placement retains those rows. The user's original is unchanged.

The real GUI then passed Prepare, Tree joint selection, 12 mouse drags across
all three joints, Escape, Reset and helper retirement on leaving Mechanisms.
It retained the source GPU packet, upload count, revision and nominal document
without material calculations (`robot-spatial-gui-1208/`, 12.646 s total).
Prepare plus framebuffer readback was 136.328 ms; event-to-framebuffer-readback
p50 was 53.7202 ms and maximum 54.2301 ms. These measurements do not measure OS
presentation and do not establish the provisional 50 ms target.

`spatial-authoring-modes-1208/` passed the actual spatial definition editor in
cs/en/de/fr/ru, in addition to the existing 15 planar motion cases and mode/
nested ownership checks (114.799 s total). Coverage includes five members,
three joints with reversed ground-first support selection, adopted stroke 17
with inherited [5,25] stops, rigid whole-component attachment, signed ratio -2,
screw lead 5, independent coordinate equations, save/reopen, Prepare, Cancel
and hidden helpers outside Mechanisms. Linux remains unverified.

The shared ray projection retained all 4,608 existing planar pointer-driven
cases, including limits, both reference orders, perspective/orthographic rays,
exact Cancel and invalidation. Evidence:
`build/verification/shared-motion-input-1208.log`. Core timings are not GUI timings.

## Copy-only factory conversion

The first serial batch considered 1,575 factory/user-library Part-based files and
23 regression inputs. 1,573 passed calculation/retained-parity conversion and
exact native readback. Fourteen untracked GP10 Parts stopped at a definition
fingerprint mismatch; their originals were untouched. Eleven historical test
inputs are not schema 58 native Parts (including deliberately old Drawing
library formats) and were rejected. These are not successful conversions.
Evidence: `build/verification/flexibility-library-stage-1208/progress.json`.

The successful copies retain final native face/edge/vertex identities and checked
physical geometry. Of their calculated roots, 806 have exact unchanged final
packets, 743 differ only in persisted intermediate Body histories, and 23 have
additional reference/numerical packet differences requiring review. No staged
asset has been promoted into `config` or test fixtures. The isolated Linux parity
fixture retains its original calculation, rather than replacing it with Windows
geometry. Regression inputs have a separate hash-verified backup manifest under
`.local-backups/20261208-flexibility-format/regression-fixtures-manifest.json`.

The converter now writes a canonical current definition before attaching the new
fingerprint to the retained old calculation. This addresses required STEP field
defaults present in serialization but absent in old raw INI rows. All fourteen
GP10 copies subsequently passed regeneration, source immutability and exact native
readback (`flexibility-library-stage-1208/robot-retry.json`). This brings successful
Part-based conversions to 1,587, with eleven intentionally historical fixtures
still excluded. Offline conversion is never linked into the product loader.

Both Assembly start-template copies passed the new schema conversion. The first
GP10 Assembly readback assertion exposed the loader's normal relative-to-absolute
source-path normalization; the converter's comparison now accounts for that
normalization explicitly. Reverification and hydrated GP10 source checks passed
using `06VX10-spatial.asmz` in the private staging directory.

Actual New Document GUI checks passed with the converted Part and Assembly
templates for both mm and in, in all five languages. The checks confirmed the
first editable Body/component context and enabled normal commands. Evidence:
`flexibility-new-document-mm-1208/` (55.932 s) and
`flexibility-new-document-in-1208/` (57.100 s). These staged templates have not
yet been promoted into factory `config`.

Header inventory confirms all 1,575 factory Part-based assets use Part envelope
58, all three factory Assemblies use envelope 40, and 142 factory Drawings use
22. Protected/user inputs also include earlier Part 48/50/57 and Assembly 37/39
files. These earlier files require separately verified offline recovery and are
not silently accepted by a new product loader. Evidence:
`build/verification/flexibility-format-inventory-1208.json`.

## Native flexible Body preparation

The new document adapter resolves a selected final Body and explicit native
feature/face ancestry. Boolean trim closures inherit a role only from an
unambiguous native boundary. Trim vertices consume their persisted incident-face
tokens; no proximity search assigns material roles. Exact native interface
curves must lie at the fixed or moving attachment station. An incompatible
rigid/deforming interface is rejected before motion.

`body-flexibility-native-1208.log` passes actual native leaf and H-sweep Bodies
with zero, one and two end cuts. It independently checks mapped face vertices,
edges and points, both limits, separate evaluators, an unrelated rigid Body,
exact Reset, missing references, source invalidation, metadata Undo and native
save/reopen. Two additional Boolean composite fixtures pass fixed/deforming/
moving region equations and explicit face overrides for axial and leaf controls.
They use rigid end blocks; they do not establish the outstanding two-hook
tension-spring case or arbitrary mixed Boolean support.

The first run exposed a stationary Boolean trim vertex on the coil. Consuming
its already persisted face incidence fixed the defect; no topology identity or
native format changed. Leaf planar triangles also needed display subdivision:
their nominal corner-only mesh cannot show distributed bending. Preparation now
refines the disposable triangle/edge packet for a 0.02 mm added bending error
bound, leaving native geometry/references intact. Independent triangle-centroid
equations passed at both signed limits. Unbounded input enlarges a reusable
preview budget; the dedicated 180/360 degree tests pass mapped vertices,
triangle-centroid tolerance, Reset, reversed motion and atomic rejection of
a folding input. An initial assertion incorrectly required the vertex count to
increase at 180 degrees even when the previous binary subdivision already met
the new tolerance. The test now checks the equations and error bound directly,
and confirms actual additional subdivision by 360 degrees. These are geometric
display checks, not collision detection or a physical spring analysis. Core spring
mapping now supports wire sections extending beyond centreline endpoints, as
required by the accepted affine visualization. Its tilted-frame equation test
passes alongside the existing core tests (`flexibility-core-1208.log`).

Suppressed/unresolved source attachments and invalid Body/feature placements
cannot consume retained last-valid geometry as motion inputs. The native tests
pass both suppressed and unresolved Point cases without changing definitions.
The shared camera-ray input passes three tilted display frames and two ray
scales for both kinds and all six trimmed/native fixtures, including both stops,
immediate reversal, parallel rays, recovery without a jump, release and Cancel.

The Part definition dialog passed actual Tree context creation, shared source
entry/inspection, signed limits, Light/Dark/Light, resizing, changed/unchanged OK,
Cancel, type changes, leaf plane entry, middle-button double-click from View,
Undo/Redo and save/reopen in all five languages. No material calculation occurs.
Evidence: `flexibility-editor-availability-gui-1208/` (10.724 s). Exact plane
filtering and missing-source checks share the native availability rules.

Part preview now has a purple linear grip or angular lever, Reset and End preview.
`flexibility-preview-limits-gui-1208/` passed in all five languages (20.135 s):
actual context-menu entry and mouse drags to both signed stops, repeated reverse
gestures, Escape, exact Reset, an unchanged passive Body, unchanged source
serialization/revision and zero material calculations. The prepared vertex
storage and complete-scene upload count remain unchanged throughout ordinary
drags. Native ray tests additionally cover oblique display parents, different ray
scales and recovery after an unusable ray.

Each accepted GUI pose matches an independently prepared native evaluator.
Incremental shading, native wires and smooth silhouettes match a forced complete
GPU upload pixel-for-pixel at identical camera/viewport settings. The initial
English comparison had different image widths (1,440 versus 1,443 pixels) after
the localized toolbar changed; the oracle now fixes its viewport and camera.
The independent timing samples precede that forced-fresh oracle.

On this private Windows desktop, preparation plus framebuffer readback ranged
44.261–69.886 ms. Per-language/type input-to-readback medians were 52.465–53.788 ms,
with a 56.291 ms maximum. These include event processing and framebuffer readback;
they do not measure OS presentation or establish the <=50 ms latency target.
The actual unbounded GUI path subsequently passed a continuous 0..420 degree
gesture across three display-budget changes, exact Escape and exit restoration
(`flexibility-continuous-return-gui-1208/`, 21.620 s, full five-language suite).
The test found a real shared motion-control defect: the initial drag threshold
was also suppressing later pointer samples near the original press point.
The threshold is now latched after movement begins. A local callback copy also
keeps the active call alive if refinement replaces the View callbacks.
Assembly flexibility bindings and multiple deformed occurrences were added in
the later integration checks recorded below.

The rigid GP10 GUI regression passed again after the viewer changes:
`robot-flexibility-render-regression-1208/` (11.689 s), all three joints and
12 actual gestures, exact Escape/Reset, mode visibility and immutable buffers and
native documents. Prepare/readback was 130.954 ms; input/readback median 52.994 ms
and maximum 53.629 ms, again not OS presentation.
No release or source/factory promotion is implied by these native passes.

`robot-return-to-start-gui-1208/` additionally passes initial sub-threshold mouse
jitter and returning to the exact press point during every gesture on all three
robot joints (12.864 s). Preparation/readback was 129.865 ms, median input/readback
53.771 ms and maximum 55.846 ms. These figures do not measure OS presentation.

### Unresolved flexibility confirmation

Flexibility now consumes the shared modeling-confirmation source-generation
guard. The first preparation failure remains private; an unchanged second OK
reuses the failed definition and commits one metadata transaction, retaining its
actual attachment frame. Structural errors remain non-acknowledgeable. New
definitions resolve a real attachment frame before region preparation, rather
than inventing a frame after failure. The ordinary native reference-error map
persists the repair state and the Tree marks it red. Repair clears that error;
explicit Part regeneration revalidates source availability and the flexible
region without changing the saved frame on failure.

`flexibility-confirmation-native-1208.log` passes creation/editing, changed draft
and source generation, Cancel, counted cached retry, exact retained frame,
native reopen, Undo/Redo, repair and explicit regeneration after suppressing and
restoring an attachment. `flexibility-frame-refactor-native-1208.log` passes the
existing native Body/ray matrix after extracting the common frame resolver.
`flexibility-shared-confirmation-regression-1208.log` passes the existing shared
Fillet/Chamfer/Shell/Assembly confirmation matrix.

The five-language dialog suite passed the new failure/repair checks in
`flexibility-render-diagnostic-gui-1208/` (15.926 s). Creation is additionally
covered in Czech; editing is covered in all five languages. An initial assertion
incorrectly expected consecutive revision IDs after an undone fixture; IDs are
intentionally not recycled. The replacement assertion verifies exact Undo
transactions and native content. A subsequent render comparison exposed a
non-repeatable two-pixel, one-colour-level difference after scene/camera
reconstruction. The oracle now forces the existing complete GPU upload in the
same View, keeping camera/viewport/helpers unchanged and retaining exact pixel
equality plus independent complete-scene normal comparisons. It verifies the
upload counter actually advances. The full five-language suite passes:
`flexibility-fixed-camera-oracle-gui-1208/`, 15.653 s. The two-pixel mismatch was
not accepted by relaxing the colour tolerance.

### Additional copy-only packet review

The detailed review of 26 changed cached packets separates added measured-area
metadata from actual coordinate/identity changes. In `box-cross-branch` all 32
old displayed Point identities remain at exactly the same coordinates; eight
aliases are added. In `tilted-cone-with-bends` all 52 old Points remain exactly
unchanged and four aliases are added. Every newly canonical edge endpoint has a
matching Point identity in the rebuilt packet. Native topology identity sets
were also unchanged in the converter's comparison. The three GP10 imported
Parts' tessellation changes and remaining dependent FORM/insertion checks still
need their final review before source/factory promotion.

## Localization review

The Family ownership, angular unwrapping and existing helper-visibility checks
add no UI text. Existing mechanism GUI coverage exercised cs/en/de/fr/ru. Any
translation-grip status texts are translated in all five catalogs. The complete
runtime translation contract passed in a private desktop:
`build/verification/grip-localization-1208/`, 27.402 s. Spatial core and definition
data structures add no exposed UI text. Development documentation is English.

The current Part-format runtime translation contract also passes in all five
languages: `flexibility-current-localization-1208/`, 18.171 s. Its first attempt
used old root factory assets and rejected their Part format; the successful run
uses the contract's existing `ZIMA_TEST_FACTORY_CONFIG` override pointing at the
converted private factory copy. The new confirmation/Tree status reuses the
existing translated preparation-failure and shared second-OK messages.

## Flexible Part inputs in spatial mechanisms

The current Assembly schema is now 56 / envelope 42. A mechanism owns explicit
occurrence/Part-definition/input/joint identities and a signed dimensionless
ratio. Part inputs remain relative to the construction coordinate: millimetres
for a sliding joint, degrees for a rotary joint. A Part's bounds intersect the
joint bounds before preparing the transmission, including coupled followers
and negative ratios. Two occurrences of one Part have separate evaluators.
This is a coordinate association, not an automatic spring-end attachment solver
or a general closed spatial linkage solver. Planar mechanisms do not yet accept
these flexible input associations.

`flexible-spatial-persistence-native-1208.log` passes independent native vertex
equations, repeated-instance isolation, rotary/linear limits, both ratio signs,
coupled follower input, exact Reset/checkpoint, rejected source/bindings,
save/reopen/rehydration, Undo/Redo and rollback after an invalid unbounded axial
deformation. `flexible-checkpoint-regression-1208.log` passes the transmission
matrix and verifies allocation-free checkpoint reuse and safe rejection of a
moved-from checkpoint. `flexible-source-snapshots-native-1208.log` passes the
existing confirmation matrix plus authoritative open unsaved sources,
immutable calculated-buffer sharing, hydrated/cold sources, repeated-source
reuse, edit/Undo invalidation, file-change idle checks and opening a previously
closed source. There are no filesystem checks during pointer frames and no
material calculation during source preparation.

`flexible-format-family-regression-1208.log` passes the existing complete native
Family suite with the new schema. Additional per-variant unresolved flexible
binding ownership checks pass in `flexible-binding-family-native-1208.log`.
Copy-only current Assembly templates are in
`build/verification/assembly56-templates-1208/`; their actual New Document GUI
gates pass in `assembly56-new-document-mm-1208/` (45.367 s) and
`assembly56-new-document-in-1208/` (43.539 s), using the converted private
factory stage and all five languages. The source factory templates and
protected user documents have not been overwritten.

The mechanism Properties table and source resolution are implemented, including
seven UI keys in cs/en/de/fr/ru. The View now has a combined deformation/rigid
path with independent occurrence bounds and refreshed smooth-edge normals.
The controller composes flexible Bodies in their construction frames, then
uses the occurrence palette for rigid motion. Its original scene is retained
for exit; source/scene publication guards retire obsolete preparation. A failed
display update restores the last published native pose.

The first combined
curved-body test exposed a material-edge mismatch: the View removes parameter
seams, whereas the new deformation packet retained them. The Part adapter now
uses the existing ordinary seam/transition display predicates and preserves
the corresponding deformation sample offsets. Native BRep/identities remain
unchanged. The expanded Body regression passes in
`flexible-visible-edges-native-1208.log`. The complete View regression passes
in `combined-full-view-regression-1208/` (15.530 s), including the 40 combined
deformation/rigid frames, existing rigid mechanism cases and 50 curved frames
with repeated/nested/passive sources, textures, decals and clipping.

`flexible-mechanism-authoring-gui-1208e/` passes in all five languages
(20.720 s): actual Properties controls, Cancel/OK/reopen, Undo/Redo, two
independent occurrences of one Part, positive/negative ratios, actual mouse
gestures, exact native stops, Escape and ordinary-mode restoration. The fixed
support is hidden but its authored references remain available. No source
document changes, material calculation or full scene GPU upload occurs during
these gestures. `flexible-hidden-support-native-1208.log` separately verifies
each hidden member and independent articulated marker equations.

The initial GUI stop check compared screen angles with native angles while a
previous test had left the camera tilted. The corrected test sets an explicit
face-on camera, checks the native coordinate to 1e-10 rad, and independently
checks the displayed handle with a bound derived from float projection precision.
This changes no modeling tolerance. The zero-duration orientation animation
does not reliably replace that previous camera in this fixture; that separate
camera behavior has not been changed here.

`flexible-mechanism-localization-1208/` passes the complete runtime translation
contract in cs/en/de/fr/ru (17.512 s), including the current factory Part schema.
The added flexible-input UI keys are present in all five catalogs. Additional
Properties resizing, lost-definition identity, source-edit invalidation and
explicit preparation after repair pass in `flexible-mechanism-lifecycle-gui-1208b/`
(21.473 s, all five languages). The dialog no longer falsely marks a hidden
support as missing. Nonzero adopted-phase bounds and rollback of an earlier
already-deformed occurrence after a later input fails pass in
`flexible-phase-rollback-native-1208c.log`.

## Current robot and interaction regression

`robot-current-format-1208/native-motion.log` passes all three real GP10 joints,
60 moves and 720 independent marker equations with schema 56. The original
Assembly hash remains unchanged; only the private copies are converted.
`robot-current-mechanism-gui-1208/` passes 12 actual gestures including the middle
joint, Escape/Reset, mode visibility and native/buffer immutability (10.580 s).
Preparation/frame readback was 111.111 ms, input/readback median 12.920 ms and
maximum 16.704 ms; these are private-desktop observations, not OS presentation.
`robot-current-placement-gui-1208/` passes the ordinary placement joint matrix
and fixed signed steps (42.420 s).

`robot-current-removal-gui-1208c/` passes real Tree confirmation No/Yes, full
operation activity, Undo/Redo and native reopen (20.942 s). Accepted removal
took 1767.970 ms and invoked no material calculation. The existing contract
requires removing an occurrence's own placement rows before deleting it. The
private terminal occurrence was released through ordinary `component.set`;
earlier unmodified-robot attempts were correctly rejected. The removal policy
has not been weakened. This is not a same-fixture baseline speedup comparison.

`current-bounded-grips-gui-1208/` passes angular and linear grip limits, both
plane sides, private Properties/OK/Cancel/Escape, Undo/Redo and native reopen
(11.396 s). `current-mechanism-modes-gui-1208/` passes five languages,
Light/Dark/Light, spatial definition authoring and 15 planar/nested/slider
interaction cases (68.965 s). Linux remains unverified.

## Independent GP10 native archive comparison

Part 2: both input solids are valid, 816 faces, and both native Boolean
differences have zero volume. Part 3: both inputs are valid, 2037 faces, but
both Boolean differences are themselves invalid; their volumes cannot establish
equivalence. Input volume differs by approximately 2e-9 mm3, maximum per-face
area difference is 1.13e-10 mm2, face bounds differ by at most 1.14e-13 mm and
centres by at most 6.05e-12 mm. The old boundary physical-property cache also
contains zero values, so the aggregate history-property comparison needs
separate interpretation rather than a blanket PASS.

`robot-brep-token-comparison-1208.json` compares the complete final native BRep
archives independently of tessellation. Parts 3 and 4 retain the same token
count and all nonnumeric topology tokens; the largest changed numeric token is
2.22e-16. Part 2's maximum changed numeric token is 2.33e-10, accompanied by the
valid zero-volume Boolean evidence. Earlier history boundary archives differ
in cache storage (some are empty after regeneration); the token report does not
claim equivalence for those empty entries. This review does not modify either
source. Remaining factory insertion/dependency and protected-project copy gates
still block release completion.

## Flexible Family ownership and hidden supports

Flexible Part input edits now use the existing owning Family transaction. Each
evaluated variant retains its own definition/input identities and limits; editing
a member does not publish those limits into the generic or a sibling. Evaluation
and explicit regeneration refresh availability against the current native Body.
An absent Body retains the definition and last valid frame for repair, and cannot
prepare motion. Restoring that same Body repairs the input without rebinding IDs.

`flexible-family-native-1208.log` passes creation and editing, absent Body
retention/repair, per-variant limits, open/closed authoritative source snapshots,
owning Undo/Redo, native Family save/reopen and restored stops. Metadata-only
input edits perform zero material calculations. The complete Family suite also
passes (`current-family_table-1208.log`). Existing cross-Part placement and
dependency suites pass with the private current templates
(`current-external_placement_workspace-1208b.log`,
`current-document_dependency-1208b.log`). Their first invocation correctly
rejected the still-unconverted root template; no product fallback was added.

Planar motion now resolves hidden immediate supports through a private reference
carrier, matching spatial preparation. It never changes display visibility or
suppression. `current-planar_motion-1208.log` passes the existing 2,304 poses and
adds 256 hidden-support moves across all four members, point/axis supports,
both branches, both scales and both spatial frames. Independent circle equations,
hidden display, immutable document state and rejection of suppressed members pass.
No material calculations occur during these moves. These native tests ran beside
other checks; their diagnostic times are not isolated performance measurements.

`flexible-family-hidden-gui-1208c/` passes the complete five-language GUI matrix,
including actual dragging with a hidden flexible occurrence. The hidden input
still limits the joint to its native stop without becoming visible. Returning to
Assembly restores the exact ordinary scene; Undo restores the original native
definition. Part Body visibility is an editing-view state, distinct from Assembly
occurrence visibility. The added GUI case confirms the existing Assembly material
contract, retained flexibility, stops and restoration when that Body is hidden in
the Part view. A previous incorrect test expectation was corrected; the product
does not redefine Body visibility. Runtime was 32.950 s alongside other checks,
not an isolated performance measurement.

## Factory format publication and dependent checks

The independent packet audit covers all 755 changed final factory packets. All
differences are classified: calculation algorithm identifiers, explicit false
import-validity defaults, calculated face-area metadata, and 243 previously absent
native intermediate snapshots materialized by cold history calculation. The last
category is additional derived data, not a claim that two previously existing
intermediate solids were compared. No unexplained final geometry/reference fields
remain. The other 806 tracked factory Part packets were exact matches. Each asset
also has converter evidence for unchanged authored definitions, native reference
identities and exact current-format save/readback.

`current-sheet_form_definition-1208.log`,
`current-sheet_form_command-1208b.log` and
`current-sheet_form_geometry-1208b.log` pass native FORM role/history checks,
repeated edits, dependent references, Pattern/Mirror, Drawing symbols, Unbend,
Undo/Redo and persistence. The command matrix initially overflowed Windows' default
1 MiB stack. Its main frame is 291 KiB; the captured failure is `_alloca_probe`
entering `PartDocument::kernel_operations` from native deserialization. Giving
this combined test the same 8 MiB reserve as the application resolves the failure;
the complete matrix passes. No geometry algorithm or assertion was relaxed.

`current-factory-form-gui-1208/` passes actual insertion, exact face selection,
planar rotation, rollback, unchanged OK, replacement, Cancel, Undo/Redo and native
reopen using the converted factory Ventilation Window. The outward factory corner
also passes its independent Cut/thickness/Bend-trim/Fuse comparison in
`current-factory-corner-native-1208.log`.

The 1,561 tracked factory Part-based assets and two Assembly templates are now
promoted locally from the verified stage. Original hashes and independent backup
hashes were checked before replacement; the per-file journal is
`build/verification/factory-promotion-1208.jsonl`. No untracked user library was
changed. Twelve current regression fixtures are similarly promoted; the Linux
parity fixture retains its calculated native packet without recalculation.
Historical fixtures remain unchanged. Converted box, cone and twisted-profile
fixtures pass their independent Bend, sheet-state and twisted-sheet suites.
`current-native_documents-1208c.log` and
`current-document_operations-1208c.log` pass native templates, Unicode/CJK I/O,
hydration, nested references, save snapshots, failed writes and history behavior.
Earlier runs against unconverted or incomplete private fixture directories failed
as expected; no product compatibility fallback was introduced.

## Protected Toyota copies

The first protected Toyota cold-converter run exceeded its 900 s limit on the
Skeleton. This remains a failed/incomplete cold-regeneration gate. A separate
copy-only route retains the calculated packet, verifies exact current-format
readback, and passes ordinary explicit Workspace open/regenerate/save/close for
the Skeleton (88.192 s), G92 Part (121.473 s) and Assembly (38.932 s). The private
Python Assembly writer initially omitted the required shared-cache envelope;
that verification-script error was corrected in a new copy, retaining the failed
copy for diagnosis. The product loader was unchanged.

`toyota-current-format-gui-1208/` passes opening and rendering the complete copied
Assembly (66,409 triangles). Exact archive comparison before/after Workspace
regeneration confirms unchanged final native BRep, native bindings, display
geometry, points and axes for both Parts. The Skeleton's original-reference
packet is also exact. The G92 original-reference differences are confined to
6,341 derived `measured_area` fields becoming deferred. Aggregate physical
properties were recomputed: Skeleton volume changes by approximately 0.107 mm3
out of 22,882,677 mm3 despite the identical native BRep. These are not claims of
byte equality for complete history/property caches or equivalence to unrecovered
historical Toyota geometry. Protected original hashes remain unchanged; no
original project files were replaced. Native Linux execution remains unverified.

Commit, packaged-runtime validation and public release are still pending.

## GP10 imported STEP movement and dependent cut

The current user Part-4 was copied after its 12:20 save into
`build/verification/robot-part4-move-1208/`; the original was not edited.
The baseline `import.set` reproduced `Exact history reference boundary was not
calculated` when changing the import's XZ placement offset from -875 to -870 mm.
Diagnostics identified missing exact boundary coverage for the downstream
Sketch's `step:edge:#126936` reference.

The freshly evaluated standalone import reused its operand result and bypassed
the normal publication path. The correction publishes the requested exact
authored references and their coverage with that reused operand packet, without
a second tessellation. The shared placement solver and file format are unchanged.

`import-history-fix-native-1208.log` passes the existing STEP/IGES/STL contracts
and eight exact boundary edge/face publication checks: four translations in
each output policy, including native save/reload between movements. The first
test draft compared Body-local output with world output and was corrected to
compare Body-local equations. Each policy starts with a cold previous packet.

`part4-move-gui-1208b/` passes actual Properties offset editing, first OK and
native save with no retained calculation errors. First OK took 10.118 s during
this isolated verification run. The empty rollback input before the first
import is intentional; the fixture was corrected not to demand a preceding
solid at this boundary.

`movement-matrix.json` passes three successive offsets (-870, -880, -875 mm),
exact B-spline pole translation and stable reference identity, unchanged-OK
revision checks, Undo/Redo, save/reopen, and explicit regeneration. The native
hole profile remains fixed to its authored origin. Concurrent GUI tests make
the later matrix timings unsuitable for performance comparisons.

`first-placement-arm-green-1208b/` passes actual rotation-handle picking and
dragging during initial component Properties with an armed reference cell,
draft isolation, Cancel/OK, Undo/Redo, reopening and partial translation states.
The handle length is doubled in screen coordinates. `dimension-layout-1208.log`
passes the native layout and actual View drag contracts.

`part4-origin-gui-1208b/` measures Default Origin at 235 ms with zero Body
calculations on a private Part-4 fixture whose placement references were cleared.
Properties opening took 3198 ms. This does not yet explain the user's much
longer interactive wait or establish a speedup.

`external-center-native-1208.log` passes the existing conic center equations,
576 Distance/X/Y variants, repeated edits/drags, constraint states, readonly
sources, and native persistence. Actual STEP GUI picking reproduces the center
being offered in ordinary selection but excluded in Universal Dimension.
The Universal Dimension support inventory omitted derived exact center IDs.
The exact user STEP center now passes ordinary and Universal Dimension picking
in `part4-center-gui-1208c/`. The general distance and horizontal reverse-order
GUI checks pass creation, three value edits and drags, Undo/Redo and native
reopen. `external-centers-dimension-gui-1208d/` passes all 36 mouse scenarios
in 90.694 s: four conic kinds, the existing three C/equality/snapping scenarios,
and Distance/X/Y in both selection orders. The dimension scenarios verify
independent equations, readonly sources, selected sides, three successive value
edits/drags, Undo/Redo and native save/reopen.
The GUI fixture must inspect the private Sketch draft before OK, rather than
expect Save to commit pending Properties edits. Its first X/Y assertion also
compared the signed initial dimension with the normalized magnitude written by
the value editor. The corrected test enters and compares magnitudes and checks
the actual native point's selected side independently; no solver change was made.
The earlier failing fixture results remain recorded, not silently counted as
passes. Native/reference/lock/fully-constrained variants are covered by the native
matrix; the added GUI distance matrix uses underconstrained native circle centers
and exact external supports. Downstream trimming is not exercised by this GUI
addition. No claim of exhaustive Sketcher coverage is made.

The return-to-original geometry comparison is exact for native BRep, topology
bindings, Body compounds, volume and surface area. See
`robot-part4-move-1208/returned-geometry-comparison.json`.

No new product text is introduced by these fixes. The existing five-language
catalog/UI contract passes in `robot-fixes-translations-1208/`. Native Linux
execution remains unverified.

At 12:51:55 the verified GUI/CLI snapshot in `robot-fixes-ready-1208/` was promoted
to the normal `build/cpp-windows-release` runtime after observing no running
normal GUI/CLI process. Runtime DLLs matched the candidate byte for byte;
promoted executable hashes match the frozen manifest. The ordinary root
`zima-cad.bat` is unchanged. The previous executables are backed up in
`dev-runtime-robot-fixes-backup-20261208-125155/`. The immediately following
rebuilds changed verification code only, not the promoted robot product fix.
The separately requested origin normalization action is recorded in
`../IMPORTED_GEOMETRY_ORIGIN_NORMALIZATION_PLAN.md` and remains future work.

## Focused mechanism commands (2026-12-08)

The user approved splitting everyday authoring into Ground component, Rigid
connection, Revolute joint and Sliding joint, with whole-mechanism management
kept separate. All four commands reuse `MechanismDefinitionDialog`, its shared
internal Properties presentation, reference controls and guarded native metadata
commit. Creation and later editing share the focused presentation. The manager
retains membership, construction-constraint policies, drives, couplings and
flexibility; these controls are hidden in the individual commands.

Ground component shows one replaceable component and its independent inspection
eye. Rigid connection shows its two supports; multiple preselected components
create explicit connections to the current primary component in one transaction.
Only those new connections appear in the batch review selector. Joint commands
show their supports, coordinate and limits. Pending edits remain private; no-op
OK uses the existing equality guard. No geometry algorithm, native format or
shared container-placement contract is changed.

The existing five shared action keys have updated translations in Czech,
English, German, French and Russian. `mechanism-focused-translations-1208/`
passes source coverage, catalog parity, placeholders and the five-language UI
contract in 18.451 s.

The independent anchor inspection failure was reproduced in
`mechanism-inspection-gui-1208d/`. An immediate root occurrence's `parent()` is
`nullopt`, while the inspection path expected an optional empty path. Normalize
that absence to the empty root for this inspection's owner check, also used by
direct-partner selection. This does not change `InstancePath` or placement.

`mechanism-focused-gui-1208a/` caught the test's previous toolbar ordering; its
expected list was updated to the approved Ground/Rigid/Revolute/Sliding order.
`mechanism-focused-gui-1208b/` passes in 125.768 s: five languages, focused
controls and titles, preselection, batch rigid creation/Cancel/Undo/Redo/reopen,
individual anchor/joint no-op Properties, exact native motion checks, direct
partner selection, root/nested ownership, source replacement and ordinary
mechanism management. There are zero Body calculations in the authoring and
inspection checks. Forty complete command openings on the small four-component
fixture took 32.8412–57.4088 ms; this is not a large-robot performance claim.
The captured Czech Ground/Rigid/Revolute dialogs were visually inspected.

Final verification additionally exercises actual Ctrl-click batch selection,
anchor replacement and Cancel, and all three relative orientation basis vectors
of a rigid partner. Its final result and runtime deployment are recorded below.
Native Linux execution remains unverified.

`mechanism-focused-gui-1208c/` passes this final matrix in 128.869 s in all five
languages. Forty measured command openings took 30.8023–57.8389 ms on the same
small fixture. Final Czech rigid-connection and French sliding-joint captures
were visually inspected; labels and controls fit the internal window.

At 13:17:10 the verified GUI was promoted to the ordinary local runtime after
checking that no normal GUI process was running and that every candidate DLL
matched the corresponding installed dependency. The installed GUI SHA-256 is
`ADA6C2E7F615E1263F466A5B6A6E08FE25DAFDD8695D6C050C4C9367CB004DA1`.
The frozen artifact and full dependency manifest are in
`build/verification/mechanism-focused-ready-1208/`; the previous robot-fix GUI
is retained in `dev-runtime-mechanism-focused-backup-20261208-131710/`.
The CLI and root `zima-cad.bat` are unchanged. This is a local development
deployment, not a published portable release.
