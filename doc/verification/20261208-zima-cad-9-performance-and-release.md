# ZIMA-CAD 9 performance and release preparation

Status: in progress, 2026-12-08. No release package has been accepted or published
from this work. The user's priority is measured application speed, starting with
identifier/reference handling, followed by completion of the robot presentation.
Assembly FEM and additional imported-body editing are deferred.

## Approved scope and compatibility

The user approved performance work, removal of unnecessary work, hardware use,
and research into established CAD approaches. On 2026-12-08 the user also
explicitly authorized native format changes and cleanup of obsolete ZIMA-CAD
files. Any format change still needs a concrete conversion/verification scope,
factory/start-template checks and the protected-project safeguards. This
authorization does not require a format change where a runtime-only improvement
suffices. Cleanup distinguishes generated build/test data from authored models.

The first published ZIMA-CAD 9 package establishes the native compatibility
baseline: subsequent versions must read its Parts, Assemblies and Drawings,
retaining authored definitions and reference identity. This is backward reading
compatibility, not a promise that older versions understand future features.
AGENTS.md and the distribution policy now record this requirement.

## Identifier and reference storage investigation

Persistent IDs are 32-character hexadecimal strings representing 128-bit IDs,
stored as `std::string`, not floating-point numbers. On the current MSVC build,
the string object occupies 32 bytes and a generated 32-character value reserves
48 bytes including its terminator; allocator overhead is additional. A pair of
64-bit integers would occupy 16 bytes but requires verified consumer changes.

The 600 native documents produced by the user's ZE0124 import occupy
800,337,053 bytes. An audit of outer text and decompressed cache JSON found
2,903,506 ID occurrences and 3,195 distinct IDs. Their 92,912,192 raw character
bytes are an expanded serialization statistic, not disk or process memory use.
The compressed caches expand to 1,694,123,337 bytes of JSON in this audit.

The earlier shared owner/key string experiment was rejected after complete
operation measurements; see
[the prior study](../performance/20261202-face-identity-storage.md). This work
instead investigates complete immutable triangle-reference records, indexed by
array-local 32-bit integers. Persistent IDs and native encodings remain intact.
Storage equivalence checks every metadata field and support pointer, rather than
the topology-only `FaceReference::operator==`. Mutable vector access detaches
and expands, preserving independent triangles and immutable snapshots.

The isolated prototype on actual imported Part 403 retained all 32,506 tags and
all metadata in 3,681 records. Counted payload fell from 10,401,920 to 1,307,944
bytes per tag array. On Assembly 25, display tags fell from 40,725,120 to
5,122,504 bytes; original-reference tags fell from 41,001,600 to 5,264,584 bytes.
These counts exclude allocator overhead, vector spare capacity and separately
shared supports. They are storage observations, not end-to-end speedup claims.

The candidate integrates indexed loading of existing native reference runs,
record-wise occurrence prefixing and surface transforms, and owned picking
metadata. A detached-mutation contract test passes: complete metadata, embedded
NUL identity, random access, aliased append, repeated insert/erase/resize edits,
transformed append, source lifetime and concurrent snapshot readers.
The Windows GUI/CLI integration build succeeds. Reference storage, Viewer,
Assembly and native document contracts pass. The Assembly template test was
updated to validate a nonempty identity rather than an obsolete literal ID;
its empty-content, parameters and relation checks remain intact.

A standalone instantiation of the new indexed container also passes GCC 13.1.0
(the installed MinGW toolchain), C++20 with `-Wall -Wextra -Wpedantic -Werror`
and the const random-access-range concept assertion. This is a shared-header
syntax check, not a Linux application build or runtime acceptance claim.

Evidence is in `build/verification/identifier-size-audit-1208.json`,
`identifier-memory-size-1208.log`, `compact-reference-part403.log`,
`compact-reference-assembly25.log` and `compact-reference-contract.log`.
Baseline resaving of Part 403 produces byte-identical native output, SHA-256
`cebfb50b967239835fb5c47a88eae064eab1b395419b92afdec77466108bf65c`.
The larger Assembly 44 contains 533 unique source
documents and 1,450 recursively counted occurrences, including its root.

Candidate resaving of the same Part 403 also produces the identical SHA-256
above, with exact native definition and calculated-boundary readback checks.
Those resave timings overlapped compilation and are correctness evidence only.

### Complete operation comparison, indexed candidate v1

Eight serial native Qt GUI runs used an ABBA order for each Assembly, the same
861 by 767 viewport at DPR 1.5 and the same private native source documents.
No build or other benchmark ran concurrently. Every run passed Point creation
and coordinate edits, Feature/Point Feature/Pattern opening, Cancel and the
source-tab open/return/close lifecycle. Geometry counts and the operation counts
for scene publication, GPU upload, adjacency construction, source refresh and
appearance construction match the baseline.

| Mean of two runs | Assembly 25 baseline | Indexed v1 | Assembly 44 baseline | Indexed v1 |
| --- | ---: | ---: | ---: | ---: |
| Open through first frame | 9.613 s | 8.264 s | 72.651 s | 59.123 s |
| Complete test process | 15.456 s | 13.730 s | 127.334 s | 104.651 s |
| Peak working set, decimal GB | 2.935 | 2.597 | 32.554 | 27.679 |
| Point command opening | 181 ms | 214 ms | 1183 ms | 1123 ms |
| Return to Assembly tab | 96 ms | 102 ms | 622 ms | 613 ms |
| Close source and return | 270 ms | 209 ms | 675 ms | 698 ms |

Opening improved by 14.0% and 18.6%; peak working set fell by 11.5% and 15.0%.
These are two observations per variant, not statistical precision or a blanket
application speed guarantee. Some short operations are mixed, notably the
smaller Point opening and larger close-source return. Appearance editing is a
separate remaining gate, because the earlier shared-string experiment regressed
that workflow. A follow-up removes mutable access from read-only Viewer paths;
its measurements must remain separate from this v1 comparison.

Raw evidence: `build/verification/compact-reference-abba.json`,
`compact-reference-abba-summary.json` and the eight `compact-reference-abba-*`
directories. Baseline and v1 binary hashes are retained in
`compact-reference-abba-binaries.json`.

### Viewer const-read follow-up, candidate v2

Read-only Viewer paths now retain immutable reference storage. Solid-state
display ancestry transforms complete records and leaves ordinary packets shared.
The Viewer contract checks unchanged ordinary storage and snapshot isolation of
state ancestry, in addition to picking and byte-exact shading comparisons.
Initial GUI display storage remains indexed (14,417 records for 127,266 display
triangles in Assembly 25; 181,938 for 1,670,892 in Assembly 44). The original
reference scene still expands elsewhere; this optimization does not claim that
all reference copies are eliminated.

A separate eight-run ABBA series added source Appearance preview, Cancel, OK,
unchanged OK, Assembly display refresh and Undo. Every native GUI run passed;
geometry and operation counts match. Means of two runs per variant:

| Complete operation | Assembly 25 baseline | Indexed v2 | Assembly 44 baseline | Indexed v2 |
| --- | ---: | ---: | ---: | ---: |
| Open through first frame | 7.834 s | 7.377 s | 63.694 s | 55.781 s |
| Complete extended test process | 16.072 s | 15.051 s | 122.011 s | 104.274 s |
| Peak working set, decimal GB | 3.268 | 2.804 | 32.538 | 27.154 |
| Point opening | 176 ms | 165 ms | 1158 ms | 1103 ms |
| Return to Assembly | 97 ms | 89 ms | 617 ms | 613 ms |
| Appearance reopening, median per run | 183 ms | 192 ms | 183 ms | 184 ms |
| Assembly refresh after Appearance OK | 1061 ms | 877 ms | 1253 ms | 1217 ms |
| Appearance Undo | 226 ms | 200 ms | 283 ms | 258 ms |

Large-scene total time improves by 14.5% and peak working set by 16.5% (5.38 GB).
Opening improves by 5.8% and 12.4% within this series. The baseline itself is
faster than in the v1 series, so do not compare absolute timings across those
series or claim a universal percentage. Filesystem caches, system activity and
CPU clocks are not controlled. Small differences in brief operations remain
mixed; there is no reproduced large Appearance regression.

Evidence: `compact-reference-view-abba.json`,
`compact-reference-view-abba-summary.json`,
`compact-reference-view-abba-binaries.json` and the eight corresponding GUI logs
under `build/verification`. The benchmark executable is retained as
`command-audit-runtime/zima-cad-indexed-v2.exe`.

Subsequent code review also fixed aliased `emplace_back` argument lifetime in the
new container and added exact-surface-pointer distinction to its contract. No
production path uses that emplacement method; the measured Viewer behavior is
unchanged, but the final build must pass the updated native contracts.

### Native loading profile and bounded queue follow-up

The separate v2 diagnostic `compact-reference-native-profile-44` passes with a
56.402 s first frame. Its hydration phase takes 33.484 s with four source-reader
workers and 532 unique Part/Assembly sources. The 489 Part loads accumulate
47.346 s of worker time; this is overlapping work, not 47 seconds of serial
waiting. Their reconstructed final Body packets accumulate 17.332 s and native
cache expansion 17.106 s. Part 403 alone takes 1.922 s, including 0.680 s of cache
expansion and 0.692 s of final packet reconstruction. Profiling adds diagnostic
overhead; these runs locate work and are not another A/B comparison.

The existing source reader is already bounded to four concurrent Parts. A
follow-up refills its available slots while the next requested Part is pending,
instead of letting a four-file batch drain completely. It retains the bound,
depth-first subassembly boundary, source cache, caller-thread resolver/sinks and
ordered consumption/errors. Four serial ABBA GUI runs passed with identical
geometry and reference counts. First-frame means were 57.353 s (indexed v2)
and 55.756 s (rolling queue), while whole-process means were 87.814 s and
90.431 s. The 2.8% first-frame reduction overlaps run-to-run variation and the
whole process became 3.0% slower. This does not establish a useful improvement;
the rolling-queue change was reverted. The accepted version retains v2's bounded
batch scheduling. Evidence: `source-queue-abba-1208.json`, binary hashes and
`source-queue-abba-summary-1208.json`. No extra queue speedup is claimed.

## Robot verification

The native pose matrix passes 160 successive reachable frames with independent
position/axis equations, a transformed tool frame and atomic rejection of an
unreachable target. Automatic native tests cover point coincidence, ball-joint
equations, repeated attached-point drags, angle bounds and cylindrical freedoms.

The actual seven-component, six-axis GP10 copy passes the Qt GUI test in
`build/verification/robot-pose-gui-signed-1208`: native Point creation/edit
container planes and Cancel, endpoint position dragging, six signed rotation
gestures over X/Y/Z while retaining the endpoint, Escape restoration,
Tree context Delete/Undo/Redo, save/reopen and unchanged evaluation. Motion
does not calculate material or upload replacement material buffers. Each
orientation oracle independently intersects the screen rays with the frozen
rotation plane; a screen circle is not assumed to have the same angular span
in an oblique world plane. The earlier failed assertion made that assumption.

This verifies motion, not repair of imported source solids: component
`06VX10-A00_00_part-5_1.prtz` is visibly marked as invalid imported geometry.
Its source condition must remain explicit in the presentation/release review.

## Generated build cleanup

Removed the obsolete reproducible native build directories
`C:/zcb/releases/r0401/b` and `C:/zcb/releases/0701/r/b`, after checking their
resolved paths, project cache, absence of reparse points and running processes.
Inventories and copied logs remain in `build/verification/cleanup-1208`.
Current source/builds, release source snapshots, published packages and user
models were retained. Logical removed size is 8,073,035,581 bytes; actual free
space increased by less because some generated files shared disk storage.

Also removed only generated native fixture documents from four obsolete gate
directories, retaining logs, reports and screenshots: `post-batch-factory-v1`,
`linked-format-drawing-gates-v1`, `linked-format-drawing-gates-v2` and
`post-batch-drawing-gates-v1`. The 2,669 removed files represent 3,957,784,519
logical bytes. `cleanup-1208/removed-generated-fixtures.json` records their
inventory. Authored library/user documents, current test fixtures and protected
Toyota copies remain intact. Git object storage was inspected but not deleted.

Generated object files were compressed with NTFS compression after compilation.
All 991 files (6,063,120,150 logical bytes) retained their SHA-256 values;
free disk space increased by 2,698,383,360 bytes while linking continued.
`compact-build-objects-1208.json` records the scope and hashes. No executable,
native document or source file was changed by this compression.

Inactive generated test linker maps were then archived as gzip files, with
independent decompression/SHA-256 verification before removing each original.
The first archive covers 199 maps and is inventoried in
`linker-maps-1208/194118/manifest.json`; the main GUI/CLI maps were retained.
These maps are reproducible build diagnostics, not required runtime or model data.

## Reported operations still outside these measurements

The user reported a long first STEP import, slow switching between a subassembly
and its parent, a long active-Part Sketch confirmation, and a lost placement
reference after returning from the Sketcher. Reselecting the face restored that
reference. The later Cut did affect the intended Part; its first Assembly view
did not visibly establish that outcome. These reports do not establish whether
the remaining cause is calculation, reference refresh or stale presentation.
This reference-storage comparison does not claim to resolve those reports or
to measure the original STEP import. The original STEP path was unavailable;
the actual imported native documents were used for the measured operations.

## Localization review

The reference-storage and const-read optimization adds no user-visible controls
or text and changes no persisted names. Verification messages are development
diagnostics. The final five-language catalog/UI contract passed, including
the robot controls and both start-template units.

## External architectural references

- [SOLIDWORKS lightweight components](https://help.solidworks.com/2024/english/SolidWorks/Sldworks/c_Lightweight_Components_SWassy.htm)
  describes loading a subset of component data and resolving further data when
  required. This supports investigating demand-driven work, not reducing exact
  geometry or reference capabilities.
- [Creo Assembly configuration options](https://support.ptc.com/help/creo/creo_pma/r2027/usascii/assembly/asm/Configuration_Options_for_Assembly.html)
  documents representations and on-demand data/memory controls.
- [OCCT 8 release discussion](https://github.com/Open-Cascade-SAS/OCCT/discussions/1275)
  describes avoiding map copies and improving container lookup costs.

These sources do not establish competitors' proprietary ID representations.
Any ZIMA-CAD change needs its own equivalent-output and complete-operation checks.

## Final candidate checks

The all-target Windows rebuild completes successfully after the test-build
corrections below (`indexed-final-all-build5-1208.log`). The selected native
suite passes all 16 tests, zero failures, in 108.69 seconds
(`indexed-final-native-1208.log`): reference storage/path, Viewer, Assembly,
native documents, document operations, Save properties, flexibility definitions,
Body flexibility and command behavior, spatial motion, repeated Sketch contour
dragging, placement reference assignment, mechanical spline, wrapping history
and CAM editors. These are correctness checks, not comparative timing claims.

All six final private-desktop GUI jobs pass (`post-indexed-checks-1208.json`):
four-joint automatic inference, six-axis robot pose, rigid-motion rendering,
New Document with millimetre templates, New Document with inch templates, and
the five-language translation contract. The robot pose run independently checks
all six signed X/Y/Z orientation gestures, retention of the endpoint, native
Point container creation/edit and Cancel, position drag, Escape, Tree context
Delete/Undo/Redo and native save/reopen. No material calculation or material
buffer replacement occurs during motion. The existing invalid imported source
condition remains visible and is not repaired or hidden by this work.

## Remaining release gates

Initial release input review selects 1,795 changed/new product paths, including the
previously verified native factory conversion, shared code, five-language
catalogs and the approved wordmark. Final build corrections add the affected
test sources; the final staged manifest records their exact scope.
It excludes private manufacturer models,
production backups, personal configuration and generated captures. The factory
configuration change is limited to the approved `lib/05-CAM/` relocation;
the user's working configuration must remain byte-identical.

`release-9-factory-hash-audit-1208.json` checks all 1,563 promoted factory assets:
all 1,561 Part-based files still match their verified promotion hashes. Only the
two subsequently regenerated Assembly templates differ; their current versions
passed the final New Document GUI checks in millimetres and inches. The packaging unit suite runs
16 tests: 14 pass and two are skipped (`indexed-package-unit-1208.log`).

The final all-target rebuild exposed test-build issues: the old unqualified
`mechanisms()` contour-test helper conflicted with the newly included namespace,
and the new exact-surface-pointer storage case lacked its complete type include.
Three fixtures used `std::erase_if` specifically overloaded for `std::vector`;
they now perform the same predicate removal through ranges and iterator erase.
The CAM editor test also needed the real shared resource-icon implementation,
resource collection and Qt Svg linkage. No Sketcher, placement or CAM product
algorithm or test assertion was relaxed by these build corrections.
The serial/parallel native-source fixture expands from eight to twelve unique
Parts so the longer post-subassembly run covers multiple four-slot batches.
The corresponding contracts passed; the queue experiment was subsequently
reverted for lack of convincing performance benefit.
Source whitespace checks pass. The only native-file whitespace diagnostics are
preserved CRLF lines in the byte-preserved Ventilation Window factory asset;
its verified bytes are intentionally retained.

Complete the candidate comparison and remaining affected GUI contracts; retain
only demonstrated improvements. Review the robot source condition and promote
its verified wrist definition without overwriting newer user edits. Review localization, factory assets and
start templates. Build the package from committed source, then verify native
dependency closure, archive integrity, extracted-runtime smoke and the recorded
compatibility baseline. Native Linux execution remains a separate verification
gap until it is actually run.

## Verified private robot promotion

The seven-component GP10 Assembly was promoted from the verified native GUI
output on 2026-12-08. Before replacement all 18 original files and private test
copies matched their source manifest. A hash-verified backup of the Assembly
was retained under `.local-backups/robot-wrist-20261208-201619`. All 17 source
Parts remain byte-identical. The first five occurrences, four original joints,
document identity and all 83 existing dimension identities are unchanged.
Only the two wrist attachments, endpoint Point definition, mechanism membership
and two new joints/five dimension identities change. The final Assembly SHA-256
is `508d1ed861bf3e0a2cb81c53a20f54b6884ab05ffdbf7fc77e4969866d8ae633`.
This private manufacturer model is excluded from release archives.

## Additional reproducible cleanup

Two clean, tagged, obsolete release worktrees were removed through Git after
checking their exact commits and retained tags. The redundant old staged source
files were removed only where their hashes matched the retained published source;
312 changed/generated files were preserved. The immutable Windows/source
extraction of release 2026120101 was also retired only after every removed file
matched the retained signed ZIP and that ZIP matched its recorded SHA-256.
Its root/user configuration and the complete published ZIP remain intact.
Records: `retired-release-worktrees-1208.json`,
`duplicate-release-source-cleanup-1208.json`, and
`retired-release-extraction-0101-1208.json`. No authored user models, private
browser data, protected Toyota originals or published release ZIPs were removed.

## Accepted scheduling and build identity

After reverting only the unproven rolling-queue change, the GUI/CLI and affected
native targets rebuild successfully with build identity `2026120901`. All four
repeated affected native contracts pass: Viewer, Assembly, native documents and
reference storage/path (`indexed-accepted-native-1208.log`). The previous full
16-test and six-GUI matrix remains the broader correctness evidence.

The release input audit records 1,803 changed/new/deleted paths, including both
sides of renames. The working personal configuration still matches its original
SHA-256; only the separately staged factory CAM-path update is exported.
`20261209-v9-native-baseline.json` records the exact 1,705 tracked native factory
assets, including drawings, and their format versions. It becomes a published
compatibility baseline only when the corresponding package is published.
