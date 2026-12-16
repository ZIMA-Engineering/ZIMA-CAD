# Named Assembly positions and Family Table

Windows Release, 2026-12-16. The [placement and motion design](../development/20261216-mechanism-program.md)
describes the workflow. The implementation uses the shared Windows and Linux
sources. Linux was not built or run in this verification.

All 18 selected CTest cases passed in one isolated Windows run (258.95 s).
They covered translation catalogs, spatial motion, Assembly storage and
occurrence contracts, the five component command suites, native Family Table,
component properties and parameters, Family Table editing, labels and rename,
the two unit systems for new documents, and the named position GUI contract.

## Construction and motion

Each immediate occurrence owns a list of positions. A position has an ID, a
user-authored name, the construction frame, and the offset and flip of each
mate keyed by its row ID and checked against its kind. The frame supplies free
coordinates and the starting point for the existing mate calculation. The
current supports, locks and travel limits remain shared. Adding or removing
a mate, replacing its row ID, or changing the kind requires updating a stored
position before reuse. Reordering the same rows preserves their identities.

A position column binds to one occurrence. Its cells contain position IDs.
Empty cells inherit the parent placement. A separate presence column can
suppress the same occurrence. Variant evaluation applies position values
before solving the Assembly. Changing a member's shared data restores the
parent placement before publishing it. Motion definitions stay local to
their existing owners. No program, playback cursor or simulated state is
written into the placement.

## Native checks

The Family Table test uses two occurrences of the same rectangular Part.
One has a plane mate with a 25 mm target and a deliberately stale Z seed.
The second moves from X = 10 to X = 35 mm with a 30 degree rotation about Z.
The test checks the solved separation, the original mate ID and the free
placement, suppression, an inherited position, a cell reset and reselection,
renaming, Undo/Redo, shared edits, save/reopen and Drawing source selection.
It rejects another occurrence's position, a locked or out-of-range offset,
a changed mate ID, duplicate position IDs, positions in a v62 packet and
deleting a position referenced by a row before evaluation. Saving only names
and confirming unchanged properties leave the solid calculation count
unchanged. Unchanged OK also preserves the session revision.

The GUI contract exercises the component editor and the Family Table with
Czech, English, German, French, Russian, Italian and Polish translations.
It checks private drafts, rename, recall, deletion and Cancel, the independent
column menu, ID storage, reopening the selection and returning to the base
position without creating an extra row. A separate catalog check validated
22 entries per language, including reused diagnostics and placeholder parity.

The first run of the existing Family Table GUI contract timed out after
285 seconds with 2,763 files in the default project directory. Repeating
the contract with an isolated fixture directory took 15.60 seconds. CTest
now gives this contract a dedicated working directory. The regenerated
test passed in 21.77 seconds under its usual 120 second limit. These times
include model creation, UI interactions, drawing operations and file
selection. They do not measure an individual position change. The component
parameter test also ran with a fresh directory to avoid a previous output
file with the same name.

## Native format and protected data

Assembly 49/63 adds optional positions. Earlier versions supply an empty list.
The two start templates were saved with the native writer and checked byte
for byte except for the two version fields. The v9 fixture retains its original
bytes. One retained 42/56 interchange file stores the native root directly.
The reader accepts that specific direct representation and the usual shared
cache envelope, with the same version and structural checks. The regression
test rejects a mismatched direct payload.

The named live Toyota folder was unavailable. The retained set consisted of
two Assembly representations and their two Part dependencies. The inventory
and SHA-256 checks were made on the working backup. Both opened with their
dependencies and produced byte-identical new Assembly files on isolated save.
No original project or library was converted in place.

The native storage check also covered all 111 factory Assemblies and three
cam examples. It compared each reloaded packet with its initial in-memory
conversion, checked that the input bytes were unchanged and that no solid
calculation ran. A separate check decoded the 14 compressed payloads before
checking the inner version. The factory run preceded the narrow direct
42/56 reader addition. Both Toyota copies, the v9 fixture, both start
templates and all three examples were checked again with the final reader.
