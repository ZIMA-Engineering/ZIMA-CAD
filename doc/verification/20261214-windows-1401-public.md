# Windows 2026121401 public acceptance

The [Windows x64 release](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121401) was published at
`2026-12-14T01:17:42Z`. The tag `ZIMA-CAD-2026121401` points to
`6d045588d04b5bb3fecf39dfcb4d87eb63a44caa`. The ZIP contains 1,654,906,628 bytes and has SHA-256
`d64b63fd779bc5821a769749eb82e2a1a3828745b0ae543b745abfd07e4145a3`.

The DXF editor now includes automatic linear dimensions, named styles,
separate display and value factors, text, rotation, offset, and independent
frame and title-block insertion from the factory library. The package checks
exercise those commands in addition to the earlier editing contract.

## Verification

The first ZIP write ran out of disk space. After restoring the affected Qt
test dependencies from the SDK, the remaining tests ran again. Packaging
resumed at ZIP creation after comparing the source inventory with the Git
archive and the three runtime executables with the build. Scratch extractions
reused identical read-only files through NTFS hard links after checking the
contents against the ZIP. Release metadata was copied independently.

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
- ezdxf 1.4.5 audited five files from the packaged DXF editor without
  errors or repairs. Independent checks covered the cutting contours, 90°
  label rotation, style and measurement factors, projected and aligned lengths,
  Unicode title values and the A4 frame and title origin.
- Anonymous downloads matched the draft and public GitHub digests. The signed
  update manifest, safe extraction, executable identities and updater checks
  passed. The installation reported trusted and current. This verification
  did not upgrade an older installation.
- Both local launch paths matched the published GUI, CLI and updater. The
  development launcher retained its settings and passed the isolated New
  Document check. The previous executables were retained locally.

Linux runtime verification remains pending. The [machine-readable record](20261214-windows-1401-public.json)
contains the release and test identities.
