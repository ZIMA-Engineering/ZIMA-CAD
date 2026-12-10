# Unchanged Component Properties presentation

## Observed work and scope

The measured large-Assembly Component Properties cycle still took roughly
7.7 seconds to open and 7.7 seconds to close. The dialog rebuilt the complete
scene to add placement dimensions even when no placement changed.

This command-local change retains the current base packet while publishing its
placement dimensions through the existing interactive dimension overlay. It
keeps source refresh, Tree initialization, reference entry, constraint feedback
and the shared placement solver. Retention requires the same document runtime,
calculated generation and viewer publication, unchanged component properties and
the exact same source packet. After solving, every component placement must still
match. Nested editing, changed sources, moved followers and changed previews use
the established complete-scene publication. A base already containing dimensions
also uses the established path.

Reference labels consume the existing exact reference packet while that same
guard remains valid; otherwise the immutable command input is prepared lazily.
Cancel or unchanged OK clears the command-owned overlay and retains the base
only after ordinary source refresh validates it again.

## Verification

The rebuilt actual component-reference GUI test passed (`tab-afa71fd2`), including
repeated unchanged Cancel/OK, View dimension double-click and editing, free and
constrained dragging, reference selection, changed-source invalidation and native
persistence. Assembly refresh (`tab-82a1ac75`) and refresh scope (`tab-7957d023`)
passed. The deterministic unchanged-cycle gate requires zero base publications
without changing document state, camera or body-calculation count. Existing
changed-input tests retain their complete geometry and transaction assertions.

The private ZE0064 immediate-component benchmark passed six Cancel/unchanged-OK
cycles. Its first cold Properties open still took 69,400.5 ms, followed by a
6,848.65 ms Cancel. It opened the existing large subassembly's source and repeated
native hydration. This is a separate unresolved cold-source cost, not a successful
one-second result. The following five openings took 245.950–266.110 ms; unchanged
closes took 188.569–195.373 ms, with zero base publications and zero GPU uploads.
The camera, persisted occurrence and material triangle count were preserved.
Logs: `build/component-overlay-component-properties.*`; first Assembly open
72,743.9 ms, full run 205.709 s, peak working set 22,725,230,592 bytes.

## Follow-up under verification

Promote a validated closed Assembly from the existing native source cache,
analogously to ordinary Part source opening. A session checkpoint preserves its
existing file-based display stamp only while authored data and descendant inputs
remain unchanged. Source refresh still traverses current dependencies. Unchanged
close can return the authored definition to the cache; a changed file, session,
identifier allocation or path rejects reuse. File reservations remain mandatory.
Five native suites passed: Assembly, Workspace, NativeDocuments, ComponentSource
and FamilyTable (19.85 s combined). The added source cases cover reservation
failure, three unchanged open/close cycles, unchanged parent packet identity,
an exact 25 mm child translation and Undo, and closed-file replacement. No body
calculation is allowed during these source-display operations.

Actual Component Properties/reference editing (`tab-621f77bb`), refresh scope
(`tab-ee897cf1`) and Assembly refresh (`tab-1a640833`) passed with promotion
enabled.

The follow-up private ZE0064 benchmark passed all six cycles with zero base
publications, zero GPU uploads and zero body calculations. First Properties open
took 494.443 ms, compared with 69,400.5 ms before cached-source promotion (140.4
times faster in these paired runs). First Cancel took 207.629 ms instead of
6,848.65 ms. The next five opens took 245.460–304.854 ms and unchanged closes
207.339–236.608 ms. The complete occurrence data, camera and triangle count
matched after every cycle. These timings include the actual rendered frame.

The first Assembly open and frame took 76,029.9 ms. This separate native-load
cost remains; the sub-second result concerns Properties on an already displayed
Assembly. Peak working set was 16,784,371,712 bytes; full run 93.711 s. Logs:
`build/cached-assembly-source-component-properties.*`. These are Windows runs on
the same private source fixture, not a cross-machine or cold-disk guarantee.

No persisted representation, placement contract or user-visible text changes.
Localization review requires no catalog entries. Linux and packaged-runtime
verification remain unperformed.
