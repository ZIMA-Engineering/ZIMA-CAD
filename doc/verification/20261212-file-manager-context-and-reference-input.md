# File Manager contexts and exact placement input selection

## Requested behavior

Home focuses the tree on the working directory and its descendants. Choosing a
configured source shows its complete tree and keeps that root while navigating
downward. Up changes the current folder by one level and exposes the enclosing
configured source, or the filesystem volume when outside configured sources.
The current path remains visible. The actual ancestor chain is expanded and the
current folder is scrolled into view after asynchronous directory loading.

Back and Forward retain the path, tree root and source identity, including two
different contexts at the same path. Setting the working directory through the
header, folder menu or source menu focuses the initiating tab on the confirmed
directory. A global working-directory notification retains other tabs' current
folder and loaded Overview content. Permission checks still use the existing
write/protection policy, independently of the displayed tree root.

A single click selects a folder. A double click opens it in the directory tree,
automatic Overview tiles and Files table. Tree arrows retain ordinary expansion
without changing the current folder. Source shortcuts and navigation buttons
retain their explicit single-click actions. Existing HTML links retain their
browser interaction contract.

The straight-sided spline icon is a simple front outline with six teeth, rendered
through the existing theme-aware SVG resource path. The user approved its visual
appearance. No new translated UI text or persisted document fields were added.

The requested Sketcher command block now follows Interpolating Spline, in its
existing order: Trim, curve Fillet, Mirror, Offset. The shared action publisher
applies this order to the toolbar and Insert menu. Action identities, callbacks,
shortcuts and availability are unchanged. This is presentation ordering only;
no Sketcher geometry, dimension or drag implementation was modified.

## Calculation change

The workspace now supplies only exact authored placement supports to ordinary
solid-history reference resolution. It reuses `visit_part_placement_references`
and `PlacementReferenceGeometryIndex`, including Body and owned Loft frames and
Mirror/Pattern supports. Matching native geometry and reference metadata remain
intact. This changes the input packet, not placement equations, tolerances,
selected sides, the shared solver or native persistence.

Histories with implicit geometry consumers retain the existing complete-input
path: construction geometry, sections, Body operations/properties, linked or
derived Bodies, sheet branches, path patterns and unsupported feature kinds.
`ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT=1` selects the preceding full-input path
for controlled comparison using the same executable.

The read-only Skeleton input has SHA-256
`749e60969581a0b9697c0c0274f4ae4223874f00a4234e6456c6e309a2b42a16`.
Verification changes the owned Sketch depth of Tažení 001 from 30 to 25 mm at
history boundary 8. The comparison includes the complete serialized definition,
original reference identities/geometry, fingerprint, topology, optimal bounds,
volume and centroid, with independent BRep validity analysis outside the timer.

## Verification

The source snapshot, build logs and compact results are retained under
`build/verification/skeleton-next-1212`. GUI tests run on a private Windows
desktop without input to the user's application. Final results and measurements
include:

- Seven native contracts passed: edited placement input, Body reference
  commands, history reference views, multiple Bodies, failed-history recovery,
  common-parent sheet branches (36 attachment cases), and owned Loft documents.
  Placement comparison includes 12 successive edits across rotated/unrotated
  Bodies and both sides, four missing-support cases, native reopening and
  Undo/Redo. The Loft contract also exercised 96 dimension states, 144 edits and
  108 degree-of-freedom drags. This is the existing contract matrix, not a claim
  of exhaustive Sketcher coverage.
- The final standalone Skeleton calculation passed BRep validation and exact
  equality for every recorded field. Fingerprint: `c1393a4dae95c26a`; volume:
  `22787679.938257217` cubic millimetres. It retained two Body calculation passes.
- The actual Properties → owned Sketch → Properties → changed OK workflow
  passed for full and selected reference inputs in the same final executable.
  Repeated draft values remained private. The new shared Sketcher toolbar was
  exercised by this workflow; a source-order check also confirmed the unchanged
  action inventory and the relocated four-command block.
- File Manager navigation exercised actual single/double clicks in all three
  native views, source switching, Up, same-path history, hidden-folder entry,
  volume boundaries, delayed tree loading and all three working-root actions.
  Additional checks covered filters, checkbox gestures, copy/move conflicts,
  protections, source branding and the Assembly component picker.

| Final GUI measurement | Complete input | Selected input |
| --- | ---: | ---: |
| Changed OK, including publication | 37.7895 s | 28.7577 s |
| Combined reference-resolution phases | 5.736841 s | 0.096988 s |
| Complete fixture, including loading and exit | 71.505 s | 61.163 s |

This paired local run reduced changed-OK time by 9.0318 seconds (23.9%). It is a
measured example, not a universal runtime promise. Material calculation remains
the dominant cost. Raw evidence is in `skeleton-reference-{full,narrow}-clean-gui-1212`
and `skeleton-next-1212/gui-clean-comparison.json` under `build/verification`.

Localization review found no new translation keys. Coverage and placeholder
validation passed for 6,135 keys and 5,660 production translation calls across
Czech, English, German, French and Russian. Actual library labels, filters,
protection explanations and component selection were exercised in all five
languages. Linux execution is not verified by this Windows run.

Early complete-input/selected-input native timings were variable: complete input
40.9885, 32.6093 and 30.4334 seconds; selected input 35.9066, 34.6470 and 62.4232
seconds. Every result was exactly equivalent and valid, with two Body calls.
These runs do not establish a stable end-to-end speedup. Temporary diagnostic
instrumentation was subsequently removed and the original document-core source
explicitly rebuilt before final verification; it is absent from both final
executables. The earlier approximately 27-second result remains exploratory.

The broad File Manager runner exposed outdated expectations about the removed
working-directory shortcut, context pages and explicit Set Working Directory.
Those assertions now use visible folder Properties and the agreed focused-root
behavior. Its 3,000-pixel layout check needs a viewport large enough for that
fixture; native Windows verification uses `QT_SCALE_FACTOR=0.5` for this runner.
An offscreen WebEngine attempt timed out during JavaScript inspection and is not
reported as a pass. Native library-page checks subsequently passed. The focused
browser contract also passed (5.197 seconds), including HTML content, parameters,
source handling and independent tabs. It is independently selectable with
`ZIMA_VERIFY_FILE_BROWSER_ONLY`; the broad preflight and focused browser contract
were verified in separate runs.

The original reported 318-second stall has not been reproduced. Reducing the
reference-resolution work does not establish that every source of long kernel
calculations is resolved.
