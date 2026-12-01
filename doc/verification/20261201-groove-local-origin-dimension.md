# Groove placement dimension after closing Properties

Date: 2026-12-01. Baseline: `4a1f41e6d`, Windows Release / OCCT 8.0.1.

## Reproduction and cause

A circular Groove was attached to its shaft feature's whole local Origin.
The shaft Origin was at Body-local Z = 7 mm and the authored axial offset was
20 mm. Properties correctly showed 20 mm. After OK and ordinary double-click
inspection, the View showed 27 mm from the Body Origin instead.

The saved placement and material were correct. Properties supplied preceding
history Origins to annotation generation; closed-Properties inspection omitted
them. The dimension generator therefore treated the placement as unconstrained
and displayed its Body coordinates. The failure was reproduced in the actual
GUI, with exact dimension identity and witness checks, before changing product
code. See `build/gear-view-20261201/groove-origin-before-final.log` and
`groove-local-origin-before.png`.

## Change

The history-feature inspection branch in `cpp/app/workspace/scene.cpp` now
supplements its annotation-only input with the referenced native history
Origins before converting to the owning Body frame. It reuses the established
Origin generator and reference selector. It does not resolve or modify model
placement, calculate material, publish extra picking geometry or change the
shared placement solver/control. The change applies to this shared feature
annotation consumer, rather than giving Groove a separate dimension definition.

There are no new user-visible strings or native format changes. Localization
review found no catalogue changes required for this fix.

## Verification

The initial four-fixture Groove GUI gate passed in 54.12 s after the fix:
external/internal, rectangular/circular, both plane/cylinder input orders,
Body-Origin and translated feature-Origin placement. Tests inspect the actual
dimension source, including transient preview dimensions. They assert the
20 mm value, correct witness points, preserved placement on save and unchanged
model/calculation counters during ordinary selection and inspection. The
post-OK screenshot shows 20 mm from the local Origin.

The extended matrix passed in 57.06 s (`groove-origin-matrix-final.log`): a Body
translated by `(31,-17,53)` mm and rotated by `(30,20,10)` degrees, local-Origin
offset changes `20 -> 18 -> 20` through the actual double-click value editor,
Undo/Redo, explicit regeneration and native save/load. Both witnesses are
checked in world coordinates after applying the Body frame. Reopening Properties
retains the same reference. Inspection remains free of material calculations
and document transactions.

Derived frame roundtrip comparison uses an explicit 1e-8 tolerance while
authored references, corrections and locks remain exactly equal. The largest
observed component difference was 3.56222e-14; a previous bitwise frame check
incorrectly rejected this ordinary rigid-transform roundoff.

The user's SHAFT file was copied for read-only inspection; its saved state
contained cylinder/end-face placement, not the reported whole-Origin variant.
The exact reported behavior was reproduced with an isolated native fixture.
The original was not converted or overwritten. Its initial SHA-256 is
`9dc03b979326fd2afa347f4de0cdf57b36a0c21b18695cebac68143f88e822c3`.
The hash was verified unchanged after the final GUI run. Personal configuration,
bending catalogue and engineering-table index hashes were also preserved.

Linux and nested Assembly inspection were not exercised in this session.
No broad change to construction-object or Assembly placement behavior is claimed.
