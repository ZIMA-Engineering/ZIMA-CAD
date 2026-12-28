# Frame sources in Assembly copies

A Mirror or Pattern source row can identify a frame in the active owning
Assembly. Picking a profile still selects its occurrence. Whole-frame inputs
are expanded to the current ordered occurrence IDs before the normal copy
calculation. A new profile enters the selection when it becomes a member of
the frame. A new Sketch segment alone does not choose its stock or end cuts.
Review the frame definition first. Existing length edits use Regenerate.

Store the authored source rows only for a copy that follows at least one
frame. The native Assembly header is 69 and the payload is 83. The stored
expanded IDs remain the reference list used by geometry, dependency checks
and drawings. The loader checks a resolved list against its source frames.
Earlier payloads through 82 initialize an empty binding map. A list that
happens to contain every member stays an explicit selection. Part and
Drawing formats are unchanged.

New member occurrences precede the earliest consuming copy. Dissolve expands
just the affected rows in place and preserves other frame links. Undo restores
the previous definition. Deleting a source in use requires removing the
dependency first. There is no auxiliary file.

## Windows verification

- `zima_cpp_assembly_fem_storage_tests` covers the v9 fixture, payload
  transitions 56 through 83, malformed rows, metadata, native readback and
  session history. Its two-path mode loads a released input, exercises an
  edit with Undo and Redo, saves to another path and compares serialized
  definitions and input bytes without recalculating geometry.
- Both assembly start templates from 55 tags from `ZIMA-CAD-2026120901`
  through `ZIMA-CAD-2026122601` yielded 26 distinct files. All 26 passed
  two-path readback, as did eight FEM and mechanism assemblies extracted
  with dependencies from `ZIMA-CAD-2026122601`. The released template
  headers covered 42, 44–46, 50, 51, 57, 58, 62–64, 67 and 68.
- `zima_cpp_frame_copies_ui_contract` uses the existing two-Sketch frame
  fixture, selects its group in Mirror and linear Pattern, reopens the source
  row, replaces it with a single member and cancels. It checks ordered IDs,
  copy volumes, changes to length and membership, native readback and
  Dissolve with Undo and Redo.
- The 2026122801 candidate failed the extra Windows frame-copy check twice
  in Qt while a test iterator outlived the Tree it was examining. It was
  withheld. The test now obtains the coordinates before sending mouse
  events. The iterator is destroyed before the preview can rebuild the
  Tree. Both Windows reruns passed. A separate offscreen Qt run stopped
  at the earlier section-selection fixture. Use the Windows platform
  plugin for this native contract.
