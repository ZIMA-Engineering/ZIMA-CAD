# Standalone Part command refresh scope

## Report and traced dependency

The user reported roughly ten seconds to open Sketch Properties in a source Part
opened in its own tab while a large Assembly remained open. The separate report
of unselectable Sketch entities was resolved by the user: the selection filter
was set to faces only. No Sketch picking fix is justified by that report.

`refresh_scene` already skipped `Workspace::refresh_source_geometry` for an
ordinary standalone Part. Properties, rollback, construction previews and active
Sketcher excluded that fast path, so entering those states refreshed every open
Assembly's occurrence snapshots despite displaying only the Part.

That workspace traversal updates Assembly occurrence snapshots; it does not
resolve authored Part or Skeleton references. The proposed scope change keeps
ordinary Part calculation, exact operation inputs, command reference geometry,
rollback and external-reference resolution intact. In-place editing still
displays an Assembly and retains source refresh. Explicit Assembly previews keep
their existing path. Returning to an Assembly still refreshes current calculated
source data without invoking mate solving or material regeneration.

## Verification plan and current status

The extended `REFRESH_SCOPE` GUI gate covers new Sketch Properties Cancel,
existing Feature Properties Cancel/unchanged OK, owned Sketch entry and return,
unchanged document revisions and zero body calculations/source-refresh calls in
the standalone Part. Existing checks cover in-place source editing, repeated
occurrences, visibility, Undo/Redo and the updated unsaved source on Assembly
return. The large-fixture timing helper measures actual frame presentation and
compares complete restored viewer/reference packets.

The first timing harness attempt deactivated its Body by omitting the ID from
`body.activate`. The second selected the Sketch plane row rather than the Sketch
row because both correctly share the Sketch identity. Both harness errors were
corrected; neither is a product regression or a successful timing measurement.
The corrected Windows baseline (`standalone-before-standalone-properties`)
passed four unchanged Cancel/OK cycles and two Sketcher returns on the private
ZE0064 Assembly fixture. First Sketch Properties opening took 5,776.21 ms;
subsequent opens took 161.005, 151.219 and 158.309 ms. Every opening refreshed
Assembly sources twice. Sketcher entry refreshed once and return twice. Close
took 48.5563–57.8557 ms without source refresh. Complete restored packets,
document revisions and zero body calculations passed. This isolates a first-use
dependency cost rather than a uniformly slow Sketch dialog.
The changed Windows run (`standalone-after-standalone-properties`) passed the
same four unchanged cycles and two Sketcher returns. Opening took 115.321,
79.6931, 89.4408 and 79.489 ms; closing took 48.1801–51.2243 ms. Sketcher entry
took 49.2861–67.4691 ms and return 48.5943–52.0374 ms. Every measured action had
zero Assembly-source refreshes and zero body calculations. Complete restored
packets and unchanged document revisions passed. The paired first opening was
50.1 times faster (98.0% less elapsed time); this is one first-use observation
on the stated fixture, not a universal or cold-disk loading speedup.

The extended `REFRESH_SCOPE` gate initially assumed the owned feature dialog
retained its QWidget address across Sketcher. Primitive Properties intentionally
recreates that window. The test now checks the owning feature identity and
unchanged definition instead. Its rerun passed, including repeated standalone
creation/editing, in-place Part edits, unsaved source changes, visibility and
Undo/Redo. `ASSEMBLY_REFRESH`, `IMPORTED_BODY`, `SKETCH_RETURN_FRAME`,
`EXTERNAL_FACE_REFERENCE` and `SWEEP_SKETCH_FRAME` also passed on Windows. The
Sweep gate exercised mouse circle input, exact contacts, all 80 framebuffer
samples and repeated profile entry. The external-reference gate checked actual
mouse selection, stored face identity, Undo/Redo and native reopen.

`EQUAL_CIRCLE` initially stopped before the tested interaction because its
previous generated input used an obsolete native format. The existing native
equal-circle test regenerated a private current-format fixture and passed its
orientation/order/side/support/state/edit and drag matrix. The GUI rerun using
that new fixture passed (`standalone-current-equal_circle`, `tab-cd4dc7bc`):
six dimension edits, three locked-distance centre drags, independent equations,
stable identities, Undo/Redo and native reopen. This is not exhaustive coverage of every Sketch
solver operation; no solver equations or dimension rules changed here.

The scope change adds no user-visible strings or persisted format. Linux remains
unverified. The listed Windows gates passed; this does not establish Linux coverage.
