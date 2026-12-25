# Configurable material and purchasing choices

Design proposal. The reference tables already let a reader inspect grades for a size. Choosing a grade in HTML changes only the displayed selection. Document palettes, occurrence choices and new Start Part definitions are deferred pending format agreement.

## Authoring a parameter

Give a parameter a stable key, its own display labels, a value type, a source and an optional default key. Let the author choose a literal, a user-defined list, a lookup table with multiple outputs, the Part's material palette, or a relation. A user can name a selector freely. A label such as “Material” never establishes a dependency by itself.

For example, add a parameter, choose the Part palette as its source and select S235JR as the default. On first use, resolve that key and show a dropdown. Keep an explicit choice on rename, translation, reordering and regeneration. Adding or removing a row cannot silently change the selection. Reject duplicate keys, incompatible value types and cycles. Each output has one writer. Make expression outputs read-only while their source is active. Support inspection of the driving row.

The existing relation inputs include `material.name`, `material.condition` and `model.mass`. Preserve existing `material = material.name` and `mass = model.mass` expressions. An explicit binding may drive the physical material through a separate selector. Reading a material name from a relation must never drive that same choice back into the model. Recalculate dependent values in order and expose errors for unresolved data.

## Start Parts and Bodies

Proposed millimetre and inch Start Parts share the following palette and **Přidat z knihovny…**. Keep **S235JR** as the default. Each library import embeds a snapshot of its properties, descriptions and units in the native Part, with a stable identity independent of its path. Refreshing from the library is explicit.

| Family | Proposed entries |
|---|---|
| Steel | S235JR, S355J2, C45 |
| Stainless | 1.4301, 1.4404 |
| Aluminium | EN AW-5754 H22, EN AW-6082 T6 |
| Copper alloys and copper | CuSn12, Cu-ETP / CW004A, CuZn39Pb3 / CW614N |
| Cast iron | EN-GJL-250 |
| Polymers | POM-C, unfilled PA6, PE-UHMW 1000 |

Twelve matching library definitions were found. Source and validate C45 and unfilled PA6 before shipping the remaining entries. PA66 and glass-filled PA6-GF30 are distinct materials. Check density and unit conversion against each template's actual unit system.

A material-bearing Body may inherit the Part choice or select a specific entry. Preserve the existing restrictions on Boolean operands, their indirect dependencies and derived copies. See [Body materials](20261224-welds-and-body-materials.md). Prevent deletion of a referenced entry without an explicit replacement. Derive mass from actual contributing volumes and effective densities. Keep the purchasing description distinct from physical data.

## Purchased components

Example only. The author can define a single selector called **Provedení** with two outputs and an optional physical material key. Each allowed row is intentional. Avoid automatic combinations of unrelated finish and strength lists.

| User choice | Class | Finish |
|---|---|---|
| 8.8 – Zn | 8.8 | Zn |
| 8.8 – bez PÚ | 8.8 | bez PÚ |
| 10.9 – bez PÚ | 10.9 | bez PÚ |

Use short labels for purchasing. Preserve the precise specification separately when known. A short “Zn” label alone cannot determine a coating system. Treat product geometry, mechanical properties and coatings separately. Compare [ISO 4018](https://www.iso.org/standard/72581.html), [ISO 898-1](https://www.iso.org/standard/60610.html), [ISO 4042](https://www.iso.org/standard/77913.html) and [ISO 10683](https://www.iso.org/standard/70609.html) within their own scopes. Validate each actual product separately. These sample rows make no claim of conformity or availability. A 10.9 library material still needs verification.

A proposed Assembly occurrence override refers to a stable allowed row and leaves the shared source Part unchanged. Different classes or finishes produce separate BOM lines even for identical geometry. A physical material override also affects occurrence mass. Use the same selection and typed output rules for Family Tables. Reopening must preserve explicit overrides and flag unavailable keys.

The initial fastener inventory counted 1,025 selectable Parts and 62 reference Parts under index folders. The 392 screws include 239 class 8.8, 46 class 4.6, 77 class 5.8, 22 class 4.8 and eight stainless examples. The remaining items are 407 nuts and 226 washers. All 1,025 have mass relations. Only three already read their material name through a relation. Preserve the five locally edited Parts. Start with disposable samples from each family.

## Size and grade evidence

The [450 section records](20261225-stock-materials.md) link each section to size-specific supplier evidence. For an international cross-check see [ArcelorMittal sections](https://sections.arcelormittal.com/News_and_media/News/5968/5728/EN) and [SSAB hollow sections](https://www.ssab.com/en/brands-and-products/ssab-domex/product-offer/tube-355-j2h). The remaining 22 factory documents are represented below. A family-level example cannot establish a grade for every section size. Store the source, product form, size, material specification, delivery condition and finish separately.

| Factory group | Sample or family reference | Candidate designations |
|---|---|---|
| Hot and cold sheet | [3 × 1500 × 3000](https://online.ferona.cz/detail/39592/plech-valcovany-za-tepla-en-10051-rozmer-3x1500x3000), [2.5 × 1000 × 2000](https://online.ferona.cz/detail/6303/plech-valcovany-za-studena-k-tvareni-za-studena-en-10131-rozmer-2-5x1000x2000) | S235JR+N, S235JRC+N, S355MC / DC01-A-m |
| Hot and drawn round bar | [32](https://online.ferona.cz/detail/44274/tyc-ocelova-kruhova-valcovana-za-tepla-en-10060-prumer-32), [45 h9](https://online.ferona.cz/detail/44450/tyc-kruhova-tazena-za-studena-en-iso-683-7-uchylka-h9-prumer-45) | C45, S355J2, C60 / C45+C, 11SMn30+C |
| Hot and drawn square bar | [20](https://online.ferona.cz/detail/26226/tyc-ctvercova-valcovana-za-tepla-en-10059-rozmer-20), [100 h11](https://online.ferona.cz/detail/42399/tyc-ctvercova-tazena-za-studena-en-iso-683-7-uchylka-h11-rozmer-100) | S235JR, C45 / S235B+C |
| Hot and drawn flat bar | [40 × 5](https://online.ferona.cz/detail/28791/tyc-ocelova-plocha-valcovana-za-tepla-en-10058-rozmer-40x5), [12 × 5 h11](https://online.ferona.cz/detail/5602/tyc-plocha-tazena-za-studena-en-iso-683-7-uchylka-h11-rozmer-12x5) | S235JR, S355J2 / S235B+C |
| Hot and drawn hexagon | [EN 10061 family](https://www.ar-profilstahl.de/en/products/bar-steel/), [8 h11](https://online.ferona.cz/detail/24525/tyc-sestihranna-tazena-za-studena-en-iso-683-7-uchylka-h11-rozmer-8) | S235JR or S355J2 with delivery condition / 11SMn30+C |
| Circular hollow section | [42.4 × 4](https://online.ferona.cz/detail/40844/trubka-podelne-svarovana-hladka-en-10219-prumer-42-4x4) | S235JRH |
| Seamless and welded pressure tubes | [63.5 × 10](https://online.ferona.cz/detail/42229/trubka-bezesva-pro-tlakova-zarizeni-en-10216-1-prumer-63-5x10), [welded family only](https://www.carbonsteel.marcegaglia.com/wp-content/uploads/2022/06/MMCS-Welded-Tubes-Price-List-Rev11.pdf#page=15) | P235TR2 / P235TR1 |
| Two rail sections | [49E1](https://railway-systems-shop.voestalpine.com/en_GB/p/rail-bar-49e1-r260-per-mm/6344/), [60E1](https://railway-systems-shop.voestalpine.com/en_GB/page/2360/rails/) | R260 / R260 and R260Mn |
| Seven crane rail sections | [A45 through A150](https://rails.arcelormittal.com/profiles/crane-rails/european-standards/), [family grades](https://ozkansteel.com/en/products/crane-rails) | 70, 90, 110 Cr-V subject to confirmation for each size |

## Compatibility gate

Before changes to native persistence, agree the scope of Part palettes, Body references, parameter sources, Assembly occurrence keys and the treatment of existing versions from v9. Inventory native Parts, shared library formats, both Start Parts, Assemblies, dependent Drawings and the protected `ZE0176-TOYOTA-G92K1X` project. That exact project path was unavailable during the review. Do not substitute similarly named data. Require a verified recoverable backup before replacing production originals.

On copies, migrate single materials and overrides without losing explicit names, properties, units, relations or IDs. Verify old and new save/reopen, Regenerate, Undo/Redo, cancel, identical OK, lost library paths, key deletion, mixed Body mass, two occurrences with different choices, BOM grouping and multilingual labels. Check supported platforms and measure open, switching, commit and regeneration before any library-wide migration.
