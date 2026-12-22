# Engineering sections and protected Part sources

## Scope

The section generator reads the engineering table data and writes native Parts to
a staging directory. The 23 family documents cover 309 rows across plain bearings,
seals, KM locknuts, MB washers, hot and cold sheet, bars and tubes. Nine individual
rail documents use tangent lines and circular arcs. The origin is at the midpoint of
the foot on the end face. Change the extrusion length on a working copy. A nominal
area or mass in a table is independent of the CAD calculation. Railway section areas
differ from the published values by about 0.002%, crane sections by up to 0.9%.

The rows are selected sizes. Simplifications include nominal thread bores, unbent
washer tabs, plain bearing envelopes and representative seal lips. The elastomers
use example compound densities for mass. They do not define a constitutive law.
No service pressure, seal life, structural capacity or interchangeability is inferred.
The spline, knurl and welding drawings illustrate the adjacent conventions. Historical
tables retain their source qualifications. The public tables are manufacturer neutral.

## Working copies

The longest matching enabled File Manager source determines the Part policy.
A protected Part permits inspection and opening saved variants. Editing, saving and
writing a copy through document operations are blocked. Use File Manager to copy
into a writable project first. The Assembly owns occurrence selection, positioning
and the BOM variant grouping setting. Cold reopen resolves an existing variant
against the source family and preserves the native identities.

## Verification

Run `zima_engineering_families sections <stage>` and
`zima_engineering_families verify-sections config/lib/02-ENGINEERING-TABLES`.
The verification checked all 318 sizes, including regenerated solids and masses.
Regenerate the remaining, shaft and fastener JSON groups with
`tools/generate-reference-tables.py --data tools/data/<group>-tables.json`,
then repeat with `--check` and run `tools/test_reference_layout.py`.
The Windows tests cover native library writes, working copies, family selection,
Assembly replacement, Undo/Redo, cold reopen and BOM grouping. The positions
GUI test exercises read-only row actions and nested source rules.

## Engineering cross-checks

[Rail cross sections](https://rails.arcelormittal.com/ckeditor_assets/attachments/1154/general_rail_catalog_-_catalogo_general_carril_-arcelormittal.pdf),
[crane A45](https://online.ferona.cz/detail/47075/kolejnice-jerabova-a-45-din-536-1),
[KM locknuts](https://metalprom.hr/wp-content/uploads/katalozi/metalprom_katalog_2020.pdf#page=194),
[MB tab washers](https://david-dorfmueller.de/media/8b/ec/ed/1723209614/DIN%205406%20MB.pdf#page=1),
[round](https://online.ferona.cz/detail/47076/tyc-ocelova-kruhova-valcovana-za-tepla-en-10060-prumer-22),
[flat](https://online.ferona.cz/detail/28791/tyc-ocelova-plocha-valcovana-za-tepla-en-10058-rozmer-40x5),
[square](https://online.ferona.cz/detail/26226/tyc-ctvercova-valcovana-za-tepla-en-10059-rozmer-20),
[hexagon](https://uyarcelik.com/en/our-products/hot-rolled-steels/hot-rolled-hexagonal-steel/),
[drawn hexagon](https://online.ferona.cz/detail/27370/tyc-sestihranna-tazena-za-studena-en-iso-683-7-uchylka-h11-rozmer-41),
[structural tube](https://online.ferona.cz/detail/26784/trubka-podelne-svarovana-hladka-en-10219-prumer-48-3x2),
[seamless tube](https://online.ferona.cz/detail/42082/trubka-bezesva-pro-tlakova-zarizeni-en-10216-1-prumer-48-3x6-3),
[hot sheet](https://online.ferona.cz/detail/6170/plech-valcovany-za-tepla-en-10051-rozmer-10x1500x3000),
[cold sheet](https://online.ferona.cz/detail/6269/plech-valcovany-za-studena-k-tvareni-za-studena-en-10131-rozmer-1x1000x2000),
[O-rings](https://www.trelleborg.com/healthcare/-/media/tss-media-repository/healthcare-and-medical/pdfs/o_ring_gb_en.pdf),
[rod seals](https://hallite.com/global/digital_collateral/datasheets/english/rod_seals/hallite_t605.pdf#page=4),
[NBR](https://static1.squarespace.com/static/64ef4ae1dfc2660e64e821a1/t/654b5ebb0ca58b1d33ef8964/1699438267779/NBR%2B70%2B02.pdf#page=1),
[TPU](https://www.apsoparts.com/media/downloads/asset/std.lang.all/9-/01/TPU_93_29-01.pdf#page=1),
[EPDM](https://eriks.com/be/en/p/eriks/rubber-sheet-epdm-70-131304-10000x1400x1-5-10017114)
and [FKM](https://eriks.com/be/en/p/eriks/rubber-sheet-fpm-fkm-75-10000x1000x3-10017254).
