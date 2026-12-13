# Windows 2026121301 public acceptance

Release: https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121301

Immutable source/tag: `befb0924946d1acfe730277f8b41be54b15f6876` / `ZIMA-CAD-2026121301`. Archive size:
1,383,563,514 bytes. SHA-256: `8be30dba8e5d89bb3f6e525985bdb63153f615e96acc0f1ea1a955313a935dbb`.

This Windows release includes Assembly FEM studies with whole-Part or individual
resulting-Body selection, explicit bonded connections, material-aware T4/T10
linear statics, exact condition identities, nested result display and native
Assembly persistence. The [integration record](20261213-assembly-fem-integration.md)
documents the finite scope, geometry checks, format conversion and limitations.

The repository candidate pipeline passed all 26 required checks: 17 sheet branch
gates, three existing FEM gates, Sketch toolbar, two spline and three gear gates.
Nine additional Assembly/FEM native targets passed against this exact committed
build. The delivered runtime passed four additional GUI runs: coupled Assembly
FEM, existing Part FEM, and New Document with millimetre/inch templates in all
five languages. All 1705 packaged native
factory assets loaded successfully.

The candidate and signed archive passed dependency, path/collision/member length,
CRC/SHA-256, safe extraction and native smoke checks. GUI, CLI and updater report
the tagged identity. GitHub draft assets matched local size/digests before
publication. An anonymous public download was SHA-256 verified, its Ed25519
publisher signature verified, and its safely extracted updater reported trusted
and current. This verifies the new public installation, not an upgrade simulation
from every preceding installation.

The accepted binaries were promoted to both established local build locations.
The root `zima-cad.bat`, user configuration, appearance settings and Qt configuration
hashes remained unchanged. The BAT-selected runtime passed its isolated native
New Document check. Previous local executables were retained for recovery.

Linux runtime execution was not performed. Assembly-owned cut/derived outputs
without Body mapping remain unavailable; nonlinear/frictional contact, dynamics
and Assembly thermal analysis are outside this release.

Detailed identities, results and evidence hashes are in the accompanying JSON.
