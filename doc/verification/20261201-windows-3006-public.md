# Windows 2026113006 public acceptance

Published release: [2026113006](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026113006).
Publication time: `2026-11-30T23:02:43Z` (2026-12-01 local time).
Signed package and public acceptance passed.

Exact source commit: `7cdd653278ce8247f77ccb6a0c16cfd23526f017`;
immutable tag `ZIMA-CAD-2026113006`.

## Artifact

- Archive: `ZIMA-CAD-2026113006.zip`; 1,168,126,991 bytes.
- SHA-256: `81a7bb63174a2d09fa242e9b4df44f0620f5b2d3c9e649b100fe0e99f91b0b97`.
- Candidate and signed finalization completed with the repository packaging
  tools. The signed archive passed Ed25519 verification with the committed
  trusted key, CRC/path/member validation and a fresh safe extraction.
- Source and runtime inventory hashes remained unchanged after all packaged
  GUI checks. Personal settings and browser data are excluded from the archive.
- All three anonymous public asset downloads match the local files and GitHub
  SHA-256 metadata. The ZIP was streamed and hashed without retaining another
  archive copy. The matching archive passed the repository validators and every
  extracted member was compared with its original archive bytes.
- GUI, CLI, updater and manifest identities agree. The delivered updater reports
  trusted/current; the existing 2026113005 updater reports 2026113006 available
  and installable. Publisher-signature verification passed.

## Verification

- All 15 mandatory sheet gates passed in 1,384.33 seconds. The complete boundary
  skeleton test took 1,183.34 seconds, including its source-edit cases; it was
  allowed to finish rather than replacing it with a narrower check.
- FEM (3), Sketch toolbar (1), Spline (2) and gear (3) release gates passed.
  The gear matrix took 132.00 seconds: geometry 63.83, compound 18.07 and
  actual GUI 50.07 seconds. These are suite timings, not command latencies.
- Sixteen additional native/GUI release gates passed in 77.10 seconds,
  including bending tools, translations, Drawing Show/Erase and bend notes,
  symbols, derived copies, native documents, measurement and Mirror axes.
- Candidate and signed Windows smoke checks passed, including isolated native
  calculation, save/reopen, GUI startup, FEM and PDF/JPEG output. All 1,255
  committed factory native assets loaded with the packaged runtime; the factory
  Drawing font/cwd check passed.
- All 34 packaged GUI cases passed with the delivered resources and templates,
  followed by complete source/runtime inventory verification. Their application
  run times sum to 509.229 seconds, excluding fixture copying and hash checks.
  Gear creation measured 2,389 ms; unchanged Properties confirmation measured
  374 ms without geometry calculation or an Undo transaction. These observations
  describe this host and fixture, not a universal performance guarantee.
- The packaged gear test covers creation/Cancel, shared whole-Origin placement,
  numeric correction, View/Tree selection, read-only diameters, repeated edits
  to both widths, failed confirmation, Undo/Redo and native persistence. Drawing
  pitch-circle Show/Erase, Undo/Redo, native save/reopen and PDF/DXF passed.
- The remaining packaged cases include both new-document unit systems,
  mechanical Pattern/Mirror selection, supplied SHAFT histories, sheet profiles
  and corners, Family deletion, symbols and circular measurement in all five
  application languages.

The normal repository `zima-cad.bat` remains the development entry point. Its
local 2026113006 binaries identify application commit `c4353bdb8429f1fc2422b778565e6ec40c58c726`;
the release commit adds only the verified packaging-source-refresh correction.
The portable GUI/CLI are built from the exact release commit, without modified
source. Personal configuration, custom bending catalogue, library index and
launcher retain their recorded pre-release hashes.

The [native gear record](20261130-spur-gear-native.md) documents the finite
geometry/pair/placement coverage and the protected project's existing unsupported
legacy formats. No production original was converted or overwritten. Native
Linux execution remains unverified; both platforms share the implementation
and OCCT 8.0.1 dependency pin.

## Storage and reproducibility

Packaging source refresh now validates the old source and releases its temporary
export before creating the next export. Tests verify the one-export bound,
preservation on export failure and rejection of unknown staged files. The
packaging suite passed 14 applicable tests; two Linux-only tests were skipped.

Obsolete identical test copies were removed only after comparison with retained
archives or recoverable backups and originals. The latest previous signed
release 2026113005, current signed archive, verification logs and protected
project backup remain available. No private browser tree or signing key was
exported. Detailed results are retained under `build/release-3006/`.

This publication record changes no application-visible text or localization
keys. The feature's five-language catalogs and live UI checks are covered by
the linked native acceptance and release gates.
