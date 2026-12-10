# Windows 2026113005 public acceptance

Published release: [2026113005](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026113005).
Exact source commit: `596c29dc1f27beedf53553fed64357f2893bc8f0`; immutable tag `ZIMA-CAD-2026113005`.
Publication time: `2026-11-30T16:28:16Z`.

## Artifact

- Archive: `ZIMA-CAD-2026113005.zip`; 1,167,885,044 bytes.
- SHA-256: `ab8c2980612aba82c92f3225aa1cf1f89f6b642cde98a1b605ff54b384b9c7d5`.
- The anonymous GitHub download, uploaded asset digest and locally signed
  archive match. Ed25519 verification passed with the committed trusted key.
- The public ZIP was downloaded anonymously and hashed incrementally without
  retaining another archive copy. Its complete byte count and SHA-256 matched
  GitHub metadata and the local signed archive. That matching archive passed
  the repository CRC/path/member validators and the reused extraction matched
  every original archive member. No extraction or integrity gate was skipped.
- GUI, CLI, updater and manifest identities agree. The delivered updater reports
  trusted/current; the existing 2026112901 updater reports this release available.

The initial finalizer ran out of disk space while extracting its second
temporary copy, after the signed archive had been completed. Validation resumed
with the same committed archive validator and smoke functions using one
extraction shared with the GUI/public checks. Signature, CRC, every inventory
member, all factory assets and smoke gates passed; signed assets were unchanged.

## Verification

- All 15 mandatory sheet gates passed.
- Candidate and signed Windows smoke checks passed, including isolated native
  calculation, native save/reopen, GUI startup and PDF/JPEG output.
- All 1,255 committed factory native assets loaded with the packaged
  runtime. The factory Drawing font/cwd check passed.
- Additional release-stage checks passed for bending tools and their UI,
  translation catalogs, Show/Erase and bend-note leaders, symbol presentation,
  annotation operations, mechanical derived copies, start-document paths and
  cylindrical measurement/picking.
- All 33 packaged GUI cases passed with delivered resources and no
  developer SDK fallback. Source/runtime inventory hashes were unchanged afterward.
  The first Symbol GUI attempt lacked the shipped symbol library in its isolated
  working directory. That fixture omission was corrected by copying the packaged
  `config/symbols`; the interrupted attempt and logs were retained, and the last
  two cases were rerun successfully without changing program or archive bytes.
- The normal `zima-cad.bat` launcher now uses this local build. Personal settings,
  the custom bending catalogue, library index, launcher and original SHAFT retain
  their pre-release hashes. No production original was converted or overwritten.

Detailed logs and checksums are retained locally under `build/release-3005/`.
The [bend-note record](20261130-bend-note-leaders.md) documents the pre-existing
Sketch text test failure reproduced before this change. It is not counted as a
passing check. Native Linux execution remains unverified by this Windows release.

The post-publication documentation changes add no application-visible text or
localization keys; the five-language catalogs remain unchanged.
