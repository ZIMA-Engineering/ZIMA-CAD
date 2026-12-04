# Large Assembly navigation investigation

## Fixture and measurement

Windows Release, Qt 6.11 and OCCT 8.0.1, on the user's workstation. The source
checkout is based on `52263391c1de5ad5e8d45dbaa336a15265f1fd97` plus the current
uncommitted delivery. This is measured development evidence, not a released
performance claim or a cross-machine benchmark.

The user supplied `ZE-CAD-01/ZE0064-0000-0000.asmz`. Verification uses a private
copy under `build/verification/assembly-performance/ZE-CAD-01`, not the original
project. A SHA-256 manifest covers 235 copied native/settings files; all source
hashes were checked unchanged after the baseline. All 233 distinct component
source paths resolve inside the copy. The 20 Assembly files contain no cuts.
The original STEP was not copied or reimported. The user reported importing
with 10 mm deflection; this work does not change it or retessellate the model.

The complete displayed packet has 1,289,386 vertices, 1,228,282 triangles,
198,737 display edges and 207,094 original reference edges. The viewport is
845 by 742 logical pixels at device pixel ratio 1.5. The native project occupies
approximately 165 MiB; the directory's additional approximately 153 MiB is its
original STEP file, rather than additional native geometry.

`ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE` selects the optional native GUI benchmark.
It opens the copied Assembly through the application's normal document path,
then uses the same `MeshView::navigate_camera` entry as mouse/controller orbit.
Each sample includes the camera action, synchronous repaint and GPU completion
(`glFinish`). Framebuffer readback/comparison is outside the timing interval.
There are three warm-up frames and 12 measured 2-degree rotations per mode.
This measures completed navigation frames, not OS mouse-event latency or a
hardware-independent FPS guarantee. No other benchmark or build ran during the
measured rotation intervals. Paint phase diagnostics are enabled on both runs.

Baseline logs and six frame captures are in the private verification directory.
Opening and first frame took 322,612 ms in that run; loading is a separate,
still-unoptimized cost and is not included in the orbit samples.

| Mode | Baseline mean ms/frame | Baseline median ms/frame |
| --- | ---: | ---: |
| Shaded with edges | 313.648 | 309.051 |
| Shaded | 270.995 | 271.397 |
| Wire | 316.929 | 325.443 |

Camera mutation alone averaged 0.010–0.013 ms. Orbit made no body calculation,
base-scene publication, document change or base geometry GPU upload. Thus the
observed slowdown is presentation work, not repeated Assembly cut calculation.
The baseline paint log attributes roughly 70–90 ms/frame to annotation/plane
preparation and 150–175 ms/frame to the base annotation layer.

## Targeted change

Plane preparation now tests the edge's presentation category before allocating
an Origin reference key. Non-Origin geometry takes the identical always-visible
branch without allocating three identity strings. Point presentation rejects
the existing globally hidden categories before doing helper/reference lookups;
actual Origin markers retain the existing visibility callback and draw order.
Axis helper parent lookup is skipped only when the persisted semantic key cannot
denote that kind of helper. Projection/FEM wire and optional highlighted-axis
searches reject irrelevant edges before doing their more expensive work.

A first measured pass reduced mean frame costs to 199.036 ms (Shaded with
edges), 168.639 ms (Shaded) and 177.934 ms (Wire). Five frame comparisons were
identical; one Shaded frame differed by one channel level in three channels.
The base scene, document state and kernel/upload counts remained unchanged.

The next pass indexes annotation, plane, Sketch, 3D-curve and centerline edges
when `set_mesh` installs a packet. This is the single structural replacement
of the base mesh; transient editing edges retain their separate live path.
Only semantic classification is reused. Visibility, colours, view-dependent
annotation strokes and selection are still evaluated from their current inputs.
Original edge order and the actual packet references are preserved by indices.

That pass measured 114.457 ms (Shaded with edges), 96.006 ms (Shaded) and
114.009 ms (Wire). Five captures were identical; the last Shaded capture had
nine channels differing by one level. Opening still took 322,016 ms. The next
change avoids helper/key work for hidden topology points when none of the
existing selection, reference, preview or transient-proximity states can expose
them. The packet contains 131,111 points and 2,774 axes; their definitions and
pick targets remain intact.

These are reordered equivalent predicates and disposable presentation indices.
There is no new persisted data, calculated-geometry cache, changed tolerance,
reduced tessellation, dropped reference or
replacement of exact geometry by display samples. Existing visible helpers,
selection and command-entry behavior remain required. No user-visible text was
added; the localization review therefore requires no catalog changes.

## Acceptance status

Ten native Windows GUI/rendering regression tests passed in 89.11 seconds:
import navigation, curve presentation, Origin display, point marker colours,
Sketch midpoint presentation, source wire GPU reuse, Feature Axis highlight,
Sketch axis visibility, Assembly refresh and Assembly visibility. The curve
presentation gate changes packets and curve categories, exercises axis visibility,
and checks rendered output and picking in multiple display modes/themes. The
other gates retain the actual command, reference and camera interactions.

After the final hidden-point predicate, the five affected point/axis/midpoint/
source-wire gates passed again in 76.95 seconds. All 235 original source hashes
were rechecked unchanged.

The final hidden-point pass completed on the NVIDIA RTX PRO 5000 Blackwell
Generation Laptop GPU (OpenGL 3.3, driver 596.58):

| Mode | Baseline mean ms/frame | Final mean ms/frame | Final median ms/frame |
| --- | ---: | ---: | ---: |
| Shaded with edges | 313.648 | 82.650 | 83.002 |
| Shaded | 270.995 | 64.138 | 65.038 |
| Wire | 316.929 | 86.256 | 85.241 |

Four captures were byte-identical; the two Shaded captures had respectively four
and one channels differing by one level. Every mode retained zero base geometry
uploads, unchanged document state/base scene revision, and zero body calculations.
Opening and first frame still took 318,776 ms. Linux runtime verification remains
required on the Linux host.

## Separate zoom and camera-reference cost

Code tracing found that zoom rebuilds the entire persisted-reference packet and
spatial picking index even though only screen-constant datum helpers change size.
Ordinary model edges, points, face identities and source geometry do not depend
on zoom. Camera restoration and selected-point fit use the same rebuilding path. This is a
separate issue from orbit, measured and verified independently.

The fix retains the immutable reference packet and its spatial index.
Only the existing screen-constant plane borders/face vertices and Origin axis
display lengths are updated, directly from original coordinates and the current
scale ratio. This avoids cumulative scaling error. The small appended helper
edge/triangle tails bypass spatial culling, so their changed bounds cannot make
them disappear from picking; the established exact intersection/filter/order
logic still determines actual candidates. Packet replacement and original-face/
container selection-contract changes retain the complete rebuild.

The added acceptance checks compare ordered candidates against unindexed traversal
after moving helper tails beyond their initial bounds, and compare zoomed native
GUI references/framebuffers against a forced complete packet rebuild. Operation
counts distinguish coordinate updates from full reference-packet construction.
All nine Windows gates passed in 27.13 seconds: Viewer picking, transition-plane
picking, import navigation, Origin display, source wire GPU reuse, Feature
selection, selection filtering, Assembly refresh and Assembly visibility. The
native picker matched all 480 complete candidate lists, including 336 moving-tail
cases. The GUI gate covered 40 zoom/camera combinations across four plane cases
and two projections, matching the complete fresh candidate lists and framebuffer
(one-channel-level GPU rounding budget). Camera-only actions made zero full
reference builds; each changed selection contract and source packet did rebuild.

Before this change, three large-fixture zoom steps averaged 1,758.03 ms including
repaint/GPU completion, of which 1,692.89 ms was the synchronous camera action.
Three pans averaged 51.561 ms, with a 0.009 ms camera action. After the change,
three zooms averaged 53.667 ms including repaint/GPU completion, with only
0.570 ms in the camera action. Pan averaged 51.040 ms. Both actions made zero
base GPU uploads and zero complete reference-packet builds. The final zoom image
was byte-identical to the baseline. This is approximately 33 times faster for
the measured complete zoom steps, with unchanged geometry and reference picking.

The repeat orbit means in this run were 70.535 / 52.807 / 77.941 ms (with edges /
shaded / wire); four captures matched byte-for-byte, and each Shaded capture had
three channels differing by one level. The earlier final-pass table is retained
to show run-to-run variation rather than selecting only the fastest observation.

## Lifecycle baseline and discovered camera defect

`ZIMA_VERIFY_ASSEMBLY_NAVIGATION_WRITE_COPY` explicitly enables writes only to
the private verification copy. The benchmark invokes real context-menu actions,
Save, document tab changes and Close. Pending global-pool work is completed
before each timed action; retirement is measured separately. Thus these numbers
are isolated operation costs, not total time for a rapid consecutive workflow.

The first lifecycle run measured:

| Operation | Milliseconds |
| --- | ---: |
| Hide immediate root component | 19,204.9 |
| Show the same component | 29,933.1 |
| Save after visibility edits, including physical analysis | 210,526 |
| Unchanged Save | 151.523 |
| Open empty peer Part while the Assembly is open | 71,365.1 |
| Return to Assembly tab | 30,652.2 |

Hide/Show and Save retained the camera and expected triangle counts. The tab
restoration check then **failed**, so this run does not pass lifecycle acceptance
and did not reach later tab/close checks. The code only remembered an outgoing
camera in the existing-tab handler; opening another native document bypassed
that handler. A fix now remembers the displayed document before open/create/
close and restores the returning document after scene publication. Remembering
the displayed identity also avoids assigning an Assembly camera to an active
nested Part. The focused Windows GUI gate passed 44 visibility/tab actions in
both projections, including independent peer cameras, reopening an already open
document and closing back to the Assembly. Assembly source refresh and both
Render UI gates also passed (four tests, 58.90 seconds). The real-fixture recheck
then passed with exit status zero, including both returns to the Assembly,
the independent peer camera and closing the Assembly. Its complete costs were:

| Operation | Milliseconds |
| --- | ---: |
| Open Assembly and first frame | 246,950 |
| Hide immediate root component | 19,411.1 |
| Show the same component | 29,617.0 |
| Save after visibility edits, including physical analysis | 218,034 |
| Unchanged Save | 154.427 |
| Open empty peer Part while the Assembly is open | 70,295.4 |
| Return to Assembly tab, first / second | 31,833.8 / 30,495.2 |
| Switch to empty peer, first / second | 3,785.25 / 3,598.90 |
| Close Assembly | 26,519.7 |
| Drain remaining background retirement | 14.480 |

Both Assembly returns retained all 3,684,846 triangle indices and the exact
camera. Navigation again made zero body calculations, base geometry uploads
and complete reference builds. Zoom averaged 53.686 ms and its image was
byte-identical to the baseline. All 235 original source hashes were rechecked
unchanged after both lifecycle runs and their private-copy Saves. Logs are
`build/verification/assembly-performance/lifecycle-after.out.log` and `.err.log`.

These slow operations are separate from steady-state orbit/zoom. Visibility
and tab display still rebuild flattened scene/reference packets and GPU inputs;
they need further attribution before replacing those paths. Save additionally
validates a full Assembly scene and publishes required current physical analysis.
No validation or physical analysis has been removed on the basis of these timings.

## Redundant line-edge storage investigation

Document insertion uses nothrow movable sessions, so vector reallocation was
not identified as a history-copy defect. The lifecycle profiler instead records
large costs when replacing existing display/reference packets. Its initial
`construction references` phase includes the preceding source refresh, appearance
and Tree work; that label alone does not attribute the time to construction
geometry. Separate phase markers now identify those stages.

The GL line renderer stores both an index into `mesh.edges` and a full duplicate
`ViewerEdge` for each uploaded range. The duplicate owns coordinates and repeated
identity strings, although its consumers read only colour/ownership metadata.
Remove that second edge vector and read through the existing ordered indices.
Both ordinary upload and equal-upload packet replacement rebuild those indices;
the latter must account for inserted/removed overlay slots. No GPU coordinate,
precision, draw order or persisted reference changes. Six native Windows gates
passed in 69.67 seconds: source-wire GPU reuse, curve presentation, Feature
selection, both Render UI variants and Assembly visibility. The source-wire gate
adds 30 equal-upload versus fresh-upload framebuffer comparisons across all five
display modes, selection/unselected states and Light/Dark/Light changes. It
inserts overlays between base edges, changes colour metadata and checks zero
unnecessary uploads. The real-fixture lifecycle subsequently passed (exit zero):

| Operation | Milliseconds after duplicate-edge removal |
| --- | ---: |
| Open Assembly and first frame | 247,945 |
| Hide / Show | 16,250.7 / 28,261.5 |
| Changed / unchanged Save | 208,573 / 175.053 |
| Open empty peer | 65,177.3 |
| Return to Assembly, first / second | 29,699.9 / 32,190.8 |
| Switch to empty peer, first / second | 3,204.95 / 2,905.10 |
| Close Assembly | 19,774.3 |
| Drain background retirement | 7,164.75 |

Closing returns earlier, but closing plus retirement is approximately 26.9 seconds
against the preceding 26.5 seconds. Therefore this is not evidence of faster total
retirement. It removes a complete redundant owned edge vector; lifecycle costs
remain high and individual timings vary. Orbit means were 70.959 / 52.597 /
73.429 ms and zoom 54.239 ms, within the preceding observations. Four orbit images
and the zoom image were byte-identical; the two Shaded images differed in one and
six channels by one level. Both tab returns preserved exact camera and all triangle
indices, and the complete lifecycle made no body calculation.

The more detailed phase markers attribute 42,581 ms of the first empty-peer open
after Save to source geometry refresh, rather than construction-reference creation
(0.104 ms). A later unchanged source refresh took 39 ms. The Save path publishes
a privately prepared Assembly analysis snapshot; tracing its source sharing and
subsequent live refresh is a follow-up, not a proven fix in this patch.

A following presentation-only patch extends the existing semantic edge indices
to filled text, projection/FEM result wires and section overlays. These categories
previously rescanned the entire base edge packet on every frame even when absent.
Their indices are rebuilt with each packet; current coordinates, visibility,
colour and transient preview strokes are still evaluated on every repaint. This
extension passed eight Windows GUI/rendering gates (curve presentation, source-wire
GPU reuse, Feature selection, compact Render, Assembly visibility, Sections,
Symbols and Projection). The FEM gate initially timed out: its repeated video
export reused an existing MP4 in the stable test workspace and waited for an
overwrite response. Export fixtures now use a private `QTemporaryDir`, retaining
the Unicode filename, playback validation and failed-export preservation check.
The complete FEM gate then passed twice consecutively in 81.29 and 81.01 seconds.
No FEM product behavior or user files were changed. All 235 original project
hashes were rechecked unchanged after the third private-copy lifecycle Save.
The extra lifecycle phase markers
separately attributed 173,151 ms of initial opening to source geometry refresh;
the next unchanged refresh took 34 ms. This is native source preparation, not
an orbit-time solid calculation.

## Final navigation check

The final presentation-index build passed the real-fixture navigation gate with
exit zero (`overlay-indices-after.out.log` / `.err.log`). Opening took 249,341 ms.
No build or other computation test ran during this measurement.

| Completed operation | Mean ms | Median ms | Maximum ms |
| --- | ---: | ---: | ---: |
| Orbit, Shaded with edges | 60.570 | 59.989 | 66.667 |
| Orbit, Shaded | 39.832 | 39.867 | 44.346 |
| Orbit, Wire | 59.624 | 59.325 | 63.334 |
| Pan, Shaded | 40.617 | — | — |
| Zoom, Shaded | 48.245 | — | — |

Camera mutation alone took 0.0086–0.0105 ms for orbit/pan and 0.624 ms for zoom.
All operations retained zero body calculations, zero base geometry uploads and
zero complete reference builds. Four orbit images were byte-identical to the
stored baseline. Each Shaded orbit image differed in three channels by one level;
the zoom image differed in four channels by one level, within the predeclared
one-level GPU rounding allowance. Document states and complete base packets were
unchanged. Against the initial orbit baseline these observed frame costs are
5.18× / 6.80× / 5.32× lower, respectively. They are not a claim of equivalent
performance in other models, viewports or on Linux. Opening, visibility, tab
publication, changed Save and retirement remain separate expensive paths.

Localization review: these viewer changes add no user-visible strings. The
test-only temporary-video-directory diagnostic is not product UI text. Windows
was exercised; Linux runtime verification remains outstanding.

## Source refresh follow-up

Tracing the expensive lifecycle paths found two redundant preparation paths:

- `Workspace::refresh_source_geometry` loaded a closed subassembly with recursive
  source hydration, then immediately visited all those descendants again through
  its own source cache. The load now reads the Assembly definition without
  hydration; the existing traversal remains responsible for source loading,
  identity checks, open-source authority, missing-file state and cycle detection.
- Copying a Workspace for save/read preparation preserved session generations but
  discarded immutable `PartState::source_geometry` snapshots. Subsequent refresh
  then rebuilt unchanged Part packets and their parent Assembly packets. The copy
  now retains these immutable snapshots and their generation keys. Mutable current
  document/history storage still uses `DocumentSession::workspace_copy`; any later
  source edit still invalidates the packet through the existing generation check.

The source-refresh benchmark passed reuse checks in both open and closed-source
workspaces and verifies that a source edit in a private copy invalidates that copy
without changing the original. It covers 32 and 128 groups of eight leaves,
plus eight open-root ordering cases. Copy plus unchanged refresh took 0.251 to
1.039 ms in these small synthetic fixtures; there is no preceding copy-time
baseline and this is not a real-machine speedup claim. Log:
`build/verification/assembly-performance/source-refresh-reuse.log`.

Workspace contracts/publication, Save properties, Family tables and appearance
commands also passed in the eight-gate combined run documented in
`20261202-planar-pattern.md`. The first real-fixture follow-up used a hidden
window. Its hidden-window orbit timings are invalid as rendered-frame
measurements, although framebuffer comparisons and no-calculation checks pass.
The navigation verifier was extended to require an exposed window and a View
paint for every timed frame; the completed stronger check is recorded below.

The first follow-up completed with exit zero. The source refresh phase took
46,171 ms on initial opening and 58.456 ms when opening the empty peer after
Save, versus 173,151 ms and 42,581 ms in the preceding lifecycle run. Overall
open was 127,532 ms and empty-peer open 19,819 ms. These include an unexposed
window and are preliminary lifecycle observations, not the final visible-frame
comparison. Changed Save was 214,740 ms, Hide/Show 18,028/30,592 ms, and returning
to the Assembly 31,927/30,190 ms: these paths remain expensive and this run
does not establish an improvement for them. Camera, triangle counts and body
calculation counts passed. All 235 original-file SHA-256 hashes remained
unchanged. Logs: `source-reuse-after.out.log` / `.err.log`.

## Presented-frame and lifecycle follow-up

An exposed-window run rejected a timed `QWidget::repaint()` that did not produce
a View paint. The verifier now waits for both a new View paint and the associated
`QOpenGLWidget::frameSwapped`, with a five-second timeout, then finishes GPU work.
A small fixture passed this stronger check at approximately 16.6 ms per frame.
The real-machine run then passed with exit zero, with no simultaneous build or
computation test. Logs: `source-reuse-presented.out.log` / `.err.log`.

| Presented operation | Mean ms | Median ms | Maximum ms |
| --- | ---: | ---: | ---: |
| Orbit, Shaded with edges | 73.942 | 75.795 | 84.127 |
| Orbit, Shaded | 49.544 | 49.943 | 53.237 |
| Orbit, Wire | 66.918 | 67.786 | 71.816 |
| Pan | 46.520 | — | — |
| Zoom | 50.113 | — | — |

These are displayed-frame latency measurements, including presentation/event-loop
cost. Do not compare their ratios directly with the earlier synchronous-repaint
timings: those did not assert presentation. Five orbit images and the zoom image
were byte-identical to the stored baseline. The remaining Shaded image differed
in four channels by one level. Camera mutation was 0.0090–0.0117 ms for
orbit/pan and 0.610 ms for zoom. Base geometry uploads, full reference rebuilds,
body calculations and document/base-packet changes remained zero.

| Complete lifecycle operation | ms |
| --- | ---: |
| Open and first presented frame | 114,795 |
| Hide component | 14,341 |
| Show component | 26,522 |
| Save after visibility change | 212,140 |
| Unchanged Save | 149 |
| Open empty peer after Save | 19,058 |
| Return to Assembly, two trials | 30,069 / 26,488 |
| Switch to empty peer, two trials | 2,002 / 2,128 |
| Close Assembly | 6,230 |
| Remaining background retirement | 4.599 |

Initial source refresh took 40,968 ms, compared with 173,151 ms before the source
reuse corrections. Subsequent refreshes in this run were 33–59 ms; the redundant
post-Save 42,581 ms refresh no longer occurred. These are repeated measurements
of this specific project, with potentially warm operating-system file caches,
not cold-storage or platform-independent claims. The expensive changed Save,
scene publication and tab returns remain unresolved performance work. The native
geometry and 3,684,846 triangle indices were preserved, and all 235 original-file
SHA-256 hashes were rechecked unchanged after the complete lifecycle.

## Actual mouse input and paint counts

The follow-up passed on the same real fixture, without concurrent builds or
tests (`source-reuse-mouse.out.log` / `.err.log`). Each of the 12 requested orbit
frames produced exactly one View paint in all three modes. No repeated View
painting was observed. Middle-button press, including pivot selection, took
0.0486 ms; the move handler averaged 0.0508 ms and release took 0.0362 ms.
The three actual mouse-drag frames averaged 64.470 ms including presentation.
Thus this case's drag latency is dominated by drawing/presentation rather than
the input handler or repeated picking during movement.

The deterministic mean frame times in this repeat were 66.347 ms (Shaded with
edges), 48.662 ms (Shaded) and 66.714 ms (Wire). All base uploads, reference
rebuilds, body calculations and document/base-packet changes remained zero.
Five orbit captures and zoom were identical; one Shaded capture differed in
three channels by one level. Opening took 120,305 ms. The repeat demonstrates
run-to-run variation; it is not a new speedup claim.

A further optimization classifies Origin/external point markers and two static
point-presence predicates when a new packet is installed, alongside the existing
profile-label indexing. It eliminates repeated full scans of 131,111 points
without changing dynamic visibility, colour, reference identity, order or
picking. All indices are rebuilt on every packet replacement. Ten relevant
Windows gates passed in 115.63 s, including point/Origin/curve presentation,
midpoints, source-wire reuse, axis highlights/visibility, Assembly refresh and
visibility, and the five-language Path Pattern interaction gate. Log:
`point-categories-gates.log`.

The subsequent real-fixture run passed (`point-categories.out.log` / `.err.log`):

| Presented operation | Before point indexing ms | After point indexing ms |
| --- | ---: | ---: |
| Orbit, Shaded with edges | 66.347 | 62.791 |
| Orbit, Shaded | 48.662 | 43.256 |
| Orbit, Wire | 66.714 | 61.326 |
| Actual mouse drag | 64.470 | 60.518 |

Every requested orbit frame again painted exactly once. Native definitions,
base packets, body calculation counts, base uploads and reference rebuild counts
were unchanged. Four orbit images and zoom were identical; the two Shaded
images differed in ten and four channels respectively, by at most one level.
The last recorded base-annotation phase was 4.866 ms versus 9.718 ms before
point indexing; this phase excludes other rendering and presentation costs.

## Conservative silhouette rejection

The smooth silhouette path interpolates the existing shaded corner normals.
It now builds normal-component bounds for consecutive blocks of at most 32
triangles on a geometry upload. A camera direction whose entire bounded dot
product interval is strictly positive or negative cannot intersect the zero
normal field. Such a block does not need individual segment calculations.
The bound includes an eight-double-epsilon absolute-product envelope; zero,
near-tangent intervals and nonfinite inputs remain on the full calculation path.
Eligible triangles retain their exact prior interpolation, source identities
and draw order. Changed geometry rebuilds the index; pan/zoom retain the existing
camera-direction cache. This is presentation acceleration, not a CAD reference
approximation or a coarser tessellation.

The native comparison passed 4,350 direction/geometry cases, comparing every
emitted coordinate, source triangle and ordering exactly with a full scan.
It covers block boundaries, empty and replaced geometry, random normals scaled
by 1e-30/1/1e30, signed zero, cancellation, subnormal near-tangent values and a
131,072-triangle coherent cylinder. It avoided 5,483,973 segment tests in that
matrix. Nonfinite bounds are separately required to retain the full path.
The existing connectivity/replacement gate also passed. Logs:
`normal-bounds-gates-2.log` and `silhouette-rejection-gates.log`.

The first real-fixture run passed exact framebuffer comparisons (one Shaded
image had three channels differing by one level). At the final measured edged
view, the filter tested 962,246 of 1,228,262 smooth triangles. Presented mean
times were 60.615 ms with edges, 42.201 ms shaded and 60.612 ms wire; actual mouse
drag was 57.649 ms. These are modest changes from the preceding 62.791/43.256/
61.326 ms and include run-to-run variation. Logs: `normal-bounds.out.log` /
`.err.log`. The Shaded mode does not calculate a silhouette: its diagnostic
triangle-count properties still describe the preceding edged mode.

An additional early return inside the individual triangle calculation was
tested and then removed: the real-fixture run did not establish an additional
end-to-end improvement (59.875/43.194/61.091 ms, with a noisy 78.061 ms actual
mouse-drag mean). Images and calculation counts still passed. The retained
implementation leaves the original individual segment calculation unchanged.
The curved-surface Windows GUI gate subsequently passed eight scenes and 288
captured frames: four radii (0.02/0.1/1/10), sphere/fillet surfaces, orthographic
and perspective projection, six view directions and three display modes.
Pan/zoom reused the silhouette; changed source vertices rebuilt it. Representative
captures were visually inspected. This complements the exact full-scan numerical
comparison rather than replacing it. Evidence: `normal-bounds-curved-ui/` and
`normal-bounds-curved-ui.out.log`. The standalone test's font lookup emitted two
warnings; its geometry-only frames and assertions completed successfully.

## Display-helper edge classification

The cosmetic-thread/Render-marker pass previously visited every uploaded line
range on every frame, including Shaded. It now records the eligible range
indices when a packet is uploaded or replaced with equal geometry. Classification
uses the original predicate; draw order, depth state and dynamic selection/colour
remain unchanged. Equal-buffer replacement rebuilds the indices because helper
colours and overlay positions may change without changing GPU coordinates.

The source-wire GUI gate passed 30 fresh-versus-reused framebuffer comparisons
across five modes, Light/Dark/Light and selection. Its fixture now includes
Render markers, cosmetic threads, unreferenced colour helpers, ordinary coloured
edges, shifted overlays and helper activation/removal without a buffer upload.
Silhouette normal bounds and connectivity also passed: three gates in 10.89 s,
`helper-index-gates.log`.

The subsequent real-fixture run passed (`helper-index.out.log` / `.err.log`):

| Presented operation | Before helper indexing ms | After helper indexing ms |
| --- | ---: | ---: |
| Orbit, Shaded with edges | 60.615 | 49.082 |
| Orbit, Shaded | 42.201 | 30.290 |
| Orbit, Wire | 60.612 | 50.083 |
| Actual mouse drag | 57.649 | 48.278 |

Each of the 36 orbit frames painted exactly once with zero base uploads.
The mouse handler itself averaged 0.048 ms. Pan averaged 27.688 ms and zoom
30.390 ms, with zero uploads or reference rebuilds. Four orbit images and zoom
were identical to the comparison capture; the two Shaded images differed in
one and four channels respectively, by at most one level. Native definitions,
base scene and kernel calculation count remained unchanged. The final logged
main-GL phase took 20.860 ms. These are measurements of this fixture and machine,
not a universal frame-rate guarantee. Source loading, saving and tab switching
retain the separately recorded costs above.
No user-visible text or native document format changed in this optimization.

## Faceted silhouette classification and scratch reuse

Additional paint-phase instrumentation isolated the remaining silhouette work.
The faceted fallback visited 1,025,473 adjacency records per orbit frame even
though only nine were unreferenced facets; native faces use the separate smooth
normal field. Those nine indices are now classified on GPU geometry preparation.
The original facet threshold, segment coordinates, identities and publication
order are unchanged. The emitted-segment vector also retains its capacity across
rotations instead of reserving 49,222,704 bytes for every adjacency candidate
on each frame. Classification is rebuilt after fresh or reused connectivity.

The normal-bound comparison passed 4,391 exact cases, now including shuffled
cylinder triangles with repeated source IDs. The source-wire gate passed in
7.22 s. Connectivity passed in 3.06 s, including a folded unreferenced ridge
whose expected silhouette is exactly one edge, native-reference replacement,
and restoration to the faceted case. Its initial test incorrectly expected reuse
before the first pending mesh upload; correcting the test to expect construction
resolved that failure. No product behavior was weakened. The curved-surface
Windows GUI gate again passed eight scenes and 288 frames, with pan/zoom reuse
and invalidation on changed vertices. Logs: `faceted-index-gates.log`,
`faceted-index-connectivity.log`, `faceted-index-curved-ui.out.log`.

The real-fixture run (`faceted-index.out.log` / `.err.log`) measured:

| Presented operation | After helper indexing ms | After facet indexing ms |
| --- | ---: | ---: |
| Orbit, Shaded with edges | 49.082 | 46.211 |
| Orbit, Shaded | 30.290 | 30.003 |
| Orbit, Wire | 50.083 | 45.509 |
| Actual mouse drag | 48.278 | 42.164 |

All 36 frames painted once without base uploads, reference rebuilds, kernel
calculations or native/base-packet changes. Three orbit captures and zoom were
identical; the other three differed in 4/1/3 channels by at most one level.
Pan averaged 28.931 ms and zoom 32.749 ms. Opening and presenting took 113,588 ms.
The finite improvement is mainly in edged views; Shaded retains its prior cost.

A normal-direction clustering experiment was rejected. It reduced individual
triangle tests from 962,246 to 288,019, but indirect memory access and sorting
slowed the complete edged frame to 57.938 ms. A second version used a compact
bitset and original memory order; its 50.332/30.158/54.357 ms three-mode means
still did not establish an end-to-end improvement. Both variants passed their
geometric/image checks, but neither remains in product code. The simpler
consecutive normal bounds remain. Evidence: `normal-cluster.out.log` and
`normal-bitset.out.log`. Linux execution remains unverified.

## Reusing picking membership metadata

The real Assembly hover benchmark now samples a 4 by 3 viewport grid twice.
It records complete ordered candidate identities, geometry indices and exact
double distances, then sends actual mouse-move events and waits for presentation.
The fixture contained 1,228,282 triangles, 198,737 displayed edges, 207,094 source
edges and 131,111 points at 845 by 742 logical pixels, DPR 1.5.

Picking previously rebuilt native face-membership sets, displayed occurrence
membership and solid-state ancestry on every query. `PickingMetadata` owns the
identity storage and reuses these derived sets until either the display or
persisted-reference packet is rebuilt. Camera movement and coordinate-only
rescaling of datum helpers do not change these identities. Exact hit equations,
candidate ordering and native geometry remain unchanged.

| Complete operation | Before ms | With metadata reuse ms |
| --- | ---: | ---: |
| Candidate query, mean of 24 | 155.615 | 36.523 |
| Actual hover mouse handler, mean | 152.266 | 30.220 |
| Actual hover including presented frame, mean | 192.176 | 71.099 |
| Orbit with edges, mean of 6 frames | 44.717 | 42.120 |
| Orbit shaded, mean of 6 frames | 26.852 | 27.415 |
| Orbit wire, mean of 6 frames | 44.801 | 41.805 |

All 64 offered candidates, their order, geometry indices and exact distances
matched the pre-change baseline byte for byte (SHA-256
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`).
Hover and navigation preserved document state, camera rules, base geometry and
kernel calculation counts without base GPU uploads or reference rebuilds.
The native picking gate passed 480 full candidate-list comparisons, coordinate
changes, six datum rescalings and changed source/occurrence membership.
Evidence: `build/hover-before.out.log`, `build/hover-metadata.out.log`,
`build/picking-metadata-native.log`. These measurements cover metadata reuse,
not the rejected small-component display experiment described below.
No native format or user-visible text changed in the metadata optimization.

## Rejected small-component display experiment

The user rejected this feature on 2026-12-02 because it provided no measured
benefit. The implementation, global setting, translations and dedicated test
targets have been removed from the working source. The following records the
experiment, not a feature available in the final application. Independent
semantic indexing and picking-metadata optimizations remain; their validity
does not depend on hiding components. The final rebuilt native viewer gate
passed in 0.88 s, and the complete Windows navigation verification passed.

The Assembly setting uses logical pixels and the existing geometric envelopes.
It filters complete occurrences from rendering and ordinary hover. Unknown or
near-plane bounds remain visible, as do the active and selected occurrence;
command reference entry retains the full scene. A zero threshold disables the
policy. Zoom restores components without loading native data or rebuilding the
base GPU/reference packets.

The native gate covers 288 envelope rotations/scales/thresholds, exact occurrence
identity, missing owner bounds, protected ancestors, clipped material ranges,
reference identity changes and vector reallocation. The GUI gate covers both
projections, five display styles and two alpha states, actual mouse input, Tree
selection, command entry, zoom and exact framebuffer restoration at threshold
zero. The settings gate covers all five languages, Cancel, actual OK, persistence
and invalid settings. These are correctness results, not evidence of speedup.

The first implementation was rejected on performance: at 4 px it hid 224
occurrences but increased mean candidate-query time from 37.744 to 181.792 ms.
Caching reference path ownership reduced that to about 104 ms. Direct component
slots for points/axes, together with rejecting unrelated semantic categories
before visibility lookup, reduced it to 30.939/32.212 ms in a 0/4/0/4 paired run.
The warmed zero-threshold query mean was 29.490 ms. All phases retained the exact
64-candidate identity/distance digest recorded above. However, the last 4 px
phase still took 55.527/40.270/59.968 ms for edged/shaded/wire orbit, versus
46.342/30.848/46.893 ms at zero. The display policy did not establish a performance
improvement and was rejected.

Evidence: `build/component-filter-direct-slots-paired.out.log`,
`build/component-filter-direct-slots-paired.err.log`,
`build/component-filter-direct-slots-gates.log`,
`build/component-filter-integrated-gates.log`,
`build/component-filter-catalog-gate.log`. Windows was exercised; Linux remains
unverified. This policy adds no native document fields and changes no geometry.

## Final navigation without component hiding

`build/assembly-no-culling-complete.out.log` and the matching `.err.log` record
the successful final run. All 64 candidate identities, order, indices and exact
distances retained the baseline digest above. The six orbit comparison images
matched exactly except for six shaded colour channels differing by one byte;
the zoom framebuffer matched exactly. No navigation step uploaded the base mesh,
rebuilt reference geometry, changed the document or calculated a body.

| Complete operation | Mean, ms |
| --- | ---: |
| Candidate query, 24 samples | 20.621 |
| Actual hover handler | 13.132 |
| Hover including presented frame | 51.180 |
| Orbit with edges, 12 frames | 42.965 |
| Orbit shaded, 12 frames | 24.903 |
| Orbit wire, 12 frames | 43.004 |
| Pan, 3 frames | 24.928 |
| Zoom, 3 frames | 25.686 |
| Actual middle-button orbit, 3 frames | 41.213 |

The earlier final attempt (`build/assembly-no-culling-final.out.log`) stopped at
zoom comparison because its selected baseline directory contained only the six
orbit images. The separate pre-change zoom baseline has the same 1268 by 1113
physical-pixel dimensions. The successful run compares against an unmodified
combination of those original orbit and zoom files; no comparison tolerance was
relaxed. Actual mouse navigation and the final state checks completed afterward.
The optional diagnostic measured reference-index construction at 493.727 ms,
empty selection at 0.0219 ms and destruction at 125.897 ms. These timings do not
explain the former nine-second command-selection phase on their own.
