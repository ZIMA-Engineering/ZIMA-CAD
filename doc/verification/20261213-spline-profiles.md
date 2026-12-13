# Fine and involute splines in Part Mechanics

## Dimensions and evidence

The [ČSN 01 4952 preview](https://nahledy.normy.biz/n.php?i=149) identifies
ST SEV 269-76 as the source for nominal diameters, modules and tooth counts.
The cross-check covered all 75 diameters and 15 module columns in the imported
matrix against [GOST 6033-80, table 2](https://allgosts.ru/21/120/gost_6033-80).
The Czech [Leinveber and Vávra tables, printed pages 171–173](https://www.pslib.cz/ales.najman/archiv/literatura/Strojnick%C3%A9-tabulky---J.-Leinveber%2C-P.-V%C3%A1vra.pdf#page=183)
also give the fine profiles and a subset of the involute sizes. The local
historical source snapshot remains unchanged. The reviewed data, tab-separated
tables, translated pages and compiled catalogue use the following corrections.

| Nominal diameter (mm) | Module (mm) | Imported teeth | Corrected teeth |
| ---: | ---: | ---: | ---: |
| 7 | 0.6 | 20 | 10 |
| 17 | 1.25 | 10 | 12 |
| 32 | 3 | 7 | 9 |
| 70 | 5 | 13 | 12 |
| 98 | 1.5 | 62 | 64 |
| 190 | 6 | 20 | 30 |
| 200 | 3 | 63 | 65 |
| 480 | 8 | 59 | 58 |

The [ČSN 01 4933 preview](https://nahledy.normy.biz/n.php?i=143) distinguishes
pitch diameter D and contact diameter D_T. For the 12 fine sizes above 60 mm
the import repeated D_T in both columns. D is 1.5 z. The generator reconstructs
the contact diameter from the shaft involute and hub flank angle and checks
the tabulated D_T within 0.001 mm. The small fine series retains the original
size designation 17 for the 32-tooth profile with a 16 mm pitch diameter,
as in [Strojnícke tabuľky, page 122](https://encyklopediapoznania.sk/data/eknihy/strojarenstvo/strojnicke_tabulky_z_roku_1965.pdf#page=122).
The cited Czech selection prints 16 for this designation. The geometry agrees.

## ISO comparison and saved parts

[ISO 14:1982, Table 1](https://webstore.ansi.org/preview-pages/ISO/preview_ISO%2B14-1982.pdf#page=3)
covers the light and medium straight-sided series with internal centering.
The merged medium-series width for 8 × 62 × 72, 10 × 72 × 82 and
10 × 82 × 92 lost its leading digit during transcription. Both Table 1 and
the [FRÖMAG tool catalogue](https://mitts-merrill.com/wp-content/uploads/2020/10/FRO%CC%88MAG-Vielkeil-Nutwerkzeuge-DIN-ISO-14.pdf#page=1)
give 12 mm. Existing parts retain their 2 mm tool and original row key.
Properties shows the saved width as custom and offers the 12 mm row for
explicit selection. Newly authored parts only list the corrected sizes.

A misplaced HTML rowspan in the historical heavy series shifted four rows
with minor diameters 28, 32, 36 and 42 mm. The common chamfer is 0.4 mm.
The corrected widths are 4, 5, 5 and 6 mm respectively. The 32 mm row also
had a major diameter of 42 mm instead of 40 mm. See the [DIN 5464 broach
catalogue](https://wiemers.de/?page_id=297) and [GOST 1139-80, Table 3](https://allgosts.ru/21/120/gost_1139-80).
The three superseded profiles remain resolvable by their original keys.
The comparison covers nominal sizes. The last three historical chamfer
deviations remain as supplied (+0.4 mm) because the comparison source
gives +0.3 mm for a different standard.

The heavy straight-sided series stays separate. The two fine series use
ČSN 01 4933. No directly interchangeable ISO series was established for them.
[ISO 4156-1:2021](https://www.iso.org/standard/77819.html) specifies metric
involute splines with side fit. Matching the pressure angle, module and
tooth count alone does not establish interchangeability. For example, the
ČSN 30 × 2 × 13 flank-centered shaft has a 29.6 mm nominal tip diameter.
For the same module and tooth count with zero fundamental deviation,
[ISO 4156-1, Table 1](https://cdn.standards.iteh.ai/samples/77819/f63f89610a5540248ecefceb0f743dbf/ISO-4156-1-2021.pdf#page=15)
gives a 28 mm maximum external tip diameter at 30°. The ČSN row therefore
cannot be relabeled as ISO. This implementation keeps the existing series
identities and does not implement a separate ISO 4156 catalogue.

## Nominal geometry

Fine straight flanks have equal tooth and space arcs at the division circle.
The external space angle is 60° and the internal space angle is 60° − 360°/z.
For the larger fine series, the 1.5 mm module shaft uses 27.5° pressure angle
and the listed shift. The mating hub line is tangent at the roll obtained
from the table's β. The root blends use the tabulated radii up to the exact
tangency limit at the symmetry plane. Rounded root data can give a single
central arc. On the size 10 nominal bore the straight flanks meet before
the unadjusted bore, leaving a pointed crest.

The 30° involute series uses the [ČSN profile equations](https://help.autodesk.com/cloudhelp/2016/CSY/Inventor-Help/files/GUID-77C11CBF-64F8-4820-B2F6-6262E2430B24.htm)
for flat roots. Given nominal diameter D, module m and tooth count z,
the pitch diameter is mz, the base diameter is mz cos α and the shift
is (D − mz − 1.1m)/2. Tooth thickness at pitch is πm/2 + 2xm tan α.
The shaft tip diameter is D − 0.2m for flank centering and D for major
diameter centering. The shaft root is D − 2.2m. The hub bore is D − 2m
and its root diameter is D. A nominal 0.15m fillet meets both the flank
and the root circle. Fits, manufacturing allowance and inspection grades
are outside this nominal model.

Native cubic B-splines approximate the involute with a 1e-8 mm Hermite
error bound. Lines and circular arcs remain native primitives. The original
compound, placement, extrusion and rotary sides, history and version-1
parameters are shared. The catalogue and row keys select the profile.
No Part file migration is required. Older executables lack the new rows.

## Regression coverage

- `tools/test_shaft_tables.py` compares the reviewed data to the retained
  inputs with explicit exceptions for the corrections above.
- `tools/generate-spline-catalog.py --check` and
  `tools/generate-reference-tables.py --data tools/data/shaft-tables.json --check`
  check the generated resources.
- `zima_cpp_mech_spline_tests` exercises both sides across 53 straight,
  26 fine and 529 involute sizes with two centering options. This covers
  2,274 sections. Checks also cover custom conversion, corrected ISO 14
  sizes and the six retired sizes on both shafts and hubs.
  Representative solids exercise the ordinary cut and circular
  pattern, edits, Undo/Redo, save, reopen and cold regeneration.
- The straight, fine and involute spline GUI contracts share the same Part
  fixture, placement actions, preview and inspection checks. The translation
  contract loads each of the five application languages.

## Windows verification, 2026-12-13

The eleven Python tests and both generator checks passed, including 100
localized shaft reference pages. The Windows Release build passed the
translation and three spline GUI tests. These cover cylinder selection,
angular placement, free diameter editing in the custom mode, rotary
runout, inspection, whole-Origin placement, Undo and Cancel. Checks of
the support inside an activated Part used a generated two-Part Assembly
and an additional shaft. All five mechanical support actions opened and
accepted the cylinder pick. Cancel preserved the document and calculated
material, with no body calculation. In this single run the measured opening
times were 185 ms for straight-sided, 175 ms for fine and 190 ms for
involute splines. These are command opening times only. The GUI test
bodies used the shaft side. Both sides are covered in the native tests.

The final native spline suite passed in 147.49 s, including the 2,274
catalogue sections and the separate checks of saved historical sizes.
The build included local working-tree changes outside this feature.
Linux and manufacturing fits were not tested.
