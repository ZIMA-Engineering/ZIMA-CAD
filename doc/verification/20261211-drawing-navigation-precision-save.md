# Drawing navigation, dimension precision and large-file verification

## Scope and contracts

The December 11 follow-up addresses three reported Drawing problems: slow first
view placement from an open large Assembly, an angular dimension between an
edge-on circular plate and an almost parallel straight plate, and slow/failed
native saves. It also implements the user's explicit request to edit related
Parts before updating their dependents.

Tab navigation now retains the last published Part, Assembly or Drawing state.
It does not refresh Assembly source snapshots or regenerate geometry. Explicit
Regenerate consumes current open, unsaved sources. Direct in-place Part edits
still publish their own calculated results into the active Assembly context.
An unchanged Drawing return retains its canvas; runtime identity, data generation
and path guard this reuse, including Undo/Redo and relocation.

An explicit Drawing projection takes a private current-state workspace snapshot.
Previously loaded native Part/Assembly entries are reused only with valid open
parent generations or unchanged native bytes. Nested read captures retain their
dependency evidence, including missing files and Windows long paths. Preparing a
Drawing does not publish new source geometry into the open Assembly.

## Dimension classification

The imported example's angular deviation from parallel is approximately
0.000136522 degrees. At three decimal places it is below the 0.001-degree
increment and automatic entry selects Linear. At six decimal places it selects
Angular. Classification uses normalized exact projected supports; it does not
round authored geometry, measured distances or reference parameters. Explicit
linear dimensions retain the previous numerical admission tolerance where that
is larger, preserving existing linear definitions at fine display precision.

Global Settings > Drawing supplies the default dimension precision (0–12 decimal
places, default 3). Existing dimensions retain their own precision. The same
precision reaches picking, automatic classification and dimension evaluation.
The label and explanatory tooltip are translated in cs/en/de/fr/ru.

## Native save implementation

The existing document envelope, schema versions, field names, reference identity
rules and pinned JSON float/string serializer are preserved. Projected edges and
triangles are emitted incrementally rather than accumulated in a second complete
JSON tree. Output is buffered in blocks of at most 64 KiB. Flush and close errors
are checked before the existing temporary-file publication step. A failed open
does not delete another owner's temporary path.

No native format migration, required sidecar or library conversion is introduced.
The original user file is read-only throughout verification. The original generic
save error does not by itself establish the cause; limited disk space was also
present. Bounded writes do not remove the need for free space for atomic saving.

## Verification

- Native Drawing serialization: exact JSON bytes against the existing serializer,
  UTF-8/escaping/extreme floating-point values, bounded writes and injected short
  writes; Save Copy remapping of streamed geometry; failed-open preservation of
  the destination and an occupied temporary directory.
- Drawing view commands: current unsaved sources, nested native dependencies,
  unchanged-timestamp file edits, cache/source immutability, exact projection and
  annotation equivalence, missing-file invalidation, nested read captures and
  changed bytes at Windows paths longer than 260 characters.
- Imported plate mathematics: three orientations, both selection orders, two
  scales, exact distance equations, repeated drags, precision thresholds,
  explicit Angular/Linear behavior and save/reopen.
- Imported plate native GUI: actual hover/click/candidate cycling, both selection
  orders, automatic and explicit Linear entry, six-place Angular classification,
  confirmation, drag, Undo/Redo, reopen and source immutability.
- Global precision native GUI: all five languages, displayed increments,
  translated label/tooltip, Cancel, OK and reopened settings. The English
  settings screenshot was also visually inspected.
- Actual application tabs: 257 occurrences, two source Parts joined by an
  Assembly mate, unsaved standalone edits, repeated Part/Assembly/Drawing returns,
  unchanged source-refresh and kernel counters, retained Drawing projection and
  navigation, explicit Assembly and Drawing regeneration, and Drawing Undo/Redo.
  Existing in-place Part publication and unchanged Properties/Sketcher checks
  remain in the same verification run.
- Native Drawing command, dimension command, annotation command, section,
  thread, DXF and portable-settings contracts passed. Localization coverage,
  catalog validation and translated UI checks passed for all five languages.

The first navigation test exposed an incorrect expected total length in the new
fixture: the command's symmetric length is a half-length. The fixture and its
independent Drawing span expectation were corrected. The native long-path test
initially passed its assertions but failed fixture cleanup through an unprefixed
Windows recursive path; its own empty directories are now removed from the leaf
with the native path helper. Both corrected tests passed.

Verification uses Windows Qt/OCCT native binaries and private GUI desktops.
Linux execution has not been performed. The source implementation remains shared.

## Large-data measurements

The private POKUS Assembly copy contains 462,958 projected edges and 1,570,767
triangles. The pre-follow-up harness and the updated harness exercised the same
open-source, first-view placement workflow on the native GPU canvas.

| Operation | Pre-follow-up | Updated |
| --- | ---: | ---: |
| Insert action to visible placement | 28.206 s | 18.259 s |
| Placement click to Properties | 74.8 ms | 70.7 ms |
| New-view OK | 6.304 s | 5.562 s |
| Unchanged Properties OK | 5.52 ms | 5.52 ms |
| Updated zoom samples | — | 2.11–6.56 ms |

These are individual local samples, not a universal timing guarantee. The updated
projection was compared with a separate fresh native-source load: projected edges,
triangles, source/reference identities, measurement geometry, model annotations
and BOM rows matched. Zoom left geometry, references and document revision intact.

The complete large-data run did **not** pass: the subsequent save reported
`Cannot write Drawing document`, and the runner then failed to write its result
with `OSError: [Errno 28] No space left on device`. A separate disk check confirmed
zero free bytes. The earlier baseline save also failed. Therefore the original
save cause and the effectiveness of the new writer on the user's large file are
not yet established. Retain the logs; the optimized runner's result JSON is empty
and must not be interpreted as a passing receipt.

After freeing space, the original 940,581,364-byte two-view document saved in
21.505 s, compared with the earlier original-writer sample of 27.6731 s. The
complete output SHA-256 remained
`6b33428d8b0436796ae5256b24dacf7670a10e63f1f5b5a65e72aab6c3ea533f`:
the new writer produced exactly the same bytes. This probe leaves the source
unchanged and retires only its own verified output.

A five-view stress case deliberately gives the additional views independent
source packets, exercising a payload above 2 GiB. Its 2,256,126,511-byte file saved
in 62.340 s and reopened with identical projected geometry and measurement
references. Its SHA-256 is
`001a3e59442f8df9c2ff03630dc222058efa52626c693f6d7153283f9dee1b9e`.
This is a storage stress case, not a reconstruction of the user's unsaved five
authored views. Large native snapshots still have substantial serialization and
loading costs; saving is not claimed instantaneous.

The final format native GUI check passed all 25 selector transitions and the
Properties update without reloading the frame. The right-hand title-block anchor
and view geometry remained unchanged. The complete large-Assembly retry then
passed placement, confirmation, unchanged navigation/geometry and saving. The
2,153,079,668-byte output was published after 40.839 s inside the save operation;
this timing excludes subsequent destruction of the serialization temporaries.
The full private GUI run completed in 105.468 s with a 13.70 GB peak working set.
The earlier fresh-source comparison had already passed and was not repeated in
this save-only retry. Its output SHA-256 was
`a86ea5fd99b5519cbe8f6f270f2a4e37f5a351419100bea326e8223332c94406`.
The derived output was retired after recording its identity and successful test
receipt. Local evidence is retained under `build/verification/`. Signed package
and public acceptance remain separate release gates.
