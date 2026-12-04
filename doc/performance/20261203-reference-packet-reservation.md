# Reserving complete viewer reference packets

Status: rejected after complete-operation measurements. The experimental
reservations and their diagnostic were removed. The earlier, separately verified
ReferencePath sharing and command lifecycle changes remain in place.

## Cause and bounded change

`MeshView::Impl::rebuild_persisted_reference_mesh` prepares the original-reference
packet used by picking. Its solid prefix keeps exact authored references and
the existing triangle coordinates. Screen-constant Origin/work-plane helpers
are then appended from their displayed borders, so the picker follows the
visible planes through zoom.

The previous reservations covered the accepted solid triangles only. Appending
the first helper therefore exceeded the reserved capacity of vertices, triangle
indices and face references, relocating the large prefix. Original edges also
grew through repeated `copy_if` appends without a preceding reservation.

The experiment counted helpers with the same predicate as the existing append
loop. It reserved four vertices, six triangle indices and two face references
per helper in addition to the solid prefix, and an upper bound for the edge
vector. It left the include predicates, row order, reference identities, coordinates,
plane scaling, candidate generation and source dependencies unchanged. No
placement solver, native format or geometry precision is changed. No user-visible
text is added or changed; the additional diagnostic is an opt-in developer log.

The experimental log recorded the solid triangle and helper counts and the
number of these three buffers growing after reservation. Zero growth was
verified. This did not establish a complete-operation speedup. The memory
experiment recorded Windows peak working set and sampled private bytes
separately from command timings.

## Decision from complete operations

Four serial runs used the order candidate B1, baseline A1, baseline A2,
candidate B2, without concurrent builds or tests. All runs passed the complete
command/appearance lifecycle and had identical scene counts and operation
counts. `build/reference-reserve-comparison.json` retains every sample;
`build/reference-reserve-{a1,a2,b1,b2}-commands.{out,err}.log` and the matching
`.memory.json` files retain the raw evidence.

| Complete operation | Baseline median ms | Candidate median ms |
| --- | ---: | ---: |
| New Point | 809.92 | 1,013.09 |
| New Feature | 805.20 | 1,034.33 |
| New Point Feature | 818.93 | 1,032.19 |
| New Pattern | 774.40 | 888.54 |
| Cancel | 193.14 | 228.29 |
| Open component source | 825.38 | 958.10 |
| Return to Assembly, completely ready | 9,815.24 | 11,583.60 |
| Return after source appearance change, completely ready | 9,618.08 | 12,220.85 |
| First retained Assembly frame | 13.31 | 14.01 |

Sampled process-private maxima varied by approximately 500 MB within both
variants. Their two-run medians differed by only 24 MB (about 0.12%), not a
repeatable practical memory benefit. Timing variation also affected operations
outside the modified allocation path, so these runs do not establish that each
individual slowdown was caused by the reservation itself. They do establish
that the experiment did not meet its measured end-to-end acceptance criterion.
It is therefore not retained. Removing buffer growth alone is insufficient.

## Experiment verification scope

- Rebuild the application, Drawing harness and affected native executables after
  removing the rejected face-owner/semantic sharing experiment.
- Run the native reference, persistence, viewer and dependent geometry matrix.
- Run GUI reference selection and exact placement, including the screen-constant
  plane helper behavior, as well as the pending Detail-placement diagnostic.
- Compare the established 24-query, 64-candidate large Assembly identity stream
  and framebuffer goldens with the original 845 by 742 viewport, DPR 1.5 and
  32.5-pixel horizontal camera anchor. Preserve all existing tolerances.
- Compare complete command, source-tab and appearance lifecycles against the
  retained pre-experiment baseline. Verify work counts, cancellation, unchanged
  confirmation and Undo, including zero implicit body calculations.

The retained baseline application SHA-256 is
`f1850d59ec59c19a9536560c8f4092ec6e32249c0dfe1b6d2a0090c0bcf110b6`.
The rejected face-sharing representation is documented separately in
[the experiment record](20261202-face-identity-storage.md). Its isolated copy
timings must not be attributed to this reservation change.

Linux and packaged execution remain unverified.

## Experimental-build verification

The shared C++ Windows Release build and the 25 selected native contracts passed
after removal of the rejected face-owner/semantic sharing representation.
`build/reference-reserve-native-gates.log` records 25/25 passes in 129.80 seconds.
Coverage includes the 97 historical fingerprint snapshots, exact placement,
reference transforms and history, native packet persistence, viewer contracts,
Assembly/Workspace behavior, Drawing handedness and sources, wrapping and
projection. These are correctness checks, not command-latency measurements.

`build/reference-reserve-gui-gates.log` records 13/13 passes in 257.44 seconds:
Component Properties, Derived Copy, Feature, Assembly tab/display refresh,
refresh scope, selection filters, external exact-face placement, Drawing
associativity/clearance and Details, boundary surfaces, surface intersection,
projection and Shell source behavior. The application SHA-256 for this run is
`b84220f32b67e0039ae5bb9374d0fd7dea72ae409099f99ac98ea91ef2fd72a6`.
Detail placement passed with the additional mouse-event diagnostic enabled;
this does not establish a cause for the earlier intermittent test failure.

The large Assembly navigation run also passed. All 24 queries and 64 ordered
candidates retained the original exact identity stream, SHA-256
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
The six orbit frames and zoom frame matched the original goldens: five orbit
frames and zoom were byte-exact, with three colour channels differing by one
level in the other shaded frame, within the pre-existing GPU rounding bound.
No tolerance or baseline was changed. Navigation performed zero uploads,
reference rebuilds, implicit body calculations or document changes.

`build/reference-reserve-b1-navigation.out.log` records 1,228,282 display
triangles at 845 by 742, DPR 1.5, and the original 32.5-pixel camera anchor.
Mean rendered times were 47.20 ms with edges, 25.95 ms shaded, 46.32 ms wire,
24.66 ms pan and 26.97 ms zoom. This single run is not an A/B speedup claim.
The exact picking packet contained 1,226,182 solid triangles and 2,772 plane
helpers; all three reserved buffers retained their initial capacities.
The wrapper recorded a Windows peak working set of 18,606,526,464 bytes and
a sampled private-byte maximum of 18,945,691,648 bytes across the complete
164.58-second verification process. These include startup and correctness
oracles and are not an incremental command-memory cost.

An opt-in `ZIMA_VERIFY_ASSEMBLY_PROPERTIES` GUI benchmark additionally prepares
an unsaved Point, Point Feature, immediate Part occurrence and linear Pattern in
a private large-Assembly fixture. Setup is outside timed intervals. It opens
each object's actual Tree Properties twice for Cancel and twice for unchanged
OK, checking native definitions and document revisions, material display,
camera and body-calculation counts after each close. The helper does not save
the fixture. Its results are pending.

After removal, the development application SHA-256 is
`46247b5343aec0e6e73772aaf2c59dd650198a452d029f8d7681c80f76f921ad`.
Viewer, Assembly refresh, external-face placement and Drawing Details passed
again (4/4, 40.30 seconds; `build/reference-reserve-removal-gates.log`).

The first existing-Properties run was stopped after its first Point open/Cancel
pair because it recorded zero GPU uploads despite replacing the base scene.
An ordinary repaint request does not guarantee a completed frame. Its 41.55 s
open and 15.22 s Cancel are diagnostic CPU observations, not accepted complete
interaction timings or a before/after baseline. The helper now explicitly
waits for the existing navigation benchmark's actual paint/frame-swap barrier
before completing a timed operation. This run's setup
also showed expensive creation of the Point Feature; setup is excluded from
Properties timings and still requires investigation. Only the owned verification
process was stopped; no fixture was saved.

The subsequent run with the actual paint/frame-swap barrier also records zero
uploads for Point Properties. Source tracing confirms that `MeshView::set_mesh`
retains unchanged GPU buffers when its exact `same_upload` checks pass, while
updating the CPU reference/presentation packet. Zero uploads alone therefore do
not demonstrate a missed frame, and the earlier repaint-only run was not proven
incorrect by that count. The explicit frame barrier remains the stronger timing
protocol; no A/B percentage is claimed across the two protocols.
