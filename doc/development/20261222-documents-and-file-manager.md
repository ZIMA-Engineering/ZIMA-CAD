# Documents, operation history and File Manager

Windows development review, 22 December 2026. The comparison build was
`d5fe57fab`. The review covered native document I/O, Undo and Redo during
save, Part history, and the File Manager entry point for batch rename.

## Save completion

An edited snapshot could overwrite the disk file after Undo had restored
the previous clean revision. Closing the live document could then lose the
result of Undo. A stale completion now invalidates a superseded save point.
A second receipt for the same source revision preserves its accepted save
point, including a Part used both directly and in a nested Assembly.

The regression reproduced the missed close warning before the fix. The
Windows checks exercised the saved contents, close guard, later Save, Undo,
Redo and failed writes for Parts, Assemblies and Drawings. Save Properties
also checks the repeated source and its calculated mass.

## Part history

The Part reader and writer now share order and coverage checks. Body history
operations and sheet group checks live in separate translation units. The
calculation and rollback paths share the rule for counting Body operations.
A malformed flat history that previously reached the writer is now rejected.
The native document tests check IDs, kinds, duplicate rows, missing rows,
owned Sketches, the history cursor and preservation of the previous file.

A separate Windows probe loaded each input, wrote a temporary copy with its
calculated data and reopened it. It compared 4,046 outputs across the two
builds, including factory templates, library documents and a local test
Part. All 4,046 pairs matched byte for byte. The check compared the outputs
of the two writers. The input files stayed in place. The file format and
shared placement contract are unchanged.

## File Manager

The bottom bar and context menu open the same batch rename preview. The
button requires at least two checked native documents in one writable
folder. File pickers hide it. The tests cover the checked set, invalid
selections, the preview and Cancel. All seven catalogs and localized guide
pages include the action.

## Verification scope

- The final Windows run passed 43 native checks. Additional checks covered
  sheet exchange, boundary skeletons, translations, unit input, metadata and
  file operations. A unit input run exceeded its former 60 second time limit
  and completed in 74.59 seconds with a diagnostic limit. The configured
  limit is now 180 seconds. The configured rerun took 57.39 seconds.
- All ten selected GUI scenarios passed across the run and its isolated
  retry. One Window menu visibility assertion failed after the batch rename
  check passed. The entire File Manager scenario passed on rerun.
- The deletion GUI test now checks the private first failure and the second
  unchanged confirmation without another kernel calculation. It exercises
  a retained dependency chain through Properties, Cancel, repair, save,
  Undo and Redo, using the current first-side length control.
- The website check covered 1,584 HTML pages and 51,979 local references.
- These results apply to the Windows development build. Linux and the full
  application test suite were outside this run. Package validation is
  recorded separately in the distribution receipts.

See [Document operations](../DOCUMENT_OPERATIONS.md) and
[File Manager](../guides/file-manager.md).
