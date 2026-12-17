# Optional manufacturer catalogues

These downloads add folders and product links to the ZIMA-CAD File Manager.
Each product list opens locally. Follow an order number to get CAD data from
the manufacturer under its own terms. Neither archive includes models,
manufacturer artwork, sign-in data or a browser profile.

| Catalogue | Coverage | Download | Browse the order numbers |
| --- | --- | --- | --- |
| ITEM | 225 profiles, including 138 in Line 8 | [ITEM.zip](https://raw.githubusercontent.com/ZIMA-Engineering/ZIMA-CAD/main/catalogues/parts/ITEM.zip) | [ITEM.csv](ITEM.csv) |
| HIWIN | 55 blocks and 16 profile rails | [HIWIN.zip](https://raw.githubusercontent.com/ZIMA-Engineering/ZIMA-CAD/main/catalogues/parts/HIWIN.zip) | [HIWIN.csv](HIWIN.csv) |

This selection excludes ITEM 0.0.710.95 and eleven QHH blocks awaiting
verification. A QHW block is a different product.

## Install

1. Open Manufacturer libraries once to create the shared categories.
2. Extract a download to an empty temporary folder. Copy `0011-ITEM` into
   `03-MODULAR-SYSTEMS` or `01-HIWIN` into `04-GUIDE-RAILS` under your
   configured manufacturer library. The default root is
   `config/lib/03-MANUFACTURERS` in the installation directory.
3. If a supplier folder already exists, keep it and compare the contents
   before adding anything. Replacing an index can overwrite local edits.
   The signed **Add from catalogue** command manages its own imports separately.
4. Reopen the library and select a product family. Click the heading to visit
   the family page or an order number to open the corresponding product.

Folder labels and index pages cover Czech, English, German, French, Russian,
Polish and Italian. Individual products link to the available Czech or English
page. A manufacturer may require sign-in for CAD downloads.

## Add a model locally

Download a STEP file for the required variant and length. In ZIMA-CAD, create
a Part in a working folder, import the STEP and save the Part. Reopen it and
check the units, dimensions and orientation before copying the `.prtz` into
the folder listed in the CSV. For example, ITEM 0.0.370.03 belongs in
`02-PROFILE-TECHNOLOGY/01-ALUMINIUM-PROFILES/05-LINE-5` under `0011-ITEM`.
The imported solid retains its supplied geometry. A STEP import does not
reconstruct editable profile lengths, hole patterns or technical threads.

## SHA-256

| Archive | SHA-256 |
| --- | --- |
| ITEM.zip | `ca20220be14bd291b351cb0a571d584295d205c3a5f791901fe21cd85502cbd7` |
| HIWIN.zip | `807e7ab191f00d614218726826a240d24b4195f11dd2077779ca1df7f02963ed` |
