# Native stock section verification

## Scope and authored geometry

The requested extension contains 418 nominal catalogue sizes: IPE 18, IPN 15,
HEA 22, HEB 22, HEM 5, UPN 19, UPE 10, T 10, unequal angles 46, SHS 76 and
RHS 175. The existing 32 equal angles remain separate. Default length is
1000 mm, editable through `L`; material is S235 with density 7850 kg/m3.
Filenames retain their initial dimensions. Native Bodies, extrusion features
and owned Sketches use English authored names. Parameter and browser labels
are localized in all five application languages.

I and H sections are centered at their centroid. Channels have their outside
web on Y and flanges extending into +X. T sections are symmetric about Y,
with the outside flange edge on X and the web extending into +Y. Angles retain
the outside-corner origin. Every section exposes its actual longitudinal
centroid axis. SHS/RHS use one centered outer Sketch and inward thin extrusion.
Nominal root/toe radii and tapered flange equations are explicit authoring
parameters, not display-tessellation approximations.

Reviewed dimensions and per-row primary-source URLs are in
`tools/data/stock-sections.json`. EN 10365, EN 10055, EN 10056-1 and EN 10219-2
are used as applicable; no ISO equivalence is invented. Hollow nominal
section-property radii follow the [Steel for Life convention](https://www.steelforlifebluebook.co.uk/explanatory-notes/ec3-ukna/properties),
with the actual product subject to manufacturing tolerances. Five contradictory
catalogue rows are retained as withheld candidates. Other missing/misclassified
rows have explicit review notes. Incorrect catalogue area/mass fields are not
copied into calculated model properties.

## Completed native matrix

Evidence is under `build/verification/stock-profiles-20261205`.

| Check | Coverage | Result |
| --- | --- | --- |
| Native authoring, explicit regeneration, save/reopen | 418 sizes, `all-models-v3` | Pass |
| Independent rounded-outline area, first moments, volume and mass | Every size and parameter edit | Pass |
| Parameter changes and return to nominal | 4868 edits, including L=250/1250 and both directions for every section parameter | Pass |
| Native unlocked point movement | 1254 successive drags | Pass |
| Relations restoring nominal geometry | Every size after manual movement | Pass |
| Fully locked point rejection without document change | 418 sizes | Pass |
| Undo/Redo, save/reopen and stable centroid references | 418 sizes, `all-edits-v3` | Pass |
| Actual analytic hollow surfaces | 251 SHS/RHS, `hollow-surfaces-v1` | Pass |

The hollow support check independently verifies four outer and four inner
cylinders, their radii, common corner centers and longitudinal axes, plus the
eight wall planes at the required outer/inner coordinates. It reads persisted
analytic surfaces rather than inferring radius or thickness from triangles.

The first representative authoring run found an authoring-script defect:
absolute coordinate values moved negative-side vertices across the origin on
regeneration. Signed coordinate drivers fix it. The original failing evidence
is retained. A subsequent edit-test failure was a fixture assumption about
Save As: it writes an independent copy and intentionally leaves the source tab
dirty. The verifier now discards only that private tab after saving the copy.
All original input hashes are unchanged.

## GUI matrix and current publication gate

The new test-only `stock_section_ui_verification.inc` loads isolated copies,
uses actual View mouse events, checks actual native points, and exercises every
non-origin vertex three times, Undo/Redo and the native inline coordinate/radius
editors. It repeats in light/dark themes with unlocked and fully locked driving
dimensions. Relations are removed only from these disposable copies to permit
manual Sketch editing independently of the already verified stock regeneration.

The initial UPE mismatch was an oracle error: a Point-on-axis constraint must
project the floating camera ray onto the exact authored axis. Subsequent runs
passed IPE, HEA, HEB, HEM, UPE, IPN, UPN 30, T, UA, SHS and RHS representatives.
Stronger picker assertions then exposed retained confirmed selection in the
fixture; RMB correctly opens its context menu instead of cycling candidates.
Each independent drag now clears selection and verifies the offered point.

UPN 320 rejected the initial 18-pixel drag because its approximately 5.73/4.01 mm
movement consumed the toe-fillet side. Independent rounded-outline equations
confirm that rejection; it is not evidence of failed legal manipulation.
The revised fixture zooms into each vertex and uses +/-0.1/0.07 mm movements,
with 210 independently valid signed targets across the 12 representatives.
The complete revised GUI matrix now passes: 12 representatives, 48 theme/lock
cases and 1,260 actual mouse drags (`gui-v7-all`). Each case also passes signed
coordinate and radius edits, Undo/Redo and native reopening. No Sketch solver
tolerance or product selection behavior was changed for these fixture defects.

The authored matrix uses native supports and driving coordinate/radius
dimensions with zero remaining geometric DOF. External supports, other dimension
kinds and deliberate underconstrained authoring are not introduced by these
assets. The checks do not claim new coverage of those unrelated solver modes.

## Engineering tables and illustrations

Seven pages contain the reviewed rows, standards, nominal dimensions, calculated
section areas and mass per metre. Eleven original vector diagrams show axes,
centroid G, section dimensions/radii and editable length L. Hollow diagrams also
label the inner radius. All eleven revised diagrams were visually inspected.

The shared renderer generated 285 localized pages across the existing dataset.
The affected semi-finished subtree passed 85 page/language combinations at
both 1100 and 700 px, including light/dark row selection, image loading and
layout checks (`table-render-v2.log`, `table-render-700.log`). The then-combined
I/H page used the existing wrapping side-by-side figure layout; all five languages passed
again at both widths (`table-i-wrap-1100.log`, `table-i-wrap-700.log`), and the
new wide Czech layout was visually inspected.

## Factory installation

All 418 verified files are installed in the corresponding semi-finished library
directories. Every installed hash matches its native authoring, parameter-edit
and applicable hollow-surface receipts. The installation gate also checks all
48 GUI reports, English authored names, five-language names, S235/density,
nonzero published mass and case-insensitive filename uniqueness against all
1,118 preceding engineering Parts. `installation.json` records every file/hash.
The maximum mass-parameter rounding is 0.000494227 kg, below its 0.001 kg display
step. Together with the previously verified 32 equal angles, the new stock set
contains 450 editable Parts.

Five fresh related native gates pass: Shell identity, Shell commands, FORM
definitions, FORM commands and profile centerlines (`native-related-contracts.log`).
Their 92.13-second suite duration is correctness evidence, not interaction timing.
The native test linker attempted redundant Qt DLL copying while the stock GUI
held those files open. All 224 candidate DLL hashes were subsequently verified
against the preceding accepted runtime (`runtime-dll-check.json`); the inputs
were unchanged. No public release follows from this record. Linux GUI execution
remains unverified.

Five final UI/catalog gates also pass: property-dialog layout, translation
catalogues, FORM topology, creation from the millimetre start templates and
Surface-from-Body source selection (`final-ui-contracts.log`, 244.61 s total).
These are finite correctness checks, not per-command performance measurements.

## Stock family navigation and outline symbols

The user's subsequent navigation request is implemented without changing the
native models. Angles now contain equal/unequal children, U sections contain
UPN/UPE children, I sections contain separate IPN/IPE/HEA/HEB/HEM children, and
Hollow sections contain SHS/RHS children. `99-WEIGHTS` is last. Physical folder
names are English; directory labels remain available in all five languages.
Each I/H family has its own dimension table and illustration. Group folders use
ordinary native directory navigation rather than an intermediate HTML page.

All 25 stock categories have original line-art `0000-index/logo-text.svg`
symbols using the existing native logo-and-text presentation. Both 64 px and
24 px examples were visually inspected in light and dark themes. Sheet stock
uses an isosceles trapezoid with a thin front edge, explicitly accepted by the
user; section families use recognizable cross-sections.
The shared category generator owns these assets and checks complete coverage.

Evidence is in `build/verification/stock-layout-20261206`:

- `relocation.json` records all 450 native hashes and old/new paths. All hashes
  are unchanged; 440 files moved and the ten T sections stayed in place.
- `validation.json` verifies 26 unique directory identities including the root,
  all five labels, 105 HTML pages and their local links, and the reviewed source
  import mapping. Existing leaf identities are preserved. The maximum portable
  package path is 139 characters under the standard package prefix.
- `render.log` and `layout-700.log` pass all 105 page/language combinations at
  1100 and 700 px, including light/dark selection, images and printed headers.
- `file-manager-branding.log` passes the existing native branding/navigation
  contract in five languages (7.52 s); this is the shared control test, not a
  claim of manually clicking all stock directories in the running application.
- Category-logo/reference-table generation checks and all four source-import
  tests pass. Unrelated table definitions and their order are unchanged.

The stock table and equal-angle generators use the new paths. Original import
catalog entries also map into the grouped directories. No modeling algorithm,
Sketch constraint, native format or application UI string changed in this
navigation update. This asset change does not constitute a new Windows release.

## Sortable filenames, shared metadata and native thumbnails

The subsequent filename pass pads size integers to three digits for SHS, RHS,
IPN, IPE, UPN, UPE and T (for example `SHS-EN10219-2-040x040x003-L1000.prtz`).
Decimal thicknesses and standards are preserved. Only filenames change; all
450 native file hashes remain identical. `filename-metadata.json` records the
269 renames and all hashes. The stock source dataset uses the same filenames.

The root publishes the existing CAD parameters `name`, `standard`, `stock`,
`material`, `quantity` and `mass` with five-language headings. Child directories
reuse the root through the existing `IncludeParameters` mechanism. Their values
come from each native Part, including nonzero published mass and localized names.
`tools/prepare-stock-library-metadata.py --check` passes after generation.

`tools/render-stock-library.py` rendered all 450 thumbnails from the saved native
geometry through the existing Drawing image exporter. It changes only the camera,
not the extrusion length or source Part. Each 320×240 PNG and source hash is
recorded in `thumbnails/manifest.json`; all source bytes are unchanged. Metadata
now points at every generated thumbnail. `audit-stock-assets.py` independently
checks all 450 source/image hashes, links and six metadata columns. The native
thumbnail contact sheet (`thumbnail-families.png`) was visually inspected for
all twelve profile families, including both hollow-section types.

The public HTML wording and source footers no longer name Ferona, as requested.
Internal dimension provenance is retained in the authoring dataset. The 105-page
render gate passed again (`render-no-supplier-footer.log`).

The actual native File Manager GUI gate now passes in all five languages:
76 SHS rows, six inherited CAD columns and a displayed 320x240 thumbnail.
The combined stock/material gate passed in 9.64 s; evidence is in
`build/verification/textures-20261206/tests-v7-details.log`. The fixture uses
private layout settings and explicitly includes both stock and material sources.

## Post-format release audit (2026-12-07)

The native format conversion changed file modification times. The stock index
was refreshed and independently compared: exactly 450 `Files/ModifiedUtc` values
changed; all other indexed values and all 450 native model bytes were unchanged
by that refresh. The metadata check passes. Category metadata key order was then
normalized by the existing logo generator, preserving every parsed value and
every SVG byte. All 18 category logos, 25 stock symbols and five-language labels
pass its check; the four engineering-table import tests also pass.

Thumbnail provenance is checked through the native conversion rather than
pretending that the old file hashes still match. For all 450 models, the original
render-source hash equals the verified conversion input, the installed model
hash equals the conversion output, and native readback is verified. Every PNG
still matches its original render hash; thumbnail links and all six CAD metadata
columns pass. Evidence: `build/verification/release-stock-post-format.json`,
`release-stock-metadata-refresh-v1.json` and `release-stock-metadata-diff-v1.json`.
No image was regenerated or substituted, and no UI text changed.
