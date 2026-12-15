# Assembly mate regeneration and branch scheduling, 2026-12-15

## Scope

Explicit regeneration validates the dependency graph before reusing a solved
placement. A checkpoint belongs to a calculated document snapshot. It compares
the instance identity and source kind, exact immutable source, hierarchy,
complete mate rows, grounding, validity and input or solved pose. A hit on a
nested source's original input restores its solved pose. A change propagates
through the current graph to every downstream component. Missing or invalid
supports retain the established repair behavior.

For plane, point and axis coincidence between components in a simple assembly,
the existing equation builder receives the moving occurrence and its targets
in document order. The same selection applies to targeted placement previews.
The full scene path remains available for assemblies with cuts, authored
datums, mechanisms, derived copies, hidden or suppressed inputs, angular or
tangent mates and other ineligible cases. The native format is unchanged.

At 32 or more visited occurrences, up to four workers including the caller
can solve independent groups. A fixed or reused target can serve several
groups. A moving target and all its dependents stay together, including
branches with a common downstream occurrence. A single dependency chain
keeps topological order. Workers publish into a private copy and the caller
copies results back only after success. No parallel solid regeneration or
automatic dependency update on tab activation was introduced.

## Reproduction and correctness

Use a Windows Release build with the usual test runtime on PATH. The shared
C++ path has not been run on Linux during this check.

- Run `ctest -R '^zima_cpp_assembly_chain_tests$' --output-on-failure`.
- Run `zima_cpp_assembly_chain_tests 32`, then repeat with 100 and 200.
  Each case has two independent stacks of the given length. The mixed stack
  alternates Parts and modules, each owning a Skeleton and a Part constrained
  to it. Moving a module always moves the whole occurrence.
- For the direct layout alone, run `zima_cpp_assembly_chain_tests 200 direct`.
  Repeat with `ZIMA_CPP_SERIAL_COMPONENT_MATES=1` for the serial control.
  Leave the variable unset for normal scheduling.

The fixture uses analytic planes of native 10 x 12 x 6 mm blocks. It checks
the positions independently within 1e-7 mm and compares the hierarchy to a
full solve from the pre-update poses with current sources. The default test
also covers an unsaved change to 8 mm thickness, nested offset edits, repeated
seed poses, broken support and repair, a changed target, cycles, direct drag
preview and release, Undo/Redo, a native stack round trip and a reversed-order
join on two moving targets. Runtime counters check traversal size and parallel
dispatch. Regeneration alone must not change the history revision or perform a
solid calculation in these fixtures.

## Local measurements

One Windows Release comparison against `3ef7ca5b7`. The table times
`workspace::regenerate_assembly` in milliseconds for two stacks of 200.
It excludes the edit, the independent verification solve and drawing a frame.
The timing samples include normal development load and are indicative only.

| Operation | Parts before | Parts after | Mixed before | Mixed after | Top-level visits after |
| --- | ---: | ---: | ---: | ---: | ---: |
| Initial | 5424 | 68.8 | 3406 | 48.8 | 400 |
| Unchanged | 5106 | 11.7 | 3478 | 12.5 | 0 |
| First in one stack | 5140 | 38.7 | 4002 | 41.2 | 200 |
| Middle in one stack | 5050 | 23.5 | 3407 | 40.8 | 100 |
| Last in one stack | 5256 | 13.5 | 3439 | 18.9 | 1 |

The mixed initial run visits two additional occurrences inside the shared
module. These tests reuse a Part source and deliberately stress mate depth.

A separate layout moved a single Skeleton five times. Median times include
dependency refresh and publication into the workspace.

| Direct children | Serial (ms) | Parallel (ms) |
| ---: | ---: | ---: |
| 64 | 10.5 | 7.7 |
| 200 | 30.9 | 20.4 |
| 400 | 64.6 | 40.6 |

A discarded experiment prepared local supports ahead of a single chain.
For a first-block edit in a 200-block stack, the median of five trials
increased from 42.5 to 46.6 ms. The selected path parallelizes independent
groups only.

## Private assembly checks

A local probe opened a private copy of a 472-occurrence assembly. It added
19 plane mates in each of two nested assemblies (52 and 53 Parts) in memory.
Candidate pairs had overlapping triangles on analytic planar faces. Each pair
was then resolved through the native face references, checking plane distance
within 1e-7 mm and absolute normal dot product within 1e-10 of unity.
The probe compared the resulting nested occurrence hierarchy to a full solve
after the edits and their reversals. The source files and fixture stay private.

The following single samples time explicit workspace regeneration for the
whole 472-occurrence assembly, in milliseconds. No component was re-authored
by the calculation. The changed build reused all 19 composed branches on the
repeat and 14 of 19 on both edits.

| Workspace operation | Before | After | Visited in edited subassembly |
| --- | ---: | ---: | ---: |
| Repeat without an edit | 194.6 | 97.0 | 0 |
| Offset an upstream mate by 0.25 mm | 207.3 | 119.2 | 5 |
| Offset a leaf mate by 0.25 mm | 179.5 | 94.5 | 1 |

A separate GUI probe used the 53-Part subassembly, 19 contact mates and
338,266 displayed triangles. Each sample triggers the actual Regenerate
action, processes events and waits for a painted and presented OpenGL frame
with GPU completion. An independent full solve uses a separate scene cache
outside the timed interval. The test viewport was 1481 x 947 at device pixel
ratio 1.5 on an NVIDIA RTX PRO 5000 laptop GPU. Medians of three trials,
in milliseconds, exclude the preceding edit. Other local verification ran
concurrently. Both builds completed without a solid calculation or revision
change during regeneration.

| Regenerate through frame presentation | Before | After |
| --- | ---: | ---: |
| No change | 1122 | 668 |
| Move the base by 1 mm | 1358 | 775 |
| Offset a leaf mate by 0.25 mm | 1337 | 777 |

The workspace and GUI measurements describe different scopes. Display mesh
composition, picking preparation and GPU uploads still contribute substantial
latency. The full 472-occurrence assembly was measured at the workspace
boundary only.

## Drag history

Both mixed drag fixtures reproduced a discarded scene on the previous Windows
build. The first release committed one move and initialized appearance metadata
during source refresh. The latter advanced the data generation again while
preserving the geometry generation. Release and history replay now check the
single transaction first, then compare geometry generations across refresh.
The next action still checks the exact data generation and viewer publication.

The independent and repeated drag tests passed with unchanged camera,
placement, reference identities and prepared scene reuse on Undo/Redo.
The source-change test modifies a private closed Part before Redo. Both
occurrences must reflect the 3 mm depth change without restoring stale geometry
or recalculating the solid in the Assembly. Additional runs covered metadata,
visibility, camera changes, cancellation, return to origin and no movement.
