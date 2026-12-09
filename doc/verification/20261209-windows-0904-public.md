# Windows 2026120904 public acceptance

Published release: [2026120904](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120904).
Publication time: `2026-12-09T18:08:06Z`.
Immutable source: `b826d0ffbf897253eec2a464c84d36676c685909`; tag `ZIMA-CAD-2026120904`.

This release adds multi-turn Assembly angles, manual scalar increments and
visible motion limits, PDF tabs and printing, and parent navigation above Home.
It includes the earlier nested-subassembly mate-selection repair. Details and
finite focused matrices are linked from the [release notes](../releases/2026120904.md).
Native document formats are unchanged.

## Accepted distribution

The signed ZIP is 1,359,392,962 bytes, SHA-256
`47b434c07a1ce13b26f335168bad6afbe94658d41b9cf88d1530bff1053f06e0`. Committed-source export, dependency closure, archive paths,
CRC, extraction, candidate and signed Windows smoke passed. GUI, CLI and updater
identities match the release. All 26 mandatory native/GUI gates passed, and the
candidate loaded all 1,705 factory native assets with hashes unchanged from 0903.

Nine additional packaged GUI runs passed: PDF tab lifecycle/rendering, motion
controls, nested subassembly mates, component reference flow, cylinder mates,
sphere mates, tangent mates, component sources and Skeleton limits. They use
the actual packaged runtime on a private Windows desktop. The complete shipped
source/runtime inventory was unchanged after these tests.

A further full Assembly/Mechanisms GUI matrix passed on the release executable
whose hash was checked against the signed inventory. It covered all five
languages, nested ownership, ordinary selection, manual motion, Properties,
anchoring, connections, source invalidation and native history.

Anonymous downloads match the accepted assets and GitHub digests. Ed25519
signature, safe extraction and trusted/current updater checks passed.
Previous-installation switching was not rerun. Native Linux execution and a
physical printer are unverified. PDF print tests use physical-size witnesses
and independent rendering of the generated PDF output. This does not certify
every printer driver. PDF printing is raster output at printer resolution.

## Local delivery and retained data

The repository `zima-cad.bat` launches the same accepted GUI, CLI and updater.
New PDF runtime dependencies come from that accepted package. Existing personal
configuration, appearance palette, projects and launcher are preserved; running
user processes were not terminated. Personal robot libraries remain excluded.

Generated test data from the preceding source stage was retained separately.
The stage was restored against the signed 0903 inventory, then independently
verified and refreshed by the normal committed-source builder. Redundant public
0903 source/runtime extractions were removed only after full hash verification;
signed archives and test evidence remain retained. Further storage recovery,
if required, is described in the machine-readable record.

The first candidate extraction exhausted disk space after all 26 mandatory
gates had passed. The unchanged complete archive passed the standard path,
CRC and per-member hash validators. Its redundant pristine tree was matched
against that inventory before retirement, and the partial extraction was
discarded. A fresh extraction and the complete standard Windows smoke then
passed. No native test was skipped or weakened during this recovery.

For signing, smoke-created project/configuration files were preserved outside
the verified candidate, and empty smoke-created directories were removed. The
repository finalizer initially attempted another complete staging copy. After
that copy exhausted disk space,
a lifecycle hook consumed that validated disposable input by an atomic directory
move at the finalizer's copy boundary and verified every member hash again.
The immutable candidate archive and smoke evidence remained retained.
Signing, source/tag binding, archive checks,
fresh signed extraction and the complete signed smoke all remained unchanged.

The finalizer completed signing but exhausted disk again during its verification
extraction. Its temporary trees were automatically removed. The unchanged signed
archive was checked independently against the candidate inventory, publisher
manifest and installed-build attestation. One fresh extraction then ran the same
repository archive validator and complete Windows smoke, including all 1,705
factory loads. Only that successful recovery produced signed acceptance. The
original finalizer exit was a failure; it is not reported as a successful run.

Machine-readable evidence: [publication record](20261209-windows-0904-public.json).
