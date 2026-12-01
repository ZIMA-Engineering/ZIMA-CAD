# Editable bending starter presets

## Scope and provenance

The editor can explicitly append 96 starter records: steel, stainless steel and
aluminum, 16 thicknesses from 0.3 to 15 mm, and two nominal V openings per
thickness. Existing records, names, calibrated values and preferred choices are
preserved. Repeated insertion is idempotent. Cancel leaves the catalogue intact;
OK uses the existing catalogue save path.

Opening choices follow the nominal opening list and V/thickness guidance in the
official Wilson Tool Air Bending Force Chart B332F (March 2019). They are estimates,
not a transcribed compatibility matrix or load-capacity calculation. The chart's
88-degree basis is not presented as calibrated 90-degree data. Ri = thickness and
K = 0.44 / 0.25 / 0.60 are explicitly identified as editable workshop defaults,
not manufacturer measurements. See [the design and sources](../SHEET_BENDING_TABLES.md).

## Verification

Windows Release, MSVC 14.51, Qt 6.11, OCCT 8.0.1. All passed:

- `zima_cpp_bending_tools_tests`: catalogue merge, existing preference/value
  preservation, repeated insertion, validation, native bending selection,
  persistence, bend notes and Sheet from Body contracts.
- `zima_cpp_bending_tools_ui_contract`: add twice, Cancel, add/save/reopen, the
  96-record count, preserved custom records, material K values, Ri, angle range,
  source note, picker selection, resizing, all five languages and both themes.
- `zima_cpp_translations_contract`: localization coverage and catalog validation.

The initial combined run passed 3/3 tests in 23.09 seconds. After widening headers
to their translated text and positioning note cursors at the beginning, the UI
contract passed again in 2.18 seconds. Czech dark and Russian light screenshots
were visually inspected; longer Russian columns use the existing horizontal
table scrollbar. Full notes remain available through the editable field tooltip.

Evidence is in `build/bending-presets-20261201/{tests,visual-tests}.log` and
`build/bending-tools-ui/editor-<language>-<theme>.png` (disposable local output).
The user's config.ini, bending-tools.json and engineering-index metadata hashes
match their pre-test receipt exactly. No native document schema or template was
changed. Signed Windows 2026120101 subsequently passed portable and public
acceptance; see [the release record](20261201-windows-0101-public.md), including
the user's later authorized removal of both local trial tools. Linux execution
remains unverified.
