# Reference repair during opening and regeneration

The shared Part and Assembly guide uses diagnostics from the active document
and exact occurrence path. Opening a new Assembly with a missing immediate
source offers repair. F5 also handles a closed file that disappeared after
opening. Switching tabs does not initiate a dependency calculation. Activate
the owning subassembly to repair its internal components.

The guide selects a Tree row and shows a temporary insertion marker before it.
The stored history cursor stays in place. Properties uses the existing editing
and rollback path. Closing the guide leaves committed changes undoable and
skipped definitions intact. Cancelling an editor returns to the guide.

* **Find original file** checks native identity and repairs the path of all
  occurrences of that source in the owner. Its source hydration is restricted
  to those occurrences.
* **Replace component** changes only the selected occurrence. It accepts a
  different native document of the same kind and checks dependency cycles.
  The existing command preserves occurrence identity, placement and mate
  definitions, including references in other positions.
* **Suppress** uses the existing command for the selected history element,
  Body, Assembly cut or component. The missing file can remain unavailable
  while the component is suppressed.

After an accepted change in the automatic guide, the editor finishes before
the next regeneration checks the current document. This is a new pass through
the ordinary regeneration path. The guide does not suspend an OCCT operation
or persist intermediate state. Manual Properties inspection in the Edit menu
retains its previous navigation behavior.

## Windows verification

The native Assembly import test checks wrong identity and wrong kind,
replacement of an unavailable subassembly, save/reopen, Undo/Redo and shared
source snapshots. Native read capture checks that relocating repeated
occurrences leaves an unrelated sibling file unread.

The GUI fixture uses 240 occurrences of two native Parts. After opening,
one file is removed in the fixture directory. The two affected occurrences
are first and last in the Tree. The test visits them twenty times, suppresses
one, replaces the other, saves and reloads the Assembly. Navigation must leave
both source refresh and kernel body calculation counts unchanged. The timings
include Qt event handling and depend on the machine and fixture.

Two visible Windows Release runs measured 161 and 153 ms from F5 to the
guide, then 322 and 323 ms for twenty changes of selection. Both counters
remained unchanged. A hidden-window run took 137 ms and 67 ms respectively.
The visible runs are the relevant comparison for interactive use.

The GUI checks also cover the Part Properties round trip, Body activation,
editor cancellation, suppression, persistence, the temporary Tree marker,
active subassembly scope and the translated action captions in all seven
application languages. Separate component-source, component-reference and
Family tests exercised the ordinary picker, Undo/Redo and context actions.

Run `zima_cpp_reference_repair_ui_contract` and
`zima_cpp_assembly_import_command_tests` with CTest. Linux verification is
outstanding. There is no change to document formats or the placement solver.
