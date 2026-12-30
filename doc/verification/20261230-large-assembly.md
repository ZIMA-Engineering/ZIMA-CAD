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
