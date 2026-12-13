# Windows 2026121304 public acceptance

The [Windows x64 release](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121304) was published at
`2026-12-13T23:14:24Z`. The tag `ZIMA-CAD-2026121304` points to
`50a0b20679e0ea1c6b6321d43f517a830ab02500`. The ZIP contains 1,654,824,586 bytes and has SHA-256
`61fe8dca45f50727d9378af261709b394fe5f396888e374a59553177ad4b1388`.

This release adds a standalone DXF editing tab, new Assembly mechanism relationships, imported face editing and additional Engineering Tables. The DXF editor works in model space and keeps unsupported records hidden.

## Verification

- All 26 mandatory Windows checks passed, including 17 sheet branch cases.
  The packaged native reader opened 4,136 factory documents.
  Both the candidate and the signed archive passed the Windows smoke checks.
- Nine additional Assembly and FEM tests passed. Seven more checks covered
  AI permissions, MCP, native documents, Drawing commands, translations,
  documentation and the File Manager workspace.
- The packaged GUI passed Assembly and Part FEM, millimetre and inch template
  creation, localized documentation, File Manager and DXF editing checks. The external
  Python MCP client created, regenerated and saved a Part, reopened it read-only
  and verified rejected writes. All package inventory hashes were preserved.
- Anonymous downloads matched the draft and public GitHub digests. The signed
  update manifest, safe extraction, executable identities and updater checks
  passed. The installation reported trusted and current. This verification
  did not upgrade an older installation.
- The extracted GUI, CLI and updater match the published inventory.
  Subsequent changes to DXF tools are separate from this signed package.

Linux runtime verification remains pending. The [machine-readable record](20261213-windows-1304-public.json)
contains the release and test identities.
