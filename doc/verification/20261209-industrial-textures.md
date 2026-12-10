# Carbon and teardrop factory surfaces

## Result

The development Appearance palette adds Carbon weave and Teardrop tread beside
the four existing wood textures. The two original 1254 × 1254 PNG images were
generated with the built-in imagegen tool, copied unchanged and inspected in
the actual tiled View. Assets and exact prompts are under `config/textures`.
No native file version or geometry algorithm changed.

Carbon defaults to a 40 × 40 mm repeat, white base tint and satin roughness 0.35.
Teardrop defaults to 60 × 60 mm. Selecting its factory swatch changes the target's
texture only, retaining the current color, roughness, metallic setting and body
transparency. Saved custom swatches continue to assign their complete stored
appearance. Removing the texture retains the base finish.

The PNG overlay has real alpha in the factory library. During palette loading,
QPainter composites it over white, the neutral multiplier for the existing
RGB color-map contract. The native document embeds that ordinary RGB map and
the existing physical projection, so reopening does not need the factory PNG.
View and CPU rendering continue to consume the same mapping and RGB multiplier.
The pattern is illustrative static shading, not lighting-dependent relief.
Near-black base colors give little contrast. The existing explicit planar
projection remains; this change adds no cylindrical unwrapping.

## Windows verification

The private native GUI runner used an isolated Windows desktop and did not
send input to the user's application. Both relevant targets compiled. Existing
unrelated `nodiscard` warnings remain in `main_workspace.cpp`.

- `industrial-textures-contract-1209-final`: PASS, 22.745 s. Six factory images,
  cached immutable-image reuse, per-pixel independent alpha-composition check,
  transparent background and visible detail, physical repeat defaults, tiled
  screenshots, gray/red/blue native save/reopen, selected color/finish retention,
  texture removal, custom palette roundtrip and Cancel. Actual swatch clicks and
  labels passed in Czech, English, German, French and Russian. Existing mapping,
  repeat, plane, frame, embedded-image corruption checks, Undo/Redo and stable
  GPU upload assertions also passed.
- `industrial-textures-existing-appearance-1209`: PASS, 49.105 s. Existing
  mirror/copy appearance and axis presentation, coincident transparency, retained
  scene exchanges, native Part/Assembly persistence, face groups, palette
  transactions, middle-button confirmation and material rendering passed.
- `industrial-textures-scene-1209`: PASS, 7.769 s. Actual application, repeated
  and nested Part occurrences, active-Part appearance editing, changed/unchanged
  OK, Cancel and three Undo/Redo cycles. New swatches were clicked during live
  Light → Dark → Light transitions; target finish, physical repeat and Cancel
  restoration passed. This theme sequence used the Russian application UI;
  the separate dialog matrix above covered all five languages.
- Localization review: all three new keys present in cs/en/de/fr/ru, placeholders
  valid; 6,016 catalogue keys and 5,559 source calls checked.

Cold preparation of all six textures measured 959 ms in the focused contract,
with unchanged-image reuse at 138 ms (742/119 ms in the full appearance run).
Actual Appearance opening measured 809 ms cold and 192–213 ms warm. These are
finite observed timings, not a universal performance promise or a speedup claim.
The scene test observed zero body calculations, zero material-mesh publications
and zero material-mesh GPU uploads during the checked appearance interactions.

Private evidence: `build/verification/industrial-textures-*-1209*/results.json`,
their `workspace.log` files, `industrial-textures-localization.json`,
`industrial-textures-assets.json`, and the `industrial-textures-ui` and
`industrial-textures-scene-ui` screenshots. Visual review included tiled carbon,
red tread, the Czech tread dialog and both actual application themes.

## Limits and delivery

Linux execution and a new portable release have not been performed for this
addition. The accepted 2026120904 development launcher was not replaced.
This check does not claim per-source color preservation when batch-assigning one
appearance to differently colored Parts: the existing Assembly batch command
still assigns a common appearance. No user palette, config, model, protected
project or robot-library draft was modified by these changes.
