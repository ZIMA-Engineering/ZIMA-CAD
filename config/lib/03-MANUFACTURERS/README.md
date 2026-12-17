# Manufacturer libraries

This directory provides an editable starting structure for the File Manager.
It contains 19 subject categories with localized labels and generic artwork.
A new installation does not include company directories, links or product models.
Separate [ITEM and HIWIN catalogues](../../../catalogues/parts/README.md)
provide optional localized folders with links to individual products.

In a portable installation, the first File Manager session creates the starter
categories under the shared `config/lib/03-MANUFACTURERS` directory. Opening a
new program version leaves an existing library untouched, including renamed or
removed categories. A custom root uses the configured path and permissions.
Development builds use the checkout's library directly.

The public structure is defined in `tools/data/manufacturer-library.json`.
Run `python tools/build-manufacturer-library.py --check` to validate it.
The optional `--local --check` also verifies the maintainer's ignored
`tools/data/manufacturer-library.local.json` against the local catalogue.
Generation preserves the original directory IDs across renumbering.
For a supplier with language-specific pages, keep the default `website`
and add a `websites` object keyed by language code. A nonempty map enables
all seven application languages. Omitted URLs use the default. All targets
pass the same URL checks before writing the local redirects.
Untracked supplier subdirectories are ignored by Git. Use the reviewed
supplier list to publish [catalogue metadata](../../../doc/FILE_MANAGER.md).
Check it with `python tools/build-manufacturer-catalogue.py --check`.
Keep private directories outside the publication process.
Use a backup for private data. Git does not preserve ignored files.

## Local verification before publication

Run `python tools/verify-manufacturer-source.py <source> [next-revision]`
with one supplier directory and optionally a second revision. The tool uses
relative paths and SHA-256 checksums in a temporary receiver. It checks repeat
imports, a conflicting local edit and the update, preserving files missing from
the newer revision. With one directory it simulates a change on a copy. Without
arguments it runs a small synthetic example. It never writes to the author's
folders, publishes data or connects to a server.
