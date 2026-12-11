# Stabilization and Mechanics follow-up, 2026-12-11

## Agreed sequence

The user approved the following work and requested a verified commit and push to
`main`, followed by a Windows GitHub release after the complete list is finished.
File edits and removal of verified unnecessary ZIMA-CAD build/test directories
are authorized. Preserve project models, user settings, unrelated changes and
the active development launcher.

1. Reproduce and repair the reported Skeleton hang. The user confirmed that the
   triggering action edited a dimension in the owned Sketch of **Tažení 001**,
   inside Properties. The screenshot reached 318 seconds. Investigate on an
   isolated native copy; do not overwrite the working project.
2. Provide actual thread geometry through the requested thread checkboxes,
   including external threads and threaded holes. Retain the lightweight
   representation when unchecked and verify editing, persistence and Undo/Redo.
3. Add source Part/subassembly **Parameters** to the Assembly component context
   menu, including selection in the View. Reuse the shared parameter dialog and
   preserve source ownership, the displayed Assembly and explicit regeneration.
4. Diagnose the console AI: the reported symptom is no response or a long wait.
   Verify request completion, timeouts, cancellation and visible failure states.
5. Complete these Mechanics gear additions, all explicitly approved by the user:
   - herringbone gearing;
   - hypoid gear pairs;
   - internal helical gearing;
   - curved-tooth bevel gearing;
   - a rack generator.

## Current investigation

Evidence is being collected in `build/verification/skeleton-hang-1211`.
`source.json` identifies the read-only original and the copied native fixture.
The GUI probe selects the exact feature and dimension instead of the last
extrusion in the model. A Properties-only mode isolates the reported interaction
from the view-only edit and Save paths. The user subsequently identified 25 mm
as the probable edited value. The owned-Sketch round trip and changed OK at
25 mm now pass in the isolated GUI fixture.

Preliminary observations are not acceptance results: a CLI Sketch dimension
edit without body calculation took about 0.39 seconds; a View-only edit from
60 to 69 mm took about 33.86 seconds, recalculating the 26 operations downstream
of the unchanged eight-operation prefix. A subsequent Save sampled inside OCCT
volume integration and was stopped with the isolated test process. The original
318-second Properties case has not yet been reproduced or fixed. A real owned
Sketch round trip with the 30 mm depth changed to 31 mm passed without saving:
the Sketch value edit took 0.163 seconds and return to Properties 1.280 seconds.
Changed OK took 69.074 seconds: 26 operations were calculated in the first pass,
16 in a second pass after reference/frame changes, and none in the final settling
pass. This is measured latency, not an accepted optimization or proof that the
original hang is repaired. A concurrent compiler may affect these timings.

Console verification now covers streamed public replies, authoritative final
text, inactivity timeout, cancellation and unchanged local command approval.
The native contract passed; the live read-only integration completed in 8.38
seconds. The reported service stall was not reproduced. The change exposes
incoming partial replies and renews the timeout on actual provider activity.
It does not promise faster remote inference.

The Assembly Parameters GUI fixture found a separate existing crash when a
source subassembly was closed. A separated annotation layer dereferenced a
retired native source despite the material snapshot remaining unchanged. The
availability proof now rejects reuse in this case and selects the full native
scene path. The isolated GUI fixture now passes for a nested Part from the Tree and a
subassembly from the View, including Cancel/OK, source ownership, unchanged
Assembly scene/calculation count, Undo/Redo and native persistence.

## Scope gates

Hypoid arithmetic, bounded surface patches and native tests already exist, but
the complete trimmed solids, rotation/contact validation and product command do
not. Reuse `HYPOID_GEAR_RESEARCH.md` and the shared gear implementation. A plausible
display shape is insufficient acceptance for a conjugate gear pair.

On 2026-12-11 the user explicitly approved extending the native format for
modeled threads and the five gear kinds, with versioned conversion from version
9, cosmetic defaults for old threads, affected factory asset/start template
updates and verification. The user subsequently confirmed deletion of the
ZE0176-TOYOTA-G92K1X project and excluded it from this verification. Opening must not overwrite originals; only
explicit Save writes the new format. The shared placement solver remains
protected.

Each completed change needs relevant native/GUI checks, all five UI languages,
geometry/reference and Undo/Redo verification, measured performance where relevant,
and explicit reporting of unavailable Linux verification. Release packaging must
use the exact verified committed source and the repository-owned pipeline.

## Measured calculation changes

The directly dependent placement is now prepared from its current source prefix
before calculating the downstream material. The existing placement solver and
full convergence verification are unchanged. The optimization has conservative
single-Body/one-row-per-operation eligibility guards; complex histories retain
the established path.

For the copied Skeleton, displayed depth 30 -> 25 mm gave 54.0081 s with the
previous scheduling and 33.8745 s with prefix preparation. Native definitions,
reference packets, shape fingerprint, volume, centroid, bounds and topology
counts were exactly equal; the final B-Rep was valid. The old path calculated
26 + 16 operations; the prepared path calculated 10 + 16. The GUI round trip
subsequently passed with changed OK at 35.491 s and Sketch return at 1.3655 s.
This remains substantial latency; it does not establish a reproduction or a
complete explanation of the originally reported 318-second wait.

The native scheduling regression covers 12 successive combinations of 0/35 degree
Body rotation, both reference flips, and depths 15/8/12, including exact native
and reference equality, unchanged authored sides, Undo/Redo and native reopen.
It reduces actual kernel operation attempts from seven to five in that fixture.

A separate error-recovery defect replayed every preceding valid operation after
each failed row. Recovery now keeps a private executable-history proof with the
failed material operation suppressed, while public boundaries retain authored
fingerprints and diagnostics. Two separated failures with independent following
features pass exact geometry/area, persistence and subsequent repair checks.
The complete history-deletion and recovery contracts, Body reference commands,
modeling confirmation and Assembly annotation-cache contracts also pass. The
history-deletion test now uses the application's 8 MiB Windows stack: its existing
missing-profile fixture exhausted the default 1 MiB stack independently of the
new recovery test.

A sequential comparison of existing Boolean scheduling on the same prepared
Skeleton gave 35.4986 s forced serial and 33.9679 s forced parallel. This is one
pair, not a statistically established speedup. The normal implementation already
enables OCCT parallel Booleans for sufficiently large topology. Further parallel
work must target measured independent work, preserve deterministic reference
identity and be verified end to end.

No new user-visible text is introduced by these calculation changes. The
Assembly Parameters action reuses the existing localized action/dialog. Final
all-language GUI/catalog checks and Linux verification remain outstanding.

## Modeled thread implementation in progress

The bounded screw-surface prototype now constructs closed, valid internal and
external metric and rounded Whitworth profiles in both hands. An independent
axial-profile volume integral agrees to relative error below 2e-10 for all eight
cases, including a non-integral turn count. Eight shapes took 1.544 s together.
Face identities follow authored profile roles and pitch periods through sewing.
The material Cut, runout, termination, document persistence and UI integration
are not accepted yet; these prototype results do not mark the thread feature
complete.

The user confirmed that the protected ZE0176-TOYOTA-G92K1X directory was
intentionally deleted and explicitly excluded it from this task. Do not restore
or search for it further. The remaining Skeleton is inspected and tested only
through the recorded isolated copy; no current project file is rewritten.

The user clarified that modeled threads primarily serve plastic 3D printing,
not the user's own construction workflow. Keep this a practical checkbox option;
do not expand the task into manufacturing tolerances or additional thread tools.

The external Shaft Thread, Opening and legacy Hole command contracts now pass
mode changes, both hands, unchanged confirmation without calculation or Undo,
Undo/Redo, native save/reopen and independent regeneration. Published-v9 and
previous-format Part opening retains cosmetic defaults and leaves source bytes
unchanged. Evidence: `build/verification/modeled-thread-1211/commands1.log`.
The actual GUI fixture passes draft changes, Cancel, unchanged/changed OK,
Undo/Redo and all five checkbox translations for all three commands
(`modeled-thread-ui1-1211`, 15.765 s for the complete fixture). The full translation
catalog/dialog contract also passes (`modeled-thread-translations-1211`, 23.188 s).

Runout verification found silent Boolean failures despite B-Rep validity. Exact
rational cone representation fixes the analytic cone/helicoid intersection;
separate axial intervals avoid a rounded-thread Common incorrectly returning an
empty shape. Empty intermediate thread material is now rejected. The screw
surface uses bounded degree-nine intervals at the same 1e-8 mm surface tolerance;
existing gear callers retain their previous default. The descending external
cone remains analytic; converting that particular surface caused a silent loss
of rounded-profile material. Internal cones and ascending external cones use the
exact rational representation. The native matrix now passes all eight basic
profiles, sixteen runout cases, four rotated oblique terminations, independent
radius/volume checks and cache identity checks (`kernel-final3.log`). The command
matrix also passes (`commands-final3.log`). The final GUI rerun passed in 13.641 s
(`modeled-thread-ui-final3-1211`), with the same three-command/five-language scope.
Factory asset conversion and start-template GUI verification remain release gates.
These edits are not installed into the user's runtime.

## Herringbone implementation in progress

Reuse the external gear's bounded transverse profile and native blank/Cut/Pattern
hierarchy. The two opposite constant-helical portions meet at the actual width
midpoint, including unequal positive/negative widths. Phase remains anchored to
the authored reference plane. Half identities extend the original curve/point
ancestry; no center cap or invented internal material boundary is added.
The command consumes the existing placement and Properties lifecycle. Draft
previews use the same motion law without OCCT; only explicit OK/regeneration
calculates the solid. Native analytic-contact/volume/persistence and GUI lifecycle
checks are in progress. The six native solid cases now pass both hands, shifted
width midpoints and rotated placement, with analytic flank contacts, independent
volume, save/reopen and cold reference identities. Complete case times were
11.425–16.584 s, including checking, Save and cold regeneration; these are not
isolated OK timings (`herringbone-native1-1211.log`). The GUI lifecycle now passes
creation, whole-Origin/numeric placement, draft/Cancel, unchanged OK without
calculation, hand/width edits, Undo/Redo, save, regeneration and five languages
(`herringbone-ui2-1211`, 17.516 s overall, 3.753 s creation OK). The first GUI run
identified a stale command label after language switching; updating that action
does not rebuild toolbars or publish a scene. This is not an installed build.

## Internal helical implementation in progress

The new explicit kind uses normal module/pressure angle and normal profile-shift
coefficients. The transverse dimensions satisfy `mt = mn/cos(beta)` and
`tan(alpha_t) = tan(alpha_n)/cos(beta)`; see the
[KHK normal-system calculation, Table 4.9](https://d2t1xqejof9utc.cloudfront.net/files/227482/gear_guide1.pdf?1634738312=#page=23).
The pinion-cutter envelope retains its authored circular corner in the transverse
section. Its UI explicitly names that radius divided by normal module; it is not
silently treated as a normal-section circular corner. This defines a helical
shaper cutter, not a reconstruction of a particular manufactured tool's relief.
The root is its exact kinematic envelope, bounded by the existing interval method.

The 16 header-level cases pass independent base-circle/normal-line equations,
normal/transverse pitch relations, root-circle envelope velocities, bounded
curve samples and the exact existing spur limit (`internal-helical-profile-1211.log`).
An old spur kind with nonzero helix is still rejected. Internal pair helices have
the same hand, as described in the
[GearEngineer manual, section 3.9](https://www.gwj.de/fileadmin/dokumente_web/gwj/GearEngineerHandb_en.pdf#page=156).
Four native solid cases now pass both hands, widths 7/3 and 0/10, rotated placement,
analytic cutter-envelope points, independent integrated volume, save/reopen and
cold face/edge identity checks (`internal-helical-native1-1211.log`, 43.990–46.291 s
per complete fixture including Save and cold regeneration). The 30/60 pair passes
17 rotation positions for each hand with zero measured common volume; deliberately
reversing the pinion hand creates interference and is detected
(`internal-helical-pair1-1211.log`, 194.879/120.190 s including construction and
intersections). These discrete checks are not a proof over all parameter ranges.

GUI creation, pair calculation, whole-Origin/numeric placement, draft/Cancel,
unchanged OK, edits, Undo/Redo, regeneration, persistence, failed confirmation and
five-language labels pass (`internal-helical-ui2-1211`, 44.125 s overall). An initial
link and GUI failure exposed old app objects whose timestamps were newer than
copied headers. Rebuilding the affected consumers corrected that verification
build. Subsequent staging compares content and writes changed files with fresh
timestamps. The final immutable release still requires its complete build gates.

## Straight rack implementation in progress

The rack has a centred length along local X, a pitch line at Y=0, material below
its teeth, and authored positive/negative extrusion widths along Z. Normal module,
pressure angle, tooth count, dedendum, circular root radius, tip shortening,
tooth thinning and base thickness define exact native line/arc geometry.
It uses one owned native Sketch and ordinary Extrusion rather than repeated
Boolean cuts. No rotary pitch circle or rotation axis is invented for the rack.
Its Properties consumes the existing placement and confirmation lifecycle;
previews use the authored section without a solid calculation. Six native cases
pass exact flank/root checks, independently integrated area, solid volume,
rotated placement, save/reopen and stable reference identities
(`rack-native1-1211.log`). Complete cases take 0.120–1.233 s for 2, 9 and 20 teeth,
with sharp and rounded roots. The 8-tooth rack/20-tooth pinion fixture passes
17 positions over one pitch with zero Common volume; moving the pinion 0.5 mm
too close is detected (`rack-pair1-1211.log`, 6.145 s including construction).
These are discrete cases, not a proof over all parameter ranges.

GUI creation, whole-Origin/numeric placement, draft/Cancel, unchanged OK,
tooth/root/width edits, Undo/Redo, save, regeneration, failed confirmation and
five-language action/field labels pass (`rack-ui1-1211`, 6.156 s overall,
0.211 s creation OK). The saved screenshot was inspected. The native hierarchy
already uses an ordinary Sketch and Extrusion; a separate rack Explode action
has not been implemented. Existing Keyway/Pulley Explode actions do not imply
that capability for a gear.

## Remaining verification, 2026-12-11 evening

Component Parameters now also passes unchanged OK (Undo still reaches the
preceding real edit) and five-language Tree/View context actions without scene
publication or material calculation (`component-parameters7-1211`, 8.531 s).
The context action uses the existing live Qt translation key. An incorrectly
invoked run without the Console verification selector ran unrelated startup
tests and failed on their long Unicode temporary path; it is not acceptance of
the component-parameter checks.

Copy-only native-format conversion examined all 1,561 selected Part-based factory
assets: 1,559 passed and two independently modified
ISO4018 screws have compact cached prefixes without exact material shapes.
The offline additive audit now explicitly reports those unavailable prefix
properties while still checking saved references and final exact material.
It then rejects a final reference-contract difference in the M10 screw; that
failure is not waived. Originals remain unchanged and no converted assets have
been installed. All five independently modified library files were also tested
from their committed HEAD counterparts, with successful conversions and unchanged
working originals (`native84-committed-assets-1211/report.json`). The pending
working variants must be preserved; those committed conversions do not validate
or authorize overwriting their edits.

The six converted Part/Skeleton/Tool start templates also passed actual New
Document creation in isolated GUI runs, in all five languages and both unit
systems (`t84mm`, 56.453 s; `t84in`, 61.703 s). These check Body activation and
command availability as well as native loading. Localization coverage passes
for all 6,090 catalog keys and 5,622 source call sites, including placeholder
parity (`mechanics-catalogs-1211.json`). The rebuilt complete translation-dialog
contract passes (`mechanics-translations-1211`, 16.907 s, executable SHA-256
`390714d5f147edfde84299cd74d630d5b6b093d28fcf2a74f390f3818374cc44`).

The initial hypoid prototype produced closed BReps but 8.52–20.66 mm3 of pair
interference. Twelve self-interference faults identified its ruled pinion caps
as invalid finite end boundaries: equal cutter azimuths do not lie in the same
normal section. An initial six-surface split also failed because the approximate
root coincided with the temporary operand boundary. Neither failure was waived.

The corrected construction trims six bounded generating surfaces against exact
normal-section width boundaries. Its temporary annular operand extends below
the root; the selected tooth/space cell must not retain this temporary interior
face. Pinion teeth join a root core; wheel spaces subtract from the blank.
No ruled caps, relaxed precision or fallback geometry remain in this path.
Interval bounds prove endpoint coverage and that the flank mouth lies above the
addendum. Sixteen finite-domain cases pass 7,200 independent width equations
(maximum residual 8.53e-14 mm). The explicit spiral-bevel family is the
perpendicular-axis, zero-offset specialization; ordinary hypoid inputs still
require a positive offset.

Kernel tests pass both members of both families, right-hand centred and
left-hand placed one-sided widths (`face-milled-bevel-kernel1-1211.log`,
`face-milled-hypoid-kernel1-1211.log`). They check one valid solid including
self-interference, 12–18 independent flank/material-side witnesses per case,
semantic reference ownership, unchanged-input cache reuse and cold regeneration
of each centred pinion. Maximum measured flank error is 6.90e-7 mm against the
explicit 0.00025 mm surface budget. Fixture times include property/witness
analysis and the pinion's additional cold calculation, and were measured while
the application was compiling; they are not interactive latency claims.

Corrected prototype pairs have maximum sampled overlap 2.54e-5 mm3 (hypoid)
and 6.00e-8 mm3 (spiral bevel), but those probes do not yet constitute final
native pair acceptance. Draft, persistence, complete-pair negative controls and
GUI lifecycle checks for the integrated commands are pending. Nothing has been
installed into the user's runtime or released.

The user clarified that herringbone gears must stay symmetric about their
placed local XY plane. The authoring UI now has one total-width field; both
width aliases update equal halves and respect family locks. Native preparation
rejects an asymmetric resolved definition. The low-level generic double-helix
law remains unchanged. Six native cases now pass both helix signs, total widths
10/14 mm, rotated placement, exact flank witnesses, width aliases/family locks,
save/reopen and cold regeneration (`herringbone-centered-native1-1211.log`,
11.17–13.65 s per complete fixture). The GUI lifecycle also passes creation,
whole-Origin/numeric placement, draft and edit Cancel, unchanged OK, total-width
edit, Undo/Redo, save, regeneration and five-language action/angle labels
(`herringbone-centered-ui1-1211`, 24.047 s overall, creation OK 5.079 s).
Its executable SHA-256 is
`3b964aa21d31f0ea5de2b48d6e50047006939177916b6f7747e009269664ce1f`;
the result screenshot was inspected. The subsequently added explicit translated
width-label assertion and complete-pair test remain pending. Only total width
is exposed as a new writable Family/Relations input; half widths remain derived.

The 64 material libraries use their separate existing format and pass the
material-library contract (`native84-material-tests-1211.exe`); they are not
Part payload conversion candidates.

## Integrated face-milled acceptance and revised herringbone scope

The integrated face-milled draft checks pass eight family/member/hand cases
without material calculation (`face-milled-drafts1-1211.log`). Native creation,
cached persistence, unchanged OK, Undo/Redo and shared failed-confirmation
checks pass both members of both families (`face-milled-bevel-native2-1211.log`,
`face-milled-hypoid-native2-1211.log`). The first native run exposed a missing
persisted green centreline in the generated Revolution Sketch; using the
existing Sketch centreline setter fixed that authoring defect. The bevel pinion
also passes cold regeneration with stable reference identities.

Final native pair tests cover 17 rolling phases and a deliberately incorrect
phase. Maximum sampled intersection volumes are 0.000111932 mm3 for the hypoid
pair (budget 0.00259817 mm3) and 9.23856e-8 mm3 for spiral bevel (budget
0.0008 mm3). Incorrect phases produce 3.35774 and 16.0638 mm3 respectively
(`face-milled-pairs-native1-1211.log`). These are finite sampling checks within
explicit numerical budgets, not proof of load capacity or zero exact error.

Both application fixtures pass creation, whole-Origin/numeric placement,
draft/edit Cancel, unchanged/changed OK, Undo/Redo, explicit regeneration,
native Save, failed confirmation and five-language labels. Bevel opening took
193 ms, creation 36.528 s and changed OK 38.304 s; hypoid opening took 179 ms,
creation 130.626 s and changed OK 139.228 s. These timings were measured with
other verification/build work running and expose remaining calculation cost;
they do not establish acceptable interactive geometry performance. Evidence:
`face-milled-bevel-ui1-1211`, `face-milled-hypoid-ui1-1211`, executable SHA-256
`fba17a2b5a2214e191508933c9b35bcf5c6ec566ce7aa2b18df86c4e6b89f112`.

The user subsequently rejected the sharp opposite-helix junction as the new
herringbone deliverable. Accepted scope is now a continuous centre produced by
CNC end/form milling, with an optional central relief groove. Earlier herringbone
tests remain evidence only for that ideal double-helix model and its lifecycle.
Manufacturing acceptance, tool-envelope trimming and paired centre clearance
remain open; see [the research record](../HERRINGBONE_MANUFACTURING_RESEARCH.md).
No release or runtime installation has been performed.

The optional central groove is now an authored eight-edge meridian and ordinary
Revolution blank. Both opposite helices cut that blank while the shaft core
remains continuous. Four native cases pass positive/negative 25-degree helices,
2/4 mm groove widths, rotated placement, independent exact volume equations,
midplane inside/outside witnesses, cached save/reopen, unchanged OK, Undo/Redo,
invalid-width rejection and one cold reference-identity replay
(`herringbone-groove-native2-1211.log`; full fixtures 13.38–24.29 s).
The isolated GUI fixture passes actual checkbox/edit behaviour, private drafts,
Origin placement, total-width/hand/groove edits, persistence, history and all
five language labels (`herringbone-groove-ui1-1211`, 29.953 s overall; creation
7.085 s). Its screenshot was inspected. Application SHA-256:
`7b8f5ba78e5d5998ed2a5609d9e78b4dee01e183c901a5a9a06c0a3ae7bf47bd`.
Catalog validation passes 6,129 keys and 5,656 source calls in all five languages
(`herringbone-groove-catalogs-1211.json`). Actual cutter runout sizing remains a
separate manufacturing check; these tests verify the authored groove geometry.

The underlying ideal 20/40 double-helix pair also passes all 17 rolling phases
with zero measured intersection, and the deliberately incorrect phase yields
76.0127 mm3 (`herringbone-pair-native1-1211.log`, 40.780 s). This establishes
the unchanged helical portions' baseline, not the new continuous centre.

Zero cutter-corner radius now has a dedicated kernel matrix and CTest entry.
Both members of both face-milled families pass valid connected solids,
18 independent working-flank/material-side witnesses, reference identities,
unchanged cache reuse, and cold replay of each pinion
(`face-milled-zero-corner-kernel1-1211.log`). Maximum measured flank error is
9.94e-7 mm. Full fixtures take 256.470/148.543 s for the hypoid pair and
104.728/86.213 s for spiral bevel, with other research running concurrently.
These are complete fixture costs, including duplicate pinion regeneration,
not pure command timings. This test-only change introduces no user-visible
text; localization review therefore requires no catalog changes.

## Final continuous herringbone and physical-analysis acceptance

The continuous herringbone implementation now uses the three-pass CNC form-tool
envelope described in [the manufacturing record](../HERRINGBONE_MANUFACTURING_RESEARCH.md).
The earlier sharp double-helix junction is not its implementation. The separate
groove option retains the existing opposite-helix construction. Both modes are
centred on the placed local XY plane and expose a single total face width.

Analytic tool/contact and material-side witnesses, periodic BRep construction,
17 actual product-pair rolling phases with an incorrect-phase negative control,
adjacent-sector self-interference, draft ownership, native persistence, cold
reference identity and failed-confirmation tests pass. See the linked record
for numerical budgets, tested parameters and limitations. Centre finishing
relief is an authored machining parameter, not an automatically certified
pairing rule; the 35-degree insufficient-relief case remains a negative control.
Tool-holder accessibility, machine setup, strength and a global whole-gear
self-interference run are not certified by these finite checks.

The final application fixtures pass actual creation/editing controls, placement,
Cancel, unchanged OK without material calculation or an Undo transaction,
changed OK, Undo/Redo, regeneration, Save, unresolved confirmation and all five
languages. Continuous opening takes 187 ms, creation 16.016 s and changed OK
16.007 s; groove opening takes 183 ms, creation 12.111 s and changed OK 6.475 s.
Complete fixtures take 119.406/32.453 s respectively. These are local timings
under concurrent verification, not a general performance guarantee. Both
result screenshots were inspected. Evidence: `cnc-herringbone-ui2-1211` and
`herringbone-groove-ui2-1211`, executable SHA-256
`d99afafb9dee9c72976db5ac95f1eeacc743c146aa9e591156e6d9f1f6c88df5`.
An earlier GUI fixture failed because its language-loop baseline preceded the
new intentional failure/Undo test; resetting that test baseline fixed it.

The existing exact span-aware physical integrator now schedules at most four
independent domains concurrently, retaining serial result accumulation and the
same integration tolerances. Three real BRep comparisons have bit-exact volume,
centroid and complete inertia tensors, unchanged serialized geometry, and
physical-analysis times of 22.575 to 6.439 s, 64.772 to 22.346 s, and 27.393 to
7.408 s (`spline-span-properties1-1211.log`). Existing Body properties, Save
properties, Loft and all modeled-thread kernel cases pass on the final code
(`span-regression-*-1211.log`). Existing spur, six helical and three internal
gear fixtures pass after the shared cylindrical-profile extraction; the valid
helical/internal logs have the `helical2` and `internal2` suffixes. Earlier
single-argument PowerShell splatting accidentally repeated the default spur
test and is not accepted as helical/internal evidence.

Final localization coverage passes 6,135 keys and 5,660 source translation
calls in cs/en/de/fr/ru (`mechanics-final-catalogs-1211.json`). Linux execution
remains unverified on this Windows host. These results precede the separate
immutable-source Windows packaging and publication gates.

## Release-gate correction: complete Sheet branch context

The first immutable-source candidate was rejected by the mandatory common-parent
Sheet branch test. The edited-placement prefix optimization also admitted Sheet
material operations. Truncating their history at one consumer lost the complete
branch ownership context, so a Bend extension edit reported unresolved placement.
The optimization now excludes histories containing `sheet_material` operations;
those histories retain their established full-context calculation. This is a
scheduling eligibility correction, not a change to the shared placement solver,
references, numerical tolerances or native format. No UI text changed.

The original unmodified common-parent regression now passes its repeated Bend
extension edits and 36 attachment variants (27.33 s). Its GUI contract passes
(60.56 s), as do model-calculation and edited-placement-input contracts (6.05 /
2.64 s). The latter still proves fewer material evaluations with identical native
definitions, exact references and volume over repeated edits, both sides and
rotated placement, including Undo/Redo and save/reopen.
Evidence: `branch-context-regressions-1212.log`, four tests passed.

The actual Skeleton owned-Sketch edit to 25 mm also passes after this guard:
changed OK takes 34.203 s and the complete isolated GUI fixture 64.177 s
(`skeleton-branch-guard-1212`). Executable SHA-256:
`578fc664f0101af57d5f78a54bb35f69365e20a12162847d74942ec57d7816c2`.
The original 318-second stall remains unreproduced. The rejected candidate log
and Sheet gate log are retained as `release-1101-candidate-rejected-branch.log`
and `release-1101-sheet-rejected-branch.log`. Full immutable-source distribution
acceptance must be repeated with this correction before publication.
