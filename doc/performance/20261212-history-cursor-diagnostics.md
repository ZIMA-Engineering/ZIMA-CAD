# History cursor diagnostics and activity

## Cause and change

The Tree evaluated deferred placement/profile references against the calculated
prefix. References whose source occurred after Insert Here consequently acquired
a missing-reference background even though the feature was intentionally deferred.
That background did not prove that downstream material had been calculated.

A disposable definition view now excludes the deferred suffix from reference
indexing, operation preparation and cached boundary-reference inspection. The
single-Body calculation projection consumes the same authored cursor boundary.
The live document retains complete definitions, references and last valid frames.
The Tree skips reference validation and calculated-error presentation for deferred
features, standalone Sketches and construction objects. Active references still
receive ordinary diagnostics. Deferred rows use the existing gray foreground.

Both Part cursor adapters now own the shared OperationActivity scope through
calculation and scene publication. Its existing calculation runner keeps painting
and elapsed seconds responsive in both directions. The normal 250 ms display
delay avoids flashing the indicator for an immediate cached transition. This
change adds no new UI strings, persistence fields or placement-solver behavior.

Expanded Skeleton roots and component rows now use the existing Tree icon engine.
Expansion no longer requests the dark checked-button image intended for an azure
button surface. Normal outline color follows the application palette.

## Windows verification

- Full `zima_cpp_edited_placement_input_tests` passed, including repeated edits,
  dependency batching, cursor rollback, both ZIMA and OCCT Fillets, exact geometry,
  Undo/Redo and native persistence. A new reference regression verifies that a
  deferred consumer is absent from cached validation, invalid deferred material
  is not compiled, and an active missing reference remains unavailable.
- Private-desktop GUI verification passed with
  `ZIMA_VERIFY_CONSOLE_ONLY=1` and `ZIMA_VERIFY_PART_HISTORY_CURSOR_ONLY=1`.
  Both Body and Part cursor adapters kept the azure overlay visible and its
  seconds advancing while one real calculation worker was held for 1.25 seconds
  by the verifier. Each direction delivered 22 observer ticks. The delay exists
  only in verification and is not a performance measurement. Overlay retirement,
  neutral deferred rows, forward validation, save/reopen and Undo/Redo passed.
- The actual Skeleton root icon was checked with light/dark palettes and both
  collapsed/expanded states: its pixels remained dark/light respectively and
  expansion preserved the same image.
- Five-language catalog/placeholder/source validation passed: 6,136 merged keys,
  5,664 production translation calls, no missing entries. The progress label and
  seconds text reuse existing translations.

The first GUI launch omitted the console-only dispatcher and entered the general
startup matrix. That unrelated matrix failed its Unicode Save Copy fixture at a
Windows path-length limit. The corrected targeted launch completed successfully;
this record does not claim that the full startup matrix passed.

## Original Skeleton, read-only source

The current user-saved original had SHA-256
`f27915dd37567a4169a4899e8b035c1b4510f8e3b2db50f8de4e902985d37c12`.
The probe loaded it without writing it and saved only a separate verification copy.

| Native operation | Seconds | Calculated history operations | Published boundaries |
| --- | ---: | ---: | ---: |
| Move cursor from 34 to 15, after Tažení 006 | 2.0016 | 1 | 15 |
| Restore unchanged cursor from 15 to 34 | 0.3848 | 0 | 34 |

At cursor 15 all 19 deferred features retained their definitions and none appeared
in cached reference validation. Inspection took 0.101 s without any kernel
operation or document mutation. Prefix save/reopen and cursor Undo/Redo passed.
These are native cursor timings, not GUI latency, cold full-regeneration timing or
the 25-to-20 mm dimension-edit result. The latter remains a separate optimization.

Evidence is under `build/verification/history-cursor-format-1212/`:
`cursor-diagnostics-native-full.log`, `cursor-diagnostics-original.log`,
`cursor-original-sha.json`, `cursor-diagnostics-localization.json`; GUI evidence is
under `build/verification/cursor-diagnostics-gui-1212/`.
The verified GUI candidate SHA-256 is
`bcaa79cebcebec0457e1da961a186dc3949a50df2f6ff2e1e0c9227fe8545981`.
Linux execution has not been verified in this Windows session.
