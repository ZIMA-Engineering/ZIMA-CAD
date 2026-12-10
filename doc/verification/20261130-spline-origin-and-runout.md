# Spline Origin diagnostics, rotary defaults and editing cues

## Defect and correction

The received `SHAFT.prtz` calculated successfully but its straight-sided spline
was red in the Tree. Its placement referenced the cylindrical material and two
datums belonging to the preceding Extrusion's internal Origin. The boundary
diagnostic requested all three identities from calculated material. The cylinder
existed there; the authored Origin planes correctly existed only in the native
datum index. The overly broad boundary request masked that valid lookup.

`cached_history_placement_reference_status` now reserves the strict material
boundary lookup for non-Origin identities. Origin identities use the existing
native reference index. This changes diagnostic ownership only, not the shared
placement solver, reference geometry, document format or model calculation.
Missing/suppressed Origins and absent boundary faces still report errors.

New spline definitions initialize both latent rotary runout angles to 45 degrees.
Opening an existing definition preserves its authored values (35 degrees in the
received model). A dedicated palette-aware SVG distinguishes splines from
Keyways; its right-hand outline ends in an arc as requested.

The existing live-dimension implementation already supplies the requested
creation/Properties dimensions. It was retained and explicitly tested rather
than replaced. Ordinary single-click selection still omits dimensions and
double-click still shows them.

## Finite Windows verification

- Received fixture copied read-only to
  `build/bending-tools-20261130/SHAFT-SPLINE-RED.prtz` (exact SHA-256 below).
- Native fixture check verifies valid Origin and cylinder references, deleted
  index entries, suppressed Origin owners, strict missing-boundary rejection,
  unchanged serialized document and zero geometry calculations.
- Normal spline regression cases also exercise a preceding material feature's
  Origin in diagnostics and both new 45-degree defaults. Existing shaft/hub,
  straight/rotary, trimmed/untrimmed, geometry equations, native round trips,
  history, no-op and Undo/Redo cases remain enabled.
- CTest: spline native tests, construction-reference Tree tests and five-language
  localization coverage all passed (3/3; 81.14 seconds total on this host).
- Actual GUI creation/editing passed in 25.083 seconds. It checks the 45-degree
  mode-switch default, live length/angle/diameter dimensions, authored previews,
  confirmation, Cancel, no-op geometry counts and ordinary selection/inspection.
- Actual received-SHAFT GUI passed in 8.086 seconds. The valid Tree row is checked
  before and after explicit Regenerate, with actual history-marker mouse drags,
  Undo/Redo and native Save. Properties preserve the original angle and expose
  dimensions; Cancel and ordinary double-click retain their established behavior.
- One persistent icon object follows Light -> Dark -> Light, with different
  foreground pixels and exact restoration; theme changes do not calculate
  geometry. The screenshots were inspected. The final curved outline is checked
  again by the packaged GUI gate.

Full received-fixture SHA-256:
`c410a1941a9281da7e2956221e18fda9d83fc777be081e138d43aea7bdee4221`.
The user's original was not overwritten. Tests use isolated native copies.

Logs/screenshots are under `build/bending-tools-20261130/spline-*`.
The first local build retry was required because an overlapping native test held
Qt DLLs while the post-build deployer tried to replace them; sequencing the test
after deployment resolved it. No product fallback or validation bypass was added.

No user-visible text changed. The existing shared translation keys cover all
five languages. The shared C++ change is used on Windows and Linux; native Linux
execution was not performed. Release-wide signed-package acceptance is recorded
separately after completion.
