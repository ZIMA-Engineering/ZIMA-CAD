# Assembly, flexibility and appearance verification

Status: development candidate; release acceptance is not yet complete.
Windows testing uses the shared C++ implementation, Qt 6.11.0 and OCCT 8.0.1.
Linux execution has not been verified in this change. The user will build Linux
after the Windows candidate is accepted.

## Scope and ownership

The requested scope includes changed-Part Assembly display performance,
interactive component placement, single Body flexibility with Family Table
limits, stable spring-end Sketch references, three teaching examples, and
Part-owned appearance editing from Assemblies. Assembly Direction reuses the
existing locked zero plane-angle definition; Distance is the presentation name
of the existing plane distance constraint. No new native format is required.

User settings and the custom palette (`config/config.ini` and
`config/appearances.json`) are excluded from this change. Unfinished local
Yaskawa GP10/GP4/GP7/GP8/GP8L library directories are excluded from Git and
distribution. Robot fixtures are verification inputs, not release assets.

## Operation and persistence checks

Evidence directories below are under local `build/verification/`. These are
development results, not substitutes for checks of the signed final package.

| Area | Verification and observed result |
| --- | --- |
| Nested Sketch Properties | Candidate input scene ready in 303.252 ms; no material calculation, full geometry upload or exact-reference rebuild. Earlier nested path took approximately 4–5 s. |
| Sketch dimension editing | Actual View double-click edits at root and nested Assembly contexts, repeated changes, Undo/Redo and deletion passed; original vertex/reference meaning retained. |
| Sketch endpoint references | Native solid/curve cases, two orientations and repeated height changes (14, 7, 12), equations, Undo/Redo and save/reopen passed. Actual spring axis/wire endpoint reference clicks passed in the compression and extension example GUI checks. |
| Flexibility numeric fields | Three global precision settings, both flexibility kinds and all five languages passed; display formatting did not change stored values. |
| Flexibility Tree and Family Table | One definition per Body, no duplicate Tree child; selecting Flexibility in Family Table input displays both selectable limits. Native persistence, actual GUI insertion, Cancel and five languages passed. |
| Flexibility region entry | Actual View face entry and Tree replacement passed in five languages. Region inspection, role text and Cancel passed. `flat-gui53-1209` additionally selected the coil and both real seating faces in the View, retained their roles and verified Cancel. |
| Component placement | `component-controls58-1209`: 8.668 s (concurrent verification load; not a performance comparison). Direction/Distance, opposed/parallel normals, free translation, repeated inline Z/RZ edits during reference entry, purple grip with hidden datums, coaxial drag, Cancel, save/reopen and Undo/Redo passed. Direction/Distance labels checked in all five languages. |
| Source-Part colors | `appearance-native57-1209`: regular and Family source metadata, repeated occurrences, atomic batch validation, retained calculated packets, Undo/Redo and native save/reopen passed. `source-appearance51c-1209`: 9.688 s, actual Ctrl selection in both Tree and View, whole-Part colors, source ownership, repeated occurrences, Cancel/no-op and Undo/Redo passed in all five languages. |
| Palette and face groups | `palette-gui7-1209`: 15.351 s. Protected presets, custom add/edit/context delete, independent assigned colors, picker Cancel/OK, theme changes, automatic trailing group entry, actual View face selection and leading row deletion passed in all five languages. Separate RGB/alpha blending preserves opaque composited framebuffer alpha and the transparent green preview's hue; image and pixel checks passed in both themes. |
| Palette material contracts | `palette-contract2-1209`: 40.540 s. Textures, transparency, selection and independent appearance transactions passed. This did not independently verify the hue of transparent colors over the light background. |
| Immediate Save feedback | `save-drawing-gui-1209`: 4.680 s. Actual Save action, registered Ctrl+S and unchanged Save covered Part, Assembly and Drawing. Feedback painted immediately; no unintended geometry calculation or document revision. |
| Render controls | `render-markers-final-1209`: 40.425 s. Screen-constant controls checked in Part/Assembly, orthographic/perspective views, four zoom levels spanning 100x and ordinary/render preview states, including picking. Size varied by at most two pixels. |
| Insert component picker | `picker60-1209`: 6.140 s. Part, Assembly and Skeleton file double-click accepts exactly once; single selection plus OK remains available; folder double-click only navigates. Five languages, existing HTML entry, Cancel, filters and resizing passed. |
| Mechanisms and construction-position reset | `modes60-1209` passed all five languages and Light/Dark/Light, root and nested activation, progressive definition creation, stable Tree interaction and 15 four-bar/nested/slider cases. The actual Construction position action preserves orthographic/perspective camera, viewport anchor and fixed-world witnesses within 0.002 pixels after navigation; no unintended OCCT or native changes. |
| Component camera after drag | `camera53-return-1209`, `camera53-cancel-1209`, `camera53-no-motion-1209`: actual drag/release, return to initial pose, Escape and Undo/Redo preserve camera slots, viewport anchor and fixed-world ray intersections to 0.002 screen pixels. Returning to the initial pose creates no history entry. Retained-scene parking now preserves its navigation center/radius. |

## Spring examples

The examples are under `www/0300-documentation/work-examples/03-SPRING/`.
Each has authored native geometry, density, explicitly regenerated mass and a
saved flexibility definition. The five localized index pages explain the
working position, signed limits, fixed/moving rigid regions and Family Table.

* `SPRING-COMPRESSION-FLAT.prtz`: both ends cut perpendicular to the coil axis;
  fixed and moving seating faces, displacement interval -15 to 0 mm.
* `SPRING-EXTENSION-EYES.prtz`: native 3D transition curves and circular end
  eyes centered on the spring axis; rigid eyes, displacement 0 to 15 mm.
  Native volume 624.54629762160835 mm³ and mass 0.004902688436329625 kg.
* `SPRING-LEAF-RIGID-ENDS.prtz`: 100 × 20 × 2 mm leaf with rigid end blocks,
  bend interval -30 to 30 degrees. Native volume 7840 mm³ and mass 0.061544 kg.

`native-spring58-1209` passed all three generated native examples.
Native checks validate one closed solid, positive volume, density and mass,
cached reopening, cold regeneration and unchanged volume. Motion checks cover
both limits, the midpoint and zero, exact rigid regions and common interfaces.
`flat-gui60-1209` reconfirmed actual View entry for the coil and both seating
faces after the final changes. The native fallback matrix
`body-flexibility-native57-1209` passed both spring kinds, trimmed regions,
rigid ends, independent occurrences, source changes, Undo and saved reopening;
its explicitly affine cases disable section preservation and are not an oracle
for the enhanced mapping. `flexibility-native56-1209` passed the independent
core equations and allocation checks.
Consumed internal caps retain their authored region through native ancestry.
The leaf is checked against an independent circular-bend equation.

GUI checks `eyes-gui53-1209`, `flat-gui53-1209` and
`leaf-gui53-1209` passed actual dragging, authored limits, native
motion comparison and exact Escape restoration, with no full material upload
or solid recalculation during the gesture. These models demonstrate visual
kinematics; they are not a stress or spring-rate calculation.

## Performance evidence and outstanding acceptance

The final quiet paired large-Assembly run used the same hash-verified 271-file
fixture and viewport. `assembly-final-baseline54-1209` measured 11.0999 s for
changed-Part refresh and 11.7169 s for Undo. The candidate measured 10.7192 s
and 10.2654 s (3.4% and 12.4% reductions); Redo was 11.5587 s. Root and nested
exact references, supports, selected sides and geometry identity passed. The
candidate includes an additional Redo and reference oracle; its whole-process
peak working set (13,164,953,600 bytes versus 11,222,478,848 bytes) must not be
compared as identical workloads. Earlier 14.12/9.38 s runs were under different
load and are not the final performance claim.

The leaf GUI initially measured 213.982 ms median and 239.192 ms maximum per
drag/readback sample. Profiling isolated 166–205 ms in dynamic mesh shading;
validation was 5–8 ms and the GPU range update about 1 ms. This bottleneck is
reduced by compacting immutable face metadata and reusing only normals with
a shared orientation. `leaf-shading-native51-1209` compares six actual leaf
poses against the frozen shading implementation byte for byte: reference
299.527–320.538 ms, candidate 52.609–60.074 ms. All 153 fan matrix cases and
60 prefix/curved cases passed, including tiny triangles whose fallback
hemispheres must not share a normal. `leaf-gui53-1209` measured 87.6791 ms median and 101.335 ms maximum for
36 actually changing drag samples with framebuffer readback. The earlier GUI
run included clamped samples, so it is not a controlled end-to-end speed ratio.
The coil example measured 33.4911 ms median / 54.4099 ms maximum; disabling
section preservation measured 33.5864 / 53.8059 ms for the same motion segment.
That disabled-mode run subsequently failed a trimmed-face selection fixture;
it is performance evidence only, not a passed full GUI contract.

The shared website generator now owns the five spring pages and explicitly
includes all three native models in the public/runtime manifest. `www/check.py`
passed 952 pages, 27,452 local references and the exact 2,279-file inventory.
`translations53-1209` passed the production catalog/source coverage and actual
translated dialogs in all five languages (24.117 s).

Completed: committed-source Windows 2026120902 package acceptance, signed publication,
anonymous download verification and local delivery. See the
[public acceptance record](20261209-windows-0902-public.md) for evidence and coverage limits.
