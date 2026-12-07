# Windows 2026120701 public acceptance

Published release: [2026120701](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120701).
Publication time: `2026-12-07T10:40:15Z`.
Immutable source: `c49e1e139f0d06d0f155809969dd3e87e0a76316`; tag `ZIMA-CAD-2026120701`.

## Accepted distribution

The signed ZIP is 1,332,644,939 bytes, SHA-256
`8a2d09ae783e3123231c969b3f2741e8ced9582b66a1c2b2979daafb435d9e26`. Committed-source export, native dependency closure,
archive paths, CRC, extraction and complete candidate/signed smoke pass.
Both the unsigned candidate and signed Windows package load all 1,705 native factory assets. Part
calculation/save/reopen, PDF/JPEG, portable fonts, GUI startup, FEM and preservation
of installation-root user settings pass. All three anonymous public asset
downloads match the local accepted files and GitHub digests. Publisher signature
verification passes; GUI, CLI and updater identify this version. The current
updater reports trusted/current; the intact previous 2026120101 installation
reports trusted and offers 2026120701. The removed 0401 extraction was not tested.

## Native and GUI acceptance

All 17 mandatory Sheet gates, three FEM gates, one Sketch toolbar gate, two
Spline gates and three Gear gates pass. All 31 additional reference, placement,
Sketch, persistence, texture, Pattern, selection and localization gates pass
(404.573 s), as do the two dependent kernel gates
(4.883 s). All 22 signed-runtime GUI cases pass
(490.724 s summed runtime). Every packaged source and
runtime checksum remains unchanged. These are finite correctness matrices;
suite durations are not individual interaction latency measurements.

The clean build found and corrected Bend anchor cancellation and differing
single-Add reference ancestry between incremental and cold regeneration. See
[Bend verification](20261207-bend-local-anchor.md) and
[reference identity verification](20261207-single-add-reference-identity.md).
The packaging corrections also refresh verified guide asset inventories;
[its evidence](20261207-release-website-manifests.md) confirms unchanged model
bytes, screenshots and complete five-language website coverage.

An earlier candidate at `fb751b2d` completed native acceptance and package smoke
after a disk-guard interruption was recovered from its verified ZIP. Its later
packaged GUI check exposed lost Assembly annotation frames on repair Cancel,
so that candidate was not published. The replacement preserves authored frames
through retained layers, nested composition and removal without republishing
material. It also checks Sweep framebuffer geometry in both themes. See the
[frame and GUI verification](20261207-assembly-annotation-frames.md). The accepted
archive was rebuilt from the corrected commit and passed the full checks above.
Its first extraction was interrupted by the disk-reserve guard after all native
build gates passed. The complete unchanged ZIP was revalidated (paths, CRC and
all inventory SHA-256 values), incomplete members were restored, and full native
factory/package smoke was completed before signing. Old package copies were
removed manually by the user after archive comparison and backup of differences;
no user models were removed by the release pipeline.

Signing produced the complete archive, manifest and signature, but its temporary
verification extraction exhausted disk space. The unchanged signed archive was
recovered without rebuilding or resigning: publisher and installed-build
signatures, candidate correspondence, source/runtime inventories, paths, CRC and
every member hash were verified. Full package smoke and all 22 GUI cases then
used one retained extraction. The signed recovery receipt records this explicitly.

## Delivered behavior and measured limits

This release includes shared current Part geometry in Assemblies, faster saving
and filtered reference entry, linked Sketch profiles, external Revolution axes,
occurrence-aware external placement references, hidden but selectable construction
points, component previews, Show all, embedded textures, material additions and
updated factory libraries/templates. The representative warm Assembly measurement
is 2.440 s changed Save, 0.206 s unchanged Save and 30.350 s reopen. Opening
does not take two seconds. See [the complete operation measurement](../performance/20261206-assembly-sketch-save.md)
and [selection scope](../performance/20261206-visible-placement-references.md).

Further optimization of the exceptional Toyota STEP Part is deferred: its last
complete Cut takes 31.934 s and first Save 89.042 s. Historical Toyota recovery
remains separate and has not replaced the protected originals. Native Linux
execution remains unverified; both platforms share the C++ implementation and
OCCT 8.0.1 pin. Mechanisms, the Bend Symmetric layout adjustment and whole-source
Sketch selection through a solid are subsequent work, not capabilities claimed
by this release. New user reports about diameter/radius text dragging in Drawing,
Sketcher and 3D View, occluded-face cycling during placement, an H-sweep deformation,
downward toolbar dropdowns and a website-tab action on the wordmark are recorded
in the development handoff for later investigation; they are not fixed here.

## Local delivery and retained evidence

The stable root `zima-cad.bat` launches the same accepted GUI/CLI/updater binaries
in the normal local build directory. Previous binaries are backed up; personal
configuration, the launcher and Qt configuration retain their recorded hashes.
Retained build/test files were compressed losslessly with SHA-256 and modification
times verified. Automatically rejected deletions were not retried.

Candidate/signed receipts are retained under `.dist-output/`; additional gates,
signed GUI, public download/signature and local delivery evidence are under
`build/release-0701/` and `build/verification/`. The accompanying
[machine-readable record](20261207-windows-0701-public.json) records accepted
identities and bounded test coverage. No private browser data or signing key is
published. This evidence adds no product text; all five catalogs are covered by
the release gates.
