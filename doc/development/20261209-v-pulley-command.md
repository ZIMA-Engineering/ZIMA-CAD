# V-belt pulley command and Part format extension

Status: implemented and verified locally on Windows; not released. The finite
acceptance evidence and remaining coverage limits are recorded below.

The user authorized the transmission generator and versioned native extension
on 2026-12-09. See `20261209-v-pulley-inputs.md` for the nominal catalogue
dimensions and source provenance. The generator supports SPZ, SPA, SPB and SPC
single-belt grooves. It does not imply a manufacturing tolerance specification,
strength check or belt-life certification. Banded-belt grooves are a different
catalogue convention. A zero bore diameter creates a solid centre.

## Geometry and ownership

One `MechVPulley` history feature owns the four generator inputs and an exact
private meridian Sketch. It creates material through the existing 360-degree
Revolution kernel request. The profile uses semantic point/edge IDs; editing
diameter or groove count preserves the IDs of surviving authored elements.
The local shaft axis is +Z, the first end face is at Z=0, and width follows
groove pitch/count and catalogue edge distance. There are no generated sibling
Sketches or independently editable children.

The command consumes the ordinary container placement solver and reference
controls, including whole-Origin entry and FRONT/TOP orientation. It does not
change their equations or contracts. Body-local input and construction references
are prepared through the existing direct mechanics-feature lifecycle.

Authored preview wires use the nominal meridian and sampled display rings.
They never calculate material. Pitch references are exact rational circles,
one per groove, with stable groove-index keys; their display samples are not
the contact geometry. The rotation axis is an exact analytic axis.

## Command lifecycle

Creation retains a valid existing input scene where the established command
path permits it. Editing first installs the preceding history boundary. Both
use `PrimitivePropertiesDialog`, with the same private parameter panel and
shared placement controls. Parameter/reference changes publish preview wires
and dimensions only. Inspection and ordinary selection use the same authored
preview source. Single selection does not expose dimensions.

OK resolves the private section, calculates the ordinary material operation,
and commits once. Unchanged OK exits before calculation or a transaction.
Cancel restores the input without a document edit. Shared failed-confirmation
handling retains an invalid definition only on an unchanged second OK, keeping
its last valid section/frame where one exists. Explicit regeneration refreshes
the section from its actual parameters and references.

Datum diameter, bore diameter and groove count are writable Family Table
parameters. Width, outside diameter and groove angle are derived. All numeric
slots have persistent semantic dimension IDs and use the shared value locks.

## Versioned conversion

Published v9 files use Part INI 59 / payload 82. The pulley extension writes
Part INI 60 / payload 83. Assembly and Drawing formats do not change in this
step. `PartFormatConversion` maps each supported input version explicitly.
The original definition fingerprint and calculated packet are checked before
conversion. The 82-to-83 converter initializes absent pulley data on existing
features without replacing their definitions, IDs, selected sides or frames.
The input file is never rewritten by Open; Save writes the current format.
Unknown future formats and pulley data falsely labelled as format 82 fail.

The immutable fixtures in `cpp/tests/fixtures/native-v9` come byte-for-byte from
published release 2026120901. Their manifest records source paths, commit,
lengths and hashes. They must never be regenerated with the new implementation.

Before release, regenerate and save affected factory/start documents using the
new code, check semantic equivalence, and test actual New commands from the
updated templates. Opening v9 fixtures, saving/reopening the conversion and
retaining calculated packets are separate checks. Test the protected ZE0176
project only on its verified backup copies; no original replacement is
authorized. Its pre-v9 files are not newly claimed to be supported by this
extension; record any existing unsupported-format result explicitly.

## Acceptance matrix

- Native BRep validity, independent volume and material probes for all four
  profiles, both groove-angle ranges, multiple grooves, solid/bored variants,
  moved/rotated frames, repeated edits, save/reopen and Undo/Redo.
- Reference placement/replacement/loss/repair, last valid frame retention,
  failed confirmation, ordinary selection and dimension editing in the GUI.
- Family variants, numeric locks, dependent features, nested active Parts and
  Drawing annotations, including unchanged source documents.
- Five-language UI and actual start-template creation; factory conversion.
- Complete operation timings and calculation/publication counts. Mathematical
  preparation timing alone does not establish interactive performance.
- Windows acceptance before runtime publication. Linux verification remains a
  separately reported gap until run on Linux.

## Verification progress, 2026-12-09

The initial native suite passed 32 solid cases across the four profiles, both
angle ranges, one/three grooves, solid/bored centres and nonidentity frames.
It checked independent BRep mass/material probes, repeated diameter changes,
stable section identities, save/reopen, regeneration, Undo/Redo, no-op commits,
reference loss/repair, numeric locks and failed-confirmation transactions.
The initial GUI suite passed creation, whole-Origin placement, preview/Cancel,
ordinary selection and double-click inspection, repeated dimension edits,
unchanged OK and Undo/Redo in all five languages. The expanded native run also
passed three persisted Family variants, six cold Drawing projections with model
annotations, exact pitch-circle radius/plane/tangent equations and repeated
groove-count edits. It retained every surviving section-point identity. Drawing
projection and Family readback performed no material calculation and left the
generic source unchanged. Evidence: `build/verification/pulley-expanded-native-1209.log`.

The expanded GUI run passed in 34.223 s. In every language it exercised three
individual plane references and their offset, Light/Dark appearance changes,
failed creation/editing with first-OK privacy, unchanged second-OK persistence,
changed-input acknowledgement invalidation, Cancel, Undo/Redo and repair. An
additional run included source editing inside a transformed two-level Assembly,
passive context, unchanged camera on Cancel, Undo/Redo and saved Part ownership;
it passed in 41.803 s while factory verification ran concurrently. These are
finite synthetic-fixture observations, not large-Assembly speed claims. Evidence:
`build/verification/pulley-expanded-gui-1209` and
`build/verification/pulley-nested-gui-1209`. The Czech Properties screenshot was
visually inspected. The downstream Boolean-cut check also passed: a through-hole
at an offset of 30 mm retained its authored definition after successive pulley
diameter edits. Independent volume subtraction and inside/outside material probes
passed before and after Undo/Redo, native readback and explicit regeneration.
Evidence: `build/verification/pulley-dependent-native-1209.log`.

The factory converter compares against the retained source packet. Intermediate
packets intentionally store only demanded references. Full-history evaluation
can add unused references there, so additive-format conversion reuses the
existing `pattern_asset_contract_error` projection of intermediate identities.
Every saved reference and its exact curve/point data still must match; mass
properties and the final packet remain strict comparisons. The existing negative
comparison tests passed (changed/removed saved references, changed prefix mass,
and added final geometry are rejected). No topology or placement migration is
enabled for this additive extension.

The first formerly blocked M8x40 bolt passed with six intermediate addition
counts `[0, 6, 1, 364, 168, 168]`, unchanged final volume
`2765.6789645187823 mm³` and area `1509.3417835119617 mm²`.
Evidence: `build/verification/pulley-prefix-probe-1209/bolt.json`.
The first stage passed all 1,702 native `config` assets, then rejected a website
example at Part format 58. There are thirteen such pre-v9 website examples;
they remain outside the approved compatibility scope and are recorded explicitly,
without header promotion or source replacement. The three v9 spring website
examples are included in the conversion, for 1,705 supported assets overall.

The compression-spring file retains exact intermediate BReps but defers their
mass/area fields. Comparing their stored zero scalars with freshly integrated
properties was an incorrect audit baseline. The additive converter now reuses
`analyze_retained_native_baseline`, already used by the Pattern conversion:
it measures only the original saved BRep, preserving that independent oracle.
The strict reference, mass and final-geometry comparisons remain unchanged.
The compression-spring probe passed with final volume
`1584.1235127820328 mm³`; evidence is in
`build/verification/pulley-spring-probe-1209/compression.json`.

The first full stage in `build/verification/pulley-factory-final-1209` stopped
on a path-guard failure with two concurrent workers; the transient resolved
paths were not recorded, so its precise cause is unconfirmed. The
converter now creates a validated relative output directory before resolving
its final path and reports all paths on guard failure. The formerly failing
angle-section asset passed separately in `pulley-path-probe-1209`. This is an
audit-tool change; the original assets remain untouched.

Two spring examples retain entirely deferred intermediate material packets in
their validated `zima-final-body-result-v2` cache. The default zero properties
in those packets are not measured empty solids. The additive audit identifies
only intermediate packets without a BRep, material mesh, bindings, material
outputs, nonzero properties or solid presence, then records their indices in
`source_omitted_material_prefixes`. It still compares all saved references and
the complete final result strictly. It does not claim independent mass
comparison for omitted material. Negative checks reject known intermediate
mass changes, saved-material misclassification and changed final mass.
The extension-eye and leaf probes passed, with final volumes
`624.5462976216083 mm³` and `7840 mm³`; evidence is in
`build/verification/pulley-deferred-probe-1209`.

The fresh complete conversion in `build/verification/pulley-factory-v2-1209`
passed all 1,705 selected assets in 846.6 s, writing 1,025,536,838 bytes into an
isolated stage. Its inventory includes 1,549 Parts, 142 Drawings, two Assemblies,
one frame, one title block and ten symbols. It combines 1,702 native `config`
assets with the three supported website springs; the three unchanged `.toolz`
files are outside this Part-format conversion. Thirteen pre-v9 website examples
remain explicitly excluded and unchanged. Five source assets have omitted
intermediate material: BridgeLance, DimpledHole and VentilationWindow prefix 0,
leaf prefixes 0/1 and extension-eye prefixes 0/1/2/3. Their final material and
all saved intermediate references passed the strict comparison.

The separate consumer check passed all 1,705 files in 246.423 s: native dependency
loading and Drawing regeneration against the untouched original sources, exact
annotations and measurement references, native readback and repeatability.
No additional measurement references were introduced. This is native integration
verification, separate from GUI checks. The installer then verified all source,
stage, executable and template-GUI hashes and installed exactly those 1,705
assets. The thirteen excluded pre-v9 examples remain unchanged. The installation
receipt is `build/verification/pulley-factory-v2-1209/installation.json`.

The first dependency pass checked all 1,705 files in 220.133 s: 1,637 passed,
and 68 Drawings required investigation. Sixty-two failures compared historical
Section Sketch/Body labels with the labels refreshed from their source Part.
`DrawingProjection` deliberately refreshes those source-owned Section packets.
The audit now compares every refreshed label against an independent refresh
from the untouched original Part, while ignoring only these labels in the
historical Drawing comparison. Section geometry, IDs, side and Body-map keys
remain strict; negative comparison cases cover all four distinctions.

The remaining six failures are the base and five localized NTW-M08 Drawings.
Their cached historical Bend-axis annotations already become unresolved when
refreshing from the untouched original Part. The Drawing source deliberately
offers current material-state bend lines instead of the original folded axis.
The conversion audit records these pre-existing unresolved annotations and
requires identical identity, value, visibility, layout and resolution status
against the untouched-source refresh. It still rejects any newly unresolved
annotation introduced by conversion. This is a known source-data limitation,
not a claim that the historical annotations were repaired. Installed Drawing
assets are native read/write conversions preserving their stored definitions;
the separately regenerated Drawing output is only consumer evidence.

The full factory conversion used converter SHA-256
`964bd0766430ca7e4d12361d7a07512131c92584b99dae46fd6f896b8d0feed4`, retained as
`command-audit-runtime/zima_additive_factory_baseline_1209.exe`. Consumer-audit
changes do not alter its evidence: dependency reports record the converter and
consumer-checker hashes separately. Application geometry code did not change
during this audit correction. The first dependency result is retained in
`pulley-factory-v2-1209/consumer-verification/report-first.json`.
The final report records twelve pre-existing unresolved annotation occurrences
across the six NTW-M08 Drawings; it records no newly unresolved annotation.

Actual New Part and New Assembly commands passed against the staged start
templates, including active editing context and command availability, in 2.888 s.
Evidence: `build/verification/pulley-templates-gui-1209`. Localization validation
passed all five catalogs (6,035 keys and 5,568 source translation calls), recorded
in `build/verification/pulley-acceptance-localization-1209.json`.

The dependent File Manager audit found a stale metadata-only header check
accepting Part 57 / Assembly 39 but rejecting the already released v9 headers
and the new Part header. It now reuses the supported Part-version mapping and
recognizes Assembly 42, while retaining the previously supported metadata-only
headers. This does not add model loading or conversion for pre-v9 documents.
Unknown future headers remain rejected. The focused native parameter-inspection
suite passed against full current Part/Assembly/library loads and immutable v9
Part fixtures, with exact Unicode/localized/empty/long values, large cache-line
boundaries and unchanged source bytes. The real File Manager GUI suite passed
in 13.328 s, including native editing, five-language library parameters, open
unsaved-document authority, tabs and CAD/browser switching. Evidence:
`build/verification/pulley-metadata-inspection-1209.log` and
`build/verification/pulley-metadata-filemanager-gui-1209`. No UI text was added.
The final ordinary application/CLI/native-contract build and runtime deployment
passed after factory readers released the DLLs, without deployment warnings.
The newly built document/OCCT contract suite also passed. Actual New Part and
New Assembly creation then passed again in 3.377 s against the staged templates
with the final application hash recorded in
`build/verification/pulley-delivery-templates-gui-1209/results.json`.
Build evidence: `build/verification/pulley-final-deployment-build-1209.log`;
native contracts: `build/verification/pulley-final-contract-tests-1209.log`.

The converted Ventilation Window FORM passed the real View reference picker,
private preview/Cancel, positioning/rotation, confirmed insertion, rollback,
unchanged OK, definition replacement, Undo/Redo and save/reopen. The fixture
compared the previewed and confirmed frames/reference identities and the signed
material extent. It completed in 63.841 s while full factory conversion was
running; its explicit insertion took 1.514 s. These are fixture observations,
not a general FORM speed claim. Evidence:
`build/verification/pulley-form-gui-1209`, using the separately staged converted
`VentilationWindow.prtz` rather than the original factory file.

After installation, real GUI checks against the working factory files passed:
native title block (11.565 s), Drawing format controls (6.030 s) and symbols
(17.005 s). These independent runs used private Windows desktops concurrently;
their elapsed times are test observations, not isolated performance claims.
They cover ordinary Body ownership/activation, Family variants, source-context
visibility in Sketch editing, insertion, Cancel, frame/title anchoring,
save/reopen, symbol Tree/View selection and all five symbol UI languages.
Evidence directories: `pulley-library-title-block-1209`,
`pulley-library-format-change-1209`, and `pulley-library-symbols-1209`, all under
`build/verification`. The normal repository BAT now honors the configured CMake
runtime output before its existing default-path fallbacks, preserving the
repository working directory and arguments. This selects the tested local
runtime while the user's already running previous executable remains untouched.
It is a local development delivery, not a new signed public release.

The protected ZE0176 project and its recoverable backups were rehashed: 172
files, 2,603,459,762 bytes, all unchanged. Both Assembly source paths resolve
within the verified backup inventory. Read/rewrite checks used only those backup
files and separate output paths; all eleven legacy documents were rejected
before output, as unsupported pre-v9 Part/Assembly/Drawing formats or legacy
`.prt`. They are not falsely reported as successful conversions. Evidence:
`build/verification/pulley-protected-project-1209/report.json`. No original or
backup was overwritten. This limitation is distinct from the version-9 fixture
conversion checks above.
