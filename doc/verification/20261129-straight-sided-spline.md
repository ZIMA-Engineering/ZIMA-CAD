# Straight-sided spline verification

## Definition and scope

The Mechanics command owns an ordinary subtractive Feature and its circular
Pattern. Its transverse tool section contains exact native lines and circular
arcs, including the root rounds. The parent retains one stable identity; both
children and their section retain deterministic identities through edits.
Selection uses the authored tool preview and does not calculate a solid.

The container uses shared placement: a cylinder interpreted as an Axis, or a
native Axis, with an axial plane/distance and an optional Angle reference.
Whole-Origin placement uses its existing frame. Cylinder orientation determines
shaft versus hub; an explicit axis retains the authored shaft/hub choice.

The two ordinary Feature sides support straight extrusion and the established
end conditions, with at most one rotary side. The runout axis is perpendicular
to the shaft axis. Its distance from the tool-floor crown equals the cutter
radius. Exchanging the two sides and reversing their common direction retain
the ordinary Feature conventions. There is no separate runout Boolean engine.

The external tool-outline offset measures from the nominal major-circle crown
to the outer closing line of the section. It defaults to **0 mm**. A positive
offset permits cutting across a larger shoulder. The generated parameter
dimension has an explicit measurement direction and a separate label anchor,
so coincident witnesses at zero do not remove its selectable annotation.
The container remains on the shaft axis. This is not a placement offset.

The catalogue contains 53 nominal rows from the curated mechanical tables:
15 light and 20 medium ISO 14 rows, and 18 heavy DIN 5464 rows. Heavy rows are
not relabelled as ISO 14. Nominal geometry does not invent fit allowances or
claim interchangeability of different national standards.

The series naming was checked against the publishers' records for
[ISO 14:1982](https://www.iso.org/standard/3596.html) and
[DIN 5464:2010-03](https://www.dinmedia.de/en/standard/din-5464/112631895).
The local curated table supplies the nominal dimensions. Historical CSN fits
remain separately identified; this change does not assert full equivalence.

## Persistence

The additive `mech_spline` kind stores its version-1 `spline_tool` definition,
ordinary Feature sides, placement and child bindings inside the native Part.
The tool section is an owned native Sketch, not an external asset. There is no
sidecar and no old/new geometry execution path. Existing document extensions
and required fields remain unchanged. No factory native spline definitions
existed before this command. The factory-load and start-template GUI checks
still apply before release.

The user authorized the format scope. The protected Toyota project was backed
up with a verified ZIP and file-hash inventory; no original was changed. Its
older unsupported native versions predate this addition. They are not silently
converted by changing version numbers.

## Verification status

The matrix uses the shared C++ implementation with MSVC 14.51, Qt 6.11 and
OCCT 8.0.1 on Windows. Native tests independently check section equations,
material probes and authored identities, rather than accepting a visible solid
alone. The final complete native suite passed in 49.470 s. Reported durations
describe observed runs, not comparative speedups.

| Check | Current evidence |
| --- | --- |
| Catalogue generation | Passed: all 53 curated rows |
| Mechanical-table tests | Passed: 11 shaft-table tests and 5 library-layout tests |
| Section equations | Passed: 36 shaft/hub, tooth-count and root-radius combinations, plus 106 catalogue sections |
| Ordinary Feature/Pattern material | Passed: eight shaft/hub, straight/rotary and rounded/unrounded cases, valid BRep and independent six-tooth probes |
| Compound editing | Passed: four shaft/hub and straight/rotary cases, repeated widths 5.9/6.1/6 mm, stable child identities, no-op confirmation, Undo/Redo and cold native reopening |
| Side exchange, reversal, face Up To | Passed, including successive -10/-20/0 mm corrections and cold reopening |
| Zero offset and stepped shaft | Passed: exact 0/3/1/0 mm outline checks with native round-trip; independent probes across a radius-18 mm shoulder, 20 mm long at Z60, with a 3 mm tool offset |
| Lost references and failed confirmation | Passed: retained frames after source loss and reference pruning, repair, atomic deletion and first/second failed-OK creation/editing |
| Start templates | Six native regenerated/reopened templates are byte-identical to Git. Actual New Document GUI passed mm and inch, all five languages and ordinary editable contexts (51.949 s and 54.220 s) |
| Related GUI contracts | Relations/template creation, ordered Up To and cylindrical Up To passed (2.756 s, 10.926 s and 6.026 s) |
| Spline GUI | Passed in 18.939 s: actual cylinder/plane/Angle picks, whole Origin, rotary branch, repeated 0/3/1/0 mm mouse dimension edits, analytical and ordered datum Up To, explicit retained sides, stored preview reuse without calculation, native save/reopen, grouped Tree, double-click inspection, successive edits, Undo/Redo and Cancel |
| Localization | Catalog coverage and UI contract checks passed for cs/en/de/fr/ru |
| Native Linux | Not executed on this Windows host |

Tree clicks in an active Up To field now dispatch the same confirmed reference
as the View picker. Spline validation resolves construction-entity aliases to
their history owner before checking ordering and suppression. A suppressed or
forward construction remains rejected. Simple datum previews retain their native
Body context without a solid calculation; multi-datum previews use the ordinary
asynchronous Feature path and its explicit retained-side choices. Installing the
initial preview after Properties ownership is established preserves the wire
when reopening the dialog. Unchanged confirmation creates no transaction.

Generated fixtures and raw logs are under `build/shaft-tool-20261129/` and are
not release source. This finite matrix does not establish every possible
combination of external/nested references, arbitrary intersecting shoulders or
every simultaneous mixed end condition.
