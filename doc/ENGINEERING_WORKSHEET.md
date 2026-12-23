# Engineering worksheet

**Applications → Engineering calculations** opens a local tab. The same
worksheet is in **Engineering tables → Engineering calculations → Worksheet**.
Each calculation has a type, known quantities, a selected unknown, a diagram,
an equation with input values, and a result. Changing the unknown carries the
previous result into its new input role. Changing the type resets that case.
Use **Add calculation** to retain other cases. Closing or reloading the tab
clears the sheet. No CAD dimensions, native documents or network services are
involved.

All inputs are positive magnitudes. Decimal point and comma are accepted.
Conversions use mm, N, MPa, N·m, kW and revolutions per minute internally.
Only presentation rounds values. Diagrams are schematic.

| Case | Relation and assumptions |
| --- | --- |
| Spur gears | Two external gears with 20° reference pressure angle, zero profile shift and full-depth teeth. `a = m (z1 + z2) / 2`. Diameters are `mz`, `m(z + 2)`, `m(z − 2.5)` and `mz cos(20°)`. See [KHK, ABCs of Gearing](https://khkgears.us/media/fqrlut1m/abcs-of-gearing-b.pdf#page=8) and [RoyMech](https://www.roymech.co.uk/Useful_Tables/Drive/Gears.html). |
| Rotary drive | Steady rotation on one shaft. `P = 2π n M / 60 000`. See [University of Washington, Shafts in Torsion](https://courses.washington.edu/me354a/salient.pdf#page=26). |
| Shaft torsion | Elastic torsion of a solid circular shaft. Surface shear stress `τ = 16 000 M / (π d³)`. See [University of Illinois, Torsion](https://mechref.engr.illinois.edu/sol/torsion.html). |
| Axial tension | Centred force in a solid round bar. Nominal stress `σ = 4 F / (π d²)`. See [University of Memphis, Strength of Materials](https://www.ce.memphis.edu/1101/notes/concrete/section_1_strength_of_materials.html). |

The gear solver rejects fractional tooth counts outside a 1e-9 numerical
tolerance for a computed integer. A low tooth count triggers an undercut
warning. The worksheet does not assess manufacturability, contact ratio,
strength limits, fatigue or stress concentrations.

Run `node tools/test-engineering-worksheet.cjs` to check the 13 solution
directions, examples, units, validation and language keys. The native browser
workspace test exercises the menu, tab, inverse calculation and case isolation.
