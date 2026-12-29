# Inch drawing starters

Selecting inch length in System Setup selects the localized
`START_DRAWING_in_<locale>.drwz` when switching from a factory default.
These seven choices share one self-contained `START_DRAWING_in.drwz`.
When creating a drawing, the program selects the corresponding embedded
Family row and sets the localized sheet name. Opening a language choice for
editing creates its own native starter in the selected template directory.
An existing localized file takes precedence. The shared master is unchanged.
A custom Drawing template remains selected. If a custom template directory
contains only the legacy starter, that file remains available.

The inch starter uses third-angle projection, the English or localized
variant of `ZE-TITLE-BLOCK-IN.tblz` and the ANSI A row of
`ZE-DRAWING-FRAME.frmz`. The paper coordinates are still millimetres.
The stock frame and title block both use the established right-hand datum.

| Paper | Width × height (in) | Width × height (mm) |
| --- | --- | --- |
| ANSI A | 8.5 × 11 | 215.9 × 279.4 |
| ANSI B | 17 × 11 | 431.8 × 279.4 |
| ANSI C | 22 × 17 | 558.8 × 431.8 |
| ANSI D | 34 × 22 | 863.6 × 558.8 |
| ANSI E | 44 × 34 | 1117.6 × 863.6 |

The title displays the selected source's length and mass units. A blank
inch starter uses in and lb. BOM rows use the respective component's mass
unit. Selecting another paper size has no effect on a model's units.
The factory inch block keeps the company artwork and surface and edge
symbols. Review the manufacturing notes for the particular project.
The ANSI designation identifies the sheet size, without implying
certification of the drawing or its annotations.

The native Drawing payload uses version 17 for ANSI sheets or a dynamic
`&document.length_unit` field. Existing versions 14 through 16 retain the
same five ISO identifiers, orientations and sizes. An old drawing retains
its embedded frame family. Replace that frame with the current factory
family if the old one has no ANSI rows. No user project migration is needed.

## Verification

The native Drawing tests exercise paper changes, sheet bounds, embedded
definitions, right-hand anchoring, Undo, Redo and reopen. PDF tests check
the MediaBox in points for all five sizes. The GUI checks cover localized
factory defaults in System Setup and New Document with a manual ISO override.
Physical printer margins depend on the driver and were not tested.

For factory maintenance, run `zima_title_block_family_tool --inch-library`
with a new destination directory. Stage both outputs under `config/formats`
in an isolated working copy and run `zima_refresh_start_templates --create-inch-drawings`
with an empty destination `config/templates`. This writes the shared starter.
Pass a locale as an additional argument to generate an independent localized
reference for comparison. Both tools reject overwriting their outputs.

Paper references include the [APS drawing procedure](https://www.aps.anl.gov/files/APS-sync/centraldocs/policy_procedures/user/docs/APS_1429632.pdf#page=52)
and the [OC San CAD manual](https://ocsan.gov/wp-content/uploads/document-center-pdfs/OCSanCAD_BIMStandardsManual-AllChapters06-03-2025.pdf#page=64).
