# Assembly edits, independent Body histories and STEP import

These changes follow the Windows 2026122403 source. They affect the shared
C++ implementation. They add no persistent fields or user-visible strings.

## Reuse boundaries

- A large direct Assembly scene keeps completed occurrence bounds when the
  immutable source, occurrence, document, component kind and placement still
  match. Construction, Sketch, weld, cut and displayed placement dimension
  contributions retain the complete pass. The root bounds still use the
  current scene. Midpoint preparation in large Assemblies groups edges by
  owner, retaining occurrence paths, exact line geometry, ambiguity checks
  and generated point order.
- A cold graph with at least four independent extrusion or revolution
  Bodies can schedule local histories concurrently. The worker count is
  capped at eight and work ahead is bounded. References between Bodies,
  copies, links, sheet operations and retained operands keep the regular
  evaluator. Warm edits still use the existing incremental path. Publication,
  cache insertion and error reporting follow history order. A restored live
  operand carries its original references and history frame.
- For multiple definitions in one prepared STEP document, index the transfer
  entities once per topology kind. Resolve each runtime shape in local order,
  retaining location preference and ambiguous matches. For eligible repeated
  frozen components in a cold import, reuse the immutable local result only
  within the evaluation. Each occurrence keeps its own placement and rebound
  references. Mesh deflection, local transforms, source identity and shared
  topology constrain eligibility. Each operand is still validated and meshed.
  No lookup survives an import or uses a filename as proof of geometry.

## Windows measurements

Release build on 24 logical processors. Times are medians of three trials per
mode on the same machine during package verification. Assembly and STEP runs
alternated the pre-change executable and the development executable. Each
multibody trial ran serial first and then scheduled on a fresh kernel.

| Operation | Baseline | Updated |
| --- | ---: | ---: |
| Changed subtractive extrusion, OK through presented frame | 4465 ms | 3991 ms |
| Nested scene final envelopes | 123 ms | 25 ms |
| Root scene final envelopes | 259 ms | 47 ms |
| Initial calculation of 24 Bodies, full properties | 298 ms | 84 ms |
| Same graph with recovery and deferred properties | 226 ms | 72 ms |
| STEP ZE0026, 501 occurrences | 32115 ms | 25051 ms |
| STEP topology capture and archive | 7344 ms | 4297 ms |
| STEP history calculation and viewer packet | 17707 ms | 14065 ms |

The isolated POKUS Assembly test changed a hole in a nested active Part.
Six occurrences were rebuilt in the 471-component Assembly. The top scene
reused 2,095 packets and built seven. Both versions already reused unaffected
geometry. The frame and midpoint changes reduce remaining publication work.
Flattening, display indices and rendering still contribute to the elapsed time.
The 24-Body test measures kernel evaluation only, with 8 revolutions and
16 extrusions with cuts. The STEP interval includes product inspection,
capture, ownership, local histories and viewer packet construction. It ends
before GUI upload. Individual phases overlap or have separate medians.

## Correctness checks

- Compared native scene frames and serialized geometry against whole-source
  composition. Verified midpoint positions, order, owner paths, existing
  points, seam exclusion, reversed duplicates and ambiguous fragments.
  The isolated GUI exercised the unsaved Part edit, active context, nested
  references and sides, return to the Assembly, Undo and Redo.
- Compared serialized Body boundaries with forced serial execution, including
  replay, a radius change and error recovery. Repeated STEP tests vary
  deflection, local position and measurement demand. The ZE0026 import
  matched the serial evaluation of the same frozen inputs at all 501
  boundaries. Of these occurrences, 415 reused a local result. The output
  had 508,222 triangles and 30,149 edges. Batch capture was also compared
  with individual archive bytes, ordered identities and locators.
- Reproduced two older STEP property test failures with the unmodified
  kernel. Their whole-face Gauss reference predates rectangular spline span
  integration. Where span splitting applies, the tests now require exact
  agreement with serial span integration while retaining independent GK
  volume and analytical checks. Other domains keep the prior comparisons.
- All 25 selected kernel, document, Assembly, viewer, GUI, stock, FEM
  source and translation checks passed in the normal Windows build. The
  wide and short CNC herringbone fixtures and the serial versus parallel
  spline span tests also passed in a separate verification directory.

This work was measured on Windows only. It does not establish a timing for
other hardware, Linux, arbitrary STEP assemblies or dependent Body graphs.
