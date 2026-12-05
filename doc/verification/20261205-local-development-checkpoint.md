# Windows 2026120501 local development checkpoint

The user authorized an interim commit/push and a personal Windows binary on
2026-12-05, followed by continued repair and performance work. This is a local
development delivery, not acceptance or publication of a signed portable release.
The previous public 2026120401 tag and package remain immutable.

## Scope

The checkpoint retains the accumulated native Fillet/Chamfer end repairs,
Assembly reference/annotation and picking-cache work, command lifecycle changes,
numeric-placement disclosure and dialog sizing, current cross-Part reference
policy, native serialization optimizations, localized manufacturer navigation,
original engineering-table artwork and verified English factory Tree names.
The shared C++ implementation and OCCT 8.0.1 dependency pin remain unchanged.
New and changed UI text has five-language coverage. The detailed finite tests and
measured limitations remain in the
[interaction audit](../performance/20261204-assembly-interaction-audit.md) and
[development handoff](../AI/CURRENT_DEVELOPMENT_HANDOFF.md).

Personal configuration, browser data, private project/backup files and user-added
YASKAWA source models are not checkpoint publication input. The existing
`zima-cad.bat` remains the normal development entry point. Local executable
replacement must preserve a recoverable copy of the preceding binary.

## Remaining work

The large Toyota cut still takes 38.54 seconds to become ready; the first Save
after it takes 757.36 seconds in the recorded case. The latter includes 422.64
seconds of exact physical analysis and 322.91 seconds of native saving.
Component insertion opening still takes approximately 7.15 seconds in the
unprofiled large-Assembly run. These are outstanding performance defects, not
accepted target timings. Native serializer reuse improved one warmed save pair
by 24.5 percent with byte-identical output; that is not a full cut/Save speedup.

Continuous purple-point dragging, the full active-Part modeling lifecycle in
large Assemblies, the queued Bend/Unbend work and nested group ownership still
need completion as recorded in the handoff. Hypoid solid generation/contact
verification remains pending. Mechanism implementation remains assigned to the
following release. Linux execution and portable release acceptance are not
provided by this local Windows checkpoint.

## Delivery verification

Build and focused acceptance logs are retained under
`build/verification/local-checkpoint-20261205/`. The Release GUI/CLI and affected
test targets built successfully. The focused run passed 18 of 19 tests in 593.48
seconds. The numeric-fields invocation failed its common real-cursor prelude:
missed Leave/release cleanup. An unchanged diagnostic rerun passed the complete
numeric contract under Fusion, Windows and Windows11 (3/3, 50.57 seconds).
The intermittent cursor failure remains recorded; its cause is not established
and no product fix or weakened assertion is claimed. A signed release still
needs its independent acceptance gates.

Passed coverage includes native Fillet/Chamfer, cache storage, document and
transaction persistence, Save properties, snapshot immutability, adaptive picking,
annotation caches, source-wire and rigid-translation GPU contracts, 720 dialog
layout cases, five-language translations, manufacturer navigation and actual
drawn Feature/cut GUI flows. The manufacturer checker reports 21 first-level and
72 second-level entries, 470 localized labels, 17 original logos and 33 websites.
The existing factory audit records 1,092 checked Parts, 1,089 renamed and no
failures, with independent regeneration comparisons; it was not rerun here.

The local GUI, CLI and updater report 2026120501. They are development builds
from the working tree based on `94df0f4d54dac0f01c556c301b8602f7b91e099a`, with
`source_modified=true`, not binaries claiming clean release provenance.
Installed GUI SHA-256:
`25facf28ad0ae0bf2e12772061e37d8b486c437d211a608e8aad28cf387eabc2`.
All three previous executables are retained in the evidence directory's
`previous-runtime/`; `local-install.json` records old/new hashes. Personal
`config/config.ini` and root `zima-cad.bat` hashes remained unchanged.

The installed normal-path GUI passed the drawn-cut smoke: exact support/side
references, actual material removal (6000 to 5284.25 cubic millimetres), Save,
Undo/Redo and native reopen. The installed newer system D3D compiler DLL was
retained; all 223 other compared runtime DLLs matched the candidate. No running
user application was terminated. No release tag or portable package was created.
