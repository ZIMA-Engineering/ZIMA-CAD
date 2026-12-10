# Component source replacement and modern leaf-spring example

Date: 2026-12-10

## Source selection and repair ownership

The component context action **Source file** now opens the existing Component
Properties source chooser. For an available source, another native document can
replace the selected occurrence. The chooser edits a private draft; Cancel
discards it, and OK publishes source and placement in one ordinary Undo step.
The existing replacement operation retains occurrence identity, placement and
authored mates. References that no longer resolve remain marked for repair.

After the replacement dialog closes, the existing reference-repair guide opens
when the active owning Assembly has unresolved references. It identifies the
affected immediate component and opens its existing Properties editor. An
activated subassembly remains the writable owner, with the displayed top-level
Assembly retained as context. The deferred callback checks the displayed document,
active document and occurrence path before opening the guide.

A same-identity file at another location uses the existing relink operation.
Private source inspection reuses an already-open document with that identity,
preserving the authoritative live source and the selected Family variant. A
missing-source recovery still requires the original document identity; its error
now describes location repair instead of referring to the removed Replace menu.
That error is translated in cs, en, de, fr and ru.

There is no native-format or protected placement-solver change. The change does
not implement automatic navigation to arbitrary errors across unrelated open
documents; it handles errors after replacement in the current owning Assembly.

## Modern leaf teaching model

The three blocks in `SPRING-LEAF-RIGID-ENDS.prtz` now use the current Feature
definition instead of legacy Extrusion. Both generation and the explicit native
maintenance mode use that definition. Existing feature IDs, Sketches, placement,
attachment references, region roles and the XZ bending plane are retained.
Other authored serialized data is compared before regeneration.

Native checks cover exact regenerated material, valid BRep, mass, persisted
reopening, cold regeneration and the existing signed deformation oracle over
6,480 vertices. Volume remains `7840 mm^3`, density `0.00000785 kg/mm^3` and mass
`0.061544 kg`. The updated asset SHA-256 is
`d0254da54d1511844a993ad1ad1cae62b54410ff1443ff34d6f2342f90abff06`.
The public/runtime inventory contains that exact asset.

## Development evidence

- `component-source-family-owner-final-1210/results.json`: actual Windows Qt
  context menu and file chooser, picker Cancel, draft Cancel, unchanged live
  documents before OK, unrelated replacement, preserved missing mates, automatic
  repair guide, one-step Undo/Redo, same-ID relocation and its Cancel/Undo/Redo.
  The nested fixture checks two occurrences, the exact owning subassembly,
  repair-editor selection, Cancel returning to the guide, native save/reopen and
  Undo/Redo. The rest of the existing Family/Table/Assembly/Drawing suite also
  passes. Total `12.208 s`, executable SHA-256
  `190942e7139f1db79b8280c7ffc3936e6d049ebf2722c6359a0fd809ce40496a`.
- `leaf-modernization-1210.log`: native maintenance, reopening and cold
  regeneration passed. Original asset preserved in the local probe directory.
- `modern-leaf-properties-verified-1210/results.json`: passed in `7.295 s`.
  Tests the real saved model's preview, mouse-driven deformation, native oracle,
  Sketch Cancel and current Properties for all three Features. Unchanged OK
  creates neither a revision nor an extra body calculation. Opening an earlier
  history Feature may calculate its required rollback input; that is measured
  before the unchanged-OK counter baseline. The Properties capture was inspected.
- Localization catalog coverage passed for all five languages: 6,047 merged
  keys and 5,581 source calls. The GUI suite also checks the changed error through
  the application translator for each language. The complete repeated suite
  passed in `12.214 s` (`component-source-family-five-languages-1210/results.json`,
  executable SHA-256
  `c881a42e25e4734f0c2ad3d241219847a6f8598f7e0bdb9558a1fa5e8e97326e`).
- `www/build.py` and `www/check.py` passed: 952 HTML pages, 27,452 local
  references and 2,279 public/runtime files.

Evidence is under `build/verification/`. Earlier development runs exposed and
fixed duplicate-ID relocation, a nested-fixture relative-path mistake and a
fixture-name collision. The unchanged-OK assertion was corrected to distinguish
the required rollback calculation from confirmation. Those failed runs are
retained and are not acceptance evidence.

These are focused development checks. Immutable Windows package acceptance,
including the updated GUI suites and native replacement contracts, is recorded
separately. Linux execution and a large production-Assembly timing measurement
were not performed for this change; no performance improvement is claimed.

## Release-test correction

The first additional native run passed 14 of 15 contracts and exposed an outdated
Flexibility fingerprint assertion. A JSON difference established that adding a
definition adds its two persistent Family dimension numbers and advances the
identifier registry. The exact document fingerprint intentionally includes that
registry; comparing against the earlier registry is not a material-recalculation
test. The production fingerprint already excludes transient Flexibility values.

The corrected test checks the two exact parameter identities, rejects unrelated
authored changes, compares fingerprints with the same reserved identities, and
verifies that changed bounds retain the fingerprint and IDs. A metadata commit
must retain the calculated-boundary allocation and make zero body calculations.
The existing mm/in roundtrip, Undo/Redo, invalid-data and atomic-commit checks
remain. The isolated test passed against the unchanged release libraries
(`flexibility-fingerprint-verified-1210.log`). Existing body/command Flexibility
tests also passed and include real calculated material. No production code,
fingerprint algorithm, persisted contract or UI text changed for this correction.
The failed receipt is retained; final acceptance must use the corrected committed
test and rerun the complete required gates.
