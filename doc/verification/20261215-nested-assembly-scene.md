# Regenerating a visible nested Assembly branch, 2026-12-15

## Scope

This extends the [scene refresh measurements](20261215-assembly-scene-refresh.md)
to a nested root. Explicit Regenerate still visits dependencies and solves mates.
A placed subassembly can contribute hundreds of immutable leaf packets. Matching
takes place before dispatch. Reuse requires the same component frame and source
identity and the same immutable leaf input. Moving a parent invalidates all its
child transforms. Independent work uses at most four threads including the
caller. Each job owns a distinct result slot. Frame merging, reference publication
and GPU upload preserve the original order.

Shading uses the same worker loop after the existing position, index, face and
packet-boundary checks. Each leaf keeps its original normal calculation and
summation order. A face split across packets still requires whole-mesh shading.
Small jobs use the serial path. The View can index face references in parallel
with midpoint preparation. It reuses complete native root envelopes only while
the material is intact. Splitting authored annotations or filtering surfaces
still takes the regular bounds path.

An unchanged refresh releases its temporary reference owner before publishing
annotations. This lets the existing ownership check transfer private material
without copying the complete reference geometry. Other readers still retain
their snapshots. The local annotation pass checks the descendant tree once.
There are no changes to mate equations, reference formats, Undo ownership,
tab navigation or localized strings.

## Windows Release measurement

A local instrumented GUI build and the same probe linked against `9ac268993`
opened a private copy of a 471-occurrence Assembly. The probe counted triangles
by root path and selected the largest visible subassembly. Its 392 occurrences
accounted for 2,056,206 of 2,110,270 displayed triangles. The full scene had
210,509 original edges. An earlier exploratory test moved an invisible branch
and was excluded. No customer files or images are included.

The probe moved the parent along Z by 1, 2 and 3 mm in separate in-memory
trials. Each trial measured an unchanged Regenerate, Regenerate after committing
the move, then Regenerate after Undo. Timings start at the action and include
event processing, a presented frame and GPU completion. Opening, the initial
warm-up, committing the edit, Undo itself and independent verification are
outside these intervals. Both versions ran with the same profiling options
at 1481 x 947 logical pixels, scale 1.5, on an NVIDIA RTX PRO 5000 Blackwell
laptop GPU. Times below are medians of three trials in milliseconds.

| Regenerate input | Before | After | Time saved |
| --- | ---: | ---: | ---: |
| No change | 722 | 411 | 43% |
| Parent moved | 6,214 | 4,522 | 27% |
| Placement restored by Undo | 6,145 | 4,627 | 25% |

For the six changed frames, median scene building fell from 2,246 to 1,388 ms.
The triangle upload phase including CPU shading fell from 1,275 to 859 ms.
Each moved or restored placement transformed 775 packets in the affected branch
and shaded 2,056,206 triangles. The viewer retained shading for the other 54,064
triangles. Each changed frame still required a full base publication and one GPU
upload. Unchanged samples required neither. No timed action calculated a Body.

## Checks

* After each action a separate complete placement solve had to reproduce the
  occurrence snapshot. The probe checked revision stability, reference packets,
  valid placements and exact triangle index and face ownership order. Every
  mapped triangle corner had to follow its parent displacement within 1e-7 mm
  or stay in place for a sibling.
* A separate run enabled `ZIMA_VERIFY_OBJECT_ENVELOPE_PUBLICATION` and
  `ZIMA_VERIFY_ASSEMBLY_SHADING_EQUIVALENCE`. Both complete comparisons passed
  across the ten states. The GPU framebuffer comparison against the baseline
  found at most 47 differing channel values per frame in the timed run.
  The maximum difference was one level out of 255.
* All 27 selected CTest cases passed, including the edge fixture, two-sided
  picking, component dragging, history, refresh scope, chain solving, source
  changes, visibility, presentation and translation coverage. Forced packet and
  viewer workers exercised small test fixtures. The native tests included eight
  whole-source scene comparisons and 60 byte-exact shading comparisons. The
  extended visibility test checks two regenerations of a rotated nested group
  sharing a Part with another occurrence. It verifies retained material, camera,
  coordinates, face identities and reference-copy counts.
* The timing probe was local. These results cover explicit regeneration of this
  model on Windows. They do not measure interactive drag latency, editing a
  source solid, solver speed in isolation or every nesting pattern. Linux was
  not run.
