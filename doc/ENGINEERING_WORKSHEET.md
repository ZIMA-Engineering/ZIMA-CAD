# Quick calculations in Engineering tables

In File Manager, open **Engineering tables → Engineering calculations** and
select **Overview**. The index links directly to individual local HTML pages.
The same calculations are available from the Drives and transmissions, Keys
and keyways, and Strength and stress folders. The existing chain sprocket
reference stays at its original path.

Each page starts with example values. Pick the unknown and units with the
inline controls. Changing the unknown carries the previous result into its
new input role. Leaving or reloading the page discards edits. No worksheet
history, model links, native documents or network services are involved.

All inputs are positive magnitudes. Decimal point and comma are accepted.
Conversions use mm, N, MPa, N·m, kW and revolutions per minute internally.
Only presentation rounds values. Diagrams are schematic.

| Case | Relation and assumptions |
| --- | --- |
| Spur gears | Two external gears with 20° reference pressure angle, zero profile shift and full-depth teeth. `a = m (z1 + z2) / 2`. Diameters are `mz`, `m(z + 2)`, `m(z − 2.5)` and `mz cos(20°)`. See [KHK, ABCs of Gearing](https://khkgears.us/media/fqrlut1m/abcs-of-gearing-b.pdf#page=8) and [RoyMech](https://www.roymech.co.uk/Useful_Tables/Drive/Gears.html). |
| Parallel key dimensions | Select the same nominal DIN 6885-1 series as Mechanics, using the interval `over < d ≤ through` for `6 < d ≤ 65 mm`. The table gives width, height and both keyway depths. No tolerance or fit calculation. See [catalogue review](MECH_KEYWAYS_STANDARDS_REVIEW.md). |
| Key shear | One key with uniform load on its effective straight length L, excluding rounded ends. Nominal average shear stress `τ = 2000 M / (d b L)`. Diameter selects the width b and remains an input. No bearing stress, notch or capacity check. See [RoyMech, parallel keys](https://www.roymech.co.uk/Useful_Tables/Keyways/key_strength.html). |
| Rotary drive | Steady rotation on one shaft. `P = 2π n M / 60 000`. See [University of Washington, Shafts in Torsion](https://courses.washington.edu/me354a/salient.pdf#page=26). |
| Shaft torsion | Elastic torsion of a solid circular shaft. Surface shear stress `τ = 16 000 M / (π d³)`. See [University of Illinois, Torsion](https://mechref.engr.illinois.edu/sol/torsion.html). |
| Axial tension | Centred force in a solid round bar. Nominal stress `σ = 4 F / (π d²)`. See [University of Memphis, Strength of Materials](https://www.ce.memphis.edu/1101/notes/concrete/section_1_strength_of_materials.html). |
| Ultimate tensile strength | Maximum force in a tensile test divided by the original round specimen area, `Rm = 4 Fm / (π d0²)`. This requires test data. See [ZwickRoell](https://www.zwickroell.com/industries/materials-testing/tensile-test/tensile-strength/). |

The gear solver rejects fractional tooth counts outside a 1e-9 numerical
tolerance for a computed integer. A low tooth count triggers an undercut
warning. The worksheet does not assess manufacturability, contact ratio,
strength limits, fatigue or stress concentrations.

Run `node tools/generate-engineering-worksheets.cjs` after changing worksheet
labels, navigation or the parallel key series in `resources/data/mech/keyways.json`.
The localized entry pages share the scripts and CSS in `51-CALCULATIONS/0000-index`.

Run `node tools/test-engineering-worksheet.cjs` to check the 20 calculation
directions including the catalogue lookup, boundaries, units, generated files
and all seven languages. The native browser workspace test opens the File
Manager index, follows the gear link, changes the unknown and units, opens
every other calculation and verifies that the gear inputs reset on return.
