# Material properties and exchange

The Material Manager and the individual library editor share the CSV / JSON
menu. Import opens one unsaved draft. Use Save As to create a new MATZ file.
Export reads the pending table, keeps the source and only creates a new file
in a writable directory. Mechanical rows can also be added to an existing
draft. User-authored descriptions and the original stress limits stay intact.

JSON contains a properties array. Each object has a unique string key, a
string value, an optional unit and optional descriptions keyed by language.
CSV uses UTF-8 and the columns property, value, unit, then description.cs,
description.en and other present languages. The writer emits a BOM, comma
separators and quoted fields with doubled quotes. Input also accepts a
semicolon delimiter. Use text columns to preserve scientific notation, names
and significant zeros. Only import trusted files into spreadsheet software.
Each format carries MATERIAL_NAME. Values use a decimal point.

```json
{"properties":[{"key":"MATERIAL_NAME","value":"Test"},{"key":"YIELD_STRENGTH","value":"235","unit":"MPa","descriptions":{"en":"ReH minimum"}}]}
```

| Key | Meaning |
| --- | --- |
| YIELD_STRENGTH | Re in MPa by default, ReH if specified by the source |
| PROOF_STRENGTH_0_2 | Rp0.2 in MPa by default |
| TENSILE_STRENGTH | Rm in MPa by default |
| ELONGATION_PERCENT | A after fracture in percent, e.g. 26 means 26% |
| ELONGATION_GAUGE_LENGTH | Original gauge length or formula |
| FATIGUE_LIMIT | Fatigue limit in MPa by default |
| FATIGUE_CONDITIONS | Loading mode, stress ratio, cycle count and surface condition |

These are optional custom properties in the existing native format. Percent
is explicit in the key and label, with the native unit left empty. Missing
data stays blank. No fatigue test result is inferred from tensile strength.
The values do not automatically change design allowables or FEM inputs.

The four structural steel entries record longitudinal minima for rolled
sections with nominal thickness from 3 to 16 mm, at room temperature, per
EN 10025-2:2019 Table 6. The maximum tensile strength is in the description.
The elongation uses L₀ = 5.65 √S₀. Check grade, section, thickness, direction
and actual delivery condition before engineering use. Sources include the
[section tables](https://emsteel.com/pdf/2025/05/heavy-section.pdf#page=55)
and [steel assortment](https://unionocel.cz/files/downloads/download11/229-uo-katalogsortimenten2020.pdf#page=7).

Windows checks covered both exchanges for 68 bundled materials, invalid rows,
JSON duplicate keys, Unicode and quoted text, the localized manager and new
material save/reopen. Linux and interactive spreadsheet software remain untested.
