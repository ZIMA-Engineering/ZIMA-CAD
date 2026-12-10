# Windows 2026120903 public acceptance

Published release: [2026120903](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026120903).
Publication time: `2026-12-09T14:57:50Z`.
Immutable source: `35c95fabbc6eb12bb3c4d48a839096460eb4cafd`; tag `ZIMA-CAD-2026120903`.

This focused repair enables supported descendant references while positioning a
subassembly. Ownership remains with its immediate Assembly. See the
[finite geometry and GUI matrix](20261209-subassembly-mate.md).

## Accepted distribution

The signed ZIP is 1,356,655,184 bytes, SHA-256
`f1c25da39a1f8d55c86b464218cacf2ac2178ad1433d1f5b405f36660682bc9b`. Committed-source export, dependency closure, archive paths,
CRC, extraction, candidate and signed Windows smoke passed. GUI, CLI and updater
identities match the release. All 26 mandatory native/GUI gates passed, and the
candidate loaded all 1,705 factory native assets with hashes unchanged from 0902.

Seven additional packaged GUI runs passed: the three-case nested mate matrix,
component reference flow, cylinder mates, sphere mates, tangent mates, component
sources and Skeleton limits. They use the actual packaged runtime on a private
Windows desktop. The nested matrix covers native and STEP-derived sources,
repeated subassemblies, nested activation, exact equations, source ownership,
Default Origin, persistence and Undo/Redo. It does not claim exhaustive coverage
of all topologies, constraint combinations or Assembly sizes.

Anonymous downloads match the accepted assets and GitHub digests. Ed25519
signature, safe extraction and trusted/current updater checks passed.
Previous-installation switching was not rerun. Native Linux execution remains
unverified; the implementation and factory assets are shared C++ sources.

## Delivery and cleanup

The repository `zima-cad.bat` launches the same accepted GUI, CLI and updater.
Personal configuration, custom appearance palette, projects and the launcher
are preserved. Existing user processes were not terminated. Unfinished local
robot libraries and unrelated pending feature changes are absent from this
commit and package.

The first candidate attempt stopped because the old staging source contained
generated test files and changed test configuration. Those files were retained
separately, and the source was restored against the signed 0902 inventory.
The ordinary candidate builder then independently verified that source against
Git, exported the new commit and completed its full build and acceptance gates.

Finalization completed the signed archive and signatures but stopped during
fresh extraction because the disk ran out of space. The redundant pristine
candidate tree was removed only after comparing every member with its retained,
verified candidate archive. Acceptance then resumed on the exact signed ZIP:
publisher signatures, the standard safe archive validator and the complete
standard Windows smoke were rerun successfully. The recovery harness initially
used incorrect signature canonicalization; using the existing release canonical
serializer resolved that harness error without changing any signed bytes.
The same verified extraction was reused for the public download checks, which
again verified every original archive member. The original failure and recovery
remain in the retained signing log.

At the user's request, 492 obsolete test binaries/runtime files were deleted
from explicitly checked build subdirectories, retaining models and test logs.
Their recorded logical size was 1,441,131,896 bytes. Current executable and
personal configuration hashes were verified unchanged. Local compiler objects
were also losslessly compressed with byte hashes and timestamps preserved.
Nine older retained executable copies were subsequently removed from the local
build root, another 260,314,112 logical bytes. Current and running images remain.
Another 63 obsolete delivery/test executable copies were removed from reviewed
verification directories, totaling 1,866,130,432 logical bytes. Across these
three cleanup steps, 564 files (3,567,576,440 logical bytes) were removed.

Machine-readable evidence: [publication record](20261209-windows-0903-public.json).
