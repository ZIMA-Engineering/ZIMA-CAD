# Native Body input/output loading

Status: accepted after native, actual GUI, six complete-Assembly measurements and
the large-Assembly navigation/identity check. Windows packaging and Linux remain
unverified.

## Trace and candidate

After the accepted native-array optimization, `load_body_result()` still loads
each `body_histories.inputs` and `body_histories.outputs` value independently.
Unmodified imported Bodies can store exactly the same complete packet in both
slots. Their decoded `BodySnapshot` is already immutable and shared by reference.
The candidate compares the complete stored input and output for the same Body ID
within one load operation, then shares the already validated input snapshot only
when they match. Changed output packets retain the complete existing load path.

Use the existing cache block comparator's exact serialized-value contract,
including signed zero, numeric representation, complete objects and array order.
Ordinary JSON numeric equality is insufficient. Both operands must use the same
file-local immutable string/array pools. Do not compare only geometry, owners,
fingerprints or apparent topology. Preserve all appearance, measurement, native
bindings, reference metadata, errors and nested history data.

No cache survives the load operation beyond the ordinary immutable BodySnapshot.
Subsequent source changes are loaded normally. This proposes no native format,
required sidecar, conversion, solver or display change and adds no UI text.

## Verification plan

The private prototype alternates the current and proposed decoding paths on the
same three representative Part payloads, times complete typed-Body loading and
the exact comparison, and compares SHA-256 of their full native serialization.
It uses the accepted array-sharing path for both sides; old array-expansion work
must not be counted again as this candidate's improvement.

If the prototype helps, cover unchanged sharing, changed geometry/appearance/
reference identity, signed zero, malformed output validation, source changes,
compound operands and independent subsequent edits in native tests. Run native
Part/Assembly/Drawing reopen and actual history/source-invalidation GUI checks.
Finally compare complete Assembly load-to-first-frame operations, peak memory,
reference counts and actual selection/navigation. Retain the change only with a
useful measured full-operation improvement. Windows evidence does not establish
Linux or packaged-release verification.

## Private prototype

Four alternating baseline/candidate/candidate/baseline typed loads per private
Part preserve all twelve full native serialization digests. Both paths use the
accepted array sharing. The candidate reuses one identical input/output pair
per file, with exact comparison costing 0.14–0.61 ms.

| Private Part suffix | Baseline typed-load median | Candidate median |
| --- | ---: | ---: |
| `part-8` | 1,969.85 ms | 1,545.895 ms |
| `part-2` | 379.998 ms | 301.9885 ms |
| `part-46` | 383.904 ms | 281.393 ms |

These are isolated typed-Body timings, excluding file I/O, decompression,
expansion, result serialization and retirement. They are not Assembly speedup
claims. Evidence: `build/native-body-reuse-probe.log`. The production candidate
reuses the existing exact cache comparator through `same_cache_value()` and
shares only the already validated immutable input for the same Body ID.

## Native verification

All seven Windows CTest gates pass in `build/native-body-reuse-native-checks.log`
(47.38 s): cache storage, five-language UI/catalog coverage, native documents,
context-reference transactions, component commands, Body links and Assembly
profile commands. The added cache contract exercises ordinary JSON, shared
strings and shared strings/arrays; complete input/output serialization; immutable
sharing followed by independent edits; changed appearance, occurrence and vertex
identity, volume and source fingerprint; signed zero; changed-source reload;
malformed output rejection; standalone outputs and supplied compound operands.
Returned snapshots remain valid after their file-local parsing pools are gone.
Existing native document tests cover Part/Assembly/Drawing reopen and history.

This change adds no user-visible strings. Actual Windows command/source-change
GUI checks pass in `build/native-body-reuse-gui-checks.log`:
`ASSEMBLY_COMMAND_SCENE` (`tab-fe2eda7b`), `ASSEMBLY_HISTORY_CURSOR`
(`tab-09a6f82a`) and `REFRESH_SCOPE` (`tab-918c449b`).

## Complete Assembly measurements and final navigation

Six separate processes ran serially in A0, B0, B1, A1, A2, B2 order on the
private ZE0064 fixture. Both executables include the accepted native-array
optimization. No other build or benchmark ran concurrently. Native I/O profiling
was enabled equally. The unchanged scene has 1,289,386 vertices, 1,228,282
triangles, 198,737 display edges, 207,094 reference edges, 131,111 points and
2,774 axes at 861 x 742 logical pixels, DPR 1.5.

| Complete open to first frame | Baseline A | Candidate B |
| --- | ---: | ---: |
| Pair 0 | 46,198.0 ms | 46,506.3 ms |
| Pair 1 | 38,923.6 ms | 38,159.4 ms |
| Pair 2 | 46,074.2 ms | 35,944.5 ms |
| Median | 46,074.2 ms | 38,159.4 ms |

The observed median improves by 7,914.8 ms (17.18%). Results are noisy: the first
pair is slightly slower and unmodified phases also vary. Do not promise this
percentage on every opening. Median typed Part packet loading falls from
9,513.684 to 6,461.223 ms; sampled peak private bytes fall from 14,839,463,936 to
13,846,360,064 (993,103,872 bytes). These measurements and the isolated exact
packet comparisons support retaining the bounded, immutable sharing change.

The final actual navigation check passes at the historical 845 x 742 golden
viewport. All 64 offered identities retain SHA-256
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Five framebuffer comparisons are byte exact; the other two differ by one level
in one and six channels respectively, within the established rendering tolerance.
Orbit, pan and zoom preserve documents and the kernel calculation count and do
not upload geometry. This correctness run opens in 50,499.8 ms; it is not an
additional controlled A/B pair and reinforces the timing variability.

Evidence: `build/native-body-reuse-comparison.json`, per-run loading logs and
`build/native-body-reuse-final-navigation.{out,err}.log`. Frozen baseline:
`zima-cad-cpp-native-array-accepted.exe`, SHA-256
`563B3A1FE093D9B4223863BD0E2AD69A7C8908BC5F9A3C6EBDDC0142E52F9E71`.
Frozen accepted candidate: `zima-cad-cpp-native-body-reuse-accepted.exe`, SHA-256
`C8466E43A3D16B4780AE56454A4C6440A9813110808DD0D895F15D2E956C44DE`.
