# Assembly scene storage transfer

Status: accepted after native, command GUI, serial loading and large-scene
navigation verification.

## Trace and scope

The first instrumented ZE0064 load takes 57055.4 ms to its first model frame.
Source hydration takes 42589.659 ms, including 30877.276 ms of Part reading and
6908.166 ms of nested scene creation. The top-level scene alone takes 2697.039 ms:
1717.981 ms for component publication (including 256.311 ms of annotation frames),
656.804 ms for datums/merging and 322.140 ms for final annotation envelopes.
This single diagnostic run is not an A/B performance result.

`append_viewer_mesh()` already owns its incoming packet. The candidate transfers
entire vector storage into empty destination arrays, rather than allocating and
moving each element. Nonempty destinations retain the same append order. Index
arrays are transferred only when their vertex offset is zero; nonzero offsets
still update each index, with one capacity reservation. Annotation maps transfer
nodes while preserving the previous destination-wins collision behavior.

This changes allocation and ownership only: coordinates, occurrence prefixes,
surface handles, semantic references, order, authored frames and geometry stay
unchanged. No placement solving, native format or user-visible text is changed;
localization requires no new strings. The implementation is shared C++ for both
platforms. Linux verification remains outstanding.

The profiled baseline executable is
`B58E204FD64749C84AC01A1A4203D7E402137230A13991B32999628E9DDD5A42`, saved as
`zima-cad-cpp-scene-transfer-baseline.exe`. Existing opt-in native-I/O diagnostics
now include Assembly scene phase timings. No private file paths or credentials
are emitted by those timing records.

## Verification plan

Compare full native-serialized scene digests, annotation envelopes, rendering,
wire-only hover/selection and exact picking in the 256/1024-occurrence native
viewer benchmark. Run Assembly contracts (including independent scalar-transform
equations for 24 direct/nested poses), history cursor, reference curves,
appearance and command GUI checks. Recheck the representative large Assembly's
ordered candidate identities and historical frame goldens.

Measure complete large-fixture loading in serial A/B processes using the same
instrumentation, recording component and merge times, complete first-frame
latency and memory. Report whole-operation results separately from local phase
savings, retaining outliers. Do not retain the change merely because individual
allocations were removed.

## Verified candidate and measurements

Candidate executable:
`6246038E3C433600ED18648B380F720398861D7FFC73D5DDB7CB195CF0844B88`.
The two complete serialized 256/1024-occurrence scene digests, both annotation
envelope files and 100 ordered rendering/selection digests equal the baseline
exactly. Both real mouse confirmation checks pass. Assembly contracts, history
cursor, reference curves and appearance pass 4/4 in 27.48 s; the separate 144-case
Sketch presentation/roundtrip matrix passes in 15.38 s.

Actual command/rollback GUI checks pass on `tab-54a73600`, derived-copy checks on
`tab-d91a8a10`, and source/appearance refresh on `tab-8d77a6f6`. These include
reference selection, unchanged close, changed source, Undo/Redo and native
reopening. Logs: `build/scene-transfer-{baseline,candidate}-benchmark.log`,
`build/scene-transfer-exact-comparison.txt`, the four bounds files,
`build/scene-transfer-native-tests.log`, `build/scene-transfer-sketch-layer-tests.log`
and `build/scene-transfer-gui-run.log`.

Six fresh processes run serially with warm file cache, identical instrumentation,
no concurrent build/test, no saved fixture changes and identical full scene counts.

| Run | Complete first frame (ms) | All Assembly scene preparation (ms) | Datums and merge (ms) |
| --- | ---: | ---: | ---: |
| A0 | 52,873.5 | 7,980.861 | 1,871.540 |
| B0 | 52,893.7 | 6,982.063 | 1,030.078 |
| A1 | 52,888.2 | 7,761.899 | 1,861.597 |
| B1 | 52,509.1 | 7,096.994 | 1,026.065 |
| A2 | 53,778.4 | 8,219.959 | 2,012.792 |
| B2 | 52,305.6 | 7,020.267 | 991.403 |

Median total Assembly scene preparation decreases by 960.594 ms (12.04%), with
a reduction in each pair. The owning/root scene decreases from 2252.998 to
1903.680 ms (15.50%). The aggregate datums/merge interval decreases 45.18%.
Complete first-frame latency decreases from 52888.2 to 52509.1 ms (0.72%);
Part reading and other phases vary independently, and A0/B0 slightly reverses
the overall result. This is a useful local preparation improvement, not a
resolution of the approximately 53-second complete-loading delay. Median peak
working set is 6,283,264 bytes lower. All samples and phase/memory medians are
preserved in `build/scene-transfer-comparison.json`; raw runs use the
`build/scene-transfer-{a0,b0,a1,b1,a2,b2}-loading.*` prefixes.

Final large-scene navigation passes with the same 64 ordered hit identities and
distances, seven historical golden images within the original GPU bound, and no
navigation uploads, reference rebuilds or kernel calls. Actual mouse orbit,
pan/zoom and document-state assertions pass. Evidence:
`build/scene-transfer-exact-navigation.*` and
`build/scene-transfer-navigation-run.log`. The local development executable has
not been replaced by the verification candidate.
