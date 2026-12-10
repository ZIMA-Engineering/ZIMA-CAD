# Windows 2026120901 public acceptance

Published release: [2026120901](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120901).
Publication time: `2026-12-09T02:05:52Z`.
Immutable source: `0a65c62d85a78bd437adfec2126f9d5427b8ac50`; tag `ZIMA-CAD-2026120901`.

## Accepted distribution

The signed ZIP is 1,342,604,380 bytes, SHA-256
`3d7d3ac1971528a644a690c1bf2279ddc83222b4fece81166e0e44742ad99e09`. Exact committed-source export, native dependency closure,
archive paths, CRC, extraction and complete candidate/signed smoke passed.
Both package smoke runs loaded all 1,705 native factory assets. Deterministic
Part calculation, native save/reopen, PDF/JPEG, portable fonts, GUI startup,
FEM and preservation of installation-root settings passed.

All three anonymous public asset downloads match the accepted local files and
GitHub digests. The ZIP was streamed through SHA-256 to avoid a second full
download copy; the byte-identical local ZIP then passed repository archive and
extraction verification. Ed25519 publisher verification passed. GUI, CLI and
updater report this build; the public installation reports trusted/current.
A previous complete installation was not tested in this release run. This does
not claim a previous-version installation/switch/rollback test.

## Native and GUI acceptance

The final clean build passed all 17 mandatory Sheet gates, three FEM gates,
one Sketch toolbar gate, two Spline gates and three Gear gates. The 12 additional
packaged GUI cases passed (302.740 s summed test runtime): ordinary
Part/Skeleton Up-to limits, exact active-Part placement scope, robot pose,
saved spring, flexibility lifecycle, rotation rings, external profile return,
face Sketches in Part/standalone/root contexts, and new documents from millimetre
and inch templates. Every immutable package source/runtime hash remained intact.
The signed finalizer binds these candidate runtime bytes and source files to
the final package and repeats full signed smoke. Suite durations are not
individual interaction latency measurements or exhaustive behavior coverage.

Two earlier candidate attempts stopped at existing GUI assertions. The
[test correction record](20261209-release-test-stability.md) explains the
stale Gear decimal-step expectation and the Sheet midpoint camera race.
Only verification code changed in those two commits; the corrected complete
candidate passed the mandatory gates afterwards.

The extra new-document harness initially lacked its private `build` directory.
After that was supplied, its menu capture also required the compiled staging
`build` capture directory, which had been removed during verified cleanup.
Both failures were retained. Creating these two empty test directories allowed
the actual packaged-template checks to finish. No source/template fallback,
product change or assertion removal was used.

## Native-file compatibility and exact factory bytes

This publication establishes the ZIMA-CAD 9 compatibility baseline. Subsequent
versions must read its native Part, Assembly and Drawing files while retaining
authored definitions, reference identities and selected sides. Older programs
are not promised support for future features. The final reference and
interaction fixes did not change the native format.

All 1,705 packaged native assets match the exact Git export of this source,
and their source/runtime copies match one another. The baseline JSON records
Git-object hashes. Five textual `START_DRAWING_{cs,en,de,fr,ru}.drwz` templates
have nine LF-to-CRLF conversions each under the existing Windows Git export.
Their normalized bytes equal the exact Git blobs and all other native assets
match the baseline hashes directly. This bounded check did not modify any
template or broaden the reader. The signed inventory records actual delivered
bytes; retain the published archive itself as the future compatibility fixture.
Both hashes for these five files are in the accompanying JSON evidence.

## Delivered behavior and measured limits

The release includes motor-free robot endpoint position/orientation control,
joint rings, the purple Assembly guide, mechanism-owned grip points with Tree
deletion, and spring compression normal to the first Sketch. Placement can
cycle through occluded faces of visible Bodies, while new placement references
stay inside the exact active Part occurrence. Explicit Up-to limits may use
another Part or Skeleton. Existing external placement definitions remain
repairable; exact cached support packets participate in Tree validation.

For saved POKUS Part 60, activation improved from 9.409 s to 0.222 s. Three
drawn Sketch returns took 0.249–0.267 s, or 0.279–0.303 s at a 3000×1650 physical
viewport. Its saved Extrusion 02 is valid in the Tree. The measured large native
Assembly opening improved from 63.69 to 55.78 s; these are fixture results,
not fresh STEP-import timings or universal promises.

Full presentation after a real Part geometry change remains about 9.23 s in
the measured Hole propagation case, and 10.25 s after Undo. Source occurrences
update correctly without Assembly material calculation, but broad presentation
preparation and GPU publication still cost time. See the
[measured follow-up](../performance/20261209-assembly-refresh-followup.md).
Assembly FEM expansion and broader imported-body editing remain deferred.
Native Linux runtime execution was not performed; the shared C++ implementation
and paired OCCT 8.0.1 pins remain unchanged.

## Storage recovery, local delivery and evidence

Candidate extraction exhausted disk space after the complete ZIP and all native
gates existed. The unchanged archive passed CRC, paths, member hashes and exact
source/runtime checks; incomplete extraction members were restored, followed by
the complete repository smoke. Generated build intermediates were retired only
after all build gates. Staged source was compared with the pristine package;
224 changed/generated files were copied and hash-verified before retirement.
The extra GUI checks then completed. Before signing, the verified disposable
candidate extraction and duplicate ZIP were retired after preserving 189 smoke
evidence files. The redundant pristine tree was also compared byte-for-byte
against the retained accepted candidate ZIP. It was retired only after the
signed archive was complete and its manifest signature, size and SHA-256
passed, leaving space for the finalizer's signed extraction and smoke. Original
user models, configuration and both accepted archives were retained.
All 271 original native fixture files were rechecked against their saved
SHA-256 inventory after verification and remained unchanged. No validation
gate was bypassed.

The stable root `zima-cad.bat` launches the same accepted GUI/CLI/updater in the
normal local build directory. Previous executables are backed up. Personal
`config/config.ini`, the launcher and Qt configuration retain their recorded
hashes; native DLLs match the clean build.

The [machine-readable record](20261209-windows-0901-public.json) records accepted
identities, test durations, factory export distinctions and log hashes.
Candidate/signed receipts are retained under `.dist-output/`; additional test,
public-download and local-delivery receipts are under `build/verification/`
and `build/release-0901/`. No signing keys or private browser data are published.
This English audit adds no application strings. Changed product text was
reviewed in all five languages; the explicit Part-limit localization check
and catalog validation passed as recorded in
[the scoped verification](20261208-active-part-placement-scope.md).
