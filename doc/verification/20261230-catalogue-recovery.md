# Configurable stock and retired fasteners

## Windows verification on OCCT 8.0.1

The engineering library contained 4,674 native Parts before consolidation. On independent copies, 1,819 historical Parts were matched to 121 generated sources. The retired files comprised 1,603 pins, 177 nuts and 39 washers (115,700,556 bytes). All 2,855 remaining Part files retained their pre-removal SHA-256 digests. This count includes the separate, previously validated stock updates. File bytes do not measure installed or compressed package savings.

For each historical Part, a synthetic two-occurrence Assembly was opened with just the generated source installed. The checks compared original document and occurrence IDs, axis and plane mates, placements, degrees of freedom, volume, density and mass, open and closed BOMs, localized fields and stored Drawing rows. All 1,819 cases passed regeneration, resave and reopen. A separate process run reopened all 1,819 resaved fixtures after removal. Another 114 nested cases covered 1,364 occurrences. The first open across concurrent workers had a median of 38 ms and a maximum of 37.72 s. Slow first calculations remain possible. Arbitrary customer models and Linux were not tested.

Recovery is read-only. The original source path and identity stay in the Assembly. An open source takes precedence. Only a missing file under the exact factory hierarchy can use a compiled mapping. The mapped generator and the reconstructed authored definition must both match their pinned digests. Changing a mapped generator requires revalidating the matching historical rows before release. Missing or changed generators leave an unresolved dependency. The cache is disposable. The family-table test exercises the retired nut fixture, warm invalidation, wrong path, wrong ID, existing file, component opening and closed BOM. The pin library test also reads six historical identities and checks generated pins and retaining rings.

## Catalogue and sets

The 465 selected stock Parts including tubes retain a 200 mm default. A controlled length of 1 through 6,000 mm in 1 mm increments drives the two symmetric extrusion sides. Independent native copies passed at 1, 237 and 6,000 mm and for 638 Family rows at 237 mm. Inputs of 0, 1.5 and 6,001 mm were rejected. Existing row values except the formerly fixed L matched the refreshed index. All 474 stock models including nine unchanged rails passed the native length inventory. Frame and route tests passed, including a 6,750.5 mm member.

File Manager tests covered dependent choices, wheel steps, draft reset and language switching. The regular Windows executable exercised Cancel, a linked M22x110 and a configured independent M22x130 copy. Set insertion, copying and reopening passed with the supported ISO 4017 stack. The retired Parts did not define set ports. The generated ISO 4014 bolt does not yet expose the automatic set-sizing interface.
