# Independent Bend widths

Status: width implementation verified on Windows; not installed or published.

General-placement Bend Properties exposes signed Side 1 and Side 2 coordinates
from the placement origin. Side 1 follows local +X; Side 2 follows local -X.
Their sum must preserve the existing directed start-profile interval and its
0.001 mm minimum. Sheet-edge attachment continues to own the width and hides
these controls. Sheet Profile correction-only editing cannot change the widths.

The controls edit the existing native DistanceX dimensions. Symmetry retains
Side 1 as the driver, changes Side 2 to a reference dimension and adds an
ordinary native Y-axis symmetry constraint. Disabling symmetry restores the
independent Side 2 driver at its current position. A reference dimension has
no drag lock: while coupled, the surviving driver is locked if either side
was locked. On decoupling both drivers inherit that lock. Undo restores the
complete preceding definition, including the original independent lock states.
User-authored reference-only or unsupported start dimensions are not silently
promoted to driving dimensions.

Changes remain in the existing private dialog draft. Preview and native Sketch
dragging must not calculate material. Changed OK uses the ordinary Bend commit;
unchanged OK and Cancel retain their established no-transaction behavior.
No document format or shared placement-solver change is required. The three
new tooltips/validation strings are translated in all five catalogs.

## Verification matrix

`cpp/tests/bend_width_contract.inc` exercises XY/XZ/YZ planes, normal/reversed
dimension enumeration, all four independent drag-lock combinations, signed
coordinates including both signed zeros, repeated edits, both endpoint drags,
symmetry, reference-only guards and dependent end-profile coordinates. Native
serialization is compared after each successful edit; rejected changes must
leave the complete Sketch unchanged.

Five material cases additionally check exact BRep volume against the independent
annular-sector equation, face ancestry, unchanged confirmation, Undo/Redo,
native save/reopen, cold and warm regeneration, and Unbend/Bend Back. Unbend
volume uses the authored neutral-axis allowance, not the folded volume.

The existing Bend GUI gate includes actual common-picker mouse drags of the
start endpoints with locked/unlocked dimensions, numeric edits, symmetry,
rejection, private preview, committed editing, save/reopen, Undo/Redo and Cancel.
The sheet-attachment GUI gate checks that edge-owned width controls are hidden.
Windows candidate SHA-256:
`c3bc116e9f6eca8e8edc4bddb12c4888f23bb48077ffda0f08c9905dc448e61d`.
The three initial gates pass in 55.01 s:

- `zima_cpp_translations_contract`: 21.67 s.
- `zima_cpp_bend_arc_only_contract`: 14.43 s. This includes 360 numeric edits,
  216 repeated native endpoint drags, five material cases and existing attached
  endpoint, corner, history and reference-loss regressions.
- `zima_cpp_bend_arc_ui_contract`: 18.88 s. Both the new width gestures and
  existing side attachment, first/second failed OK, Cancel and reference repair
  passed. Preview and Sketch dragging made zero Body calculations.

Logs: `build/verification/toyota-step-20261205/build-bend-width-gui-v3.log` and
`bend-width-initial-gates-v3.log`; detailed assertions are in the corresponding
CTest `LastTest.log` (retained as `bend-width-initial-detailed.log`). The affected
Bend-family layout checks pass 120 combinations: four dialogs, five languages,
three available window sizes and both themes. Light/dark runs took 48.51/47.45 s.
Captures are in `bend-width-layout-light/` and `bend-width-layout-dark/`; native
Bend captures in all five languages were visually inspected with no clipping.
Linux execution is not verified by these Windows results.

## Separate downstream-material requirement

The requested tube → Bend → ordinary tube chain is a separate verification
requirement. Standalone width/Unbend checks do not establish that downstream
ordinary authored material follows its attachment. The separate
[downstream-material investigation](20261206-bend-downstream-material.md)
records the reproduced defect, candidate fix and remaining release checks.
