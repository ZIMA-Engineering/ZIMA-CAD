# Sketch check exit and the equation directory

## Manual inspection

Opening Sketch check ended the active tool and gave the inspector a temporary selection contract for dimensions and constraints. The dialog had saved an empty contract and restored it on exit. Even an unchanged OK could therefore leave the next point drag without a selectable point.

The dialog removes its event filter and temporary highlighting first. The owning workspace restores the active sketch scene once on exit, preserving the view. The document and sketch identities must still match. Unchanged OK and Cancel leave the sketch and history intact. A repaired sketch goes through the existing mutation path. The constraint solver, geometric references and document format are unchanged.

### Windows verification

| Path | Matrix and checks |
|---|---|
| Manual GUI inspection | Inspect a driving Y dimension. Confirm unchanged OK, then drag each endpoint immediately with mouse events. Repeat with Cancel in reverse endpoint order. Check actual point motion, point identity, driving dimension identity, the 8 mm target and agreement of the measured separation with the unlocked dimension. Undo and redo the drag, then undo both moves and compare serialized input. |
| Native check | 16 cases covering both point orders, both signs, X and Y distances, locked and unlocked drivers. Convert to reference or remove the conflict, round-trip the repaired definition, perform three successive point moves and length edits and verify horizontal or vertical alignment and length within 1e-6 mm. Reject the conflicting driver and preserve the original sketch. |
| Conflict GUI | Duplicate dimension through the ordinary dimension tool, inspect and cancel, repair by conversion or removal, Undo/Redo and reopen. |
| Other coverage | The sketch check, dimension command, contour drag, dimension entry, exact spline and equation dialog checks passed. |

The manual first-drag regression uses a movable segment. It does not claim a complete cross-product of locked sketches, supports, trimming or curve families. The change concerns the return to picking and does not change drag equations. Linux and macOS execution remain unverified.

## Shared directory

Global settings expose **Sketch equations** next to drawing formats and symbols. The setting is `Paths/SketchEquations` with default `sketch-equations` relative to the configuration directory. Both Sketch and DXF use the resolved directory for **Load equation** and **Save equation**. File Manager exposes the same editable source. The built-in library remains available independently of the files.

The [starter directory](../../config/sketch-equations) contains 13 text files that round-trip through the existing parser. The installed default is seeded only if the writable directory does not exist. An upgrade leaves existing user files alone. Portable factory-source tests covered the first copy, edits, version switching, a custom directory and settings reload. Both file pickers opened the specified temporary directory and cancellation left the sketch untouched. The dialog test compared each supplied example with its built-in formula. The source name and the associated dialogs were reviewed across all seven catalogs.
