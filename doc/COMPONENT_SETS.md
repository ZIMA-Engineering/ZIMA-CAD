# Insert Set and Copy Set

In an Assembly, **Insert set** places a stack of native Parts or
subassemblies on a bore or axis. **Copy set** adds linked placements.
The Route editor has a separate [flange set](HEATING_LIBRARY.md#flange-sets-on-straight-runs)
command for a straight run. Both use the same opposing port frames.

## Place a set

1. Choose a new set or select an existing one by name. Pick the first
   seating plane, then the bore wall or an axis. Optionally select a
   clocking reference. Select an opposing face or enter a positive grip
   length measured into the material from the first plane.
2. Add components from the File Manager. The upper stack grows upwards
   from its bottom row. The lower stack grows downwards from its top row.
   The section is schematic. The displayed grip comes from the actual
   axis and planes. Check the box beside a row to move that layer.
3. Choose the Family row and the contact and outer ports defined in
   Relations. Both ports must face outwards on a common axis. Changing
   one to the other swaps the pair. For a separate editable Part, save
   the Assembly first and check **Copy**. Confirmation creates a project
   source next to the Assembly. Removing its occurrence leaves the file.
4. For a screw with **Auto length**, select the nominal screw family.
   The minimum is the grip plus the port spacings of the washers, nut
   and other layers. The shortest compatible available row wins. An
   estimate appears when calculated source data is available. Confirmation
   evaluates the chosen row. Explicit Regenerate checks the length again.
   A manual row stays fixed. No allowance for thread protrusion is added.

An internal cylindrical face supplies the clearance diameter. A metric
thread on a directly selected Part Hole or Thread feature supplies its
nominal diameter and pitch instead. The current factory rows are
right-handed. Selecting a bare axis alone does not establish a hole
diameter. The command checks compatible sizes within the selected Family.
It does not search unrelated files, infer a hidden thread across nested
assemblies, check thread engagement or certify joint strength.

## Copy and edit

Choose a master, then pick the target cylinders. Coplanar holes share
the seating references. Replace the planes or grip for another location.
Accepting two references to the same seat is prohibited even if different
face identities were selected. Editing a master updates its linked stacks.
Each copy keeps its own seats, grip and stable occurrence identities.
Detach one copy or the entire group before editing the layers separately.
Dissolving an independent set leaves ordinary components in place.

## Flanged joint

Use the gasket mid-plane as the station. The grip is the **installed**
thickness. Align the two raised faces toward the gasket. Use each first
bolt hole to clock the flange. Verify the pitch circle, count, hole diameter
and sealing faces before repeating the separate fastener set. The same DN
can have more than one drilling pattern.

For a slip-on flange, use an explicit insertion depth on each side.
The pipe end lies inside the bore. The flange backing face and sealing face
are distinct references. If the distances from the sealing faces to the
outside seats are b1 and b2, the space excluded from pipe stock is
`b1 + grip + b2 - insertion1 - insertion2`. Preserve the two weld references
even when the two flanges are represented by one route component.

The DN 50 test uses two 20 mm thick type 01 B1 PN 16 flanges with a
2 mm gap and synthetic engagements of 14 and 13 mm. It leaves 15 mm
between pipe ends. This is a geometry fixture, not a weld specification.
No gasket compression, bolt preload or service rating is inferred.

Weld ownership belongs to the pipe-to-flange interfaces. Keep fabrication
location selectable for each weld (shop, field or unspecified). A bolted
joint can connect shop-welded spools on site. Creating a route alone cannot
determine the fabrication sequence. Do not weld through the gasket.
See the [shop fabrication example](https://www.robenmfg.com/piping-spools/).

## Editing and persistence

Assembly header 70 and payload 84 add optional component sets. Older
documents start with an empty set list. The set stores its own identity,
master, support references, grip choice, ordered occurrence IDs, port names
and automatic length flags. The ordinary occurrence holds the source
and Family row identity and the last valid placement. Model changes stay
private through preview. Cancel and unchanged OK preserve the revision.
A lost seat or unavailable length during regeneration keeps the previous
placement for repair. Fix the source and regenerate explicitly.

## Verified fastener inputs

The individual factory ISO 4017 screw Parts, ISO 4032 nuts and ISO 7089
washers declare bearing ports A and B. Port A is the underhead seat of
a screw. B is its outer head face. The shaft continues through A into the
grip. On a nut or washer A and B are opposing axial seats. Use the actual
seat separation for the next layer. All three expose `SET_SIZE` in mm.
Threaded members also publish `SET_PITCH`. Screws publish `SET_LENGTH`
from the driven shank dimension and up to three `SET_CLEARANCE_n` values
from the hole tables. Absence of a clearance series requires an explicit
selection.

The 29 single-diameter screw Families contain 341 lengths in total. The
six generated flat washer Families in `06-WASHERS/01-HEXAGON` expose
the same two axial ports. Select the nominal size in the Variant column.
Each Family maps the authored bore dimension to its catalogue size.
Components may be added before selecting assembly supports. Confirmation
requires valid placement.

The Variant field on each of these washers defaults to Automatic when
adding a file. The Family declares explicit columns for `SET_BORE` and
`SET_THICKNESS` and uses metric row names. A cylindrical hole requires a
unique matching bore within 0.000001 mm. An identified metric thread uses
its nominal diameter instead of the core diameter. For an axis without
a diameter or when there is no unique match, choose a row manually.
Manual rows stay fixed when the supports change. The automatic choice
is a dialog aid. The resolved row ID is stored with the occurrence and
reopens as a fixed choice. Select Automatic again to refit a washer.

Automatic length remains an independent setting on a screw with a direct
`SET_LENGTH` Family column. A washer contributes its declared thickness
to the preview. Confirmation checks the resolved bearing ports.

Run `zima_engineering_families verify-set-washers
config/lib/02-ENGINEERING-TABLES/05-FASTENERS` to regenerate the 113 rows
and verify their mass, bore, contact planes, thickness and nominal size. The native selection helper
accepts one compatible size and pitch, then the shortest eligible row that
reaches the requested length. It rejects ambiguous alternatives.

The automatic series intersects the original marked lengths with the limits
in [ISO 4017:2022, Figure 1](https://cdn.standards.iteh.ai/samples/72585/1179998ddd594550a909d6e13c416f3e/ISO-4017-2022.pdf#page=6).
An asterisk in the engineering tables identifies a supplier example outside
that range. [Würth M16 × 180](https://eshop.wuerth.de/Hexagonal-bolt-with-thread-up-to-head-ISO-4017-hot-dip-galvanised-88U-steel-TZN-SCR-HEX-ISO4017-88U-HDG-WS24-M16X180/415316%20180.sku/en/US/EUR/),
[Würth M16 × 200](https://eshop.wuerth.de/Hexagon-bolt-with-thread-up-to-the-head-ISO-4017-steel-88-plain-SCR-HEX-ISO4017-88-WS24-M16X200/005516%20200.sku/en/US/EUR/) and
[Contorion M18 × 200](https://www.contorion.de/p/iso-4017-sechskantschraube-vg-m18x200-stahl-8-8-blank-54337186) illustrate the distinction.
Availability, material and finish require independent confirmation.

To audit the installed factory entries, run `python tools/fastener_set_rows.py
<manifest.json>`, then `zima_engineering_families verify-fastener-sets
<manifest.json> config/lib/02-ENGINEERING-TABLES/05-FASTENERS`.
Use `fastener-sets` only with the original unmodified, single-size Parts
as input and a new staging folder as output. It refuses to overwrite a
custom table or an existing staged file. The audit checks the two ports,
grip orientation, regenerated mass and the volume change of the cylindrical
shank for each reopened length.
