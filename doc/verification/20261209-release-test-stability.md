# Release GUI test corrections

Two candidate attempts stopped at existing GUI assertions before creating or
publishing a release archive. The corrections below change verification code
only. They do not change product geometry, interaction, persistence, placement
or user-visible text. This record describes the focused checks; full package
acceptance is recorded separately after completion.

## Gear numeric stepping

The first candidate expected an ordinary unit-step field to return from `0` to
`0` after Up then Down. The established shared decimal-step contract instead
refines the step at one: `0 -> 1 -> 0.9 -> 0.8`. The existing
[input consistency record](20261207-input-consistency.md) documents this behavior.
Explicit non-unit steps, including the Gear module increment, remain fixed.

Commit `f8a2a90656da0a629dd7d366368aea09646fd35b` verifies the ordinary and fixed
step paths separately, sends complete key press/release events, restores the
original fields and checks that draft input has not calculated material or
modified the document. The shared unit-input test passed in 0.95 s and the
complete Gear GUI contract in 50.94 s. The failed expectation was not retained
as a product requirement and no numerical-control behavior was changed.

## Sheet midpoint dimension interaction

The next complete candidate passed the native Sheet geometry tests but failed
the Sheet GUI test at the midpoint dimension double-click in fragment 1,
Flat creation. The unchanged isolated GUI test then passed in 52.64 s. The
test calculated its click position immediately after opening Sketcher, while
the camera orientation animation could still be running. Processing events
between press and double-click could therefore move the label away from the
recorded position.

Commit `0a65c62d85a78bd437adfec2126f9d5427b8ac50` waits for the actual View
animations to stop, with a five-second failure bound, before resolving the
dimension label. It also completes the second mouse release. It does not
disable animation, skip the click, call the editor directly or weaken the
dimension, persistence and Undo/Redo assertions.

The full Sheet branch GUI case passed three consecutive runs: 66.09, 64.73
and 64.47 s. Each run covers four material-side boundary fragments, Flat,
Bend and Sheet Profile creation, and endpoint/midpoint attachment. Flat and
Bend midpoint cases change the displayed dimension successively to 6, 8 and
10, check the resulting value and Undo/Redo, then confirm native geometry,
reference validity, reopening and Cancel. Across the three runs, 72 dimension
edits reached the animation guard. Waits ranged from 0 to 879 ms, confirming
that the previously unguarded camera transition was present. The complete
repeated CTest invocation, including the common-parent fixture, took 281.99 s.

These are finite attachment/value-edit checks, not exhaustive Sketcher coverage
or a measurement of user interaction latency. This correction adds no new
dimension kinds, constraint states or dragging behavior. Native Linux GUI
execution was not performed on this Windows host.

## Retained evidence

- `build/verification/gear-decimal-stale-expectation-1209.log`
- `build/verification/gear-decimal-accepted-1209.log`
- `build/verification/sheet-gui-midpoint-failure-1209.log`
- `build/verification/sheet-gui-midpoint-isolated-1209.log`
- `build/verification/midpoint-camera-build-check-1209.log`
- `build/verification/midpoint-camera-accepted-1209.log`

Localization review: only test diagnostics and this English development record
changed; no application translation keys or displayed product strings changed.
