# Large Assembly Drawing performance and interaction checks

## Scope and implementation

The requested operations are initial view insertion, placement, Properties and
zoom on a large Assembly Drawing. Sheet-format changes and a linear dimension
between a cylinder's upper rim and another Assembly occurrence are separate
regression checks. No native document format, mathematical tolerance or shared
container-placement contract changes are involved.

Published projected edges and triangles use immutable shared storage. Drawing
copies, Undo snapshots and renderer caches retain their owners instead of copying
the complete projection or keeping raw allocation addresses. Geometry replacement
invalidates the bounds/depth caches. Placement and its Properties reuse the same
prepared projection. Finishing the operation reuses its private source workspace
only after checking the live source generations and captured native file bytes.
Annotation preparation reuses those validated native sources; ordinary callers
without the capture retain fresh loading. Projection lookup keys borrow immutable
input strings for the duration of one call. Views without section markers no
longer build an unused obstacle list from every projected edge during each paint.

## Measured user-visible operations

Windows native GPU harness, private desktop, unchanged copy of `POKUS.asmz`,
1,570,767 triangles and 462,958 projected edges. The source Assembly is already
open; setup time is outside the insertion measurement. Times include Qt event
processing and painting. No source document is saved. These are representative
individual runs, not universal latency promises.

| Operation | Baseline | Optimized candidate |
| --- | ---: | ---: |
| Insert action to placement preview | 34.526 s | 25.282 s |
| Move placement preview | 269.7 ms | 0.61 ms |
| Placement click to Properties | 5.131 s | 64 ms |
| New view OK | 150.543 s | 5.011 s |
| Zoom, 12 successive wheel steps | approximately 0.55–0.68 s | 2.7–10.5 ms |
| Existing view Properties | not recorded in this baseline summary | 51 ms |
| Unchanged OK | 2.333 s | 5.3 ms |

Initial preparation remains significant: approximately 9.9 s refreshes the
private native source graph, followed by roughly 4.7 s to assemble its viewer
packet. This work has not been eliminated. Unchanged OK creates no history entry;
zoom preserves the complete projected geometry, depths, measurement packet and
reference identities. Baseline and final optimized placement/before/after PNG
files are byte-identical, including the temporary-key allocation optimization.

## Sheet format

The native command check and actual GUI selector check cover all 25 transitions
among A4, A3, A2, A1 and A0 using the embedded factory frame. The GUI also changes
the format through Sheet Properties. Frame variant, paper dimensions, title-block
right anchor, existing view geometry and revision behavior are checked without
reloading the frame. The native check covers Undo/Redo and save/reopen.

## Cylinder rim to Assembly edge

The fixture uses separately authored native Parts and distinct Assembly
occurrences. Eighteen actual GUI pairs cover top and oblique views and the user's
90-degree side view, where the cylinder axis is vertical and its upper circle
projects to a straight segment. Both selection orders are exercised. Top/oblique
cases cover center and both tangent sides; the edge-on case covers the center,
the projected line and automatic dimension type. A directional tangent across
an edge-on circle has no unique contact and is not substituted for its line.

The side-view vertical dimension independently measures `6 - 3 = 3 mm`.
Checks verify linear type, exact values and orientation, native occurrence
references, two text-drag actions, Undo/Redo and native save/reopen. The source
Part revisions remain unchanged. The reported malformed presentation was not
reproduced in these configurations; this is not a claim about every user model.

## Verification state

Detailed logs, executable hashes and private-desktop results are under
`build/verification/drawing-*-1211`. The full large-Assembly baseline comparison
passed: every projected edge and triangle (including depths and occurrence
references), measurement geometry, model annotations and all BOM row fields match.
The 2,153,079,666-byte derived baseline Drawing was subsequently removed to reclaim
disk space; its SHA-256 was
`457d43b0bfdaef314d8326326076e9f3ba8f92a0313cd61eeb56f847d892c225`.

Nine native checks passed: Drawing view commands, Drawing commands, document
contracts, dimension commands, measurement picking, annotations, sections,
thread drawings and DXF commands. Thirteen GUI groups passed: ordinary placement,
measurements, details, breaks, Show/Erase, balloons, source picker, view controls,
rotational dimensions, parallel dimensions, clearances, format changes and the
cylinder-rim/edge matrix. The GUI runner supplies the authored Drawing libraries
and Czech settings required by existing fixtures. The dimensioned-view drag
fixture now selects the view before dragging its interior, following the existing
ordinary-selection contract; no drag assertion was removed.

Break-editor verification exposed an additional sizing defect: queued shared
dialog fitting restored the original fixed height after the editor calculated
its A4 preview aspect. The editor now supplies that calculated initial size to
the existing shared layout implementation. Its original aspect, resizing,
reference entry, endpoint/segment drags, dimensions, OK/Cancel, projection
inheritance, PDF/DXF and five-language light/dark checks passed.

The layout contract requires the Windows GPU backend and the bundled ISO font;
its complete run passed after the runner supplied both. An earlier offscreen
run and a run without the bundled font were invalid environments for that check.

The Workspace contract also passed, including companion Drawing copies, source
identity remapping, unsaved state, unchanged originals and collision rejection.
The main application's Drawing workspace check passed before and after installing
the development executable. Its stale plural Settings-tab expectation was updated
to the existing singular tab title; the same original assertion failed in the
published 1002 executable.

An additional broad command-host suite is not included in the passing checks.
It expects 331 commands, while both published 1002 and this candidate expose the
same 332-command catalog. A diagnostic run correcting that count also reached a
legacy box-volume fixture failure. No command-host test or production modeling
behavior was changed for this Drawing task; the broad suite remains unverified.

Localization review: production changes introduce no user-visible strings.
The full five-language GUI translation contract passed.
Catalog validation passed for 6,048 keys and 5,589 source translation calls,
including matching formatting placeholders and complete language coverage.
Linux execution has not been verified in this Windows session; production code
remains shared C++.

## Local development delivery

The normal repository-root `zima-cad.bat` resolves to the newly built development
runtime in `build/cpp-windows-release/command-audit-runtime`. GUI SHA-256:
`5016d694c8a6ca5747e6524bede61f55b19ff18cd1cdb2edd32f7989d12b6ea0`.
CLI and updater were copied from the same build and checked after copying.
The previous local executables are backed up. A private-desktop Drawing workspace
check passed using the installed executable, not only the build-directory copy.

This is a local development build based on 2026121002, with `source_modified=true`
and `commit=unknown` because the isolated source directory is not a Git checkout.
The release packager's immutable-commit override was removed before compiling it.
No new official Windows archive or release was published for this Drawing change.
