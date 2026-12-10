# Repeated exact reference geometry during native loading

Status: rejected after six complete-operation measurements. Production code
is restored; the candidate and its checks remain private experimental artifacts.
No native format or required storage contract changes.

## Cause and scope

The accepted shared-array reader and Body input/output sharing still decode
identical original-reference packets repeatedly inside one calculated Body and
its history. This includes exact spline and surface definitions, occurrence
identities, measured lengths, side metadata and native reference coordinates.
The result is already available in typed form after the first validated decode.

The candidate retains at most four decoded reference packets within one top-level
Body load. Recursive calls on that thread share the scope; parallel history rows
have independent scopes. Reuse requires the exact complete stored JSON value and
the same immutable string and array pools. The established exact comparator
preserves numeric representation and signed zero. A miss runs the complete
existing decoder. Returned geometry has ordinary value semantics; no mutable
vectors are shared between independently editable results.

The input JSON tree and pools outlive the scope. RAII clears the thread-local
scope on success or exception. No reference cache survives between source loads.
The fixed retention bound prevents comparison cost from growing quadratically
with the number of unique history states. It bounds entry count, not the size of
one geometry packet; measure actual peak memory before accepting the change.

This changes no solver, attachment, source invalidation, modeling precision,
file format, dependency ownership or UI text. It is separate from the proposed
per-subassembly prepared geometric result. That proposal remains experimental;
its first JSON-based prototypes do not provide a useful loading improvement.

## Private representative probe

`build/reference-geometry-reuse-probe.log` records A/B/B/A typed loads for three
private ZE0064 Parts. Both paths include previously accepted optimizations.
All twelve full native serialization digests match their respective original.
Each candidate load finds four repeated packets among two unique packets;
exact comparison takes 0.42–1.63 ms. The prototype was unbounded; the production
candidate limits retention to four entries and must be measured independently.

| Part suffix | Baseline typed-load median | Candidate median |
| --- | ---: | ---: |
| `part-8` | 1,916.97 ms | 1,598.31 ms |
| `part-2` | 396.967 ms | 335.551 ms |
| `part-46` | 418.077 ms | 322.976 ms |

These exclude file reads, decompression, cache expansion, result serialization
and display. They are not complete Assembly speedups.

## Verification gates

The native contract compares decoded data with the standalone reference decoder,
which does not use a Body memo scope. Cover complete reference serialization,
exact spline and analytic surface data, occurrence identities, selected side,
measurements, signed zero, independent edits, pooled/unpooled loading, more
unique history packets than the retention bound, parallel history rows, changed
source data and malformed-input rejection followed by another valid load.

Run the existing native document, dependency transaction, component, Body-link,
Assembly-command and five-language catalog gates. Follow with actual GUI history
and changed-source checks. Alternate fresh-process baseline/candidate complete
Assembly loads against the accepted Body-sharing executable, compare first-frame
time, peak memory and reference counts, then verify actual navigation and
selection identities. Keep the candidate only if the complete operation benefits.
Linux and packaged-release verification are separate outstanding gates.

## Native and actual GUI results

Seven Windows CTest gates pass in 49.02 s, recorded in
`build/reference-geometry-reuse-native-checks.log`: cache storage, translations,
native documents, context-reference transactions, component commands, Body links
and Assembly profile commands. The added independent-reference oracle covers
all three decoding modes and the failure/recovery cases described above.
Existing native suites supply document persistence and transaction coverage.

Actual application checks pass in `build/reference-geometry-reuse-gui-checks.log`:
`ASSEMBLY_COMMAND_SCENE` (`tab-6dae7767`), `ASSEMBLY_HISTORY_CURSOR`
(`tab-b9a3210e`) and `REFRESH_SCOPE` (`tab-705f8e64`). These cover ordinary command
scenes, rollback/history and current source refresh. No user-visible strings
changed; the shared five-language catalog validation also passed.

## Complete-operation result and rejection

Six separate application processes ran serially in A0, B0, B1, A1, A2, B2 order.
The baseline is the accepted Body input/output-sharing executable, SHA-256
`C8466E43A3D16B4780AE56454A4C6440A9813110808DD0D895F15D2E956C44DE`.
The candidate SHA-256 is
`9C1B8FDAEA99AC99CF818ADB5F36FCF2F269D59C618A83F90DFD8E1EAF374115`.
No build or other benchmark ran concurrently. Scene counts and viewport match:
1,289,386 vertices, 1,228,282 triangles, 198,737 display edges, 207,094 reference
edges, 131,111 points and 2,774 axes at 861 x 742, DPR 1.5.

| Complete open to first presented frame | Baseline A | Candidate B |
| --- | ---: | ---: |
| Pair 0 | 43,401.7 ms | 43,370.0 ms |
| Pair 1 | 42,922.3 ms | 42,928.0 ms |
| Pair 2 | 44,574.3 ms | 42,189.9 ms |
| Median | 43,401.7 ms | 42,928.0 ms |

The median difference is 473.7 ms (1.09%), with essentially no complete-operation
improvement in the first two pairs. Typed Part decoding consistently improves
(median 7,151.770 to 6,102.161 ms); complete Part loading improves from 21,394.581
to 20,454.550 ms. This does not establish a useful repeatable first-frame benefit.
Median sampled private memory decreases only from 13,870,247,936 to
13,824,110,592 bytes. Do not retain the extra memoization/lifetime complexity on
this evidence. The user's requirement is useful end-to-end improvements.

Evidence: `build/reference-geometry-reuse-comparison.json` and its six loading
logs. The rejected source and regression are preserved as
`build/reference-geometry-reuse-candidate.cpp` and
`build/reference-geometry-reuse-contract.inc`; the rejected executable is
`zima-cad-cpp-reference-reuse-rejected.exe`. The production loader was restored
from the immediately preceding accepted state, retaining shared arrays and
Body input/output reuse. The memo-specific test hook was removed with it.
No additional large-navigation test is required for a discarded candidate;
the accepted baseline already passed that check.
