# Bending tools and periodic Groove persistence

## Scope and platform

Windows Release, MSVC, Qt 6.11, OCCT 8.0.1. The native implementation is shared
with Linux; native Linux execution was not performed. The user approved the
embedded Part tooling contract, template/factory checks and read-only checks on
verified copies of the protected Toyota project before implementation.

The optional catalogue and ownership model are documented in
[Optional bending tables](../SHEET_BENDING_TABLES.md). This change does not alter
the protected shared placement solver or native document extensions. Bend and
Line Bend records, and the Part default, embed their assigned tooling snapshot.
Manual definitions do not acquire a required catalogue dependency.

## SHAFT investigation

The reported saved SHAFT was copied and its original SHA-256 preserved:
`514ece8d1271623f020417bd54f9a03d7f7b9f36455429e21603ebc3d83405eb`.
The original was not overwritten. The invalid cached result was BRepCheck-valid:
that check alone did not detect the missing material.

The topology serializer previously deep-copied the shape with
`BRepBuilderAPI_Copy` before removing unused p-curves. The copy loses a second
periodic p-curve on an edge shared by opposite cylinder parameterizations after
a keyway. Copying initially preserves volume, but the next Boolean cut can then
remove distant shaft material. Removing unused p-curves alone, fuzzy-tolerance
changes and Boolean non-destructive mode were not the cause or a correction.

Persistence now archives the exact source topology and all its p-curves without
rebuilding edge representations or mutating shared input. The native shape-set
format remains unchanged. Existing corrupt cached geometry requires explicit
regeneration from authored history; merely reopening a file does not repair it.

The user-copy input volume was 339650.5142497489 mm3. A 2 mm wide, 1 mm deep
groove must remove 245.04422698 mm3. The previous cached result had volume
191267.74087777644 mm3 and lost the negative axial end. Correct cold and warm
results have volume 339405.47002279438 mm3 and retain axial bounds -100..180 mm.
Successive depths 0.8, 1.2 and 1 mm produced 339453.47355854168,
339357.96914187161 and 339405.47002279438 mm3 with the same axial bounds.

The committed regression uses an independently authored synthetic shaft, not
the user's file. The prior serializer route gave 192580.41606329335 mm3;
the correct result is 339883.41240471601 mm3. It checks independently expected
annular subtraction, material point classification, axial bounds, cold/warm
replay, native save/reopen, successive edits, reference identity and Undo/Redo.
Volume integration uses relative tolerance 1e-12. No speedup is claimed.

## Factory and protected documents

Current native code refreshed the Part, Skeleton and Assembly start templates
and rewrote/reopened both TOOL templates. New Document GUI tests cover mm and
inch templates, first editable context, ordinary commands and all five languages.
The global tooling preference is exercised through actual new Part creation,
native Save, and disabling the preference for the next new Part.

All four repository FORM definitions were recalculated and reopened. Bridge
Lance, Corner Gusset and Dimpled Hole passed the exact-surface asset verifier.
Ventilation Window's strict exact-surface route reported extra retained reference
ancestry, so that result was not accepted as an exact-reference pass. Ordinary
authored-history regeneration was performed twice independently instead. Full
authored-history, Body ownership and reference-contract comparisons passed for
original-to-candidate and candidate-to-repeat. Both shapes were valid and their
bidirectional Boolean difference was zero; volume was 5266.606681784309 mm3 and
area 2242.6602041487336 mm2. The verified repeated result was installed. No
verification gate or geometry tolerance was weakened.

All ten protected-project documents have a recoverable, SHA-256-verified backup
(1,466,074,680 bytes). Read-only reopening of those copies reports unsupported
older Part, Assembly or Drawing formats for all ten. Their bytes remain unchanged.
Modeling/reference operations on these legacy documents therefore remain
unverified; no compatibility adapter or conversion of the originals was added.

## Verification evidence

Local logs and receipts are under `build/bending-tools-20261130/`. The catalogue
editor passed draft editing, duplication/removal, atomic save, Cancel, fixed row
heights, resizing, all five languages and both themes. Native tests cover Bend,
Line Bend and Sheet from Body, compatible/incompatible Ri, K and thickness,
per-bend overrides, source edits, native persistence, Unbend/Bend Back and
metadata-only/no-op calculation counts. Drawing tests include Show/Erase,
native text contours, independent paper placement and native reopening.

The Drawing operation test exposed an existing category validation range that
ended at Construction and rejected Symbol. The range now includes Symbol;
ordinary symbol and annotation tests are included in verification.

Numeric tool selection respects locked radius/K inputs. New UI labels and
errors are translated into cs/en/de/fr/ru. The five end-user guides include
unaltered native editor captures with illustrative, explicitly non-factory data.
The current picker applies to independent Bend, Line Bend and bound Sheet from
Body bends. Sheet Profile children retain their parent-owned editing contract.

Final gate timings and signed/public package acceptance are recorded in the
release record; this document does not substitute for those release gates.

The final local checks passed:

- All 15 mandatory sheet-branch gates: 1544.34 s elapsed, including the boundary
  skeleton/source-edit matrix (1476.25 s) and both GUI gates.
- Bending catalogue, Bend/Line Bend, native/Drawing persistence, Show/Erase,
  Unbend/Bend Back and Sheet from Body tests: 1.26 s.
- Tool editor/picker GUI, including radius/K locks: 2.61 s. Five-language
  translation/catalog validation: 27.20 s.
- Ordinary Drawing annotation commands: 1.50 s; Show/Erase GUI: 7.72 s;
  native symbol Drawing regression: 0.17 s.
- New-document/template GUI matrices: mm 61.38 s and inch 60.10 s. Portable
  settings: 0.61 s. Keyway, spline and native-document regressions also pass;
  the full Groove matrix includes the periodic-input regression.
- Distribution unit suite: 32 tests, 30 passed and two platform-specific skips.
  Website generation/check: 1980 files, no stale output.

The initial distribution unit invocation inherited an incomplete Git configuration
environment through Python on Windows. Repeating it with Git's injected config
count cleared for the disposable test repositories passed. No product behavior,
release gate or test assertion was removed to address that environment issue.
