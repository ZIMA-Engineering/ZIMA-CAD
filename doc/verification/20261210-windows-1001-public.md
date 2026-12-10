# Windows 2026121001 public acceptance

Published release: [2026121001](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121001).
Publication time: `2026-12-10T10:28:51Z`.
Immutable source: `7598ef38e0f67d515d4aabdce448afb53a81d9c5`; tag `ZIMA-CAD-2026121001`.

This combined release includes changed-library update review and configuration
preservation, Fillet and Loft repairs, Pattern textures and nested Patterns,
the native V-belt pulley, basic mechanism motor, spring preview and Point
visibility, the XZ leaf example with current Feature Properties, and component
replacement with repair in the owning Assembly. See the
[release notes](../releases/2026121001.md) and their focused verification links.

The approved pulley extension writes Part INI 60 / payload 83. The version-9
59 / 82 baseline remains readable through the internal conversion chain. Factory
assets and start templates were converted and verified. Assembly and Drawing
formats are unchanged. The unfinished transmission-mate Assembly extension and
personal robot libraries are excluded.

## Accepted distribution

The signed ZIP is 1,377,981,231 bytes, SHA-256
`4531327f4bd439e8dd34ca3b91e2dc55ecd2a3647e5e332dc9c1b65b2bec2530`. Committed-source export, dependency closure, archive paths,
CRC, member hashes, fresh extraction and full candidate/signed Windows smoke
passed. GUI, CLI and updater identities match the release. All 26 mandatory
gates, 15 additional native contracts, 36 signed-installer tests, 25 update-choice
GUI cases across five languages, and update-shutdown handoff passed.

All 1,705 factory native documents loaded with the packaged reader. New Part and
Assembly creation from the millimetre and inch templates passed in the GUI.
Fourteen additional packaged GUI runs passed, covering update review, pulley,
Loft, motor, existing Assembly modes, Fillet preview and edits, appearances,
both template unit systems, Pattern textures and Pattern of Pattern,
Flexibility, XZ leaf/current Properties, and component source/Family ownership.
Their original 27,927 source/runtime inventory members remained unchanged.
The accepted GUI SHA-256 is `fc50872231424fc0e62e72b342a3774b8f7ff1c1c87c635595e853bdad0c6c91`.

Anonymous asset downloads match the accepted files and GitHub digests.
Ed25519 publisher signature, safe public extraction and trusted/current updater
checks passed. Previous complete-installation switching was not rerun. Native
Linux execution remains unverified. These are finite checks; the spring preview
does not establish force or stress analysis, and foreign-CAD parametric import
is not part of this release.

## Local delivery and storage recovery

The stable repository `zima-cad.bat` and pinned shortcut use the accepted local
GUI executable. GUI, CLI and updater hashes match the public package. Existing
native dependencies were checked; personal configuration, appearance palette,
launcher and `qt.conf` were preserved. Previous binaries remain available locally.
Local delivery used the fully accepted signed archive while upload was still in
progress; subsequent anonymous-download verification confirmed identical binaries.

The first archive creation failed with disk full after all mandatory gates had
passed. The user removed reviewed reproducible build/test copies. Protected
models, configuration and the prepared application retained their hashes.
Resumption rechecked Git source, binary identity and the complete original file
inventory, then created a new archive and ran fresh extraction and full smoke.
No failed run is counted as a pass and no required gate was skipped.

GUI-test-generated preferences and an empty updater-state tree were retained
outside the candidate before signing. They are absent from the archives.
To bound disk usage, the unchanged repository finalizer consumed the validated
disposable package by an atomic move at its copy boundary. Every moved member
was rehashed; the immutable candidate ZIP remained retained. Tag/source binding,
signatures, archive checks, fresh signed extraction and complete signed smoke
all remained active and passed.

Machine-readable evidence: [publication record](20261210-windows-1001-public.json).
