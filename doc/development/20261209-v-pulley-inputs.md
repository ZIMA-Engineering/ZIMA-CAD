# V-pulley generator inputs

Status: research and mathematical design; the factory reference pages and
original dimension schematics are implemented. Native generator implementation
and acceptance are recorded in [the command record](20261209-v-pulley-command.md).
Accessed 2026-12-09. End-user tables omit source
attribution as requested; this development record retains verification provenance.

## Checked manufacturer material

- [Optibelt KS product description](https://web.optibelt.com/en-sg/v-grooved-pulleys/optibelt-ks-for-taper-bushings-4796442411271?reset=true)
  distinguishes datum and outside diameters and lists the SPZ/SPA/SPB/SPC family.
- [Optibelt technical manual](https://d347awuzx0kdse.cloudfront.net/industrialworld/content-file/Optibelt-TM-v-belt-drives.pdf),
  printed page 49, PDF page 51, Table 14: ordinary V-groove dimensions.
- [SIT V-pulleys](https://sitspa.com/wp-content/uploads/_documents/en/V-pulleys-only.pdf),
  printed page 101, PDF page 3: an independent groove drawing and dimension table.

Both PDF pages were rendered with Poppler and visually inspected. They agree on
the following nominal inputs (millimetres except angle):

| Profile | Datum width b | Radial height c above datum | Groove spacing e | Edge distance f | 34-degree diameter threshold |
| --- | ---: | ---: | ---: | ---: | ---: |
| SPZ | 8.5 | 2.0 | 12.0 | 8.0 | 80 |
| SPA | 11.0 | 2.8 | 15.0 | 10.0 | 118 |
| SPB | 14.0 | 3.5 | 19.0 | 12.5 | 190 |
| SPC | 19.0 | 4.8 | 25.5 | 17.0 | 315 |

The included angle is 34 degrees at/below the threshold, 38 above it. Optibelt
lists ordinary wedge-belt minimum datum diameters 63/90/140/224 and groove depths
11/14/18/24 respectively. SIT lists depths 11/13.8/17.5/23.8 for these profiles.
Keep the selected catalogue convention explicit; do not silently mix depth rows
or substitute the separate banded-belt tables.

## Exact parameter construction

For datum diameter D, groove count n and selected depth t, derive rather than
independently round the following dimensions:

```
outside diameter = D + 2*c
overall rim width = (n - 1)*e + 2*f
groove width at radial coordinate r = b + 2*(r - D/2)*tan(alpha/2)
top width = b + 2*c*tan(alpha/2)
bottom width = b - 2*(t - c)*tan(alpha/2)
```

The catalogued approximate top width is a cross-check, not an additional exact
input. Example: SPZ at D=80 and alpha=34 gives top width about 9.7229 mm,
consistent with an approximate 9.7 mm label. At D>80 the 38-degree angle changes
that derived width. A generator must not constrain both widths inconsistently.

Generate a single exact meridian profile, with semantic IDs for each groove
flank, root and rim, then reuse the existing Revolution calculation and placement
contract. Persist profile selection, D and groove count; derived pitch geometry
must keep exact identity for the Assembly transmission picker. User-defined hub,
bore and edge treatments must retain their normal editable ownership.

Validate positive root width, remaining material around the bore, groove spacing
and actual solid durability. Catalogue minimum diameters describe the selected
belt application; do not equate an uncommon but valid geometric model with an
invalid solid. Distinguish such recommendations from a non-manifold result.

For initial mathematical tests, cover both sides of each angle threshold,
one/two/twelve grooves, unit conversion, narrow remaining rims and bore changes.
Independently verify meridian distances and revolved volume before UI integration.
The eventual factory examples require explicit regeneration, density/mass checks,
save/reopen and five-language navigation. No belt-life, load-capacity or slip
prediction follows merely from matching these dimensions.

## Flat-pulley reference material

[Forbo Siegling Extremultus, Technical Information / Calculation methods](https://www.forbo.com/media/document/6c8f7c3c-de51-4e9a-ac23-53d6d8ee9953),
printed page 7 (PDF page 7), was downloaded, rendered with Poppler and visually
checked on 2026-12-09. The compact crown-height table is transcribed into
`tools/data/transmission-tables.json`; original ZIMA SVGs illustrate radial
height and exact open-belt tangency without copying the manufacturer's artwork.

The source explicitly prints separate diameter pairs 125 and 140, 160 and 180,
200 and 224, and 250 and 355. Preserve those discrete values rather than inventing
continuous ranges. Its two width headings are `b < 250` and `b > 250`; the source
does not define the equality case. The page therefore directs the user to select
the actual belt's value for `b = 250`, unlisted diameters and diameters over 2000.
These are reference heights, not a complete DIN/ISO manufacturing specification,
an interpolating catalogue, a universal crown curve or a load-capacity result.

The independently derived open-belt geometry uses circle radii R >= r > 0,
nonintersecting coplanar pulleys with C > R+r, and negligible belt thickness:

```
delta = R-r
straight span = sqrt(C*C-delta*delta)
small-pulley wrap beta = pi-2*asin(delta/C)
L = 2*straight span + pi*(R+r) + 2*delta*asin(delta/C)
```

The tests compare this expression with the two exact tangent segment lengths
plus the independently calculated large/small circle arcs. The speed relation
uses effective diameters and assumes no slip; it does not silently substitute
a V-pulley's outside diameter for its datum diameter.
