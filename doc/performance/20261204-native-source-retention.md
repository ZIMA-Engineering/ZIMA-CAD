# Retaining native sources without copying prior geometry

## Scope and cause

Assembly hydration retains loaded Part and Assembly documents for the eventual
owner-thread handoff. This prevents a second disk read when the first scene is
published or a component is opened in its own tab. The retained Part also owns
its calculated history boundaries.

On the current Windows MSVC build, neither `LoadedPartSource` nor
`LoadedAssemblySource` is nothrow move constructible. Growing the private vectors
in `PreparedNativeDocument` therefore copies prior elements to preserve the
vector's exception guarantee. The copies include the large Part boundaries;
this work does not resolve any new reference or calculate new geometry.

Use a deque for those two private, append-only source queues. Appending no longer
relocates prior sources. Iteration and handoff retain their original order.
Source reading, validation, current-open-document authority, file-stamp guards,
native storage and scene construction remain on their existing paths. No
placement solver or persisted format is changed.

## Initial diagnostic

`build/source-retention-probe.cpp` uses the ordinary Assembly loader on the
isolated ZE0064 fixture, with either vector or deque retention. It records
the original address of each Part's last boundary vertex array before retention
and checks it after all sources have been read.

| Storage | Load, ms | Retention callbacks, ms | Relocated nonempty packets |
| --- | ---: | ---: | ---: |
| vector | 21,206.6 | 3,173.42 | 208 |
| deque | 20,729.9 | 0.3551 | 0 |

Both runs retain 214 Parts and 19 nested Assemblies, with 557,925 unique-source
vertices, 527,370 triangles and 85,011 reference edges. Both perform zero Body
calculations. This single diagnostic pair identifies unnecessary copying; it is
not a repeated full-application speedup measurement. In particular, its total
load difference is smaller than the eliminated callback time.

Baseline application SHA-256:
`596056684DD56AC4FE75EF9D1ED45381E0FCCE87452235D7F994C7BB7C3E9AEB`,
frozen as `zima-cad-cpp-source-retention-baseline.exe`.

## Full-application measurements

Six fresh processes alternate the frozen baseline and candidate in the order
A0, B0, B1, A1, A2, B2. All runs are retained in
`build/source-retention-comparison.json`. No build or second benchmark ran
concurrently. This does not control unrelated activity on the user's computer.

| Run | Baseline first frame, ms | Candidate first frame, ms |
| --- | ---: | ---: |
| 0 | 35,817.1 | 34,036.9 |
| 1 | 35,499.7 | 31,912.8 |
| 2 | 37,259.8 | 32,113.8 |
| Median | 35,817.1 | 32,113.8 |

The median complete first-frame improvement is 3,703.3 ms (10.34%). Median
source hydration decreases from 26,089.05 to 22,665.412 ms. Part loading itself
is effectively unchanged: 16,037.485 versus 16,008.655 ms. This distinguishes
the eliminated retention copies from an unrelated improvement in disk/cache
reading. Median peak working set is 13,298,315,264 versus 13,271,498,752 bytes;
sampled peak private bytes are 13,834,588,160 versus 13,887,610,880. This change
does not establish a meaningful memory reduction.

All six runs use the same 861 by 742 viewport at DPR 1.5, 1,289,386 vertices,
1,228,282 triangles, 198,737 display edges, 207,094 reference edges, 131,111
points and 2,774 axes. These are measurements of this fixture and machine, not
a guarantee for every document or system load.

Accepted candidate SHA-256, frozen as
`zima-cad-cpp-source-retention-accepted.exe`:
`0B23D207E261AAB215CC4D0CD9B698A485C90726A917FBFC9F72F1956A5EEDB4`.

## Verification status

All five selected suites passed in 34.20 seconds, recorded in
`build/source-retention-native-checks.log`: native documents, component sources,
component opening, activation, and five-language translations. The new native
handoff case covers 17 distinct saved Parts, placed occurrences and out-of-order
promotion of every retained source; it compares the exact serialized authored
documents, calculated boundaries and scene references. Existing tests additionally
cover nested repeated sources, current unsaved documents, changed files,
Undo/Redo and native reopening.

- `build/source-retention-final-navigation.out.log`: large-Assembly mouse
  navigation and 64 candidate identities match digest
  `723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
  Six of seven golden frames are byte-identical; the remaining frame differs
  by one channel level at six channels, within the unchanged existing tolerance.
  Orbit, pan and zoom perform zero geometry uploads; document state and kernel
  calculation count remain unchanged. This verification uses an 845 by 742
  viewport and records a 32,168.6 ms first frame; it is not another A/B pair.
- `build/source-retention-final-tabs.out.log`: source opening and tab restoration,
  appearance preview/Cancel/OK/unchanged OK, Assembly display and Undo passed.
- `build/source-retention-refresh-gui.log`: refresh-scope GUI checks passed in
  the private document directory `build/verification/tab-7272d9a2`.

Keep the change. The normal development executable and root launcher remain
untouched pending the complete release verification.

Localization review: no user-visible strings or translation keys are changed.
The implementation is shared C++; Linux execution is not yet verified.
