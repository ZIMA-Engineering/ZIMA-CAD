# Heating library and pipe stock

The Engineering Tables pages under **Pipes and valves → Heating** link to
the native Part families for elbows, flanges, gaskets and heads. Tube sections are
also available in **Semi-finished products → Tubes**. Choose a size in the
Family Table. Keep a linked library member read-only. To change the angle,
make an independent Part in the project and drive the angle input there.

| Model series | Rows | Definition |
| --- | ---: | --- |
| EN 10253-1, type 3D | 27 | Circular elbow, 90° catalogue angle |
| EN 1092-1, type 01 B1 PN 16 | 20 | Plate flange with raised face, DN 15–600 |
| EN 1514-1, IBC PN 16 | 19 | Flat ring, EPDM-70, nominal thickness 2 mm |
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
- **Insert flange set** places two flanges and the gasket in the route.
  The [component set design](COMPONENT_SETS.md) describes separate fasteners
  and reusable sets.
- Route can include placed fittings. It compares exact seat stations on
  shared straight runs before making stock. A negative gap reports the
  missing length. Coincident faces get a separate message. The current
  solver requires a positive pipe segment between fittings. The check is
  axial and does not replace solid interference detection.

## Spatial spline tube

Pick an interpolating 3D spline as the only source of a Route. A circular
hollow profile follows the entire curve as one member. The tube inherits
the authored points and tangent directions. Stock splitting, mitres,
branch bores and inline seats do not apply to this run. The two end ports
remain available. Use a separate Route for straight runs or elbows. The
1D flow tool currently excludes spline members.

The generated Part contains a native circular thin-wall Sweep. The route
length is computed from its cubic spans by averaging chord and control
polygon bounds after subdivision to a total error budget of 0.00001 mm.
The display samples do not set the length or define the end axes.
Regeneration compares the interior points and their tangent frames as well
as the end stations so an equal-length change can replace the sweep.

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
elbows or flange sets retain version 1. Explicit regeneration follows angle changes.
If the original node disappears, repair the path or explicitly remove its
unassigned elbow. A changed angle alone supplies no hydraulic loss data.
For 1D flow, provide the fitting characteristic in Relations.

## Flange sets on straight runs

1. In **Route**, assign a round tube and select its straight run.
2. Choose **Insert flange set**. Set a distance from the chosen end to the
   middle of the gasket. The reference stays on that endpoint if traversal
   changes. A second insertion on the run creates a separate station.
3. Choose the drilling pattern. **Automatic** uses the first matching
   catalogue pattern in ascending hole count. For DN 65 explicitly choose
   four or eight holes when mating an existing part. The rotation applies
   to both bolt circles.
4. Set the installed gasket thickness and the insertion depth from each
   flange back. Near and far follow the measuring end. Inspect the preview
   and confirm. With two 20 mm flanges, 2.5 mm installed thickness and
   insertions of 4 and 7 mm, the space between pipe ends is 31.5 mm.
5. Reopen Route to edit or remove a set. If the run disappears, restore it
   or remove the unassigned set explicitly. A missing size or insufficient
   space requires a correction. The command keeps a positive length of
   straight pipe between consecutive fittings.

A route with sets uses version 3 of its Assembly record. Each set retains
the run and endpoint, station, drilling, angle, thickness, insertions and
three occurrence identities. The project copies use native Family rows and
the gasket's installed thickness input. No bolt pattern or weld is added.
This is geometry only. The 1D solver reports a missing characteristic
for these sets until joint losses can be specified. Do not infer a pressure
rating or required compression from the catalogue model.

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
400 × 300 mm rectangle includes the following checks.

- Four 133 × 4 mm elbows with R = 181 mm flag both 300 mm runs by 62 mm.
  Removing one elbow clears one warning. Cancel leaves no Parts or revision.
- Two 42.4 × 2.6 mm elbows with R = 48 mm leave 304 mm between their seats.
  The six Parts survive reopening. The test checks Undo, Redo and zero
  body calculations on unchanged confirmation.

- A DN 32 set at 120 mm from the end checks drilling, a 35° rotation,
  2.5 mm gasket thickness, preview without body calculations and Undo/Redo.

The native point profile test checks R = 76 mm at 90°, 48.75°, 110° and
65° on an inclined plane, with a reversed source and a repeated 65° update.
It compares the transformed ports, lengths, turn, volume and identity.

## Dimensional sources

- [Ferona DN 50 elbow](https://online.ferona.cz/detail/37897/trubkovy-oblouk-90-en-10253-1-rozmer-3x90x60-3x2-9) and the [EN 10253-1 3D elbow table](https://www.hbmetals.com/news/en-10253-1-type-3d-elbow.html).
- [Ferona DN 50 flange](https://online.ferona.cz/detail/23360/plocha-privarovaci-priruba-en-1092-1-01-b1-dn-50-pn-16-rozmer-50x60-3) and [Moravia Systems type 01 B1 dimensions](https://www.moraviasystems.cz/upload/files/1740739121k7d85-1563521482qa5nz-privarovaci-priruby-ploche-pn-16-cz.pdf).
- [GORE EN 1514-1 IBC ring dimensions](https://www.gore.com/sites/default/files/resources/pdf/2025-09/gore-gasket-dimensions-en15514-tech-en.pdf) for PN 16 bore and outside diameters. Material and thickness are model inputs.
- [Marcegaglia welded steel tubes](https://www.carbonsteel.marcegaglia.com/wp-content/uploads/2022/08/MMCS-Welded-Tubes-Price-List-Rev12.pdf#page=16) and the supplier records in `tools/data/pipe-stock.json` and `tools/data/dished-heads.json`.
