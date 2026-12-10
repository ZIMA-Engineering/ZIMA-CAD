# Progressive Assembly display during initial loading

## Accepted scope

On 2026-12-03 the user approved displaying completed components progressively
while the remainder of a large Assembly loads. Publish completed batches with a
stable camera, visible progress and elapsed seconds. Measure first useful model
presentation separately from complete readiness. Continue reducing total loading
cost; early display alone is not evidence that loading became faster.

Use the native calculated source data and preserve exact geometry, occurrence
paths, reference identities and the authoritative state of open source documents.
Partial presentation must not become an editable mathematical source before its
required reference data is available. Do not recalculate mates or material merely
to display a completed component, and do not rebuild the accumulated full scene
for every individual arrival. Preserve the already verified retained-tab path.

This document records approved behavior, not an implemented or verified feature.

## User-reported comparison

On 2026-12-03 the user timed opening the corresponding native Assembly in an
already running Pro/E session at approximately six seconds. This is a user
observation, not an instrumented like-for-like benchmark: source formats, cache
state and the exact readiness milestone have not been independently aligned.
The current ZIMA fixture took 61.182 seconds to open and present its first frame
in `build/placement-modes-reference-entry.out.log`. Treat this substantial gap as
motivation to investigate total loading, not as evidence that progressive display
alone achieves comparable loading performance.

On 2026-12-04 the user noticed roughly 30 seconds while watching our tests on
screen and clarified that this was not a separate or exact measurement. Use the
instrumented logs for timing comparisons; do not treat that visual estimate as
another benchmark result or evidence of progressive component presentation.

## Current lifecycle audit

`workspace/documents.cpp::open_document_path()` captures authoritative open-source
snapshots on the UI thread, runs `read_native_document()` on a private worker,
and inserts the completed native document only after reading succeeds. The worker
retains loaded Part/Assembly sources for insertion rather than rereading them.
`AssemblyDocument::hydrate_sources()` reads each unique source once and preserves
Assembly-owned operation results. Missing sources, nested ownership, source
identity, cycles and Family source selection remain part of that lifecycle.

The representative root has one immediate subassembly containing almost all its
geometry. Publishing only completed immediate children would therefore provide
little early feedback: the sole useful child arrives near the end. Progressive
publication must understand nested occurrence paths and placement order, with
private completed leaf batches and no partially editable native document.

`DocumentViewTransition` currently displays retained pixels only for an already
presented document. It cannot provide a new Assembly's progressive geometry.
`MeshView::set_transient_context_mesh()` provides authored wire/point/axis context,
not an incremental solid-loading renderer. Avoid presenting either facility as
an implemented progressive loader. A dedicated batch presentation path must
reuse the exact current display geometry, apply the established nested transforms,
preserve a stable camera, and discard private batches safely on load failure.
It must not reconstruct the accumulated complete scene for every source arrival.
These observations do not change the current tab-restoration or native loading
contracts; implementation and timing remain pending.

## Proposed prepared-display cache, 2026-12-04

The user proposed a prepared Assembly display cache to reduce opening latency,
including the common case of one immediate subassembly. Evaluate this alongside
progressive loading. A parent owns one placement for that subassembly, but its
internal source geometry still has to become available. Opening already reads
saved placements; the cache must not be justified by an assumed full mate solve
that ordinary opening does not perform.

A candidate optional cache would live inside `.asmz`, retain occurrence-to-display
mapping, and provide an early presentation while authoritative current sources
are checked. A retained preview cannot supply editable mathematical references
before current source geometry is ready. Open unsaved Part sources remain
authoritative; changed source data must replace outdated presentation without
requiring Assembly regeneration merely for display. Missing/invalid cache data
must not remove authored definitions or prevent the ordinary native loading path.

Measure time to the first model and to complete readiness separately, plus file
size, memory, save cost and source-change handling. A display cache is neither
proof of reduced complete-open time nor permission to persist an additional
required external file. Prototype measurements may use disposable private data;
before changing native storage, agree the concrete format, factory/template and
protected production-project scope under AGENTS.md. No prepared-display cache
or native-format extension is implemented by this note.

The user clarified that reuse belongs at each subassembly level: a subassembly
owns its prepared result in its local coordinates; its immediate parent applies
that occurrence's outer transform. Reuse an unchanged source result across its
occurrences without solving internal placements again. Validity depends on the
actual transitive source inputs, not merely the parent file timestamp. Invalidate
affected results and their dependents after a source change, while preserving
unaffected branches. Activation changes editing ownership without recalculation.
Measure the first private display-packet prototype before extending native
storage or adding a persistent per-level cache. This is a target architecture;
current native loading already restores calculated source results, and remaining
decoding, scene construction and GPU preparation must be measured independently.

## First disposable display-packet probe: rejected

`build/prepared-display-probe.cpp` uses the ordinary Body packet serializer on a
private prepared Assembly scene, followed by the existing cache compressor. It
does not change native formats or production loading. Preparation uses the full
scene as the framebuffer oracle; the proposed display payload omits hidden
original-reference geometry and cannot be selected or edited.

The first native-source load and presentation took 31,053.540 ms in the standalone
probe (not the full application). Preparing and saving the 78,853,286-byte payload
took another 37,255.909 ms. Fresh preview processes took 23,831.879 and 25,275.210 ms
to present; cache expansion alone took 11,078.352 and 11,395.787 ms. The payload's
complete serialized digest round-tripped, but the first framebuffer check failed
with 338,565 changed channels and a maximum difference of 209.

This is not acceptable display equivalence or a useful production cache result.
The ordinary Body packet is not a complete serialization of a prepared View:
for example, its calculated-point rows omit display labels/visibility and its
calculated-edge rows omit construction/overlay flags normally recreated by the
document's presentation path. Removing original reference data also requires
review of datum marker ownership. Do not repair this by silently hiding helpers
or accepting a looser screenshot tolerance. Full application appearance,
transitive freshness and a useful first-model latency are unverified. Keep this
experiment private; no candidate display-cache code has entered the product.

Evidence: `build/prepared-display-prepare0.*`,
`build/prepared-display-preview0.*`, and
`build/prepared-display-preview-diagnostic.*`. This experiment does not address
the user's subsequent clarification that the reusable result must also contain
the subassembly's actual calculated solid geometry.

## Clarified result-cache scope

On 2026-12-04 the user explicitly clarified a prepared geometric result per
subassembly, including BRep, rather than a display-only cache. The design must
retain the separate source solids and occurrence identities, the outer placement
owned by the parent, and the original editable history in each source document.
It should reuse both completed geometric results and prepared display data when
their real dependencies are current. A flattened Boolean union is not implied.
Opening or activating does not authorize reconstruction of feature histories or
mate solving. Geometry changes still invalidate dependent results, and open
source documents remain authoritative. The current trace and proposed private
result-cache experiment are recorded separately before any persisted change.
