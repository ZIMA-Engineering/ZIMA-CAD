# Wood, OSB and polystyrene material library

The added `.matz` files use the existing material format. The existing 53 factory
materials are unchanged. The new entries supply density for physical mass
estimation; no isotropic elastic constants, strengths or sheet-metal defaults
are invented for wood, composite panels or foams.

## Reviewed values

| Entry | Density, kg/m³ | Condition and source |
| --- | ---: | --- |
| Norway spruce | 440 | 12% moisture, Swedish Wood |
| Scots pine | 470 | 12% moisture, Swedish Wood |
| European oak | 710 | Air dry, 12–15% moisture, LWF table 1 |
| European beech | 710 | 12% moisture, CIRAD atlas, printed page 168 |
| OSB/3 | 600 | Explicit reference density; EGGER declares at least 600, not a universal mean |
| EPS | 15, 20, 25, 30 | Selected bulk densities represented by Austrotherm's white-EPS declarations |
| XPS | 30, 37 | Approximate bulk densities in Austrotherm's 2026 technical table |

Density conditions and limitations are included in each material's localized
property descriptions. `rho` in foam filenames denotes density, never the
compressive-strength designation. Foam and OSB values must be adjusted when the
actual supplied product differs. Wood density varies with species, moisture and
individual stock. These entries do not assert a structural design grade.

Primary references reviewed on 2026-12-06:

- [Swedish Wood: properties of softwood](https://www.swedishwood.com/wood-facts/about-wood/from-log-to-plank/properties-of-softwood/).
- [Bavarian LWF: spruce and comparison species](https://lwf.bayern.de/forsttechnik-holz/holzverwendung/172486/index.php).
- [CIRAD Tropical Timber Atlas, hosted by CITES](https://cites.org/sites/default/files/timber_id_materials/files/E-TMT-SDP-010-12-R1-M-Tropical%20Timber%20Atlas.pdf).
- [EGGER OSB/3](https://www.egger.com/en/building/range/products/osb3).
- [Austrotherm environmental declarations](https://www.austrotherm.at/downloads/umwelt-und-nachhaltigkeitsdokumente).
- [Austrotherm 2026 technical catalogue](https://www.austrotherm.at/fileadmin/user_upload/Austrotherm_AT_Preisliste_2026_web.pdf).

## Implementation and verification

`tools/prepare-wood-polystyrene-materials.py` authors eleven native materials and
four directory metadata records with Czech, English, German, French and Russian
labels. Material names remain authored English identifiers, as in the existing
library; property descriptions are localized. OSB is under wood-based panels,
separate from solid timber. EPS and XPS are under Plastics / Polystyrenes.

The generator and the shared localization checker pass for all 64 factory
materials. The native material-library gate has been extended to check these
densities, conversion to native kg/mm³, roundtrip preservation and absence of
unsupported mechanical properties. The native gate passed in 0.54 seconds
(`build/verification/cross-part-placement-20261206/tests-material-binding-v7.log`).
The actual native File Manager GUI navigation/language gate passes in all five
languages: four solid-timber entries, one OSB entry, six foam entries, and all
four localized metadata headings. The combined stock/material gate took 9.64 s
(`build/verification/textures-20261206/tests-v7-details.log`).

Texture support is a separate proposal in
[the appearance design note](../development/20261206-surface-textures-proposal.md);
these material files do not implement texture rendering.
