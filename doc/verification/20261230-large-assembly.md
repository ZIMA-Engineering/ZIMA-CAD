# Large STEP assembly verification on Windows, 2026-12-30

The test used isolated native copies and two new imports of the same 129,232,787-byte STEP model with invalid geometry allowed. No customer data or absolute project paths are included here. The native inventory comprised 5,746 Parts and 975 Assemblies including the root. Both imports produced the same relative native file names. An independent walk found 6,721 distinct document IDs, 8,891 source references and 18,181 nodes over 12 levels. Each referenced file resolved to its recorded ID.

## Navigation

A hidden Windows OpenGL window used a 1920 × 1080 viewport at DPR 1.5 on an NVIDIA RTX PRO 5000 laptop GPU. Timings include framebuffer readback. They do not measure display scanout. The test used the same saved assembly with 1,094,426 triangles for all runs. The baseline already included the directory watcher fix. The comparison below predates the independent single-Point selection fix.

| Operation | Baseline mean, ms | Optimized mean, ms |
| --- | ---: | ---: |
| Mouse orbit | 168.214 | 62.446 |
| Zoom | 150.573 | 51.525 |
| Pan | 143.810 | 36.243 |

The test checked camera motion, display modes, retained geometry, document state, reference-index builds, uploads and kernel work. Navigation required no new base uploads, reference rebuilds or solid calculation. Five of seven captured images matched exactly. Two differed in 7 and 3 color channels respectively by at most one 8-bit level.

## Import and Save

Each row measures one complete GUI operation on a private import. The first implementation already shared one immutable capture of the open models, narrowed eligible background subassembly contexts and removed unnecessary file-type reads from the directory tree. The subsequent build also coalesced shared source saves, indexed open Family rows during publication and accelerated repeated document lookups. The builds ran under varying concurrent compilation and test load. Times are observations, not guaranteed limits.

| Metric | First implementation | Subsequent build |
| --- | ---: | ---: |
| STEP command through first frame | 469.684 s | 613.020 s |
| Longest event heartbeat gap during import | 65.024 s | 53.139 s |
| Five post-import rotations | 333–366 ms | 80–96 ms |
| Save preparation | 34.061 s | 19.057 s |
| Save command through return to event processing | 274.691 s | 132.635 s |
| Repeated unchanged Save | 13.577 s | 2.780 s |
| Native writes / distinct target documents | 3,744 / 2,841 | 2,841 / 2,841 |

The second Save check made no additional writes. The first Save delivered 941 timer ticks in the subsequent build. The largest sampled private allocation in the monitored interval was 35,417 MiB. The import time increased in this run. Final synchronous publication and preparation can still interrupt interaction even with the phase indicator visible. The first import probe required termination after it logged both Save timings. Application shutdown is excluded from all operation times and can take several minutes for this model.

A separate editor test reopened a copy of the subsequent native result, exercised command entry and cancellation, and opened component sources in 473–625 ms. Closing an unchanged source returned to the Assembly in 1.756 s. A retained frame appeared after 48 ms. Return reused the prepared scene with no base upload, source refresh or reference rebuild.

## In-context editing

The activated Part tests kept the assembly in view. The circular profile was seeded as a native Sketch on the private fixture. Confirmation used the real Extrusion Properties dialog. A first subtractive test picked a zero-volume single triangle and failed the authored-face check. The repeat used a rectangular solid with independently checked bounds and volume. Subtraction took 15.0 s and return took 3.33 s. Addition on the same solid in a separate run took 12.1 s and return took 2.53 s. Undo and Redo returned the expected material and face identities. These are separate trials from the same saved starting state.

The interactive rectangle run covered activation, two mouse clicks, two corner drags, two native driving-dimension edits, inspection, selection cycling, reopening, cancellation, unchanged confirmation, editing the existing Sketch, repeated inline edits and Undo/Redo. The rectangle equations and command checks passed before the harness timeout during shutdown. Existing inline confirmations still took about 24–25 s. This exercised assembly interaction only. Reference and locked dimensions, every contact orientation, trimming and the full Sketcher matrix were not tested. No Sketcher solver or manipulation contract changed.

The automated tests also cover stale save receipts, changed revisions, two branches sharing a source, reuse of the same save plan, position hints after document reordering, origin visibility, point selection, placement handles and directory filtering. The filter fixture now waits for asynchronous model delivery before checking the actual proxy row. All seven translation catalogs contain the reused progress strings and matching placeholders. Native Linux performance and physical dual-monitor presentation were not measured.

## Windows shutdown follow-up

The long pause in the second STEP trial occurred after both Save calls returned. From the first sample after the last Save through the last sample, the process read and write counters stayed constant for 19 min 37 s across 115 samples. Private memory fell from 35,334 to 704 MiB. The process used 1,153 more CPU seconds. That probe returned from its verification function without an explicit window close event. Its last sample was about 19 min 45 s after the last Save. This is an estimate of teardown time.

A separate reproduction reopened a saved copy of that import on Windows 11 x64. During teardown, 18 sampled main-thread stacks included the mesh view destructor and 26 included destruction of prepared Assembly reference snapshots. The samples showed heap frees of cached view data, mesh records and nested source geometry. The Windows GUI executable now requests the segment heap through its build manifest. The ordinary close checks, document ownership, cleanup and native formats are unchanged.

The paired Release navigation probes used the same saved copy and the same offscreen rendering setup. The timer for the final column starts at the last navigation log line, with approximately one second of polling uncertainty.

| GUI heap | Open through first frame | Peak sampled private memory | Remaining time to process exit |
| --- | ---: | ---: | ---: |
| Previous | 54.66 s | 27.86 GiB | ~269 s |
| Segment | 62.19 s | 25.38 GiB | ~12 s |

Both runs reported 2,413,484 vertices, 3,050,524 triangles, 327,917 display edges, 268,617 reference edges, 218,855 points and 54,543 axes. Navigation preserved the documents, base scene and kernel calculation count. The first frame took longer in the paired run. Loads varied across runs, so these results support a shutdown improvement only. On a smaller 1,728-triangle subassembly, both processes exited within about 0.4 s of the final navigation log line.

The navigation verifier accepts `ZIMA_VERIFY_ASSEMBLY_SHUTDOWN=tab` or `window` with `ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE`. Tab mode closes the last document, checks that the workspace is empty and separately waits for queued work before closing the window. Window mode directly exercises the Qt close event. Measure the process outside the application to include destruction after that event. For the import path, use `ZIMA_VERIFY_NAVIGATION_STEP` with only the STEP copy in a fresh private verification folder.

On the saved crane the last tab took 1.199 s to close, with 0.874 s of additional waiting for background work. In a separate run the regular development executable accepted the window close in 5 ms and exited about 14 s later. A normal startup with the native file and a subsequent quit request in an isolated instance took 12.17 s from quit to exit.

A command lifecycle run reopened the same private copy, entered and cancelled commands, opened a source and closed it without changes. The first retained Assembly frame appeared in 42 ms. Return completed in 1.889 s with the same camera and triangle count, zero GPU mesh uploads, zero source refreshes and zero reference rebuilds.

### Fresh STEP import and normal exit

The new run used the same STEP input with invalid geometry allowed. It reached the first frame in 389.850 s, with a longest heartbeat gap of 42.002 s. Five rotations took 58–77 ms each. Save returned in 97.494 s with 2,841 writes. Repeated Save returned in 2.091 s with no further writes. The normal window close event with 6,721 documents took 4.604 s. The process exited successfully about 19.1 s later, about 23.8 s after the close request. This interval includes the close event omitted by the earlier STEP probe. The parent sampled progress every 150 ms.

An independent walk compared both native output directories. It matched every relative filename and checked each stored source ID against its target in that import. All 8,891 ordered component references matched in source path, kind, placement, placement validity, grounding, visibility and suppression. Both trees expanded to 18,181 nodes over 12 levels. All 5,746 Parts matched in frozen BREP, source component path, invalid geometry setting and 267,903 stored topology entries. This checks equivalence to the previous conversion, including retained invalid geometry.

The regular Windows build passed direct import, STEP save and last tab closure, nested presentation with dirty Cancel and Discard, two-editor sharing and closure, tolerance dialogs and exploded view playback with Undo and Redo. Its embedded manifest includes the segment heap setting. No UI strings changed. All seven catalogues matched the English key and placeholder sets. Linux was not run and its allocator selection did not change.

## In-place Part return in the development build

These measurements follow Windows 2026123002 and are outside that release. A separate working copy of the saved crane had 5,746 Part and 975 Assembly files including the root. The Windows offscreen GUI check used 1920 × 1080 at DPR 1.5 with readback, 1,094,426 triangles, 327,917 display edges, 268,617 reference edges, 218,855 points and 54,543 axes. It used the same three-level Part occurrence and additive Extrusion before and after the change. The subtraction run checked the same return path. These are individual observations under concurrent build load, without physical display presentation. They are separate from the shutdown dataset above.

| Return through frame readback | Previous addition | Updated addition | Updated subtraction |
| --- | ---: | ---: | ---: |
| Unsaved Part edit | 2.015 s | 1.097 s | 1.054 s |
| Undo | 2.235 s | 1.211 s | 1.155 s |
| Redo | 2.531 s | 1.236 s | 1.144 s |

The updated runs enabled `ZIMA_VERIFY_RETAINED_ACTIVE_PART_RETURN` and `ZIMA_VERIFY_NO_RETURN_REFRESH`. All six returns kept the material publication and reference build count stable, with zero source refreshes and zero style rebuilds. The verifier checked the changed occurrences, exact reference identities, supports, sides and kernel calculation count. The additive run saved the changed source, saved again unchanged and saved after Undo in the private directory (1.77, 1.78 and 2.06 s). These timings include background task completion and frame readback. Extrusion confirmation still took 8.91 s for addition and 8.26 s for subtraction. The three timed Part entries in the addition run ranged from 1.62 to 7.66 s.

The reuse check compares the displayed Assembly, active path, open document identities, data generations and paths with the synchronized inputs. The root may reuse styles from active Part editing only when the complete occurrence style was already present and equal. The ordinary paths remain available for previews, changed inputs and differing overrides. Large scenes request the activity indicator immediately on activation and return.

A separate command run passed Point, Feature, Point Feature, Pattern, cancellation, source tab navigation and the appearance lifecycle (preview, Cancel, OK, unchanged OK, Assembly display and Undo). Closing the unchanged Part through the next Assembly frame took 1.30 s. The Windows tests also covered the appearance and activity contracts. All seven translation catalogues matched the English keys and placeholders. Linux was not run.
