# Assembly measurement and point-on-path motion

Windows x64, 2026-12-16. The implementation is shared C++. Linux was not run.

## Assembly measurement

Body measurement in an active top-level Assembly inspects the last published
construction state. It reads immutable physical results without building a
flattened scene, recalculating Parts, solving mates, creating a Part history
record or saving the Assembly. Movement during playback does not redefine the
construction state. Reopening the dialog reads the current published data.

- Volumes and surface areas are sums over occurrences, including hidden and
  repeated components. They do not represent a Boolean union or exposed area.
  Suppressed occurrences and skeletons do not participate.
- Each child centroid and central tensor is transformed through the placement
  hierarchy. The mass-weighted merge uses the parallel-axis theorem. The
  geometric centre is labelled separately when mass distribution is unknown.
  A stored heterogeneous mass does not supply a uniform material density.
- Missing, unresolved, invalid or deferred geometry produces an explicit
  geometric subtotal with the number of exclusions and the first affected
  component. Assembly mass and inertia are withheld in this case.
- A native regression checks nested 90-degree rotations, translation, unequal
  densities, hidden and suppressed instances, missing density, missing source
  and deferred physical data. The expected mass is 6 kg and the central
  diagonal moments are 12.5, 0.4 and 12.9 kg mm².
- The GUI contract uses two Parts with different materials. Inspection shows
  18,000 mm³ and 0.0795 kg, checks the weighted centroid, and closes with
  both OK and Cancel. It asserts unchanged document state and no solid calls.

For an already open private copy of POKUS, action trigger through Qt event
processing and dialog availability took 98 ms and 26 ms on successive opens.
The 1,019 measurable occurrences yielded the same geometric subtotal both
times. One invalid import, `ze0118-0000-0000_part-203_1.prtz`, was identified.
The measurable Parts in this copy did not provide material densities.
Opening the document itself is outside those timings. The two-Part native
cam returned 16,260 mm³ (rounded), 0.124798 kg and central inertia.
The independent volume and mass equations are `5000π + 552` mm³ and
`5000π × 7.85e-6 + 552 × 2.7e-6` kg.

## Spatial point on path

The route comes from the existing connected placement geometry of an ordinary
Sketch or a native 3D Curve. The saved reference names its branch and optional
occurrence. Display samples are used only for the green wire. Motion evaluates
the native rational supports. Point and path can come from immediate Part
occurrences. A path drawn in the Assembly can also follow a moving carrier.
A direct point coincidence to an Assembly Point on a whole route can be
inferred in placement-driven motion when there are no other placement rows.
This inference supports one such guided member. A saved explicit guide takes
precedence. There is no general surface-contact or force model.

The [native example](../../examples/mechanisms/eccentric-cam/README.md)
uses a grounded-axis rotating disk and an independent vertical slide.
The solver checks both transverse conditions and rejects a missing or
ambiguous intersection. The native test checks the analytical contact at
722 signed angles, a blocked independent slide, reset, reference identity,
Undo/Redo, source suppression and recovery. The GUI test opens the actual
sample, inspects the attachment and checks 200 motor steps over a full turn.
The placement test crosses a two-segment Sketch junction in both directions
without changing authored station or history. Normal Point entry also runs
through the View with whole-route cycling, confirmation and native reopen.

## Persistence

Assembly format 47, payload 61, extends the optional spatial follower.
Older payloads preserve their original fixed Assembly path meaning. Runtime
density data is reconstructed during hydration and adds no persisted fields.
Both mm and inch Assembly start templates were regenerated. A read, isolated
save and reopen check compared serialized definitions and original bytes for
111 factory Assemblies and a retained private copy of the ZE0176 Toyota
Assembly. Each input passed without solid calculation. The native v9 fixture
remained unchanged. No factory model or production project was batch converted.
