# Insert Set and Copy Set

[Route flange sets](HEATING_LIBRARY.md#flange-sets-on-straight-runs) use
the native port placement calculation. The route editor creates, stores and
edits these three-part joints. The general layer editor, automatic fastener
selection and associative Copy Set command below are design targets.

## One command, several placements

Insert Set should accept an assembly hole or a station on a route.
Start with a new definition or select a named definition in this assembly.
The placement container comes first, followed by a live preview and two
lists. Both sides start at the contact plane and grow away from the grip.
The upper list displays the innermost layer last. The lower list displays
it first. Removing a washer brings subsequent layers back to the exposed
seat.

- For a hole, use a cylindrical face or axis and a top plane. Measure the
  grip along the axis to the opposite plane or enter it explicitly. Retain
  the selected side. Use the thread and pitch when known. A clearance
  diameter may suggest several nominal sizes and needs disambiguation.
- For a straight pipe run, locate a station from a selected end. Use the
  tangent and an explicit roll reference. A flange pair can be created
  directly here. A reusable subassembly can publish the same two external
  ports. Keep internal mates in the subassembly.
- Each layer selects a Part or Assembly through File Manager, its Family
  Table row and the contact and outgoing ports declared in Relations.
  A linked library member stays read-only. An independent project copy may
  change its own relations and input values. Never drive the shared original
  on behalf of one occurrence.
- For automatic selection, first filter by compatible size, pitch, standard
  and available rows. When a minimum bolt length is required, select the
  shortest available length at least that long. Keep a manual choice fixed.
  Length series vary by standard and diameter. An unlisted length is not
  an available member.
- Copy Set can reuse the seating plane for a list of compatible cylinders.
  Reject duplicate axes. On a new plane reselect the opposing face or use
  an explicit grip. Linked copies follow the master until detached. Detach
  one set or the entire group while retaining the last placements. Dissolve
  an independent set to leave ordinary occurrences.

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

## Editing and persistence targets

Persist stable occurrence, row and seat identities inside the owning
Assembly. An unavailable source retains its last position for repair.
Calculate material only at confirmation or explicit regeneration. Preview
uses the current source packets. Cancel and unchanged OK leave the revision
alone. Creation, linked edits, detachment and dissolution each require
save/reopen and Undo/Redo checks.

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
multi-size generated examples remain unchanged. The native selection helper
accepts one compatible size and pitch, then the shortest eligible row that
reaches the requested length. It rejects ambiguous alternatives. The complete
assembly layer editor and associative copying still require integration.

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
