# Windows 2026120101 public acceptance

Published release: [2026120101](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120101).
Publication time: `2026-12-01T09:12:33Z`. Candidate, signed Windows smoke,
packaged GUI and public acceptance passed.

Exact source commit: `12676ec80bf0a50060cd2074d3f440110d80ca7e`;
immutable tag `ZIMA-CAD-2026120101`, pushed to GitHub.

## Signed artifact

- Archive: `ZIMA-CAD-2026120101.zip`; 1,168,248,963 bytes.
- SHA-256: `c4c5b6c032480637921f7ba7eb79d40e8812dbca81f3d11efdee84745fba881e`.
- Publisher and installed-build Ed25519 signatures, candidate-content equality,
  safe archive extraction and complete Windows smoke passed. All 1,255 native
  factory assets loaded and the factory Drawing font/working-directory check
  passed again from this exact signed extraction.
- The signed archive was retained unchanged through the resumed acceptance
  described below. The successful signed receipt was written only after the
  complete committed smoke function returned successfully.
- All three anonymous public asset downloads match the local accepted files
  and GitHub SHA-256 metadata. The ZIP was streamed and hashed without storing
  another archive copy. The matching archive passed the committed validators;
  every original extracted member was compared with its archive bytes.
- Public publisher-signature verification passed. GUI/CLI identify the exact
  release commit, version and unmodified source; the updater version agrees.
  The delivered updater reports trusted/current. The retained 2026113006
  updater reports trusted and offers 2026120101 as available and installable.

## Packaged GUI acceptance

All 34 cases passed using the delivered runtime, resources and templates,
followed by complete source/runtime checksum verification. Their application
runtimes sum to 657.234 seconds, excluding fixture copies and final hash checks.
The gear scenario passed in 92.120 seconds; its spur creation fixture measured
3,046 ms, and unchanged Properties confirmation measured 542 ms without material
calculation or an Undo transaction. These measurements describe this host and
fixtures, not a universal performance guarantee.

The matrix covers helical preview, pair correction, creation, unchanged OK,
hand/width edits, Undo/Redo, regeneration and native persistence. It also checks
the existing spur creation/placement/selection/dimension paths, side/Section
pitch lines with Show/Erase and vector output, cylinder-axis placement, mechanical
Pattern/Mirror selection, supplied SHAFT histories, local-Origin Groove witnesses,
new-document templates in both unit systems, sheet profiles/corners, Family
deletion, symbols and circular measurement in all five application languages.
The signed-runtime `helical-preview.png` and `helical-result.png` were visually
inspected.

## Accepted candidate

- Archive: `ZIMA-CAD-2026120101.zip`; 1,167,127,883 bytes, unsigned candidate.
- SHA-256: `d10b6553f55a738e1b877dc6709c473f49149f136a7f5f9566a6a4d7fb44709a`.
- The repository packaging tools exported committed source into a short Windows
  staging directory. GUI and CLI identify version 2026120101, the exact commit
  above and unmodified source; the updater identifies the same version.
- All 15 mandatory sheet gates passed in 1,664.33 seconds. The complete boundary
  skeleton and source-edit test took 1,439.21 seconds.
- FEM (3), Sketch toolbar (1), Spline (2) and gear (3) release gates passed in
  116.00, 16.56, 82.33 and 176.08 seconds respectively. The gear group includes
  geometry, compound history and actual GUI checks. These are suite runtimes,
  not individual command latencies or a speedup comparison.
- All 20 additional native/GUI release gates passed in 271.91 seconds, including
  bounded screw surfaces, complete helical geometry, bending tools, translations,
  native documents, derived copies, symbols, measurement and Drawing Show/Erase.
  The helical geometry gate took 97.92 seconds.
- Candidate Windows smoke passed: isolated native calculation, save/reopen,
  GUI startup, FEM, PDF/JPEG output and portable launch. All 1,255 committed
  factory native assets loaded with the packaged runtime; the factory Drawing
  font/working-directory check passed.

## Scope and limits

This release adds normal-system cylindrical helical gears and 96
editable bending starter estimates, along with pitch geometry in the model
View and side/axial-section Drawings, gear cylinder-axis placement and practical
field increments. Groove inspection retains its selected local-Origin witness.
See [helical native acceptance](20261201-helical-native.md),
[independent geometry and pair evidence](20261201-helical-solid-research.md) and
[bending preset acceptance](20261201-bending-starter-presets.md).

The tested complete wheels and fixed-center pairs provide finite evidence, not
universal manufacturing certification. An extreme multi-turn helical wheel
still encounters an OCCT intersection failure and remains unresolved under the
ordinary failed-confirmation/repair contract. The bending presets are editable
workshop estimates, not manufacturer-certified load or bend-deduction data.

The repository `zima-cad.bat` remains the current local development entry point.
The portable binaries are built independently from the exact committed source.
The local executable identifies version 2026120101 and base commit `075b1698c`
with modified source because it was compiled before the application commit;
it must not be presented as the exact clean portable binary.
Personal configuration, the custom bending catalogue, library index, SHAFT and
the protected Toyota project are excluded from release edits. Separately, the
user explicitly requested removal of both local trial tools (`100`, `dad`);
those two records were removed atomically after a recoverable backup, preserving
all five material groups. The resulting local catalogue hash is
`153bdb73005655e4a3df2f261bbe291c2914925ccc75f99361c8f02d20072b4b`.
Configuration and library-index hashes remain unchanged. Linux execution is not
verified; both platforms share the implementation and OCCT 8.0.1 dependency pin.
Directory metadata presets and directory prototypes remain queued follow-up
work, not capabilities of this release.

## Evidence and storage

Candidate receipt and archive are retained under
`.dist-output/2026120101-candidate/`; release orchestration, identity receipts
and logs are under `build/release-0101/`. Previous signed archives 3005 and 3006
remain retained. Cleanup of a redundant candidate ZIP and extracted smoke copy
was prepared only after checking the retained archive hash and completed
acceptance; automatic execution was rejected with `blocked by policy`, and the
user removed those exact temporary copies manually. Their absence, the retained
candidate archive hash and the retained signing input were then checked;
approximately 11.48 GB of free disk space was observed after cleanup.

The signing finalizer produced the complete signed archive and manifest, then
its verification extraction failed with `OSError: [Errno 28] No space left on
device`. The temporary assembly/extraction was automatically released; the
signed output and failure log remain available. Acceptance resumed against the
unchanged signed bytes: verify publisher/installed-build signatures, compare
every accepted candidate checksum (allowing only the finalizer's official
metadata and added signed inventory/README), invoke the committed archive
validator with one retained extraction, and run the complete committed Windows
smoke before writing a successful receipt. That extraction was then reused for
the packaged GUI and public-download checks. No validation gate was omitted and
no private key is needed to resume these checks.

After signed acceptance, the original `p-8kph6v4p/ZIMA-CAD` signing input was
also removed manually at the user's confirmation following another automatic
cleanup rejection. The accepted signed ZIP, current public extraction, previous
signed releases, logs and protected project backups remain retained. No private
browser tree or signing key was exported. Final public evidence is recorded in
`build/release-0101/public-verification.json`.

This verification record changes no application-visible text or localization
keys. The feature catalogs and five-language checks are covered by the linked
native acceptance records and release gates.
