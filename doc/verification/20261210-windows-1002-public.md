# Windows 2026121002 public acceptance

Published release: [2026121002](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121002).
Publication time: `2026-12-10T22:51:58Z`.
Immutable source: `9bfdc1c3f72dd5f6338b3a3491438553f84b1ec8`; tag `ZIMA-CAD-2026121002`.

This release optimizes active Part/Assembly reference entry, Sketch editing,
unchanged tab navigation and changed material publication. It includes Ctrl
component selection with batch actions, two distinct tread patterns and the
Rotate/Flip terminology correction. See the [release notes](../releases/2026121002.md)
and [owned-Sketch measurements](20261210-owned-sketch-return.md) for measured
examples and their finite scope. No native document-format change is introduced.

## Accepted distribution

The signed ZIP is 1,380,000,727 bytes, SHA-256
`fb228686739816d7c15c1fdbed210de4bb507fa3f99bd69359f4ed12c49d02f4`. Committed-source export, dependency closure, archive paths,
CRC, member hashes, fresh extraction and full candidate/signed Windows smoke
passed. GUI, CLI and updater identities match the immutable release source.
All 26 mandatory gates and 15 additional native contracts passed, including
Sketch contour dragging, dimension commands, Assembly Sketch Properties and
ordinary Sketch Properties.

All 1,705 factory native documents loaded with the packaged reader. Eighteen
additional packaged GUI runs passed: Assembly navigation, changed Extrusion OK
and owned-Sketch return, placement references, component colors/Ctrl selection,
immediate/nested Sketch editing, Sheet profiles/boundaries, tread textures,
millimetre/inch templates, update review and Feature-owned Sketch/type/side/
modeling behavior. Their original 27,945 source/runtime
inventory members remained unchanged. GUI tests used a private Windows desktop
and did not send input to the user's application. The accepted GUI SHA-256 is
`cc1f6b8c9222f6645c10a67f2f67acda99e874074c664828664ed24c29d651df`.

Anonymous asset downloads match the accepted files and GitHub digests.
Ed25519 publisher signature, safe public extraction and trusted/current updater
checks passed. A complete upgrade from the older installation was not rerun;
the reported modified `bending-tools.json` failure is not claimed fixed.
Native Linux execution remains unverified. These are finite checks, not a
timing or correctness guarantee for every document or hardware configuration.

## Local delivery and main branch

The new local GUI, CLI and updater were made available for user testing before
public acceptance finished. Their bytes now match the publicly verified package
at both established local launch paths. Configuration, appearance palette,
launcher and `qt.conf` were preserved during delivery; previous binaries remain
available locally. Public verification does not require replacing an already
matching running executable.

The complete development and release histories were merged into `main` without
rewriting published commits. The user's primary checkout now uses `main`;
13 modified tracked files and 5,501 untracked paths were preserved at the switch.
Future completed work is committed and pushed there. The release tag remains
bound to its exact source commit.

Signing copy handling: verified atomic move of consumed candidate into standard finalizer staging; candidate archive retained. All standard source, signature, archive,
extraction and full smoke checks remained active.

Post-publication cleanup removed two disposable staging trees and two unsigned
candidate archives. Current/previous signed packages and public runtimes,
development builds/SDKs, source work, user settings/models and verification
records remain retained. The observed free-space increase was approximately
9.92 GB. Candidate validation reports remain available;
their archive bytes were retained through signing and public acceptance.


Machine-readable evidence: [publication record](20261210-windows-1002-public.json).
