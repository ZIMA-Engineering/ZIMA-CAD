# Windows 2026120401 public acceptance

Published release: [2026120401](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120401).
Publication time: `2026-12-04T16:31:35Z`.
Exact immutable source: `cdbd8913cc7fd41cabb5b8e2bfb9ff9d56105574`; tag `ZIMA-CAD-2026120401`.

## Accepted distribution

- Signed archive: `ZIMA-CAD-2026120401.zip`, 1,276,331,487 bytes.
- SHA-256: `f9561af7bcd81d989eb05d2338914a62e09b431f5e5702e18ffad984e3334ad8`.
- Committed-source export, dependency closure, candidate and signed Windows
  smoke, native factory loading, safe archive paths, CRC and member checks passed.
- The signed runtime successfully loaded all 1,255
  delivered native factory documents.
- All three anonymous public asset downloads match the accepted local files and
  GitHub digests. The ZIP download was streamed and hashed without retaining
  another copy. Its matching archive and every extracted original member passed
  the repository validators.
- Publisher signature verification passed. The delivered GUI, CLI and updater
  identify this release. The current updater reports trusted/current; the
  preceding 2026120101 updater reports trusted and offers 2026120401.

## Native and GUI acceptance

All 15 mandatory sheet gates passed, including independent branches, conversion,
the six-box boundary/skeleton/source-edit matrix, trimmed and lost supports,
native reopening, cold regeneration and Undo/Redo. The fresh gate initially
exposed a surviving endpoint alias lost between full and compact boundary
packets. The final source repairs it with same-edge and both-endpoint checks;
shortened, foreign and curved edges cannot recover unrelated aliases. See
[the focused repair](20261204-sheet-boundary-endpoint-aliases.md).

The packaging pipeline's FEM (3), Sketch toolbar (1), Spline (2) and gear (3)
gates also passed. All 46 additional native/GUI gates passed in
732.173 seconds. These include Drawing DXF, handedness, selection,
details and dimensions; Sketch roles, ordinary Fillets, Sweep frames and profile
retention; Pattern, placement, native documents, source references, Bend,
Sheet Revolution anchors, gears and five-language catalogs.

All 15 additional signed-runtime GUI cases passed, with summed application
runtimes of 303.870 seconds. The matrix covers
gear creation, mm/in factory templates, nested activation, reference repair,
Skeleton limits, native point targets, Sketch roles, Sweep profile frames,
temporary reference retirement, library template editing, ordinary feature
selection, selection filters, Assembly visibility and symbols. Every packaged
source/runtime checksum remained unchanged. Suite runtimes are correctness
evidence, not individual command latency measurements.

## Delivered behavior and measured limits

Completed Assembly, Drawing, Sketcher, Sweep, gear-axis, attachment, reference
and library changes are included. Drawing DXF uses a separate `HIDDEN` layer
with dashed hidden edges; see [DXF acceptance](20261204-drawing-dxf-hidden-layer.md).
Ordinary Sketch Fillets remain independent arcs, as explicitly agreed for this
release. Mixed-role creation remains rejected; support restoration is deferred.

The paired large-Assembly direct component-drag Undo/Redo median improved from
8.254 seconds to 0.235 seconds (35.1 times faster), preserving exact geometry and
references, with about 3 GB extra peak memory for one retained scene. Initial
drag and general/nested history operations are outside that improvement.
See [measurement scope](../performance/20261204-assembly-history-source-reuse.md).
Loading, source refresh and some command confirmation paths remain slower than
the one-second target. An intermittent Sketch geometry jump remains unreproduced.

Deferred work includes ordinary Fillet provenance, expanded Sheet Revolution
end profiles, complete Hypoid geometry, further performance work and the airplane
model. Projected-view side restrictions and centered diameter-dimension text
were explicitly queued for a later release. This is finite Windows acceptance;
native Linux execution is not verified. Both platforms share the implementation
and OCCT 8.0.1 dependency pin.

## Local delivery and retained evidence

Candidate assembly initially exhausted disk space while copying a factory
template. The already successful mandatory tests were retained against the
unchanged committed build. Resumption compared the retained source with a fresh
Git archive stream and independently rebuilt and compared the native dependency
closure, then ran the unmodified committed asset-copy, archive validation and
complete smoke steps. This did not relax a release gate or change product code.

The signed finalizer also exhausted disk space during its second extraction,
after producing the complete signed archive and publisher metadata. Acceptance
resumed against those unchanged bytes: publisher and installed-build signatures,
candidate-content equivalence, source/runtime inventories, safe extraction and
the complete committed Windows smoke were verified. One retained extraction
served the subsequent packaged GUI and public-download checks. No signing key
was loaded again and no signed artifact was rewritten during resumption.

The stable root `zima-cad.bat` launches the accepted clean release GUI in the
normal development build directory. Its GUI/CLI binaries match the signed package;
their previous versions were backed up before replacement. The launcher,
personal configuration and engineering-library index retain their recorded
hashes. The protected Toyota production project was not overwritten.

Candidate and signed receipts are retained under `.dist-output/`. Detailed gate,
packaged GUI, public-download, signature and local-install evidence is retained
under `build/release-0401/`. No private browser profile or signing key is included
in the committed source or public artifacts. This record changes no product
text or localization keys; five-language catalogs are covered by the release
gates.
