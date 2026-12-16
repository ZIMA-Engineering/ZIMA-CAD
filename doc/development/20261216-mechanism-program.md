# Placement states and motion programs

Status on 2026-12-16. Component Placement, the parent Assembly Family Table
and spatial mechanism programs can use named occurrence positions. A Drawing
can use an evaluated Family variant. Transferring a simulated pose to a saved
position and choosing a position directly in a drawing view remain proposals. The existing
[mechanism notes](20261209-mechanisms-followup-scope.md) cover drive
capabilities and dynamics separately.

## Ownership and the return to Assembly

**Keep Program in Mechanisms.** Assembly Placement defines the construction
position, its native references, sides, lock state and limits. It should work
without a simulation. For a slide, set the mate distance to 0 mm and click
**+ New position** above the placement table. Rename the first tab Retracted.
Click **+ New position** again before editing the second tab. Rename it
Working and set the distance to 100 mm. Each tab owns its placement and its
mate rows, including the selected supports, sides and limits. Switching tabs
keeps the edited rows with their position. OK publishes the set and selects
the active tab for construction. Cancel discards all pending edits.

Double-click the component for inspection. The position control in the upper
left of the View shows the occurrence and its current position. Choosing a
position opens a preview in Properties. **Add position to Family Table**
opens the table with the column for that occurrence. Selecting a different
source file in Properties also updates the preview before OK.

In the parent Assembly Family Table, use **Add component position** to
choose the occurrence. Assign a position in each row or leave **Base
position** to follow the construction placement. Add a separate column for
each additional component that participates in the same machine state.
Presence remains independent. Remove all uses of a position before deleting
it and remove the column before deleting the last position on the occurrence.
See the [current verification record](../verification/20261216-motion-program.md)
and the [original position tests](../verification/20261216-component-positions.md).

## Proposed extensions for motion programs and drawings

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
Dedicated approach and retreat controls remain a proposal. Use extra visits
for those moves in the current editor.

Reject unresolved or contradictory orientation references. A point alone
does not determine any rotation. A single direction leaves roll unspecified.
Use the second plane for a fully oriented target. Keep the existing branch
unless an explicit branch change is requested and feasible.

## Minimum simulation workflow

Select a spatial mechanism and open **Motion program**. Choose an Assembly
Point attached to one moving member. Start at construction or a specified
target. Add a step for each visit to a fixed Point or to a named position of
that member. Each row starts at the preceding destination. For a curve,
choose a continuous sketch chain or a 3D Curve. Both endpoints must lie on
the selected route. Extra turns require a closed route. The last row must
stop. Only two adjacent line segments can blend.

Use **Run program** to play, pause and resume. **Construction position**
discards the preview. The mechanism owns the program definition. Assembly
placements and the Family Table remain unchanged during playback.

| From | To | Path | Timing | Arrival |
| --- | --- | --- | --- | --- |
| Home | A | Coordinated joints | 2 s | Exact stop |
| A | B | Line | 100 mm/s | Blend within 5 mm |
| B | C | Line | 1 s | Exact stop |
| C | D | Selected curve, forward | 3 s | Exact stop, wait 0.5 s |
| D | Home | Coordinated joints | 2 s | Exact stop |

## Simulation limits and design goals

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

Requested linear speed sets nominal duration from the path length.
Acceleration at stops and blending affect instantaneous speed. Coordinated
joints use a common duration and solve for the destination frame. Intermediate
tool positions follow joint motion. The player performs kinematic simulation.
It does not optimize the motor sequence, check collisions or dynamics, or
generate controller code. The [verification record](../verification/20261216-motion-program.md)
lists the checks for this implementation.
