# File Manager navigation and development templates, 2026-12-11

## Report and change

The user reported that Up appeared to jump to the drive root, and New Document
could not find `command-audit-runtime/config/templates/START_PART_mm.prtz`.
The authored start template existed in the repository's `config/templates`.

Navigation already computed the immediate parent, but the address field displayed
the unchanged working directory, a new drive shortcut appeared, and the tree
expanded the entire drive. The working directory now has its own row. Navigation
shows the actual current folder; an internal filesystem page is not a visible
configured source. Outside the shortcuts its tree shows the current folder's
children. Home and write-protection policies retain their existing meanings.

Non-installed development executables below a source tree's `build/` now resolve
their base configuration from that tree, identified by `VERSION`,
`cpp/CMakeLists.txt` and `config/config.ini`. This precedes CWD and incomplete
configuration beside an executable. Portable installation ownership and explicit
project overrides are unchanged. A missing custom template remains an error;
it is never replaced with an unrelated default definition.

No native document format or modeling calculation changed. The new current-folder
label is present in all five catalogs. Development documentation is English.

## Verification

- `zima_cpp_portable_settings_tests`: PASS (0.895 s). The new fixture covers
  source-root, nested-runtime and two unrelated project startup directories,
  template availability, project override precedence, missing custom templates
  and returning to defaults in another project. Existing portable GUI/CLI
  configuration, persistence and version-switching cases also passed.
- `zima_file_manager_ui_tests --file-controls`: PASS (3.824 s) after the final
  tree change. Actual Qt controls cover Up, Back, Forward, Home, sibling
  navigation, source reload, changed working directory, filesystem-root limits,
  file/subdirectory contents, separate displayed paths, absence of the drive
  shortcut and the tree root. Existing checkbox, filtering and write-protection
  checks remain in this command. The new label was checked in actual widgets in
  Czech, English, German, French and Russian.
- `ZIMA_VERIFY_NEW_DOCUMENT_OPTIONS_ONLY=1`, millimetre templates: PASS
  (52.166 s). The product executable ran from the actual nested development
  runtime on a private Windows desktop, with an unrelated working directory and
  no template-directory override. Real factory templates, creation, naming and
  localized New Document settings passed in all five languages. This run preceded
  only the final File Manager tree presentation adjustment, which the final
  dedicated GUI check covers.
- All five JSON catalogs parse without duplicate keys and contain 4,308 keys.
  The new label is translated in each. Scoped `git diff --check` passed.
- The final parent-navigation screenshot was visually inspected: the two paths
  are distinct, only configured shortcuts are visible, and both the tree and
  file table show the parent folder's own contents.

Evidence is under `build/verification/`: `file-manager-settings-1211`,
`file-manager-navigation-final-1211`, `file-manager-new-document-1211`,
`file-manager-catalogs-1211.json`, `file-manager-parent-1211.png` and
`file-manager-local-delivery-1211.json`. The final GUI test executable SHA-256 is
`c58c373d3339f3eff10c93f98a788e53315f5b766e9cd4d17dded5fa5d141739`.
The delivered development product SHA-256 is
`28b4601003fe06c18cbe222634ab8722034c62c4b473b0640564b868616678bd`.
The existing `zima-cad.bat` launch path is unchanged, and the prior executable was
retained before replacement. Linux native execution remains unverified.

## Disk reserve

Removed 64 validated vcpkg binary-cache ZIPs (2,041,511,852 bytes), followed by
85 Qt/vcpkg download-cache files (1,302,396,273 bytes). Qt archive hashes matched
the SDK provenance record. Installed tools, SDK libraries, current releases,
user models and private browser data were retained. Receipts are
`vcpkg-cache-retired-1211.json` and `download-caches-retired-1211.json` under
`build/verification`. Free space rose to approximately 7.2 GB immediately after
the second cleanup; subsequent builds and tests consume part of that reserve.
