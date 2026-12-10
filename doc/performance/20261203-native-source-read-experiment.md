# Bounded native Part read experiment

Status: rejected and removed after end-to-end measurements showed no improvement.

The representative ZE0064 Assembly still takes about one minute to open.
The experiment overlapped native decoding of independent closed Part files.
It preserves the current native format, exact source geometry, source/occurrence
identity, ordered handoff callbacks, and the first error in authored source order.
Caller-provided source resolvers retain their sequential behavior. Workers own
private documents; native byte capture and callbacks remain on the caller thread.
The bounded queue must stop before an earlier nested Assembly, so later sibling
Parts cannot occupy all slots while that Assembly's children load sequentially.

The temporary measurement variable `ZIMA_CPP_ASSEMBLY_PART_READ_WORKERS` selected
two or four readers. Its implementation and dedicated experiment tests were
removed after measurement. No user-facing configuration option was introduced.

## Correctness

Windows `zima_cpp_native_documents_tests.exe` passed with two requested workers:

- Six distinct source paths and a repeated source: exact serialized definitions,
  full viewer/reference packets, and ordered callbacks match sequential loading.
- Repeated sources share calculated data. Handoff runs on the loading thread.
- Native byte capture detects a subsequent source-file change.
- Concurrent invalid files report the same first error as sequential loading.
- Existing nested-source handoff, authoritative unsaved sources, changed disk
  sources, native reopen, and Undo/Redo checks passed.
- No geometry calculation or native format change was introduced.

The depth-first queue adjustment passed the same checks again in
`build/parallel-depth-first-native-tests.log`.
Linux verification remains outstanding. This experiment adds no visible UI text.

## Initial complete-open samples

The candidate was measured in fresh processes on the same machine, with warm OS
file caches, the same private native fixture, and actual first-frame presentation.

| Requested readers | Open to first frame | Peak working set | Sampled peak private bytes |
| --- | ---: | ---: | ---: |
| 1 | 62.807 s | 14,378,659,840 | 15,553,601,536 |
| 2, initial queue | 66.718 s | 14,385,074,176 | 15,523,151,872 |
| 2, depth-first queue | 70.698 s | 14,391,074,816 | 15,548,493,824 |

Logs: `build/native-read-serial-loading.*`, `build/native-read-two-loading.*`.
Both runs displayed 1,289,386 vertices, 1,228,282 triangles, 198,737 display edges,
207,094 reference edges, 131,111 points and 2,774 axes. The second sample is slower
and does not justify enabling parallel reads. The corrected queue also failed to
improve the complete operation. Its diagnostic confirmed two readers, 214 queued
Part reads, 233 unique source keys, and no caller resolver. This was an active
parallel experiment, not an accidentally sequential comparison.

Final experiment logs: `build/native-read-depth-two-loading.*`. All runs returned
success and the same scene counts. Run-to-run variation is significant; these
results establish no useful improvement and do not justify retaining the added
concurrency. Ordered source loading and the independently verified native-source
handoff remain in production. Further work targets redundant data copies and
scene preparation.

## Serial loading cost breakdown

The 62.807-second serial run recorded 34.547 seconds across 214 complete native
Part loads. Their nested phase totals must not be added again to that total:

- Native data reading/decoding: 16.405 seconds. INI scanning itself took 0.384 s.
- Shared-cache decompression: 6.482 s, including 0.612 s Base64 decoding,
  0.419 s codec decompression and 5.421 s parsing the decompressed JSON.
- Shared-block expansion: 8.394 s, including 0.696 s DAG inspection and 7.676 s
  consumption/expansion.
- Native Part reconstruction and validation: 11.523 s, of which final Body packet
  reconstruction accounted for 10.147 s.
- Approximately 6.6 s of the complete Part-load scope falls outside the explicit
  read/reconstruction phases, including destruction of temporary JSON structures.
  It is not a separately measured allocator/destructor-only interval.

The main scene then took 3.690 s for appearance preparation (including assembled
geometry), 2.918 s for viewer preparation/publication, and 5.076 s in triangle,
edge and adjacency upload phases. Those upload phases include CPU preparation;
do not label the complete interval GPU execution time. About 16.6 s remains
outside these identified top-level intervals. Additional Assembly hydration and
workspace-insertion diagnostics are being measured before attributing it.

Two redundant ownership copies were removed without changing formats: Assembly
loading maps source paths in its exclusively owned parsed root, and Part loading
moves the consumed cache string from a mutable local INI table into its immutable
native-cache owner. Native document, Assembly, source and derived-copy suites all
passed (`build/selected-support-native-tests.log`, 4/4, 19.53 s). No loading speedup
is claimed for these small changes separately.

## Hydration diagnostics

The subsequent `curve-confirm-native-profile` run opened to the first presented
frame in 70.021 s. Whole hydration took 55.273 s: native Part reads/validation
39.054 s, conversion to Part source packets 1.279 s, nested Assembly definition
reads 0.103 s, and nested source-scene construction/capture 10.633 s. These
intervals exclude recursive child loading from the nested-scene time.
Workspace insertion of the completed native documents took 22.692 ms.
The remaining hydration time includes ordered source propagation, capture and
temporary retirement. This points to native Part reconstruction and repeated
scene transformation, rather than workspace insertion, as the larger targets.

## Completed temporary JSON retirement (separate experiment)

Status: rejected after six serial, same-executable measurements; implementation,
worker-specific test and temporary A/B switch removed.
The rejected parallel Part reader above remains removed.

After the packet-allocation changes, `packet-reservation-b2` records 31858.570 ms
across complete Part loads: 15177.102 ms reading native data and 10140.710 ms
reconstruction/validation. The remaining 6540.758 ms includes temporary-object
destruction; it is not an isolated measurement of JSON destruction alone.

The candidate retains the ordinary sequential native reading, validation and
source publication. Once a Part and its calculated cache are fully constructed,
it may move the disposable expanded JSON tree to one cleanup worker. Eligibility
requires an encoded native cache of at least 4 MiB. There is at most one pending
tree in addition to the worker's current tree; a full queue uses synchronous
destruction. Shutdown drains accepted work. Thread-start/scheduling failure also
keeps the normal synchronous path. The worker receives no document, geometry,
GUI object or external file ownership. This changes neither native formats nor
the required persisted data. Both platforms use the same C++ implementation and
the existing CMake Threads dependency.

The ownership/shutdown check passes 192 concurrent submissions and four drained
shutdowns, preserving the completed consumers, signed zero and Unicode content.
Native cache, native documents, Assembly, viewer and appearance suites pass
(5/5, 39.56 s; `build/json-retirement-native-*`). The separate 144-case Sketch
presentation/framebuffer/candidate matrix passes in 15.50 s. No new user-visible
strings are introduced. Linux execution remains unverified.

Large-fixture timing and memory measurements use executable
`7B616E268AA4152DDF130F8E249D92BC11DB0338DF397E5D3649731D24B73ACB` for both
control and candidate. The temporary measurement-only variable
`ZIMA_CPP_DISABLE_JSON_RETIREMENT=1` selects synchronous disposal in the same
binary; both modes enable identical native-I/O diagnostics. This avoids comparing
different generated kernel-cache version stamps after CMake regeneration.
All six processes completed with identical full-scene counts (1,289,386 vertices,
1,228,282 triangles, 198,737 display edges, 207,094 reference edges, 131,111 points
and 2,774 axes). No build or other verification process ran alongside them.
These are warm-file-cache, fresh-process measurements, not cold-disk benchmarks.

| Run order | Mode | First complete frame (ms) | Peak working set (bytes) |
| --- | --- | ---: | ---: |
| B0 | Deferred cleanup | 59,885.7 | 14,287,601,664 |
| A0 | Synchronous cleanup | 53,156.4 | 14,275,715,072 |
| B1 | Deferred cleanup | 52,471.0 | 14,301,315,072 |
| A1 | Synchronous cleanup | 54,355.4 | 14,273,773,568 |
| B2 | Deferred cleanup | 51,800.1 | 14,310,400,000 |
| A2 | Synchronous cleanup | 52,861.2 | 14,281,699,328 |

Each B run deferred two trees. Median latency changed from 53,156.4 to 52,471.0 ms
(1.29% lower), while the mean changed from 53,457.7 to 54,718.9 ms (2.36% higher).
B0 is retained in both summaries; its slower native reconstruction is observed,
but no proven external cause justifies discarding the run. The two later paired
improvements are too small to justify adding worker ownership and shutdown
complexity in this change. Ordinary synchronous cleanup remains in production.
Exact whole-scene presentation/picking verification of this rejected experiment
was not performed; geometry counts alone are not presented as that proof.
The accepted packet vector-reservation and bounded picking-tree changes remain.
Raw evidence is in `build/json-retirement-{a,b}{0,1,2}-loading.*` and the parsed
comparison is `build/json-retirement-comparison.json`.
