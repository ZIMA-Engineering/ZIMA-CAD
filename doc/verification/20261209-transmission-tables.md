# Transmission reference tables

Verified on Windows on 2026-12-09, following motor commit `ace43dfec`.
This changes factory HTML/metadata and its generators, not a native document
format or a Part/Assembly modeling algorithm.

## Result

The engineering tables now have a top-level **Transmissions** category containing
**Gears**, **V-belt pulleys** and **Flat-belt pulleys**, with all five localized
directory labels, page texts and an original category icon. Shafts and Splines
retains its existing physical directory name and no longer contains Gears.
The original import catalogue maps the historical source location to the new
destination so a future import does not recreate the retired gear directory.

The V-pulley page provides nominal SPZ/SPA/SPB/SPC dimensions, the 34/38-degree
threshold, minimum datum diameters, an original dimensioned groove schematic
and derived width/diameter equations. The flat-pulley page provides reference
crown heights, a dimensioned crown/open-belt schematic and ideal kinematic
relations. The source conventions and limitations are recorded in the
[development provenance](../development/20261209-v-pulley-inputs.md).
End-user transmission pages omit source-link controls as requested.

## Preservation and mathematical checks

- Compared all 37 pre-move page definitions against `ace43dfec`, allowing only
  the gear path relocation. All IDs, rows, sections, notes and source assignments
  match. All 15 moved native directory identities remain unchanged.
- All 117 moved non-HTML/non-metadata assets are byte-identical. All original
  source-cell tables, source hashes and calculation-correction records remain
  present across the split shaft/gear datasets. Historical source paths remain
  unchanged in provenance records.
- The 25 Python tests passed, including original gear and shaft equations,
  retained source reconstruction, 43 diametral-pitch rows, 27 chord rows,
  159 span rows, 225 torque values, all 80 archived source records and the new
  nominal groove/crown checks. Exact SVG tangent orthogonality and circle radii
  are checked independently; open-belt length agrees with tangent-plus-arc length.
- All internal links/assets in the regenerated shaft, gear and transmission
  pages resolve. A separate import fixture verifies links in both directions
  across the moved categories and unchanged source-derived identity.
- Generator checks pass for 40 directories and 185 localized HTML files,
  two pulley SVGs, all 19 category logos and 25 stock icons. The 53-row native
  spline catalogue remains synchronized and unchanged.
- The full reference-layout test covers 302 visible topics. The old literal
  count of 293 was stale: the untouched `ace43dfec` datasets already contained
  300 topics. The relocation adds none; the two pulley pages account for 302.

## Native interface

Built `zima_file_manager_ui_tests` and ran `--transmission-tables` on a private
Windows desktop, without changing user-window focus or configuration. The final
run passed in **33.115 seconds**: four page/navigation cases, five languages,
and Light -> Dark -> Light on each page. Checks cover the three-child transmission
overview, five-child shaft overview, existing gear/shaft tables, native HTML,
localized content, company link, row highlighting, palette propagation without
reload and pulley image loading. The actual captured diagram background is
checked after a settled render frame in both themes.

Visual review of the first screenshots caught light diagram ink on an inherited
white image background in Dark mode. The SVG now paints a matching theme-aware
background; the final screenshots and pixel checks confirm readable diagrams.
Czech Dark flat-pulley and English Light V-pulley captures were visually reviewed.

Private evidence:

- `build/verification/transmission-tables-python.log`
- `build/verification/transmission-relocation-audit.json`
- `build/verification/transmission-tables-native-1209-final/results.json`
- `build/verification/transmission-tables-native-1209-final/workspace.log`
- `build/verification/transmission-tables-ui/` (20 language/theme captures)

The native GUI log contains Chromium shared-image mailbox diagnostics on the
private desktop; all assertions and captured pixels passed. Linux and physical
printing were not exercised for this change. The tables are reference material;
native pulley generation, strength calculation and a complete tolerance standard
are not claimed by this verification.
