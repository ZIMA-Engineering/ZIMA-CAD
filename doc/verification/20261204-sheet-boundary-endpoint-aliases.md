# Sheet attachment endpoint aliases at history boundaries

## Release regression

The mandatory `zima_cpp_sheet_exchange_tests` failed when converting a finished
STEP sheet back into native Flats and Bends. The second Bend selected its
parent Flat's authored endpoint. The exact history boundary published the
coincident joined vertex under the preceding Bend's identity and omitted the
selected Flat endpoint from the visible reference packet. The retained-frame
guard correctly rejected the unresolved attachment; disabling that guard would
hide the defect.

The authored endpoint and edge remained in the boundary's original references.
The selected straight edge still had the same identity and both geometric
endpoints; the observed vertex-coordinate difference was approximately
`2.04e-14 mm`. Creation and subsequent history resolution therefore disagreed
about a surviving endpoint alias, rather than a genuinely removed edge.

## Repair

The native boundary publisher certifies the same native straight sheet edge and
both endpoints against its authored packet, using an explicit `1e-7 mm` endpoint
tolerance. Both full and compact requested-reference packets retain its authored
endpoint bindings and corresponding point aliases. A missing or shortened edge
does not pass the two-endpoint check. Current face boundaries, material sides,
edge identity and other branches are retained. The full sheet-boundary selector
uses the same helper when collecting its visible edge and point references;
the shared placement solver remains unchanged.

The certified endpoint coordinates are consistent between the edge and its
point cache. Mixing Boolean vertex roundoff with authored point coordinates
otherwise caused alternating external-Sketch caches during settling. No solver,
precision setting, topology identity format or document format is changed.

A consumer-only prototype fixed STEP conversion, cold regeneration, native
reopening and Undo/Redo, but failed the subsequent outward-corner case. Its
compact boundary alternated with the full packet and lost the same point alias.
Publication and full-boundary selection now reuse one narrowly scoped helper;
neither packet size may lose a surviving native alias.

The existing STEP fixture checks seven native branches, the circular opening,
reverse endpoint selection, finished setbacks, a subsequent Bend, cold
regeneration, native persistence and Undo/Redo. Additional assertions require
every converted attachment to keep its reference definitions, position and
owned Sketch frame through those operations. The full mandatory branch matrix
must also pass, including trimmed and lost supports.

Eight focused guard cases cover both endpoint orders, absent/existing point
markers, idempotent publication, shortening either end, a foreign branch and an
exact curved support sharing the same endpoint positions. The last four must
not acquire authored point aliases.

The combined publication/selection prototype passed the complete native sheet
exchange contract in **68.692 s** on Windows. The final extracted shared helper,
additional guard cases and attachment assertions then passed the complete
contract in **108.627 s**, with no stderr output. These are separate correctness
runs under varying machine load, not a paired performance comparison.

The clean committed Windows release run then passed all 15 mandatory sheet
gates in 1610.99 seconds, including the boundary/Skeleton/source-edit matrix
(1401.14 seconds), STEP exchange, transformations and branch GUI interactions.
The receipt is `C:/zcb/releases/r0401/sheet-branch-tests.log`. Subsequent verifier
corrections require final committed packaging acceptance before publication.

Localization review: no new product text or translation keys. Linux execution
is not verified.
