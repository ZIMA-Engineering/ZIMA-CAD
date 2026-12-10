# Immutable Assembly operation inputs

Status: Windows implementation built; all 17 native gates and eight GUI checks
passed. The focused large-fixture confirmation check and complete 16-pair
Properties benchmark passed. The measured ownership change is retained.

## Observed ownership

`AssemblyCut::input_component_bodies` stores complete `BodyResult` values.
Each Assembly document copy therefore copies every retained input mesh, including
copies made for current-source refresh, Properties and the Undo transaction.
`AssemblyCutRollbackContext` makes another such map copy when Properties opens.
The large fixture acquires this cost as soon as its first Point Feature owns an
input boundary, even though no component material has changed.

The component's `calculated_source` already uses immutable `BodySnapshot`.
Operation inputs should retain that same exact snapshot. Ordinary copies then
share it; a new calculation or source change publishes a replacement. This is
an in-memory ownership change, with no change to document extensions, format
versions, saved geometry, reference identities or numerical precision.

## Consumers and planned verification

The traced readers are Properties rollback, history cursor display, Sketch body
references and intersections, measurements, native serialization and failed
operation restoration. Failure recovery is the one mutable consumer: it must
copy the immutable input before recording the new failure in its output.

Verify exact serialized input packets against the prior value-based representation,
snapshot sharing through document copies, unchanged old inputs after a new source
or failure result, history rollback, Undo/Redo, native save/reopen, Sketch references,
intersections, measurements, component removal and existing material cuts.
The same completed-frame Properties benchmark must pass and be measured before
claiming a speedup. Opening, Cancel and unchanged OK must retain their geometry,
camera, reference picking and zero-calculation/zero-transaction contracts.

No UI text is proposed. Localization review covers all five supported languages;
no new catalog entries are needed. The affected Windows development-runtime
verification passed; Linux and packaged-runtime verification are not claimed.

## Focused Windows result

The Assembly contract, Assembly profile command and modeling confirmation gates
passed (0.90 s, 3.56 s and 1.80 s respectively). The profile matrix covers Point,
Axis and Plane against both saved closed and unsaved open sources. After a later
height edit, the current source independently measures 1,800 cubic millimeters
while the retained input still measures 1,400. Document copies share the exact
input snapshot; complete serialized retained documents remain unchanged.
Failure restoration produces a separate output containing its error and leaves
the retained input clean. Existing native round-trip and repeated Undo/Redo
checks remain active.

Log: `build/assembly-rollback-snapshots-focused-native.log`.
Executable SHA-256:
`b0bc60bf1176932a9e3e7bd3250343526ea97c34e100831f614359df71c00f24`.

The 14 dependent native gates passed, including existing material cuts, ordered
Up To limits, history cursor, source replacement, family variants, component
removal, Sketch intersections, Sections, derived copies and measurements.
Their log is `build/assembly-rollback-snapshots-dependent-native.log`.

Seven actual-dialog checks passed: measurement inspector, component Properties,
Assembly history cursor, Axis endpoints, Assembly curves, current-source refresh
and refresh scope. The CTest run also repeats the required native curve fixture.
Log: `build/assembly-rollback-snapshots-gui.log`.
The separate reference-tools GUI check passed in a fresh private directory,
covering Point/Axis/Plane confirmation, native save, Undo/Redo, reopened Cancel
and unchanged OK. Its first invocation stopped because a previous run's test
filename already existed; no product failure was suppressed. The repeat uses
`build/verification/assembly-rollback-reference-tools-40d9c1b2` and is recorded in
`build/assembly-rollback-snapshots-reference-tools-gui.log`.

Native and GUI correctness runs overlapped partially. Their durations are test
execution records, not performance comparisons. Large-model timing runs alone,
after both suites finish, using the existing completed-frame protocol.

## Large-fixture confirmation

The focused confirmation run passed at 22,468.9 ms, including its completed
frame, with exactly one transaction, unchanged component/material/identity data
and no body calculation. It includes the source-only datum preparation change;
its 10.45-times comparison with the accepted previous full run must not be
attributed to snapshot ownership alone. Protocol, logs and limits are recorded
in [the datum preparation result](20261203-assembly-datum-calculation.md).

The complete Properties run subsequently passed. Opening medians were 22.78%
shorter for Point, 35.82% for Point Feature, 29.70% for Pattern and 41.83% for
Component than the accepted preceding build. Closing medians were 13.47--19.58%
shorter. Peak working set fell from 32,012,963,840 to 18,602,246,144 bytes in the
matching complete process (41.89%). Each transition preserves its required
scene and exact GPU-upload reuse checks. The one-second target is not met.
See [the full measurements and limits](20261203-existing-assembly-properties.md#immutable-operation-input-run).
