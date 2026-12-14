# Skeleton unification and native gear mechanisms

## Scope and input protection

The requested follow-up is disk headroom, the Skeleton owned-Sketch dimension
edit, and editable native gear-pair Assemblies with saved motors. The original
Toyota B1 Skeleton is read-only throughout this investigation. Its isolated input
is SHA-256 `749e60969581a0b9697c0c0274f4ae4223874f00a4234e6456c6e309a2b42a16`.
The operation changes displayed depth from 30 to 25 mm in the owned Sketch of
`01a16eab5e0e7ef0929da8eb63621a10` (Tažení 001), at history boundary 8.

Deletion of two inspected obsolete release/research directories was rejected by
automatic approval review. No alternate deletion method was attempted. Lossless
NTFS LZX compression of the research export and staged build instead recovered
7,343,337,472 bytes; free space immediately afterward was 10,626,228,224 bytes.
The accepted packages, user models and browser profile were retained. Raw evidence:
`build/verification/space-1212.json` and the adjacent compression logs.

## Unification lifecycle

The provenance check previously ran both face and edge unification on a probe.
When cross-source face boundaries required protection, that entire result was
discarded and both stages ran again with protected edges. Edge healing on the
discarded probe is unnecessary for deciding which face boundaries disappeared.

The new path first unifies faces and checks those boundaries. A rejected probe
uses the unchanged protected build. An accepted probe completes its edge stage
on the existing context, then rebuilds initial-to-final history. It does not
repeat face unification. The final published B-Rep receives the same complete
geometric validation; tolerances, ownership rules and reference propagation are
unchanged. This is shared C++ code, without a platform-specific modeling path.

The staged adapter follows the pinned
[OCCT 8.0.1 Build/FillHistory implementation](https://github.com/Open-Cascade-SAS/OCCT/blob/V8_0_1/src/ModelingAlgorithms/TKShHealing/ShapeUpgrade/ShapeUpgrade_UnifySameDomain.cxx):
Build executes faces, edges, then history. The adapter retains the shape context
and clears only the earlier public history before constructing the complete
mapping. `ZIMA_CPP_TEST_FULL_UNIFY_PROBE=1` retains the old path for same-binary
comparison. No shared placement solver or persisted format is changed.

## Verification

The new native comparison covers 12 planar/circular/spherical histories with
four offsets, including subtraction, overlap, touching and separation. Every
published history boundary has identical native definitions, complete viewer
and reference packets (excluding opaque B-Rep serialization), and valid solids
with volume difference below 1e-8 mm³.

Existing edited-placement tests cover 12 combinations of Body rotation,
reference flip and repeated depth edits, plus persistence and Undo/Redo.
Boolean split-edge, multibody, history recovery and the common-parent Sheet
branch matrix (36 attachment variants) also pass. This kernel change does not
alter the Sketch constraint solver or its mouse interaction rules. The actual
Skeleton GUI path is checked separately; these tests are not an exhaustive
Sketcher dimension/drag matrix.

Three same-binary baseline runs took 40.7280, 40.7257 and 41.3602 seconds;
the corresponding candidate runs took 37.6043, 37.0028 and 37.2079 seconds.
Median calculation time decreases from 40.7280 to 37.2079 seconds (8.64%).
Runs were sequential, with alternating order in the middle pair and no concurrent
build or gear calculation. All six have exactly equal native definitions,
reference packets, shape fingerprints, bounds, centroid, volume and topology;
an independent BRepCheck passes. Both paths perform two Body calculations.
Raw logs and `final-benchmark.json` are in
`build/verification/skeleton-hang-1211`.

The production GUI fixture opens Properties, visits its owned Sketch, returns,
performs successive draft edits, and explicitly commits 25 mm. It passes with
37.1654 seconds for confirmation and 71.066 seconds for the complete fixture,
including loading and editing. Peak sampled private memory is 7,142,428,672 bytes.
This separate GUI run is not an end-to-end before/after speed comparison. Its
record is `build/verification/skeleton-unify-gui-1212/results.json`.

The historical 318-second stall has not been reproduced. A measured
improvement in this specific calculation must not be described as a complete
explanation or universal fix for that stall. Linux execution remains unverified.

## Native gear examples

`zima_cpp_author_gear_mechanisms` is an explicit, excluded-from-default-build
authoring target. It calls ordinary Mechanical gear preparation, explicit Part
and Assembly regeneration, native saving and the existing prepared spatial
mechanism solver. There is no separate geometry or animation implementation.

Each example contains two independent editable Parts and one Assembly with two
native reference bearings, one signed rotation-ratio coupling and a saved motor.
Assembly-owned axes provide ground references. No artificial meshing mate or
automatic dependency regeneration is introduced. Source paths are relative, so
the complete example directory is portable.

This exposed a readiness defect: the prepared spatial solver already has an
implicit owning-Assembly ground, but the shared readiness predicate required a
grounded component. The predicate now recognizes explicit spatial joint supports
in the owning Assembly. Exact support resolution, connectivity, missing-source
and invalid-frame checks remain in the existing solver. Planar readiness is
unchanged. No format extension or placement-solver change is involved.

The new Assembly-ground regression covers both support orders, four successive
angles, exact marker equations, Reset, native definition reopen, and rejection
after the support disappears. The existing spatial suite also passes its 648
coordinate updates, 16 support orders, 18 camera-ray gestures, coupled stops,
flexible source inputs, persistence and Undo/Redo checks. The unchanged planar
suite passes 2,304 poses and the nested source-display buffer checks. Motion
does not perform a Body calculation or change native state.

The five cases are continuous CNC herringbone, double helical with a relief
groove, internal helical, curved-tooth bevel, and hypoid. Continuous herringbone
uses the authored cutter-envelope reversal and center relief; it is distinct
from joining two ordinary helical gears. Both herringbone examples are centered
on XY. The face-milled cases use the existing conjugate-pair pitch frames.
A common rigid presentation frame turns both face-milled members and their
bearings together so the default isometric View exposes the toothed side.

Acceptance includes native reopen, density/mass publication, 1,441 motion poses
over ±720 degrees, fixed bearing centers, exact ratio/orientation equations,
unchanged document revision and zero material calculations during motion.
Seventeen B-Rep intersection phases and an intentionally wrong tooth phase check
the pair oracle. Finite phase sampling and numerical overlap budgets are not a
continuous collision proof or cutter-holder/load/manufacturing certification.

All five native pairs pass. Their signed speed ratios are -1/2, -1/2, +1/2,
-1/2 and -5/96. The respective maximum sampled overlaps are 0, 0, 0,
9.24e-8 and 1.12e-4 mm³; intentionally wrong phase produces substantial
interference in every pair. The JSON companion records tolerances, physical
masses and hashes of the fifteen native files.

The production GUI fixture opens each saved Assembly, activates its mechanism,
triggers Prepare, verifies 120 signed motor coordinates and visible movement,
then exercises the real timer Start/Pause actions and Reset. All five pass with
unchanged native state, camera and source mesh buffers, and zero Body
calculations during motion. Leaving Mechanisms clears the transient display.
The final herringbone, bevel and hypoid captures were visually inspected.

The [five gear pairs](../../www/0300-documentation/work-examples/04-GEARS)
are tracked with the work examples. Copy each `GEX-N-mechanism.asmz` with
its matching `GEX-N-driver.prtz` and `GEX-N-driven.prtz`. Open the Assembly,
activate **Gear pair motor** in Mechanisms, then use **Evaluate constraints**
and **Start motor**. Use **Construction position** to restore the initial pose.

| Pair | Teeth, driver / driven | Driven / driver rotation |
| --- | --- | --- |
| GEX-1, CNC herringbone | 20 / 40 | −0.5 |
| GEX-2, grooved double helical | 20 / 40 | −0.5 |
| GEX-3, internal helical | 30 / 60 | +0.5 |
| GEX-4, spiral bevel | 20 / 40 | −0.5 |
| GEX-5, hypoid | 5 / 96 | −5/96 |

The starting speed is 15 degrees per second. The authored ratios are constant.
After changing tooth counts, update the ratio, placement and phase, then
regenerate the Assembly. The [verification record](20261212-skeleton-unification-and-gear-examples.json)
contains the individual checks for all five pairs.

The authoring utility's diagnostics are developer-facing English. Persisted
example names follow the English authored-content convention. No localized
application control or other user-interface string changes in this patch.
The production INI/JSON catalog merge and placeholder audit passes for all five
languages: 6,135 Qt keys and 979 named keys per language, with coverage of 5,660
production translation calls. No changed UI text requires new translations.

## Local delivery

The tested GUI and CLI replace the normal local development executables; the
previous binaries are preserved in `build/verification/before-skeleton-gears-1212`.
`zima-cad.bat` remains unchanged and resolves to the tested GUI. The installed
runtime also passes the real herringbone motor GUI fixture. Both executables
identify themselves as modified development builds, not an immutable release.
GUI SHA-256: `f77a85b61d5c06f8874fb19e8a20dba7962918927c54ab94fdd1d50e1812e39b`.

The existing signed 2026121101 package, published tag and accepted portable
installation are unchanged. This follow-up does not publish a new Windows
release or replace its prior release evidence. Unrelated working-tree changes
are excluded from the isolated build and commit.
