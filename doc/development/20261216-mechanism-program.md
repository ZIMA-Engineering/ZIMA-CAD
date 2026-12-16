# Placement states and motion programs

Design status, 2026-12-16. Named positions are available in component
Placement and the Assembly Family Table. A Drawing can use an evaluated
Family variant. The Program editor, transferring a simulated pose and
selecting a position directly in a drawing view remain proposals. The existing
[mechanism notes](20261209-mechanisms-followup-scope.md) cover drive
capabilities and dynamics separately.

## Ownership and the return to Assembly

**Keep Program in Mechanisms.** Assembly Placement defines the construction
position, its native references, sides, lock state and limits. It should work
without a simulation. For a slide, set the mate distance to 0 mm, enter
Retracted under **Named positions** and click **Save position**. Set it
to 100 mm and save Working. Select a name to preview it. Selecting the
same name and saving an edited value updates that position. Use **Rename
position** to change the label while keeping its identity. All changes
remain private until OK. Cancel discards them.

In the parent Assembly Family Table, use **Add component position** to
choose the occurrence. Assign a position in each row or leave **Base
position** to follow the construction placement. Add a separate column for
each additional component that participates in the same machine state.
Presence remains independent. Remove all uses of a position before deleting
it and remove the column before deleting the last position on the occurrence.
For technical details see the [verification record](../verification/20261216-component-positions.md).

Proposed extensions for motion programs and drawings

- A drawing uses construction by default. A view could explicitly select a
  saved state, independently of the current simulation time. It must keep its
  object identities, report a broken state and respect manual regeneration.
  A view never follows the playback cursor.
- A mechanism can adopt or release placement rows by identity for that
  mechanism alone. Retain active constraints and joint bounds. Simulated
  dragging, solving and playback affect the preview only. Pause retains
  the preview. Reset and exit restore construction. Cancel or failed
  simulation cannot create a placement edit.
- Offer **Save as position** separately for a useful preview. First reapply
  the Assembly constraints and validate all related values. Reject any pose
  that only works with temporarily released mates. Replacing construction
  would require a separate explicit Placement edit with Undo/Redo.
- Example: in simulation a part can pass from a fixture to a gripper. Change
  the temporary attachment at the handover instant, preserving the world
  transform. Reject incompatible contacts and conflicting drives. Ownership
  of the occurrence stays with its immediate Assembly. A handover needs no
  permanent mate to a robot link and no second instance of the part.

## Tool and targets

Use ordinary authored points and their resolved FRONT/TOP frames. A target
may be placed at an endpoint, by distance along a continuous route or at a
fraction of its arc length. Preserve the selected chain, direction and
reference sides. A full closed loop needs an explicit direction and lap
count even when both endpoint identities are equal.

Define the tracked tool frame once relative to its controlled body. Each
target supplies the desired world frame, including orientation. With column
vectors, the required controlled frame is

    world_from_body = world_from_target * inverse(body_from_tracked)

Thus the tool offset rotates with the tool. A separate optional target offset
is expressed in the target frame and defaults to zero. Approach and retreat
belong to a visit. Changing the tool length should not move the workpiece
targets. The direction of travel does not determine the tool axis.

Reject unresolved or contradictory orientation references. A point alone
does not determine any rotation. A single direction leaves roll unspecified.
Use the second plane for a fully oriented target. Keep the existing branch
unless an explicit branch change is requested and feasible.

## Minimum simulation workflow

Choose the tracked point once and set a start target. Each row inherits the
preceding destination. Show both endpoints but avoid duplicate input.

| From | To | Path | Timing | Arrival |
| --- | --- | --- | --- | --- |
| Home | A | Coordinated joints | 2 s | Exact stop |
| A | B | Line | 100 mm/s | Pass within 5 mm |
| B | C | Selected curve, forward | 3 s | Exact stop, wait 0.5 s |
| C | Home | Coordinated joints | 2 s | Exact stop |

- A target can be reused with different arrival rules. Stop, exact pass and
  tolerance-based blending are distinct. A wait requires an exact stop.
  A sharp corner cannot be traversed exactly at nonzero speed with finite
  acceleration. A blend requires permission to leave both adjoining paths
  near the shared target. Never blend across an exact contact or handover.
- Specify either requested speed or segment duration, plus a separate dwell.
  Keep a constant tool orientation or smoothly interpolate the target frames
  along the path. Explicitly handle complete turns. A joint transfer need
  not trace a straight line. Coordinate joint speeds on a common time base.
- Least joint travel is an optional preference among admissible solutions
  over the sequence, including the next move. Compare unwrapped, weighted
  joint changes with explicit scales for linear and rotary axes. Actual
  motor travel needs transmission ratios. Minimum time, energy and travel
  are different objectives. Keep the programmed path and tolerances binding.
- Check intermediate poses, joint limits, orientation and branch continuity.
  A failed solve keeps the last valid preview and identifies the step.
  Distinguish an infeasible duration from an unreachable pose. Do not infer
  collision clearance, load capacity or controller feasibility from IK alone.

## Verification boundary

The existing motion controller already has transient poses, construction
reset, row adoption/release and a full-frame inverse solver. Native tests
exercise an offset tool on an inclined ellipse. These checks cover solver
inputs and outputs only. A future editor must separately verify target
selection, program timing, stops, blending tolerances, repeated visits,
source edits, view-specific state, Cancel, save/reopen and Undo/Redo. Agree
any new persistence and shared placement contract before implementation.
