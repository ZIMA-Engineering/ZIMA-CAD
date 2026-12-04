# Assembly reference confirmation and cancellation

## Measured baseline

The private ZE0064 fixture was opened with the prepared-scene candidate on
Windows. A calculated Part was inserted as an immediate occurrence in this
unsaved test document because ordinary Assembly placement references belong to
immediate components. The setup was outside the measured commands.

Two actual Plane creation cycles picked a native point through the common View
candidate cycle and then cancelled. The test checked the selected occurrence,
owner and semantic identity, exact placement, unchanged document revisions,
camera and restored mesh counts, and zero body calculations. It saved no fixture.

| Action | First cycle, ms | Second cycle, ms |
| --- | ---: | ---: |
| Open Plane | 974.875 | 938.566 |
| Arm reference | 199.151 | 177.613 |
| Confirm reference | 13,399.3 | 13,520.5 |
| Cancel entered Plane | 7,642.96 | 8,198.26 |

Both confirmation and cancellation republished the complete base scene despite
unchanged source geometry. Confirmation refreshed sources twice and cancellation
once. Neither operation uploaded new base GPU buffers. Thus retained GPU data
alone does not remove the repeated CPU scene preparation.

Evidence: `build/placement-point-before-reference-entry.{out,err}.log`.
Two earlier face-picking harness attempts did not find an eligible Face candidate
and stopped before confirmation. They are not successful Face verification and
are not included in these timings.

## Approved scope and verification plan

On 2026-12-03 the user explicitly extended the previous index-only approval to
avoid repeated complete-scene preparation when a dialog has synchronously
completed the current preview and the source geometry is unchanged. The shared
placement solver, reference meaning, orientation, offsets and interaction remain
unchanged. Deferred or incomplete previews must retain their normal refresh.

Verify actual reference entry/replacement, orientation and independent inspection,
preview consistency, Cancel, OK, save/reopen and Undo/Redo. Compare complete scene
packets and operation counts as well as action-to-presented-frame timings. Changed
source data must invalidate retention.

## Completed preview retention and selected datum references

The command records completion only after a synchronous retained preview has
validated its current base/source generation. Reference confirmation consumes
that completed publication; incomplete and deferred previews still refresh.
Point, Axis and Plane draft resolution selects the exact requested references
from the current packet, including its unchanged identities and ordering.

The final measured run in `build/placement-modes-reference-entry.*` produced:

| Action | First cycle, ms | Second cycle, ms |
| --- | ---: | ---: |
| Open Plane | 854.807 | 847.234 |
| Arm reference | 187.890 | 189.468 |
| Confirm reference | 3,298.68 | 3,312.55 |
| Cancel entered Plane | 192.673 | 199.124 |

Confirmation and Cancel made zero base publications/uploads and one source
refresh each. Confirmation is about 75% shorter than the recorded baseline;
Cancel is about 97.5% shorter. These two-cycle observations are not general
hardware-independent guarantees. Confirmation still misses the one-second
target. Initial opening took 61.182 seconds and has not improved in this change.

Viewer selection-mode transitions also retain the reference packet when their
actual local-face inclusion is unchanged. The small GUI oracle checks all mode
combinations against complete fresh rebuilds for local and nested material faces,
and checks datum candidate order and pixels after repeated camera changes. The
large run did not isolate a material timing gain from that additional change.

Windows checks passed: transition-plane picker (2.28 s), Assembly command scene
(`tab-352b3eb2`) and Assembly refresh (`tab-91f77a16`). The command scene covers
actual point entry/replacement, inspection, exact overlays, invalidated-base
restoration, Cancel, OK, native persistence and Undo/Redo, in addition to eight
existing rollback/restore cycles. Earlier placement Origin preview, Origin drag,
surface placement and exact surface/curve native gates passed with the retained
preview/index changes. Linux remains unverified. No user-visible strings or
native-format contracts changed in this optimization.

## Offered-candidate reuse and atomic datum preview

The next run (`build/placement-atomic-reference-entry.*`) reused the already
offered first candidate at the identical pointer position, under the existing
scene/camera/filter invalidation rules. Datum reference assignment also deferred
its intermediate preview until the owned work plane was updated. It retained
the required shared placement notifications.

Two actual point confirmations took 1,413.01 and 1,445.85 ms; Cancel took
183.485 and 181.120 ms. Both actions still made zero base publications, uploads,
reference-packet builds and OCCT calculations. Each refreshed sources once.
The one-second confirmation target is not met. Initial opening took 55.104 s;
this run does not establish an initial-loading improvement.

Windows checks passed: transition-plane picker (2.04 s), feature-type UI
contract (25.94 s), placement Origin preview (`tab-962517e7`), Origin drag
(`tab-d02012b1`), surface placement (`tab-b9317637`) and Assembly command scene
(`tab-9a64202e`). The separate face benchmark did not find an eligible planar
face and is not included as successful verification.

## Synchronous selected-support reuse

The selected datum packet now lives for one synchronous reference confirmation.
It includes both the existing rows (including a replaced support needed for
angle measurement) and the proposed reference. Shared branch solving, datum
placement, the private work-plane context and parameter dimensions consume
those same exact supports. Whole-Origin expansion retains the complete packet.
The scoped packet is discarded before subsequent input; source replacement
cannot reuse it across events. No solver equations or persisted data changed.

`build/placement-selected-reference-entry.*` passed two actual point picks:

| Action | First cycle, ms | Second cycle, ms |
| --- | ---: | ---: |
| Open Plane | 1,024.71 | 920.705 |
| Arm reference | 211.574 | 197.726 |
| Confirm reference | 575.901 | 713.253 |
| Cancel entered Plane | 215.660 | 279.085 |

Confirmation meets the one-second target in these two samples and is about
95% shorter than the original 13.4–13.5 s baseline. Each confirmation and Cancel
made zero base publications, uploads, reference-packet builds and OCCT calls,
with one source refresh. Placement/reference identity, unchanged document,
camera and geometry checks passed. Initial loading was 56.957 s; the first
command opening slightly exceeded one second. These results do not establish
face-reference, Sketch reference or initial-loading performance.

The actual Assembly command-scene regression also passed (`tab-09b935b6`),
including reference replacement and source/base invalidation. Linux has not
been run. The optimization adds no user-visible strings.

## Planar-face confirmation

`build/placement-face-view-reference-face.*` passed two actual planar-face picks
after aiming the camera at a planar patch of the inserted immediate source.
The earlier whole-Assembly screen grid missed that source and did not verify
face selection. The camera setup is excluded from interaction timing.

| Action | First cycle, ms | Second cycle, ms |
| --- | ---: | ---: |
| Open Plane | 951.973 | 995.859 |
| Confirm face reference | 730.497 | 713.798 |
| Cancel entered Plane | 207.638 | 228.899 |

Both confirmations preserve exact occurrence/support identity and place the
Origin on the authored plane within 1e-6 mm. Each confirmation and Cancel made
zero base publications, GPU uploads, reference builds and geometry calculations.
Initial loading was 71.442 s; it remains a separate unresolved performance task.

## Shared command comparison

`build/placement-all-planar-reference-commands.*` passed two actual planar-face
placement picks for each command in the same large private Assembly. The source
face and camera were shared; the test independently checked exact support
identity, the plane equation, unchanged documents and Cancel restoration.
It covers container placement, not owned Curve Points or Pattern source/path
entry, and does not measure existing Pattern Properties.

| New command | Open, ms | Confirm placement, ms | Cancel, ms |
| --- | ---: | ---: | ---: |
| Point | 1,165 / 1,236 | 722 / 690 | 258 / 248 |
| Axis | 1,208 / 1,218 | 867 / 869 | 271 / 261 |
| Plane | 1,156 / 1,140 | 864 / 838 | 264 / 246 |
| 3D Curve | 23,036 / 22,202 | 23,782 / 24,954 | 9,961 / 9,756 |
| Pattern | 1,055 / 1,152 | 12,644 / 13,104 | 9,647 / 9,942 |

All actions made zero geometry calculations and zero GPU uploads. Curve opening,
confirmation and Cancel each rebuilt the reference/base scene once. Pattern
confirmation and Cancel also rebuilt it once, invalidating its creation-scene
retention. Those two lifecycle paths are the next optimization targets. First
frame loading was 75.281 s in this sample; these timings also demonstrate run-to-run
variation and must not be presented as universal latency guarantees.

The user accepted roughly 1.1-second opening latency and asked to prioritize
remaining multi-second delays. The original one-second goal remains a target.

## Retained empty Curve and Pattern placement preview

`build/retained-all-planar-reference-commands.*` passed the same two-pick matrix.
New empty Curve placement reuses the already resolved source packet and publishes
its transient overlay. Adding owned Points returns to the complete existing
construction resolver. Pattern/Mirror placement marks its completed retained
preview so confirmation does not immediately publish the base scene again.
Source-generation and base-publication guards still reject reuse after changes.

| New command | Open, ms | Confirm placement, ms | Cancel, ms |
| --- | ---: | ---: | ---: |
| 3D Curve | 1,312 / 1,226 | 2,314 / 2,116 | 329 / 239 |
| Pattern | 926 / 857 | 2,590 / 3,105 | 223 / 359 |

All measured actions made zero base publications, reference builds, GPU uploads
and geometry calculations. Point/Axis/Plane placement remained in the preceding
range (733–1,023 ms confirmation). Initial open was 78.872 s and remains unresolved.
This verifies a substantial reduction of duplicate scene preparation, not the
one-second target for Curve/Pattern confirmation or existing Pattern Properties.

`ASSEMBLY_COMMAND_SCENE` passed in `tab-92613069`, including empty Curve placement,
transition to two owned Points compared with the full native Assembly resolver,
and repeated Pattern placement/Cancel. The follow-up selected-support candidate
passed the same gate in `tab-3d56aef1`; its large-Assembly timings are pending.

Localization review: these changes add no visible text. Linux remains unverified.

## Selected-support follow-up

`build/selected-support-all-planar-reference-commands.*` passed the same complete
two-pick command matrix. A Pattern/Mirror with no authored source or external
copy/path reference can borrow the exact placement-support subset during its
synchronous confirmation. Populated commands retain the complete source packet.
Whole-Origin entry still uses the complete packet. Empty Curve placement preview
likewise resolves and checks constraints against its exact selected supports.

Pattern confirmation measured **644 / 616 ms** and opening **920 / 917 ms**.
Empty Curve opening measured **1,122 / 1,128 ms**, but confirmation was still
**1,538 / 1,577 ms**, requiring a follow-up to its confirmation checks.
No base publication, reference rebuild, upload or geometry calculation occurred.
Source and packet identities and actual Cancel restoration passed. These numbers
do not establish timing for populated curves, copy sources, or existing Pattern
Properties. Native supporting suites passed 4/4 in 19.53 s.

## User-reported Pro/E interactions

The user describes reference selection while sketching in the top-level Assembly
as instantaneous, and also describes creating a Plane from a face as instantaneous
on the same representative Assembly. These are qualitative user observations,
not stopwatch measurements. Keep them distinct from the measured native-point
Plane-placement action above. Add actual face-to-Plane and Assembly Sketch
reference scenarios before claiming equivalence for those interactions.
