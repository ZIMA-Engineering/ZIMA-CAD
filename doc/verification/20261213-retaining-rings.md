# Retaining ring catalogue verification

Windows x64, 13 December 2026. All 164 historical ČSN entries and 129
selected DIN sizes have distinct native Part documents. Each reference page
uses the same symbols for both series. The two tables remain separate.

| Family | Selected DIN sizes | Historical ČSN sizes | Size used for stock |
| --- | ---: | ---: | --- |
| External circlips | [DIN 471](https://www.dinmedia.de/en/standard/din-471/399916408) · 58 | 02 2930 · 76 | Shaft diameter |
| Internal circlips | [DIN 472](https://www.dinmedia.de/en/standard/din-472/399918034) · 54 | 02 2931 · 77 | Bore diameter |
| E-clips | [DIN 6799](https://www.dinmedia.de/en/standard/din-6799/399915336) · 17 | 02 2929 · 11 | Groove diameter |

DIN Media identifies the May 2026 editions. No direct ISO replacement was
verified. The dimensions are reference data from the historical library and
catalogues, including the [external](https://www.roymech.co.uk/Useful_Tables/Circlips/Circlips_External.html)
and [internal](https://www.roymech.co.uk/Useful_Tables/Circlips/Circlips_Internal.html)
circlip charts and the [E-clip chart](https://www.fasteners.eu/standards/din/6799/).
Coverage is selective. Verify fits, material, load capacity and substitution
with the supplier and applicable standard before manufacture.

## Historical entries

The archived inputs remain unchanged. The displayed historical rows mark four
provisional corrections with asterisks and show the original values above the
table. These comparisons do not establish ČSN and DIN interchangeability.

* A 175 mm shaft previously had a zero-depth groove. The reference model
  uses a [170 mm groove](https://herrajesdelponiente.es/wp-content/uploads/2023/05/FC-D471E.pdf#page=3).
  For the 200 mm shaft the old free bore of 195.5 mm exceeded the 195 mm
  groove. The [comparison size](https://www.skobo.de/files/content/Sicherungselemente/DIN-471.pdf#page=2)
  has a 190.5 mm free bore.
* For 21 and 22 mm bores the historical 1.2 mm thickness exceeded the minimum
  groove width of 1.1 mm. Both rows use the [1 mm comparison thickness](https://www.fasteners.eu/standards/din/472/).
* The E-clip illustration uses d₁ for the shaft, d₂ for the groove and D for
  the outside diameter. The historical table labels these d₃, d₁ and d₂
  respectively. The ambiguous historical groove-width allowance is omitted.

## Models and checks

The XY origin is the centre of the seated ring. The groove diameter defines
the concentric contact arcs. A symmetric extrusion uses half the thickness on
each side of XY. Split clearance, eccentricity, lug blends and E-clip reliefs
are representative. The model describes the installed shape without
simulating elastic deformation. The BOM mass comes from the model volume
and spring steel density of 7.85 × 10⁻⁶ kg/mm³. Historical tabulated masses
are separate reference values.

1. `tools/generate-ring-library.py --cli <native-cli> --stage <fresh-directory>`
   authors the Parts and thumbnails. Optional `--series` selects a single
   series. Use a separate directory for each run. All 293 profiles had zero
   remaining degrees of freedom and maximum residual below 10⁻⁸. Each Part
   passed two regeneration, save and reopen cycles without calculation errors.
2. An independent signed boundary integral includes the arc segments and
   subtracts both plier holes where applicable. Compare area times thickness
   against native volume with tolerance max(10⁻⁷ mm³, 10⁻⁸ × volume).
   The largest observed absolute difference was below 1.1 × 10⁻¹⁰ mm³.
   The native Drawing exporter produced a 320 × 240 shaded PNG for each Part.
   Rendering preserved each saved Part's SHA-256 digest.
3. `tools/draw-ring-library.py <diagrams>` writes the three SVG schematics.
   The matching JPEGs were rendered using Qt SVG at twice the native image
   size on white at quality 95 with the suffix `.svg.jpg`. The one-time
   `tools/install-ring-library.py --stage <stage> --diagrams <diagrams>`
   accepts repeated stage arguments and rejects existing Part names. Keep
   installed document identities when maintaining the catalogue.
4. `tools/ring-tables.py` refreshes the 21 HTML pages independently.
   `tools/verify-ring-library.py` checks the installed variants, illustrations,
   thumbnails, metadata, translations, stock and mass. All 293 installed
   Part and thumbnail pairs matched the staged hashes.
5. The native `zima_cpp_pin_library_tests` check covers two occurrences of
   one example from every ring series and each existing pin family. The BOM
   kept all six ring sources distinct, including identical nominal stock
   across different standards, and retained seven localized names.
6. All 21 pages passed local browser checks for illustrations, language
   navigation, row counts, selection and narrow layouts. Scrolling preserved
   the headers in all seven languages. All nine reference datasets passed
   generation checks and the five layout tests passed. Repeating the legacy
   generator required no writes to the native catalogues.

Linux runtime verification remains pending.
