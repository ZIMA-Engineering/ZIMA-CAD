# Axis angle and Sketch symmetry verification

## Scope

The existing placement Angle now also controls a frame around a selected axis.
It keeps the origin on that axis; surface mode retains its circumference
placement. Direction/Angle conversion retains the authored FRONT/TOP role,
corrections, orientation side and quarter turn. No new persisted fields or
native format version are introduced by these changes.

Symmetric Sketch dimensions display their full width without an implicit
diameter prefix. An explicitly authored prefix, including `⌀`, is preserved.
Actual circle diameter dimensions retain their established notation.
Construction-line inference prefers symmetric endpoints over midpoint-on-line
when the second endpoint lies within the reflection capture band. Ordinary
segments retain their previous inference ordering. Inference still respects
the automatic-constraint settings.

## Windows results, 2026-11-29

Built with the shared C++ sources, MSVC 14.51, Qt 6.11 and OCCT 8.0.1.

| Check | Result |
| --- | --- |
| Placement reference assignment | Passed: 768 independent axis-frame cases, Direction/Angle conversion, repeated angles, corrections, locked zero-plane replacement, reference rows, orientation roles and capture locks |
| Placement commands | Passed: 12 existing surface and 12 axis cases; history, replacement/repair, unchanged confirmation, native reopen and Undo/Redo |
| Placement reference removal | Passed: construction, Body and Sweep references, retained frames, native persistence and Undo/Redo |
| Symmetric dimension presentation | Passed: 36 valid combinations of axis orientation, endpoint order, driving/reference, locking and anchoring; 12 invalid reference-lock combinations rejected atomically |
| Repeated width edits and drags | Passed: widths 24, 18 and 22; successive drags; independently checked reflection and full-width equations, fixed positions and read-only reference dimensions |
| Authored prefixes | Passed: empty, `⌀` and `2×`, including serialized reopen |
| Existing midpoint regressions | Passed: 128 midpoint rectangles, 180 projected/symmetric, 32 diagonal and 20 angular-drag cases |
| Full Sketcher contract executable | Passed, including external-support dimensions, tangent contacts, trimming, native/externally supported slots and repeated edits/drags |
| Construction-line GUI | Passed: 12 cases across X, Y and an oblique native construction line, both endpoint orders and construction/ordinary modes; actual mouse creation, S preview priority, persisted constraints, successive endpoint drags, save/reopen and Undo/Redo |
| Surface and axis Angle GUI | Passed: actual cylinder selection, creation, angles 0/90/-45/180/450/30 degrees, corrections, OK/Cancel, unchanged OK, native reopen, Undo/Redo and whole-Origin replacement |
| Localization catalogs and UI contracts | Passed for cs/en/de/fr/ru; changed strings translated in all five catalogs |

The GUI Angle test exposed a no-op defect: the initial dialog comparison was
captured before reference-derived orientation and DOF fields were initialized.
An unchanged axis frame with corrections could consequently create a transaction.
Placed-feature dialogs now capture their comparison after the first preview,
before user interaction, using the existing initialization mechanism. The GUI
regression asserts unchanged document revision after OK.

Two older assignment fixtures needed alignment with existing contracts: FRONT
and TOP can both remain enabled, and a free-form face requires its exact surface
definition instead of relying on display triangles. The capture fixture now
owns a validated bilinear spline surface. Production orientation and exact-face
capture behavior were not changed to accommodate these fixtures.

GUI mouse fixtures choose coordinates outside unrelated first-point alignment
bands. This keeps their requested endpoint reflection tied to the actually
accepted first point; it does not relax the S-priority or geometric assertions.

The clean portable run exposed a second fixture issue: its fixed 250 ms wait
was shorter than the View's 850 ms camera animation. Diagnostic runs showed
the ray at the same pixel moving between the S preview and confirmation,
producing an ordinary midpoint relation at a different endpoint. The fixture
now waits for the View's actual camera animations to finish, with a bounded
three-second failure timeout, before fitting and computing mouse coordinates.
The application camera, inference and solver implementations are unchanged.
With that wait, three consecutive diagnostic runs linked to the unchanged
candidate's product libraries passed all 12 cases each (36 total). The final
portable build reruns the corrected fixture as part of its recorded acceptance.
This follow-up adds no user-visible application text; localization is unchanged.

## Limits

Linux was not built or run in this Windows session. GUI Angle coverage uses a
cylinder, while the native matrix also covers conical and explicit axis sources.
The new inference GUI matrix uses native axes; externally supported geometry is
covered by the existing native Sketcher regression suite, not by every new GUI
combination. The dedicated symmetric-prefix matrix is native; it does not claim
mouse coverage of every prefix editor, driving/reference and locking combination.
No performance improvement is claimed from these checks.

General Fillet and straight-sided splines have separate verification records:
[conical runout Fillet](20261129-conical-runout-fillet.md) and
[straight-sided spline](20261129-straight-sided-spline.md).
