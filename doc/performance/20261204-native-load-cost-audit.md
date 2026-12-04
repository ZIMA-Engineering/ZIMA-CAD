# Remaining native loading costs

Status: read-only audit; no loader or native format change.

## Representative measured breakdown

The profiled B0 process in `build/pattern-input-retention-b0-properties.err.log`
contains 214 native Part loads. Summed existing phase timers report:

| Phase | Total |
| --- | ---: |
| Part load | 37,417.071 ms |
| Reading native Part data | 17,891.599 ms |
| Cache expansion, including decompression | 16,222.033 ms |
| Reconstruction and validation | 12,030.678 ms |
| Final Body packet construction | 10,305.163 ms |
| Final Body history restoration | 797.627 ms |
| Definition decoding | 683.802 ms |
| Outer cache JSON parsing | 590.841 ms |

These are nested phases, not disjoint additions. The cache instrumentation
separately totals 6,609.000 ms for compressed payload JSON parsing (217 calls)
and 8,462.386 ms for graph expansion (236 calls, including Assembly caches).
The approximately 7.5-second gap between the Part load total and its named
read/reconstruction phases also includes local-object retirement and other
unlabelled completion work. Do not assign that entire difference to one operation
without an explicit timer. Prior rejected asynchronous retirement experiments
remain rejected; this audit does not justify restoring them.

## Existing representation and candidate direction

Geometry coordinates and indices are already stored as lossless binary arrays
inside the native packet (`f64le-u32le-base64-v1`). Replacing textual coordinate
arrays therefore is not a new optimization opportunity for these files. The cache
reader already retains pooled strings and expands the validated reachable block
DAG in descendant-first order, moving each last use and copying prior uses.

`load_body_result()` constructs typed packets after that expansion. Repeated
body-history inputs/outputs and their reference geometry are ordinary expanded
JSON objects at this boundary. A possible future optimization is to consume
validated shared blocks directly into typed immutable packets, preserving their
file-local identity instead of first expanding copies into JSON. This must remain
a read-path optimization with the same native data, validation and output.

Before implementation, trace all cache consumers, malformed reference/depth
validation, pooled-string scope, final Body/history restoration, shared input and
output ownership, authored-definition proof and source invalidation. An identical
source fingerprint alone is insufficient proof for reusing an entire packet:
appearance, reference metadata and other actual inputs also matter. Do not add a
shape-based heuristic that mistakes an arbitrary JSON object for a valid native
Body. Do not use display tessellation as mathematical reference geometry.

This document proposes no schema change and authorizes no conversion of user
files. Protected projects remain read-only; any future required persisted-format
change still needs the explicit agreement required by `AGENTS.md`.

## Rejected in-memory binary codec experiment

`build/native-cache-decode-probe.cpp` reads only isolated current-format Part
copies, decompresses their cache payload, and compares the existing JSON parser
with the installed library's CBOR decoder. It creates CBOR in memory, never
converts or writes a native document, and alternates six trials per file. Every
decoded canonical value matches the original JSON exactly in all 18 pairs.

| Private Part suffix | JSON parse median | CBOR parse median | CBOR overhead |
| --- | ---: | ---: | ---: |
| `part-8` | 1,353.125 ms | 1,677.280 ms | 23.96% |
| `part-2` | 257.344 ms | 356.7665 ms | 38.63% |
| `part-46` | 243.1735 ms | 367.5425 ms | 51.14% |

The largest cache's uncompressed representation decreases from 118,733,533 to
96,864,076 bytes, but its zstd-compressed representation increases from
29,010,948 to 29,102,952 bytes. The two smaller compressed payloads shrink by
approximately 3–4%; none decodes faster. These are isolated parser timings with
verification and destruction outside the timed interval, not complete-open times.
Reject this candidate: no production codec, format, dependency, UI or factory
asset changed. Evidence: `build/native-cache-decode-probe.log`.
