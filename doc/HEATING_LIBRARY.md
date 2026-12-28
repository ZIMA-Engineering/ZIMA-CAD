# Heating library and pipe stock

The Engineering Tables pages under **Pipes and valves → Heating** link to
the native Part families for elbows, flanges and heads. Tube sections are
also available in **Semi-finished products → Tubes**. Choose a size in the
Family Table. Keep a linked library member read-only. To change the angle,
make an independent Part in the project and drive the angle input there.

| Model series | Rows | Definition |
| --- | ---: | --- |
| EN 10253-1, type 3D | 27 | Circular elbow, 90° catalogue angle |
| EN 1092-1, type 01 B1 PN 16 | 20 | Plate flange with raised face, DN 15–600 |
| DIN 28011 and DIN 28013 | 23 | Torispherical and ellipsoidal heads |
| EN 10219 | 77 | Structural welded hollow sections |
| EN 10216-1 | 180 | Seamless pressure tubes |
| EN 10217-1 | 123 | Welded pressure tubes |
| EN 10210 | 94 | Hot finished hollow sections |
| EN 10305-1 | 11 | Precision tubes |
| ČSN 42 5715.01 | 7 | Seamless tubes |
| EN 10255 | 10 | Threadable tube sizes, including M and H |

The 502 tube entries are distinct diameter/wall pairs within each series.
The selection includes the project's existing sizes and the checked stock
tables. Finishes and multiple grades with the same cross-section do not
multiply the row count. The models represent bare, nominal sections with a
specified default material. Stock availability, tolerances and design ratings
must be checked separately. Head records without sufficient curvature data
remain reference rows. The individual legacy heads remain available.

## Interfaces

Read the named ports from Relations. Use the actual seat plane and axis.
For circular elbows, the axis is the tangent at the exact end of the
revolution. The stock template has no straight cylindrical bore at the bend.
A head has one port and can close a free end. A planar mitre or saddle has
no square outlet on its cut side.

- `PIPE_OD` is the mating tube outside diameter. For a flange it differs
  from the flange envelope and from `FLANGE_BORE`.
- Tubes, heads and elbows expose `PIPE_WALL`. The elbow also publishes
  `BEND_RADIUS`. Its `TURN` input accepts a deflection strictly between
  0° and 180°. A changed angle describes custom geometry. Check availability
  and fabrication separately.
- Flange A is the back and B the sealing face. The first bolt hole defines
  clocking. The two DN 65 patterns have separate four- and eight-hole
  models. Face height is included in the tabulated total thickness.
- The [component set design](COMPONENT_SETS.md) covers a pair of flanges
  with a gasket and a separate fastener pattern. The geometry test uses
  actual catalogue faces and a specified installed gap. Interactive set
  insertion is separate work.
- Route can include placed fittings. It compares exact seat stations on
  shared straight runs before making stock. A negative gap reports the
  missing length. Coincident faces get a separate message. The current
  solver requires a positive pipe segment between fittings. The check is
  axial and does not replace solid interference detection.

## Elbows at route nodes

In Assembly **Route**, assign the same tube outside diameter and wall
thickness to two straight runs. Select their mitre node, then enable
**Elbow EN 10253-1 (3D)**. The preview uses the analytical bend and the
shortened stock. It leaves the source sketch and 3D curve intact. Both
runs must match a row in the elbow family. A nearby nominal size will
not be substituted.

Two outward unit directions `a` and `b` give the turn
`θ = atan2(|a × b|, −a · b)`. Each tangent seat lies `R tan(θ/2)` from the
vertex. For two right angles and R = 76 mm, a 140 mm leg is 12 mm short,
a 152 mm leg has coincident seats and a 175 mm leg leaves 23 mm of tube.
The plan and run list mark each affected span in orange with its signed
clearance. A zero value means that the two seats coincide. No cut length
is published for that span. Edit the layout manually or change the
fittings. Preview checks the node elbows. Confirmation also checks the
explicitly included components.

A short pipe with one mitred end can still have a positive wall length
even when the mitre crosses its midpoint. In that case the extrusion
sketch is centred on the shortest wall. For a 119 mm run of 133 × 4 mm
tube with one 45° cut, the extreme lengths are 52.5 and 185.5 mm.

Confirmation creates an independent project Part, drives `TURN` and
checks the actual port positions and normals against the analytical seats.
The Assembly stores node assignments in version 2 of the route record
using two run endpoint identities and an elbow occurrence. Routes without
assignments retain version 1. Explicit regeneration follows angle changes.
If the original node disappears, repair the path or explicitly remove its
unassigned elbow. A changed angle alone supplies no hydraulic loss data.
For 1D flow, provide the fitting characteristic in Relations.

## Factory checks

Run the following from the repository root with the native tools on PATH.
Use a fresh staging directory for new models. The authoring tool is intended
for factory maintenance. Keep released document and row identities when
publishing replacements. Verify the installed files independently.

```text
python tools/heating_families.py build/heating.json
zima_engineering_families heating build/heating.json build/heating-stage
zima_engineering_families verify-heating build/heating.json config/lib/02-ENGINEERING-TABLES
python tools/render-heating-library.py --cli <path-to-zima-cad-cli> --evidence build/heating-previews --publish
python tools/generate-reference-tables.py --data tools/data/remaining-tables.json --subtree 15-SEMI-FINISHED/08-TUBES --subtree 12-PIPES-VALVES/01-HEATING --check
```

The preview command renders installed models. Omit `--check` to update
the two selected HTML subtrees. Each language includes the model links.
Native validation reopens the Part, evaluates every row and compares its
volume to the nominal section, toroidal arc, flange or revolved head
formula. It checks density, mass, resolved ports and flange clocking.
The assembly tests cover a driven DN 50 elbow, a pair of opposed flanges,
reversed runs and long and short circular members.

For the node editor, run the Assembly modes verification with both
`ZIMA_VERIFY_FRAME_LAYOUT=1` and `ZIMA_VERIFY_ROUTE_LAYOUT=1`. Its
400 × 300 mm rectangle has two separate checks.

- Four 133 × 4 mm elbows with R = 181 mm flag both 300 mm runs by 62 mm.
  Removing one elbow clears one warning. Cancel leaves no Parts or revision.
- Two 42.4 × 2.6 mm elbows with R = 48 mm leave 304 mm between their seats.
  The six Parts survive reopening. The test checks Undo, Redo and zero
  body calculations on unchanged confirmation.

The native point profile test checks R = 76 mm at 90°, 48.75°, 110° and
65° on an inclined plane, with a reversed source and a repeated 65° update.
It compares the transformed ports, lengths, turn, volume and identity.

## Dimensional sources

- [Ferona DN 50 elbow](https://online.ferona.cz/detail/37897/trubkovy-oblouk-90-en-10253-1-rozmer-3x90x60-3x2-9) and the [EN 10253-1 3D elbow table](https://www.hbmetals.com/news/en-10253-1-type-3d-elbow.html).
- [Ferona DN 50 flange](https://online.ferona.cz/detail/23360/plocha-privarovaci-priruba-en-1092-1-01-b1-dn-50-pn-16-rozmer-50x60-3) and [Moravia Systems type 01 B1 dimensions](https://www.moraviasystems.cz/upload/files/1740739121k7d85-1563521482qa5nz-privarovaci-priruby-ploche-pn-16-cz.pdf).
- [Marcegaglia welded steel tubes](https://www.carbonsteel.marcegaglia.com/wp-content/uploads/2022/08/MMCS-Welded-Tubes-Price-List-Rev12.pdf#page=16) and the supplier records in `tools/data/pipe-stock.json` and `tools/data/dished-heads.json`.
