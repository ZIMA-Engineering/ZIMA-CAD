# Active Part placement and reference diagnostics

## Report and authoring policy

The saved POKUS assembly contains repeated ZE0118 Parts. The user's
`ze0118-0000-0000_part-60_1.prtz` has a valid first placement support in its
own imported Body, but Extrusion 02 also contains two external placement
supports from Part 92. New placement entry must stay in the exact active Part
occurrence, including occluded faces of visible Bodies. Other Parts and
Skeletons remain eligible for the separate Up-to termination command.

This changes candidate admission, not the shared placement solver. Existing
native external definitions are retained for editing and repair. Assembly
mate and mechanism reference entry keep their existing ownership rules.

## Reproduced diagnostic

Read-only inspection of the saved Part reports no Tree reference issue for
the import or Extrusion 01. Extrusion 02 is marked missing specifically for
its two external face supports. Its stored placement is valid. The Tree
index had omitted external support packets, although the resolver consumes
them. The index now consumes the same available exact packets. Unavailable
repair packets, a different dependent document, or a missing selected identity
must still report a broken reference.

## Verification scope

Native tests cover available/unavailable external supports, wrong dependent
identity, missing geometry identity, read-only inspection and native reopening.
GUI coverage rejects foreign View confirmation in all five placement fields
and foreign whole-Origin Tree entry, for flat and repeated nested occurrences.
Existing-binding tests now inject a native fixture instead of authoring a new
foreign placement through the View; their editing, owned Sketch return,
Cancel, native persistence and Undo/Redo checks remain applicable.

Windows native Tree checks pass, including 4,960 Assembly index queries and
the new external-support cases. Inspection of the actual saved Part reports
valid stored and resolved placement, no missing reference, and no cached
calculation error for both Extrusions. The View mouse matrix for occluded
faces, active occurrence filtering and hidden Bodies passes again (1.311 s).
The full application GUI checks pass for flat and repeated nested occurrences
(11.571 s); the owned-profile return matrix also passes (8.340 s). Linux is
unverified.

## Explicit external extrusion limits

Inspection found that Up-to entry still admitted only Skeleton files. It now
also admits another ordinary Part, using the existing exact capture, native
dependency identity, read-only source and cycle checks. Repeated occurrences
of the dependent Part and derived occurrences remain excluded. Other commands
that request a bounded external support retain their previous Skeleton scope.
No native format changes are needed. The new rejection text is translated in
all five catalogs; the existing Skeleton text remains for the bounded-support
path. Native and GUI limit matrices now include ordinary source Parts.

## Performance fixture

271 saved POKUS/ZE0118 native files (308,935,667 bytes) were copied with
SHA-256 verification into a private verification directory. Originals remain
unchanged. A baseline using the largest planar source Part completed in
33.303 seconds overall; owned Sketch Finish was 432.350 ms and Cancel
496.491 ms, with zero base-scene publications, GPU uploads or geometry
calculations during return. This is not yet a reproduction of the user's
six-second return on Part 60. The command fixture now accepts an exact
occurrence path and separately reports context activation time so that
the reported Part can be tested explicitly.


## Exact saved Part 60 measurements

On commit 23d749ad8, with no simultaneous compilation, the exact saved Part 60
occurrence completed owned Sketch Finish after real drawing in 257.622 ms,
with zero base publications, GPU uploads or geometry calculations. Activation
still took 9,408.95 ms despite zero geometry calculations. Inspection found
that non-visible, material-feature-owned profiles unnecessarily disqualified
retaining the complete current source. Eligibility now follows idle Sketch
visibility; visible Sketch annotations retain their original publication path.
The generation, source and publication guards remain unchanged.

Changing this Part through a small native Hole in a separate tab and returning
to the Assembly took 9,230.55 ms; Undo restored the complete vertices and
triangles exactly in 10,251 ms. Every visible occurrence reflected the change,
without Assembly material regeneration. These are remaining full-presentation
costs, not an accepted subsecond result. A guarded Save of the private fixture
took 1,469.79 ms after the change, 1,099.31 ms unchanged, and 1,263.09 ms after
restoration. All original native files remained byte-identical; private fixture
changes were restored from the verified inventory after the test. The Hole
exercise measures source propagation, not the user's exact Extrusion Boolean.

The rebuilt native activation/cache contract passes, including exact rotated
reference geometry and source/placement/visibility/history invalidation. The
external limit matrix passes 96 signed/rotated plane cases across ordinary and
Skeleton Parts, curved and split supports, and 32 point-limit cases. The actual
GUI/CLI face/vertex matrix passes in 10.779 s. It includes hover, cycling, LMB,
self-occurrence exclusion, Cancel/OK, correction, exact volume, Undo/Redo and
native persistence. The five-language GUI/catalog contract passes in 44.033 s.

On code commit 5012241f8, the exact saved Part 60 activation drops from
9,408.95 ms to 222.340 ms at the same 861x767 logical viewport (DPR 1.5).
The test requires zero base-scene rebuilds and zero material calculations.
It also requires the actual saved Extrusion 02 Tree row to have no missing
reference or calculation error; that check passes. Three successive drawn
owned-Sketch sessions finish in 249.293 / 251.855 / 266.648 ms and cancel in
241.675 / 248.202 / 264.342 ms, preserving exact material and document state.

A second complete GUI run at 2000x1100 logical pixels (3000x1650 physical)
passes with 241.073 ms activation and 279.303 / 303.146 / 286.719 ms Sketch
Finish. The same saved Tree check passes. No compilation or other verification
job ran during these measurements. Native geometry, references, model precision
and source files are unchanged. This improvement concerns activation; it does
not claim to remove the separately recorded full-presentation cost after a
real Part geometry change.

Evidence directories: `build/verification/pokus-part60-activation-fixed-1208`,
`pokus-part60-activation-wide-1208`, `ordinary-part-limit-gui-1208` and
`part-limit-localization-1208`; native logs are `activation-profile-native-1208.log`
and `ordinary-part-limit-native-1208.log`. Linux execution is unverified.
