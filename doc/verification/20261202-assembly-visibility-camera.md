# Assembly visibility camera preservation

## Report and cause

The user reported that hiding a component recenters the camera. The component
context menu committed the visibility flag and republished the scene with its
default Fit All policy. Its normal refresh now uses the existing camera-preserving
path. Show/Hide, suppression and grounding share this menu branch; none requests
a camera fit. Part behavior and the explicit Fit All action are unchanged.

The regression also found that Assembly Undo/Redo independently requested Fit All.
History stepping now preserves the displayed Assembly camera, including when a
Part is active inside it. The history transaction and scene/picking refresh remain
in place; no general refresh callback or solid-calculation gate was disabled.
There are no new UI strings or native-format changes.

## Windows verification

`zima_cpp_assembly_visibility_ui_contract` creates a synthetic Part, a subassembly
and a top-level Assembly with a second distant occurrence of the same Part.
It invokes the real Tree context menus and Undo/Redo actions. There are 36 actions
across orthographic and perspective views: repeated Show/Hide of direct and nested
occurrences, hiding the whole subassembly, hiding the final visible component,
and restoring the result through Undo/Redo. Every step checks visible geometry and
the independent remaining occurrence, unchanged camera rotation/zoom/pan/pivot,
field of view, projection and viewport anchor, and zero body calculations.

The world-space viewing line is independently checked within 0.005 mm transverse
distance and 1e-5 direction difference. The near-plane point itself must not be
equal: clipping correctly tightens to the current visible scene. These budgets
cover the viewer's float projection arithmetic; no CAD reference tolerance changes.

The test reproduced the original Show/Hide failure. After the menu fix it also
reproduced the separate Undo failure (action 14). A test-only orientation animation
was replaced by a completed camera frame so its pending timer could not change
the measurement. The final native Windows GUI run passed in 3.88 s; stderr was
empty (`build/verification/assembly-visibility-final.out.log`). The user's existing
application instances and project documents were not stopped or modified.
The existing Assembly history-cursor and refresh/dimension/JPEG-export GUI
contracts also passed (2.58 s and 4.13 s respectively,
`build/verification/assembly-visibility-related.log`).

The subsequent large-fixture investigation exposed a separate missing camera
snapshot when opening another document. The shared document lifecycle now
remembers the outgoing displayed document and restores the returning View.
The GUI gate was extended to 44 actions, adding open/switch/reopen/close with
independent Assembly and Part cameras in both projections; it passed in 3.32 s.
The Assembly refresh and both Render UI contracts also passed. See
[the measured large-Assembly investigation](20261202-assembly-navigation.md)
for the real-fixture timings and separate rendering/reference changes.
Linux GUI execution remains unverified.
