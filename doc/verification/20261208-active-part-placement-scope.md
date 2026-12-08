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

Execution of the changed tests is pending. No new UI text or native format
change is introduced. Windows verification is required; Linux is unverified.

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
