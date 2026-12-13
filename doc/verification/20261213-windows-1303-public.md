# Windows 2026121303 public acceptance

The [Windows x64 release](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121303) was published at
`2026-12-13T18:11:35Z`. The tag `ZIMA-CAD-2026121303` points to
`f9942353c674e568cfeaa62968b7b6c385e44280`. The ZIP contains 1,578,968,643 bytes and has SHA-256
`05da1a0296c23311d59cdd319496456a54c2ecb0aa18ff8026c235d56b08a01a`.

The release expands Engineering Tables with seven families of native
pins, adds pitch-based mechanism constraints and introduces a provider
selector in the AI console. It includes Polish and Italian localization,
Sketch checks, sprockets and linkage closure. See the [provider and motion
checks](20261213-pitch-ai.md) and [pin and surface checks](20261213-pins.md).

## Verification

- All 26 mandatory Windows checks passed, including 17 sheet branch cases.
  The packaged native reader opened 3,462 factory documents.
  Both the candidate and the signed archive passed the Windows smoke checks.
- Nine additional Assembly and FEM tests passed. Seven more checks covered
  AI permissions, MCP, native documents, Drawing commands, translations,
  documentation and the File Manager workspace.
- The packaged GUI passed Assembly and Part FEM, millimetre and inch template
  creation, localized documentation and File Manager checks. The external
  Python MCP client created, regenerated and saved a Part, reopened it read-only
  and verified rejected writes. All package inventory hashes were preserved.
- Anonymous downloads matched the draft and public GitHub digests. The signed
  update manifest, safe extraction, executable identities and updater checks
  passed. The installation reported trusted and current. This verification
  did not upgrade an older installation.
- The extracted GUI, CLI and updater match the published inventory.
  The development launcher remains on a later build. The separate change
  for chamfering disconnected rounded rims is outside this release.

Linux runtime verification remains pending. The [machine-readable record](20261213-windows-1303-public.json)
contains the release and test identities.
