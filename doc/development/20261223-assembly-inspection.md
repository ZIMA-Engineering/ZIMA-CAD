# Assembly interference and library inspection

Windows x64, MSVC Release, OCCT 8.0.1. Baseline 7b5cb2467. Changes here follow
the 2026122301 package and do not change its signed bytes.

## Collision detection

The Assembly command takes the last calculated results at the active Assembly's
history cursor. It includes hidden components, repeated placements and solid
welds. It skips skeletons and suppressed occurrences. Nested placements compose
from parent to child. A complete calculated occurrence shape takes precedence
over constituent metadata. No navigation, mate solve, body regeneration or
history edit is required. The report is a snapshot, so run it again after updates.

The worker uses native B-Reps, conservative bounds and non-destructive OCCT
intersection. It reports pairs with common volume above 1e-9 mm³. Tangential
contact is excluded. Unavailable geometry and failed pairs produce an incomplete
report. Closing stops the worker between operations. The command does not test
clearances, swept motion or interference inside a single Part.

The native test covered boxes, face contact, cylinders with line contact, a
curved intersection, overlapping bounds without collision, identical parts,
hidden and suppressed copies, a missing source, invalid placement, a rotated
subassembly, history rollback and cancellation. The synthetic 100 separated
boxes required zero Boolean operations and took 77 ms for input capture and
checking in one warm local run. This excludes GUI presentation.

Windows CTest passed assembly_collision_tests, assembly_modes_ui_contract,
assembly_weld_tests, assembly_weld_ui_contract, translations_contract,
component_positions_ui_contract and family_table_tests (zima_cpp_ prefix).
Assembly modes exercised the localized action and result headers in seven
languages, return to command availability, unchanged revision and zero body
calculations. The generic Feature action stays in Insert alongside the direct
reference commands. The independent panel button is removed.

## Library inspection

A Czech viewport pixel test reproduced the indistinct row and column boundaries.
It now passes with a solid grid in both editing and read-only modes. All seven
locales retain variant selection and the read-only edit restrictions. A temporary
49E1 copy retained its Rail identity and 1500 × 125 × 149 mm envelope after a
length edit, regeneration, save and reopen. The factory file hash was unchanged.

Native checks covered color, density-derived mass and dimensions for 42 O-rings,
9 shaft seals, 6 piston seals and 5 rod seals. The four generic Parts retain their
original bodies, histories, identifiers and Family tables. Their thumbnails were
rendered from the saved geometry using the stored body colors in an isolated
authoring renderer. Normal shaded Drawing output is unchanged.

Linux execution remains pending.
