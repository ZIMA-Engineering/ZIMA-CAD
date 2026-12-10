# Gear rotation axis

## Report and repair

The user could see the pitch circle of a bevel gear but no central rotation axis.
The gear datum producer created only the circle. The generated bevel Loft and
tooth Pattern do not provide a parent-owned rotation axis.

The existing gear datum producer now also publishes an analytic `ViewerAxis`
with identity `centerline:from:gear:rotation-axis`, owned by the gear container.
Its support is the placement's local Z through the reference-section centre.
Its finite display extends one millimetre beyond each authored axial end. Width
changes do not change the infinite support or its identity. This applies to
external, internal, bevel, worm and worm-wheel definitions. Suppression removes
both the displayed and original-reference datum.

This consumes existing axis visibility, picking, placement, Body/occurrence
transforms and Drawing annotation paths. It introduces no native field or
sidecar and performs no material calculation. The native gear definition remains
the source of truth. No new UI text is introduced; all five catalogues use the
existing shared axis labels.

## Windows verification

- Passed: 90 combinations of family, helix parameter, translated/rotated
  frame and forward/reverse widths; exact circle/axis equations, downstream
  placement, suppression and zero body-calculation calls.
- Passed: 540 Drawing orientation cases, annotation identity, Show/Erase,
  native annotation serialization and refresh visibility.
- Bevel GUI passed in 31.58 seconds: real axis selection, Point attachment,
  native save, regeneration and Undo/Redo, in addition to the existing bevel
  editing lifecycle. The captured side view shows the central axis extending
  beyond both axial ends.
- Evidence: `build/gear-rotation-axis.log`, `build/bevel-axis-gui.log` and
  `build/cpp-windows-release/bevel-gear-ui-contract/bevel-rotation-axis.png`.
- Linux and the final packaged runtime are not verified. The focused matrix
  does not establish a separate nested-Assembly occurrence-axis check.
