# Assembly Tree reference diagnostics

Status: native and focused GUI checks passed; end-to-end measurements pending.

The existing-Properties diagnostic on the private ZE0064 Assembly copy recorded
5.7–6.3 seconds in Tree and selection preparation. Every active construction or
Feature requested an Assembly reference index, even with no references or only
references to the owning Assembly Origin. Building that index copies and combines
the full component scene and registers all persisted reference identities.

The Tree now owns an operation-local lookup with the exact native Assembly Origin
identities and valid construction-child Origin identities. These are a subset of
the unchanged complete builder. A lookup outside this subset lazily invokes that
builder once, including its existing hidden-component policy and midpoint keys.
No lookup object survives the Tree publication or a source edit. Empty reference
lists do not request the complete scene. Input-boundary status still overrides
final-scene availability, including a requested but missing input reference.

The change affects diagnostic lookup scheduling only. It does not modify placement
solving, reference identities, authored definitions, model precision, geometry
visibility or native storage. No user-visible text changed; the existing localized
diagnostic presentation remains in use for all five languages.

Verification includes comparison with the complete builder for positive identities
and deliberately wrong owners, keys and occurrence paths, visible/hidden and
suppressed components, invalid construction children, source replacement and
input-boundary overrides. The native test passed 1,600 exact positive/negative
queries, the existing missing-child/repair cases through both lookup paths,
unchanged native serialization and zero body calculations. Empty and owning-Origin
queries performed no complete-scene index build. Evidence:
`build/assembly-tree-lazy-index-native.log` (0.36 s test duration).

Seven Windows GUI contracts passed: Component Properties, Derived Copy, Feature,
Assembly tab/display refresh, refresh scope, selection filters and external-face
placement. Evidence: `build/assembly-tree-lazy-index-gui.log` (182.98 s combined;
this is suite runtime, not a command speed claim). The tested application SHA-256
was `093ea250a68e9db1b287ea86fa42666b72bb18a1bbaa33b2ffad3f3afc0ba6fd`.
The subsequent benchmark revision improves progress logging and reuses the
established paint/frame-swap barrier. Complete large-Assembly frame timings and
Linux verification remain outstanding.

## Construction Properties scene publication

The Tree Properties entry point previously published a complete scene before the
Point/Axis/Plane dialog immediately published its own resolved preview. That first
scene was not consumed. Valid, unsuppressed, top-level construction objects now
follow the existing command-owned publication path. Curve objects, construction
children and invalid/suppressed objects retain their previous path. No placement
solver, reference-entry control or persisted definition was changed.

The Windows Assembly curves GUI contract now covers 12 existing Point/Axis/Plane
opens (two repetitions each of Cancel and unchanged OK). Each open publishes
exactly one base scene; exact component-point identities and coordinates, material
triangles and the camera are retained. Both closing actions preserve document
revision/dirty state and construction definitions, with no body calculation. The
existing creation/reference-picking/Undo/Redo/native-save checks also passed.
Nested active-Assembly construction Properties were not separately exercised by
this added matrix.

`build/assembly-construction-and-ui-contracts.log`: all three checks passed in
48.32 s combined: the broad UI contract, native Assembly curve fixture and Assembly
curves GUI contract. The application SHA-256 was
`0218c01685843415ceba38287054ee0e647412f86abab90fecbca48a1985aaaf`.
This runtime is not an end-to-end command speed claim.

The broad UI test required updating stale expectations: Construction is purple
and dashed while Centerline is green and dash-dot; a direction-only combo offers
exactly one non-editable Direction choice; a newly selected plane for a Point
uses the existing TOP/local-XY convention. Product placement behavior was not
changed to satisfy these checks. Color checks ran Light/Dark/Light. History Tree
and all five language catalog checks had already passed in
`build/assembly-tree-lazy-index-ui-catalog.log`; that earlier run still recorded
the stale broad-UI failure, superseded by the successful rerun above. The scene
publication optimization adds no user-visible strings.
