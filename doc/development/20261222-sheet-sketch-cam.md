# Sheet metal, Sketcher and CAM review, 2026-12-22

## Scope and compatibility

The review covered the changed editors, view selection, analytic support
geometry, persistence boundaries and the CAM inspector. Existing document
fields store the new editor choices. No schema or conversion change was
required. Placement still uses the shared solver. The Windows checks below
are development results. Release packaging runs its own acceptance checks
from the tagged commit. Linux and macOS were not exercised.

## Sheet metal

- The shared exclusive row binds to a stable endpoint or midpoint. The
  selected button remains cyan. Edge attachment controls the sketch plane
  and locks manual rotation reversal and side swapping for a revolved
  sheet. A free revolution retains both sides. A twisted strip keeps one
  branch and accepts width changes from either end or the midpoint.
- Sheet Cut uses a symmetric option and two adjacent side editors.
  A swap moves the end condition, length and target together. The
  independent second length survives a temporary switch to symmetry.
  Empty sketches report a localized validation error. Preview-only Bend
  end offsets use the authored outside placement even before history
  insertion. The ordinary double-click path is unchanged.
- Unbending supplies a second analytic bend-line reference on the opposite
  skin. A selected matching face determines which reference is accepted.
  The companion stays out of normal rendering and drawing annotations.
- A Boolean can merge a cylindrical rim's end face into a preceding Flat.
  The selection index now follows the cylindrical skin in either face order.
  A foreign cap requires the generated rim or its descendant and a matching
  end plane. The native tests reject unrelated edges and displaced planes.
- A copied five-feature Part with two Flats, two Bends and an attached
  revolution reproduced four rejected arcs. The corrected selection and
  commit probe passed all four arcs at three positions with an 8 × 8 mm
  tab. It checked one valid solid, save/reopen and Undo/Redo. The separate
  GUI fixture covered the buttons, width, manual offset, replacement,
  confirmation and Cancel. The stored tab offset is relative to the arc
  midpoint. Recheck alignment after a later change to the parent arc.
- Other Windows checks included 40, 20 and 32 mm strip widths, the
  sheet state and revolution GUI tests, the Profile and Bend dialogs,
  projected axes, the cut editor and downstream material.

## Sketcher verification matrix

| Area | Actions and checks on Windows |
| --- | --- |
| Circular spline tangency | 84 circle variants and eight arc combinations. Interpolation and control splines, reversed selection, explicit or shared incidence where applicable, repeated slides, radius and tangent equations, retained contact after removing tangency. The GUI checks marker colour, blocked tangent editing, drags, Undo/Redo and reopening. |
| Rounded tangent profile | 1,792 native variants covering rotated and external supports, selection order, driving and reference dimensions, lock and freedom states. Three GUI modes each exercise span, height, crown and corner radius, and flank angle. The test reads the active draft, verifies displayed values through successive edits and drags, checks Undo/Redo, then saves and reopens after confirmation. |
| Parallel distances | Both endpoints must satisfy the signed line distance. A constrained 10 mm offset rejects a conflicting 15 mm edit while an independent point distance remains possible. Rectilinear and general solver checks include reversed geometry and 384 external point/line cases with edits, drags and reopening. |
| Witness lines | GUI angle sectors include the dashed axis. Pixel checks distinguish the clipped overlap from the visible extension. Dimension arrows and text retain their layout. |
| Related operations | The Sketcher, trim contact, contour drag, midpoint profile, native tangent contact, double-circle tangent and viewer tests passed. The GUI tests use private working directories for their generated documents. |

These checks cover representative native and read-only external cases.
The mouse tests do not repeat every solver permutation, imported spline
representation or combination of simultaneous driving dimensions.

## CAM

The machine and fixture examples were saved and reopened. The spindle,
chuck and three jaw Bodies were checked against the analytic volume of
two annular cylinders and three rectangular prisms. The machine editor
round-trips X/Z turning limits and restores Y for milling. Turning still
fails the unsupported-machine check at calculation.

The Windows CAM and localization run passed 13 tests, including 334
setup and tool UI checks. The inspector tests cover feed-weighted seeking,
manual stepping, pause, stop, speed changes, the exact final endpoint,
replay and unchanged document state. The clock uses a single origin for
each speed interval to avoid accumulating per-frame timing errors.
The CAM tests also cover profile milling, NC blocks, swept volume, stock,
collision, clamping, persistence and setup chaining. This is a geometric
preview. No controller or physical machine was tested.
