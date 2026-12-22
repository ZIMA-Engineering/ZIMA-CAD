# Engineering tables and retainers

## Family Tables

The original 2,429 individual Parts remain available. The new generic Parts
use the same standard and initial stock as their reference Parts. Copy a
generic to a project, open the required Family member and save the project
copy with its evaluated members before exchanging the Assembly.

| Category | Generic Parts | Reference members |
| --- | ---: | ---: |
| Clevis pins | 147 | 381 |
| Dowel pins | 112 | 1,755 |
| E-clips and retaining rings | 6 | 293 |

The ring families cover DIN 6799, DIN 471, DIN 472 and ČSN 02 2929,
02 2930 and 02 2931. Non-similar profiles use feature suppression. The
verification tool opens each installed generic and recalculates its rows
against the original native Parts, checking active profile and hole data,
stock, material density, mass, volume and area. Run the
`zima_engineering_families` executable from the repository root with
`verify-pins ROOT ROOT`, where both arguments identify the absolute path
of `config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS`.
For regeneration use `pins ROOT STAGE` with a fresh staging directory.

## ISO 1234 split pin prototype

The generic is `SP-ISO1234-D3.2x032-generated.prtz`. Select 32 or 40 mm
and a wrapped (B) or straight (S) state. Double-click the first Sketch
`ØD × L` in the Tree. Set the diameter of the construction circle to the
shaft diameter D and regenerate. For example, Ø24 mm produces 12 mm of
symmetric extrusion on each side. The extrusion is a relation output.
Changing it directly only lasts until regeneration.

The Sketch lies in YZ, normal to the shaft axis X. The origin stays on
the shaft axis. Its construction segment measures L along the shank axis
Z from the eye-side shaft surface at −D/2 to the shorter straight tip
at L − D/2. The wrapped state keeps this straight length as its reference.
The hole size is nominally
3.2 mm. Two half-disks of radius 1.38 mm leave a 0.04 mm gap between
flats. The symmetric extrusion spans D. The eye is separate and the
longer leg extends 3.2 mm beyond the nominal length when straight.

Each formed leg sweeps its section along two tangent arcs by exact
revolution. For R = D/2 the lead centre in the YZ plane is (±1.52, R).
The outer wrap radius is hypot(R, 1.52) + 1.5 mm. The neutral path passes
through the half-disk centroid, offset by 4r/(3π) from its flat. Subtract
the developed lead length from the free length before dividing by the
neutral wrap radius. This preserves solid volume through the change of
state. The fixed section at 12.3° remains between the tangent and the
shortest supported tip. Both revolution angles are relation-driven.

The model accepts D = 14–28 mm for L = 32 mm and D = 18–36 mm for
L = 40 mm in either state. These are geometric limits of the prototype.
The shaft diameter is shared. It must fit the generic and all evaluated
members of that file. For example, use a separate project copy with
generic length 40 mm for a shaft larger than Ø28 mm. Set L before D
and evaluate only the 40 mm rows in that copy.
The Relations checks leave at least 4 mm of free length and keep the long
leg clear of the eye. The 20 mm initial shaft is an example. This is a
geometric representation without forming simulation, springback or a
manufacturing approval. See [ISO 1234](https://www.iso.org/standard/20000.html)
and the [Czech adoption](https://nahledy.normy.biz/n.php?i=55372).
The historical ČSN 02 1781 table retains its original data.

## Linchpins and reference tables

The four DIN 11023 models cover nominal sizes 6×42, 8×42, 10×45 and
12×45 from the [K2014 dimensional series](https://tlnzzassetsprd.blob.core.windows.net/document/DOC_K2014_DATASHEET_27671_KLAPPSTECKER_DIN_11023--DE.PDF).
Each is one purchased Part with two solids and closed (C) and open (O)
envelopes. The ring is rigid and the opening angle is 100°. The models
omit spring contact and elastic deformation.

The eleven retainer categories include five with native model families.
The other six remain reference tables. Separate the [DIN 11024 series](https://www.aspenfasteners.com/content/pdf/Metric_DIN_11024_spec.pdf)
from the [supplier's single-loop steel series](https://www.fastenersfixingsandtools.co.uk/assets/file/pdf/RCLIP%20DIN11024.pdf).
The historical ČSN 02 2702 entry of 0.004 kg for t = 40 mm is flagged
for verification. The archived figure is preserved. The shaft plate table
distinguishes the lower and upper range limits and the mass headers use
the selected UI language. Centre-hole pages belong to their own generator.

## Windows verification

The split pin regression edits D in the standalone Sketch through the
same workspace operation used by the View, regenerates and checks the
world coordinates of both gauge points. It checks linked variants,
Undo, Redo and saved geometry. A member edit now evaluates the merged
generic's Relations after restoring its own row inputs. This keeps the
generic extrusion and mass consistent with its own dimensions.

The generator checks the split pin and linchpin solids after save and
reopen with BRepCheck, independent volume and bounding-box calculations.
The split pin checks include 14, 16, 17.98, 18, 20, 24, 28, 28.1 and
36 mm shafts and rejected out-of-range edits. The pin library tests insert
and replace a split pin and an 8×42 linchpin in separate assemblies,
then check Undo, Redo, a second reopen, and both live and offline BOMs.
The two states have distinct member identities. Mixing them in the same
assembly may produce separate BOM rows.

The Windows checks covered 2,429 reference comparisons, 299 retaining-ring
Parts, all eight linchpin states, four split-pin rows, localization,
reference page layout and the archived cell inventory. No native file
format change was required.
