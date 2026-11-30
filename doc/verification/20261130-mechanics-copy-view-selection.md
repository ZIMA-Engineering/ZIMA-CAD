# Mechanical Pattern/Mirror source selection - 2026-11-30

## Cause and bounded correction

The copy command accepted only IDs in its available authored-source list. Tree
selection supplied the mechanical parent, but a View hit supplied its generated
cutter. The keyway/spline children are intentionally absent from that source list.
The command now follows the existing `mechanics_binding().parent_id` relation
before checking availability. Exact occurrence identity, Body/history limits and
the common picker remain authoritative. No placement solver, geometry algorithm,
native format or backward-compatibility branch was changed.

Whole-source entry also opts into the existing authored-preview presentation.
Ordinary command editing had disabled that presentation, so the original Groove
source was pickable but did not use that complete cached preview. Other reference
entry retains the normal editing presentation.

## Focused evidence

Windows Release, real Qt mouse events, isolated copy of the received SHAFT file
(SHA-256 `c410a1941a9281da7e2956221e18fda9d83fc777be081e138d43aea7bdee4221`).
The user's original file was not changed.

Before the fix, the test confirmed successful Tree selection and missing View
candidates for Keyway and Spline. Groove was offered, but the authored-preview
assertion failed. That baseline stopped before the Mirror half of the matrix.

After the fix, all six combinations (Pattern/Mirror x Keyway/Spline/Groove)
passed Tree selection, View hover/cycling/confirmation, exact parent source ID,
nonempty copy preview, wire-only presentation and Cancel. Document state and
body-calculation count remained unchanged; Cancel retained the camera.
The first complete run took 5.648 seconds including application startup/loading.
This is a test observation, not a performance improvement claim.

The test hook is `ZIMA_VERIFY_COPY_SAVE_ONLY=1` with
`ZIMA_VERIFY_COPY_MECHANICS_FILE` naming the source fixture. It copies the input
into its test working directory. The final refinement excludes points covered
by Properties, so the mouse target is also directly accessible to a user.

The refined visible-target matrix passed in 5.240 seconds. Existing copy Save
GUI (2.55 s), full copy GUI including nested contexts (96.07 s), Pattern
dimensions GUI (22.44 s), and five-language catalogs (20.02 s) passed. Rebuilt
native copy geometry, command/persistence/Undo/Redo and query gates passed 3/3
in 9.01 seconds. The first broader run used an outdated command-test executable
and lacked the query executable; rebuilding both resolved those harness issues.
Their initial failures are retained in the local logs and are not counted as passes.

Packaged verification will be recorded after completion. No user-visible text
changed. Linux execution and mechanical selection inside a
nested Assembly are not claimed by this focused fixture; the existing general
copy GUI matrix covers nested Part/Assembly copy interactions separately.
