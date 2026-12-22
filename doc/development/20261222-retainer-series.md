# Engineering tables following Windows 2026122205

## Scope and compatibility

Use tag `ZIMA-CAD-2026122205` for the matching Linux build. The following
factory library work belongs to the next version. Native formats are unchanged.

The split pin directory keeps its ID and physical path. Its displayed standard
is ISO 1234. The two ČSN 02 1781 tables are separate historical references.
The previous 3.2 mm prototype is a byte-identical native test fixture at
`cpp/tests/fixtures/retainers/2026122205.prtz`. Existing project copies retain
their own identities and their shared shaft dimension. The new templates
have new IDs. Replacing a prototype is a deliberate project operation.
Direct filesystem links to the old factory filenames can require relinking.
The two padded linchpin filenames keep their original native IDs.

## Design basis

The [ISO 1234:1997 record](https://www.iso.org/standard/20000.html) and
[table preview](https://preview.sist.si/sist-preview/20000/20c8379e049642bc9694ccddf451fad5/ISO-1234-1997.pdf)
identify the dimension definitions and commercial length ranges. The sixteen
nominals in `tools/data/split-pins.json` cover 175 combinations. The diagrams
use d₀ as the nominal hole designation and d for the selected free diameter.
The short leg's actual length is the Family length. Each length has a straight
and a wrapped state. Each state stores its own assembly shaft diameter in
a single YZ sketch circle. The generic starts wrapped. Its shaft diameter
defaults to 0.625 times the length, rounded to one decimal place.

The flat face gap, the choice of free diameter, runout and wrap around the
shaft are construction choices. The two half-round legs preserve developed
length at their section centroids. The lower and upper diameter guards are
geometric limits of this construction. They are independent of the ISO size
limits. The Part has no auxiliary line representing length.

The [DIN 11023 record](https://www.dinmedia.de/en/standard/din-11023/547263)
identifies the linchpin group. The four sizes retain the library's two-body
rigid approximation with closed and open states. The [DIN 11024 record](https://www.dinmedia.de/en/standard/din-11024/504924)
identifies the spring clip group. The existing dimensional series for the
single and double forms is retained. The double eye uses two inclined
semicircles tangent to the pin and return path. The unloaded arch uses the
lower shaft size. Opening force, contact and springback are outside the model.

The historical sources cover [grooved-pin clips](https://www.normservis.cz/download/view/csn/02/00383/00383_nahled.pdf),
[wire rings](https://www.normservis.cz/download/view/csn/02/00379/00379_nahled.pdf),
[shaft plates](https://www.normservis.cz/download/view/csn/02/00336/00336_nahled.pdf)
and [pin keepers](https://www.normservis.cz/download/view/csn/02/00335/00335_nahled.pdf).
The clip blends are illustrative. Wire rings above D = 18 mm use a schematic
opening of four wire diameters. The plates model one or two screws. The
unclear D = 70 mass entry is preserved in the archive and omitted in the
display table. The original t = 40 mass remains flagged. At 7850 kg/m³ the
model masses for these two examples are 0.215722381 kg and 0.042106046 kg.
S235JR provides a common CAD density reference only. The material and the
profile approximations do not specify springs for manufacture. These
checks do not establish conformity to the complete standards.

## Verification on Windows

- 606 installed files across 11 groups. Each saved result passed BRep,
  solid count, mass and bounding box checks before and after explicit regeneration.
- 175 straight split pins and 16 generics. All 350 states passed the volume
  and envelope checks. Four ordinary linchpins and four generics have two solids each.
- Six further series provide 102 individual Parts and six Family Tables.
  Volume checks use independent wire lengths or section areas. Select a size
  through its Family row, which also activates the matching feature set.
- The other 299 retaining ring files and their six Family Tables remain in place.
- The native pin test reads the prototype, edits the new bent 3.2 × 32 member
  from Ø20 through Ø22 to Ø18 while retaining Ø25 on 3.2 × 40, checks Undo,
  Redo, rejection of Ø30, save/reopen, Assembly replacement and BOM grouping.
- A separate Windows GUI probe double-clicked the shaft sketch and its
  diameter on a project copy of the new 3.2 × 32 generic. It entered 24,
  16 and 22 mm in succession. Regenerate and Save followed by native readback
  gave symmetric half-lengths of 12, 8 and 11 mm. Inspecting the sketch left
  the document revision unchanged.
- The File Manager catalogue, translations, native engineering metadata and
  Family Table tests passed. Seven languages, 77 HTML pages and 903 local
  links were checked. The library PNGs are native shaded views. The original
  SVGs use the catalogue profiles with a nominal first dimension offset of
  8 mm at 60 mm print height. The screen scales the diagrams with the window.

Build the optional `zima_engineering_families` target. Run commands from the
repository root with fresh external staging paths for generation. The
`split`, `linch` and `retainers` modes create fresh document identities.
Never copy the output over an existing user's working models.

```text
python tools/retainer_catalogue.py <manifest.json>
zima_engineering_families verify-retainers <manifest.json> <retainers-root>
zima_engineering_families verify-split <retainers-root>/01-SPLIT
zima_engineering_families retainer-bounds <retainers-root>
python tools/verify-retainers.py
python tools/verify-ring-library.py
python tools/verify-pin-key-filenames.py
python tools/verify-standard-profiles.py
python tools/generate-reference-tables.py --data tools/data/remaining-tables.json --check
python tools/test_reference_layout.py
```

For a single staged series, redirect its `retainer-bounds` output to UTF-8
JSON lines. Pass the staged folder, native CLI and report to
`tools/render-retainers.py`. Use `tools/retainer_views.py` to refresh SVGs.
