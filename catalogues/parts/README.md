# ITEM and HIWIN manufacturer libraries

| Full download | Native Parts | Files | Order numbers |
| --- | --- | --- | --- |
| [ITEM.zip](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/download/catalogue-libraries-20261217/ITEM.zip) | 225 profiles | 2,709 | [ITEM.csv](ITEM.csv) |
| [HIWIN.zip](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/download/catalogue-libraries-20261217/HIWIN.zip) | 55 blocks and 16 rails | 270 | [HIWIN.csv](HIWIN.csv) |

These community libraries preserve the source folders, native Parts, previews,
metadata, logos and localized HTML redirects to the manufacturers. They are
unofficial. Manufacturer approval has not been confirmed. Check dimensions,
material and mass against the manufacturer's data before manufacturing.

## Installation

In ZIMA-CAD 2026121707 or later, use **Add from catalogue** in Manufacturer libraries
or **Update this folder** for an existing import. The signed catalogue selects
the full download. File Manager also keeps a local update record. From
2026121801, a revised catalogue Part overwrites local edits to that original
without a backup. Keep custom variants under a different name. Locally added
files and custom folder labels stay in place.

For a manual copy, extract a full ZIP into an empty manufacturer library root.
The default is config/lib/03-MANUFACTURERS. The supplier folders are
03-MODULAR-SYSTEMS/0011-ITEM and 04-GUIDE-RAILS/01-HIWIN. Back up existing
work before merging. A manual copy has no automatic update record.

On Linux 2026121706 use the full ZIPs above to get all artwork. The built-in
reader in that release rejects SVG files. Its automatic download uses the
compatibility ZIP with the same Parts and HTML redirects, omits SVG files
and retains the older handling of top-level supplier settings.

## SHA-256

| Archive | SHA-256 |
| --- | --- |
| ITEM.zip | fec8ce85d8c3332b692657b96122074c710fb2c0fee70bf5ebbf4f2d15703105 |
| HIWIN.zip | f7cc4323e342ff2f368d1cad69c9a16239d0de1d6a7c85ed3f2a19b0a1cc679d |
