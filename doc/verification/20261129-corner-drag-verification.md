# Corner-radius drag verification correction

The previously reported `zima_cpp_sketch_equal_corner_drag_ui_contract`
failure was a verification error, not a reproduced geometry or picking defect.
The old test queried committed Sketch entities while Sketch Properties owned
an editable private draft. The first requested R5 therefore appeared as the
committed R3, even though the actual draft and preview had changed to R5.

The test now inspects the existing read-only `active_sketch_for_test()` accessor
during editing. It retains the requested-radius assertion and independently
checks the evaluated circle equations, equal radii, authored supports and
constraint identities. It also requires the committed document state and
revision to remain unchanged throughout draft edits and draft Undo/Redo.

The related inline-dimension test had the same obsolete history assumption.
Individual edits belong to draft Undo/Redo until Properties OK. After OK, one
document Undo must restore the complete pre-Properties Sketch. Both levels are
now verified separately, including exact serialized identity restoration.

## Windows results

The Release build used Qt 6.11.0 and OCCT 8.0.1. Actual GUI cases delivered Qt
mouse/key events through the application window and common picker. No solver,
drag, selection, persistence or user-visible text implementation changed.

| Verification | Coverage | Result |
| --- | --- | --- |
| Equal-corner mouse drag | Four corners, both tangent handles, R5/R2 from each handle (16 drags), independent circle equations, unchanged supports, three equal-radius relations; exact draft Undo/Redo after each drag | Passed, 8.630 s |
| Collapse and revival | Dependent handle to R0, two-support gesture to R4, draft Undo back to R0 and Redo to R4; OK, native save/reopen and complete document Undo/Redo | Passed in the same mouse test |
| Inline corner dimension | R5/R2/R4; successive draft Undo through R2/R5/R3 and Redo; one document transaction, native save/reopen and document Undo/Redo | Passed, 9.752 s |
| Sequential L-corner gesture | Second corner creation, preservation of original source geometry/constraints and first radius, native reopen and Undo/Redo | Passed, 3.565 s |
| Rounded thin profile | Repeated radius edits, native reopen, independent solid volume equation and Undo/Redo | Passed, 3.486 s |
| Curve fillet GUI | 38 Part/Assembly cases in five languages; reference replacement/inspection, resizing, both selection orders, Cancel, native/virtual fillets, manual R/D, repeated edits/drags, Undo/Redo and reopen | Passed, 144.028 s |
| Native Sketcher contracts | 320 equal-corner configurations: chain/star relations, both relation orders, every driver, fixed/free points, visible corner/R/D dimensions and lock states; repeated R5/R0/R2/R0/R4, read-only external supports, atomic invalid-radius rejection and reopen | Passed, 61.41 s |
| Corner annotation study | 48 edit/drag configurations plus 16 atomic locked-reference rejections; R/D, driving/reference, locked/unlocked, both orientations/contact sides, native/external origin supports, successive values and point movements, fixed-point rejection and reopen | Passed within Sketcher contracts |
| Native viewer contracts | Candidate ordering and complete picking results | Passed, 0.30 s |
| Native contour drag | Existing constrained/free contour manipulation contracts | Passed, 2.23 s |
| Native trim contact | 32 cases, 1,920 numeric edits and 2,688 moving drags; R/D, distance/X/Y/angle, selection orders, lock/reference states, mirrored native/external contacts, independent equations, Undo/Redo and reopen | Passed, 52.03 s |
| Native serialization | Sketch serialization contracts | Passed, 0.34 s |
| Native curve fillet | Exact curve fillet geometry contracts | Passed, 14.09 s |
| Localization | Catalog coverage and validation for cs/en/de/fr/ru; no changed product strings | Passed, 32.849 s |

Durations describe these observed runs; they are not a performance comparison.
Windows GUI checks do not establish Linux GUI acceptance. The complete native
lock/reference matrix was not replayed in every GUI orientation; those variants
are covered by native contracts, with the GUI cases stated explicitly above.

Raw logs, fixtures and the reviewed framebuffer are in the ignored
`build/corner-drag-20261129/` directory. Catalog results are in
`build/ui-options-20261129/translations.result.json` and `translations.log`.
Temporary diagnostic logging was removed after tracing the actual draft.

This closes the corner-drag verification gap recorded for Windows 2026112901.
The published product runtime remains unchanged: this correction updates its
verification path and does not require a new product package or file format.
