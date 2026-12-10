# Owned Sketch return and view terminology

## Scope and cause

The user accepted the improved active-Part workflow and requested a final
reduction in Sketcher exit latency before the next Windows release. Returning
from a private Feature-owned Sketch initialized the unchanged Assembly input
twice: once in `finish_active_sketch`, then again in the recreated Properties
dialog. Extrusion and Revolution already avoided that intermediate refresh.

The same bounded handoff now includes Feature. It requires the exact retained
source/publication generations, active occurrence, a private uncommitted owner,
no rollback, no extra Origin or inspection context, and native Assembly
dimensions only. Properties still initializes its Tree, selection and authored
preview. Invalidated sources retain their ordinary path.

A separate existing-profile check exposed two full Assembly publications on
return from an Extrusion-owned Sketch, taking approximately 11 seconds. The
Properties rollback packet is now retained through its private Sketch session
using the existing MeshView prepared-scene mechanism. Its source/runtime
identities, source generations, exact active occurrence, history boundary and
Origin context must still match. Properties restores its own prepared packet;
it never substitutes the final Part body for rollback input. The private Sketch,
operation wire, parameter dimensions, Tree and selection retain their ordinary
update paths. Unsupported packets or invalidated inputs fall back to complete
publication. Closing the parent releases the retained packet.

No placement solver, native format or geometry algorithm changed.

## Measurements and checks

The private POKUS fixture contains approximately 1.57 million displayed
triangles. Measurements include event processing and a completed native Windows
OpenGL frame; builds do not run concurrently with timing checks.

| Operation | Before | After | Evidence |
| --- | ---: | ---: | --- |
| New Feature-owned Sketch return, nested active Part | 837.228 ms | 665.885 ms | Source refreshes decreased from two to one; zero base publications, uploads, reference rebuilds and history evaluations. |
| New Extrusion-owned Sketch return, nested active Part | 328.016 / 307.354 ms | Unchanged production path | Two successive round trips retained the serialized private Sketch and document revision. |
| Existing Extrusion-owned Sketch return, nested active Part | 11053.7 / 11008.0 ms | 338.035 / 336.649 ms | One prepared-scene restore, no reference packet rebuild; one source refresh instead of two. The second return follows two successive radius edits. |

The Feature check uses a real face pick and mouse-drawn rectangle, verifies
axis equations, every displayed native segment and its occurrence transform,
private draft ownership, subsequent OK, Undo/Redo, unchanged material vertices,
triangles and face identities. Logs and executable hashes are retained under
`build/verification/pokus-owned-sketch-exit-{before,after}-1210`.
Extrusion evidence is in `pokus-extrusion-sketch-exit-before-1210`.
Existing-profile before/after evidence is in
`pokus-extrusion-existing-exit-1210` and
`pokus-extrusion-existing-exit-after-1210`. The latter GUI executable SHA-256 is
`89c82407f30bc1cf391b3890e4adc23724cf1031c21ab38729601d9232521d55`.
Every round trip compares material vertices, triangles, face identities and the
serialized exact reference packet. Radius equations are checked independently
after two private edits. Returning preserves the complete private Sketch,
document revision and material-calculation count; Cancel discards the edited
profile. The enclosing changed-material/nested-occurrence/Undo/Redo contract
also passed (147.145 seconds including setup and comparison work).

The final View-ownership guard was verified with executable SHA-256
`ada3227054e6a06a9b1b74aa78e17d1fa49dd3b1049d730661b0369744c4ca39`.
The repeated new-profile returns took 302.165 / 313.495 ms; existing-profile
returns took 347.418 / 387.944 ms, still with no reference-packet rebuild.
The complete check passed in 162.995 seconds, including independent comparisons.
Evidence: `pokus-extrusion-existing-exit-final-1210`.

The immediate-Part Feature-owned GUI check passed in 36.354 seconds, with a
415.065 ms return, one source refresh and no base publication, upload, reference
rebuild or history evaluation. Its explicit visible occurrence ends in `35ec4`.
The earlier automatic choice ending in `35ec3` was occluded and rejected during
fixture preparation before Sketch testing; enlarging the viewport did not fix
that setup. No geometry was hidden to make the final selection test pass.
Evidence: `owned-feature-immediate-visible-return-1210`.

The focused Feature type-transition, contact-side reversal and modeling GUI
contracts also passed (5.462, 34.491 and 8.067 seconds respectively), recorded in
`owned-sketch-feature-regression-1210.json`.

The four native Sketch contour-drag, dimension-command, Part Sketch Properties
and Assembly Sketch Properties suites passed in 4.562 seconds. Their applicable
dimension, constraint, dragging, persistence and history coverage is recorded in
[the editing matrix](20261210-pokus-active-editing-performance.md).
The new owned-profile GUI matrix adds creation and existing editing, repeated
return, private radius edits and Cancel; it does not repeat every native
dimension kind in the large Assembly GUI. These are finite examples, not
universal timing guarantees. Arbitrary multi-Body/history combinations and
Linux execution have not been newly verified. Final package acceptance is
recorded separately after completion.

## Localization review

The shared `Otočit` key is Rotate (English), Drehen (German), Tourner (French)
and Повернуть (Russian). The distinct `Převrátit` action retains its established
Flip translations; Czech wording is unchanged. The production key is consumed
by the shared Sketch view action, so every surface exposing that action uses
the corrected label.

The current native translation contract passed all five catalogs, including
production source coverage and placeholder validation. The native Sketch
toolbar GUI suite passed all five languages in both themes (26.320 seconds).
Actual dark-theme captures for all five languages were visually inspected and
show the two distinct labels. Evidence:
`build/verification/flip-rotate-catalog-current-1210.log` and
`build/verification/sketch-toolbar-localized-after-1210`.

The performance change introduces no user-visible strings.
