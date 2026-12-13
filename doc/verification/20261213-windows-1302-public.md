# Windows 2026121302 public acceptance

The [Windows x64 release](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121302) was published at
`2026-12-13T10:30:52Z`. The tag `ZIMA-CAD-2026121302` points to
`4d38e3a22ce82ecee18370ea1bec9ff51ba91467`. The ZIP contains 1,386,632,579 bytes and has SHA-256
`950e3fa50646af9ec1dcbb85883ecd2a65dbe0e51059421424906fd22a6ddd7c`.

The release adds fine and involute splines, local dictation and 3D pointing,
workspace permissions, an external MCP server, File Manager navigation and
context Open. It includes the A4 to A3 Drawing fix, portable BOM references
and 175 command articles in each of five languages. See the [Drawing and
MCP checks](20261213-mcp-drawings-guides.md) and [library and guide
checks](20261213-library-guides.md).

## Verification

- All 26 mandatory Windows checks passed, including 17 sheet branch cases.
  The packaged native reader opened 1,705 factory documents.
  Both the candidate and the signed archive passed the Windows smoke checks.
- Nine additional Assembly and FEM tests passed. Seven more checks covered
  AI permissions, MCP, native documents, Drawing commands, translations,
  documentation and the File Manager workspace.
- The packaged GUI passed Assembly and Part FEM, millimetre and inch template
  creation, five-language documentation and File Manager checks. The external
  Python MCP client created, regenerated and saved a Part, reopened it read-only
  and verified rejected writes. All package inventory hashes were preserved.
- Anonymous downloads matched the draft and public GitHub digests. The signed
  update manifest, safe extraction, executable identities and updater checks
  passed. The installation reported trusted and current. This verification
  did not upgrade an older installation.
- Both local launch paths matched the published GUI, CLI and updater. The
  development launcher retained its settings and passed the isolated New
  Document check. The previous executables were retained locally.

The two extended FORM volume comparisons described in the library checks
still fail on both the original and the repaired test inputs. Linux runtime
verification remains pending. The [machine-readable record](20261213-windows-1302-public.json)
contains the release and test identities.
