# ZIMA Fillet at a conical cutter runout

## Scope and implementation

The isolated `FWEEW.prtz` user fixture has a 60 mm shaft and a tool made by a
straight cut followed by a circular runout. Its two selected root routes meet
plane/cylinder and cone/torus supports. ZIMA Fillet previously attempted to read
a cone as a cylinder and failed. The user's original document was not modified.

The new route branch is restricted to routes containing a conical support whose
surfaces are exactly invariant under the authored straight or circular motion.
It builds a tangent section from the exact supports, then uses the established
prism/revolution and cutter-union paths. Existing non-conical route construction
remains in place. It retains terminal clipping, contact-side selection and
source ancestry. No new native fields or document version are introduced.

The shared wire preview now evaluates cone supports and resolves a circular
terminal against an exact cylinder with a bounded quartic solver. Bounded
half-angle charts avoid the tangent singularity; derivative isolation retains
tangent roots. Candidate intersections are checked against the surface equation.
Display tessellation is not used to define the support or intersection.

## Windows verification

Release C++ build, MSVC 14.51, Qt 6.11 and OCCT 8.0.1. Evidence and disposable
fixtures are under `build/shaft-tool-20261129/`.

| Gate | Result |
| --- | --- |
| User model: ZIMA calculation, valid BRep, native save/reopen and shared wire | Passed |
| User model preview to calculated boundary | Maximum distance 5.07185e-8 mm |
| Synthetic conical runout: rotations 0/37 degrees, both route orders, radii 0.5 -> 1 -> 2 -> 1 mm | All 16 combinations passed |
| Synthetic preview to native boundary | Maximum distance below 5.40e-8 mm; gate 1e-5 mm |
| Each synthetic edit: commit, unchanged commit, Undo/Redo, save/reopen, cold regeneration and volume | Passed |
| Full native planar-edge-fillet suite | Passed |
| Full edge-treatment command suite, including existing sheet, node, radius, section-distance, ownership, lock and rollback cases | Passed |
| GUI user model: published preview, dimensions, Cancel, exact shared-preview comparison | Passed, 5.11 s |
| GUI user model: actual single click, Tree synchronization, whole wire, double-click dimensions and rollback/Cancel | Passed, 3.06 s |
| GUI repeated radius edits 0.6 -> 1.4 -> 1 mm, OK, Undo/Redo, save/reopen, unchanged OK and Cancel | Passed, 5.96 s |
| GUI failed-history recovery with first failed OK private and second unchanged OK unresolved without recalculation | Passed |

Preview, inspection and unchanged confirmation checks assert zero added geometry
calculations and no unintended document/Undo changes. GUI durations describe the
whole automated scenario on this machine, not per-command performance promises.

The native regression covers existing convex/concave and mixed routes, node
branches, oversized radii, rotated/reversed routes, toroidal/cylindrical ribs,
angled ends, planar and curved intersections, spline routes, preceding-radius
contacts, half-turns and returning terminals. See `fillet-regression-2.log` and
`command-regression-8m.log` for the executed cases.

The full command executable initially exhausted its default 1 MiB Windows stack
in the existing joined-sheet test. With the same 8 MiB reserve used by the
application, the complete suite passed. Its CMake target now explicitly uses
that reserve. An older GUI recovery assertion expected the first failed OK to
commit; it was corrected to check the established two-confirmation contract,
including unchanged revision after the first failure and no second calculation.

## Limits and localization

ZIMA volume on the user fixture is 1021476.69327664 mm3; the existing OCCT blend
reference gives 1021476.69738076 mm3. These are not asserted to be identical
algorithms. Their owned face counts differ, and terminal-cap seams are not a
blanket G1 claim. The tangent section construction checks its support contacts.

Linux execution has not been verified here. The synthetic matrix is finite and
does not establish support for arbitrary non-invariant conical routes. The
production change adds no visible text; errors reuse existing translated keys.
Test diagnostics and this development record are English.
