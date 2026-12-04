# Assembly scene materialization audit

Status: private instrumentation of the accepted implementation; no production
scene, placement, reference or rendering contract changed.

The user requested further large-Assembly loading improvements after the
reference-geometry memo experiment failed to demonstrate a useful repeatable
complete-operation benefit. The next investigation follows data through nested
scene construction rather than repeating rejected identifier sharing or parallel
Part-loading experiments.

## Trace

`hydrate_sources()` reads each unique source once and calls
`create_assembly_occurrence()` for a hydrated subassembly. That function stores
a complete locally materialized `build_scene()` packet, plus shared immediate
`body_outputs` and the occurrence hierarchy. The parent scene then copies the
packet, prefixes its references and applies the parent's placement. A deep leaf's
records can therefore be materialized once per enclosing level even though its
native geometry is already calculated. No mate or Body calculation is required
by this process.

The existing scene builder already reserves component vector capacities,
transfers owned intermediate vectors, shares immutable occurrence strings and
reuses six trigonometric values per occurrence. Preserve those accepted paths.
It also computes object envelopes from the source packet, transforms their
frames, adds the owning Assembly's datums/dimensions, validates cut targets and
array alignment, and calculates final annotation envelopes.

## Private phase observation

`build/prepare-assembly-scene-phase-probe.py` instruments a private copy of
`assembly_document.cpp`; it adds timers inside component packet publication and
links a standalone native diagnostic. `build/assembly-scene-phase-probe.log`
records one load and final scene construction on the private ZE0064 fixture.
Body calculation count remains zero.

| Phase | Large immediate subassembly (7 components) | Root (1 component) |
| --- | ---: | ---: |
| Complete scene | 1,766.292 ms | 1,797.762 ms |
| Display vertices/indices | 18.333 ms | 20.565 ms |
| Original vertices/indices | 20.500 ms | 18.249 ms |
| Display face references | 236.561 ms | 264.339 ms |
| Original face references | 244.770 ms | 237.530 ms |
| Display edges | 411.021 ms | 432.442 ms |
| Original edges | 126.708 ms | 118.460 ms |
| Source annotation envelopes | 187.381 ms | 185.872 ms |
| Final annotation envelopes | 216.112 ms | 217.836 ms |

Other time includes helper records, owning datums and final vector merging.
The coordinate/index phases are comparatively small. Face-reference and edge
materialization dominate the component pass; faster rotation arithmetic alone
cannot remove most of that cost.

Native hydration took 20,180.286 ms in this standalone observation, including
14,310.581 ms reading Parts and 4,539.303 ms preparing nested results. This is
not an application first-frame measurement or an A/B improvement. It does not
retain the application's complete closed-source editing cache or run its GUI
and upload path. Its raw scene has 1,228,282 triangles, 212,024 display edges and
207,094 original edges; application visibility processing produces a different
display-edge count. Do not compare this native timing directly with the
43-second application observations.

Across all 40 scene-builder calls (including definition-only empty scenes),
the diagnostic processes 4,410,776 display triangles before delivering the
1,228,282-triangle root. Summed component phases spend 1,499.001 ms on display
edges, 457.608 ms on original edges, 859.451 ms on display face references and
850.396 ms on original face references. Source envelopes take 618.640 ms;
display/original vertex and index phases total 145.164 ms. These are additive
phase observations within this one diagnostic, not estimates of guaranteed
savings from eliminating any particular level.

## Next candidate and correctness boundaries

Investigate retaining immediate immutable result packets and placements as a
hierarchical prepared result, materializing final reference/display records only
where an existing consumer actually needs them. A parent should not recreate all
internal records merely to represent a child result. This is an investigation,
not an implemented scene-graph renderer or a promised speedup.

Any prototype must preserve record ordering, complete occurrence paths, original
native reference geometry, annotations, helper visibility, Assembly-owned
operations, suppression, missing sources and current open-document authority.
Keep the existing per-level transformation order: multiplying transforms into
one matrix can change floating-point results. Assembly-origin display size and
annotation frames depend on local geometry and must also remain equivalent.
Verify native packets, actual OpenGL frames, selection, nested activation,
source changes and complete opening/command costs before integration. No native
format or protected placement change is authorized by this diagnostic.

A separate inventory run (`build/assembly-scene-phase-inventory.log`) confirms
20 Assembly definitions in the fixture, with no Assembly-owned constructions,
Sketches, cuts, placement-reference rows or derived copies. Four component rows
are hidden. A first hierarchy prototype can explicitly restrict itself to these
simple saved placements while retaining hidden-component semantics. This fixture
alone cannot prove correctness for Assembly-owned features or mate dimensions;
those require independent cases before any general implementation.

## Point confirmation after native-source retention

The accepted source-retention executable
`0B23D207E261AAB215CC4D0CD9B698A485C90726A917FBFC9F72F1956A5EEDB4`
passed the large-Assembly Point Feature confirmation check in
`build/source-retention-point-audit-datum-confirmation.{out,err}.log`.
The complete operation took 5,126.47 ms, with identical material coordinates,
triangles, ordered face/occurrence identities and component data, one native
transaction and zero Body calculations. This is a new audit, not a paired
confirmation-speedup measurement for the source-retention change.

The calculation wrapper took 26.618 ms and source preparation 542.630 ms.
Closing the command and publishing its restored scene took 4,038.704 ms:
appearance preparation 1,792.550 ms, including one native scene at 1,494.848 ms;
viewer publication 2,099.921 ms. Viewer envelopes took 246.473 ms, presentation
596.175 ms, picking setup 257.994 ms and the reference-mesh phase 974.575 ms.
Both display and reference spatial trees were reused (zero new trees).

Further substantial improvement must preserve the prepared component geometry
through local datum changes and reduce scene publication work. Repeating the
rejected face-owner/semantic sharing experiment, skipping validation or changing
placement equations is not supported by this audit. No additional production
scene-cache or rendering change was made during this check.
