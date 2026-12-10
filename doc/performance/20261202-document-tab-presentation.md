# Immediate document-tab presentation

## Requested behavior

The user prioritizes immediate visual confirmation of a tab change. The target
tab must display its last completed model View while any longer display refresh
is pending. On completion, replace that presentation with current calculated
source data. Explicit Regenerate retains responsibility for mates, Assembly
operations and Drawing regeneration. Display refresh itself is not regeneration.

## Implementation under verification

The current application owns a shared model View. A tab change previously
rebuilt its destination scene before presenting that destination. A transient,
in-memory last-frame presentation now bridges this interval. Frames belong to
the displayed top-level document, including when a nested Part is active.
Closing a document releases its retained frame and camera. Nothing is written
to a native file or a required external cache.

The target frame and existing operation indicator are painted before reference,
Tree or scene preparation. The transition persists through the real View's
pending GPU upload. Picking and commands are blocked during this interval;
retained pixels are never reference geometry, export data or an editable model.
Resizing preserves aspect ratio. The ordinary current native scene replaces the
transition after its completed paint, including unsaved source changes.

This first change preserves synchronous scene preparation. The indicator can be
painted before that work, but continuous animation and navigation during its
longest synchronous phases are not yet established. Separate optimization of
preparation and regeneration remains required. Do not equate first presentation
with an interactive, fully refreshed View.

## Verification status

The Windows build passed. The focused GUI check uses real tab mouse
clicks, captures the transition pixels before any base-scene publication, and
compares them to the destination's prior framebuffer. It checks the activity
indicator, restored camera, unchanged document state and zero body calculations
for both Part and Assembly. Both directions passed with byte-exact RGB pixels
before the first scene publication. The small fixture measured 72.49 ms to the
retained Assembly frame and 111.30 ms to completion; Part measured 8.61 and
43.63 ms respectively. These are single samples, not large-model promises.

The Assembly refresh, refresh-scope and browser-workspace GUI gates all passed
(19.41 seconds total). Refresh-scope also verifies unsaved source height changes,
Undo/Redo and the updated Assembly occurrence without an implicit body calculation.
The first test run correctly showed the retained frame but its document comparison
incorrectly expected the active/displayed flags to stay unchanged across tabs.
The corrected check requires those two flags to identify the destination while
all native revision, dirty and other document fields remain identical.

Logs: `build/document-tab-presentation-state-gates.log` and the preceding
`build/document-tab-presentation-gates.log`. Exact surface placement, reference
path and all-five-language translation gates also passed (1.36, 0.02 and 19.03
seconds). The completed large-Assembly measurement below reports first-frame
and complete-refresh times separately. Linux is unverified.

The extended Drawing/closed-tab/aspect-ratio GUI gate passed in 3.88 s
(`build/document-tab-drawing-fixed-viewport-gates.log`). It checks exact retained
Part and Drawing frames before scene publication, unchanged native revisions,
projection edges and measurement geometry, zero body calculation, and that
reopening a closed document does not reuse its retired frame. Independent
colored-quadrant checks exercise both horizontal and vertical letterboxing and
parent resize coverage.

The initial Drawing transition comparison failed because the Drawing toolbar
reduced the viewport from 968 to 933 physical pixels in width. Inspection of
both captured images confirmed the correctly centered, aspect-preserving cached
image, with top/bottom borders. Exact framebuffer identity is now tested at a
fixed viewport, separately from the explicit resize equations. The product
presentation was not altered to make this test pass.

## Large Assembly measurement

`build/document-tab-presentation-commands.out.log` and `.err.log` completed
successfully on the same ZE0064 fixture (1,228,282 triangles). The two ordinary
returns presented the retained target frame in 13.39 and 12.86 ms; the return
after a source appearance change took 13.56 ms. Complete refresh took 10,048,
10,173 and 10,318 ms respectively. First presentation is therefore immediate,
but complete refresh is not faster than the preceding 9.6-second samples.
Do not describe this as a ten-second regeneration reduced to thirteen milliseconds.

All command and source-appearance lifecycle guards passed, including current
source display, preview, Cancel, changed/unchanged OK and Undo. Returns performed
one scene publication/upload with reused adjacency and no body calculation.
Point opened in 824.97 ms, Feature in 1,148.98 ms and Pattern in 830.46 ms. The
Feature target remains unmet. The lazy index constructed in 0.014 ms but needed
164.18 ms for its first lookup; the full paired lookup gate remained byte-exact.
It did not produce a demonstrated Feature-opening improvement in this run.

The three new status strings are translated in all five Qt catalogs. JSON
validation found no duplicate keys in any catalog (3,918 keys each).

The subsequent complete large navigation gate passed against the unchanged
historical candidate stream and framebuffer goldens. See
`20261202-reference-path-storage.md` for the camera-anchor diagnosis, exact
candidate digest, pixel results and timings. This verifies that immediate tab
presentation did not alter ordinary navigation or selection output.

## Follow-up after release

After all currently authorized fixes, verification, commit, push and the Windows
release, the user approved modeling a Zlin Z-50 in one Part, with separately
authored Bodies and editable Sketch/history structure. Obtain dimensional
reference material before modeling. This is subsequent work, not a completed
release deliverable.
