# Assembly sphere/plane and cylinder/plane tangency

Status: Windows implementation and the native/GUI regression matrix passed;
delivered to the normal local launcher. Linux remains unverified.

## Scope and authorization

The user explicitly requested a new Assembly tangent mate, initially a sphere
against a planar face, subsequently extended to a cylinder/plane pair, and authorized the associated file changes. The mate uses
the existing placement row identity, exact reference identities and persisted
side flag. It adds `tangent` to the native mate-kind values in schema 53, without
adding fields, a sidecar, a legacy loader or a new format version. Both Assembly
start templates must be rewritten and reopened with the changed implementation,
then exercised by the actual New Document GUI gate before delivery.

The protected Toyota project remains read-only. The earlier schema-53 inventory
and verified backups remain applicable; this additive kind does not rewrite any
existing user document. Old executables cannot read a row using the new kind.

## Exact geometric contract

For sphere centre C, radius R > 0, plane point P and oriented unit normal n:

```text
dot(C - P, n) = side * R
Q = C - side * R * n
side = +1 when flip is false, -1 when flip is true
```

Q lies on the supporting plane and is one radius from C. The sphere centre and
radius come from persisted analytic surface data, independently of display
vertices. The plane uses the existing exact planar-reference resolver. Either
support may belong to the moving immediate occurrence; the other remains fixed.
An isolated tangent mate adds one scalar constraint and leaves five rigid-body
degrees of freedom. It does not align the sphere's orientation.

For a cylinder, use a point C on its exact authored axis and its radius R in the
same signed-distance equation, and add `dot(d, n) = 0` for unit axis direction d.
These two equations leave four rigid-body freedoms in isolation. Both moving
supports and initially normal-to-plane cylinder axes are in the test matrix.
This mate does not couple angular and linear displacement (no no-slip rolling).

This is a bilateral mate to the infinite supporting plane, consistent with the
existing planar placement references. It does not prove that the contact lies
inside a trimmed face, prevent collision with other faces, model contact loss or
implement general cam/roller contact. Those are distinct mechanism/contact gates.

The existing flip flag is an absolute contact-side choice. Zero offset and no
distance/angle limits are required; these controls are disabled for tangency.
Reference loss retains the last valid component pose. Conflicting rows must fail
atomically. Ordinary shared Part/container placement is outside this change.

## Completed verification matrix

| Area | Required coverage | Result |
| --- | --- | --- |
| Native contact | Both shapes, both moving supports, both sides, three orientations, six successive changes; independent contact equations and four/five DOF | Passed, 144 poses |
| Source changes | Radius and target pose changes; no dependence on tessellation | Passed |
| Stability | Repeat unchanged solve, reference loss/repair, conflicts, invalid offset/limits | Passed |
| Persistence | Native row identity and side, save/reopen, Undo/Redo | Passed |
| Command path | Component properties and CLI, both orders/sides, existing sphere and cylinder mates | Passed |
| Actual GUI | View selection, repeated side changes, replacement, independent eyes, resizing, OK, Cancel, unchanged OK and calculation counts | Passed, four shape/moving-support cases |
| Localization | All five catalogs and translated dialog controls | Passed, cs/en/de/fr/ru; six GUI runs including both Czech themes |
| Templates | Rewrite both units, New Document with editable context and commands | Passed, mm/in, all five languages |
| Platform | Native Windows | Passed |
| Platform | Linux | Not run on this Windows host |

Build logs: `build/verification/tangent-mate-build-1207-c.log` (full candidate)
and `build/verification/tangent-mate-build-1207-d.log` (GUI verification correction).
The sequential runner is `build/verification/run-tangent-1207.py`. Tests ran
after compilation and runtime copying finished, never concurrently with a build.

Final native evidence is in `build/verification/tangent-final-1207-c/results.json`:
Assembly 2.353 s, construction commands 0.687 s, component properties 0.263 s,
native mechanisms 0.423 s, translations 30.194 s, existing sphere GUI 2.564 s and
existing cylinder GUI 7.507 s. The tangent-specific native matrix took 1.00804 s
inside the Assembly suite; it includes serialization and other checks, not just
the solve. The final tangent GUI result is
`build/verification/tangent-final-1207-d/results.json`: four cases passed in
21.560 s, with no body calculations after fixture preparation. These are suite
durations, not measured pointer-to-frame latency or large-Assembly speed claims.

The earlier tangent GUI assertion treated lazy opening of a clean source Part
for Family choices as a document edit. Candidate d corrects the verification:
all previously open documents must remain identical, and any newly opened source
must be clean at revision zero. Subsequent draft checks compare the post-open
baseline. No production code was changed to suppress this legitimate source load.

## Templates, localization and guide evidence

`build/verification/tangent-templates-1207/results.json` records verified backups,
native rewrites and GUI New Document checks (53.011 s for mm; 52.767 s for in).
Both rewrites were byte-identical to their tracked originals, so no artificial
template content change was committed. Original files were not replaced.

`build/verification/tangent-locales-1207/results.json` records six successful
runs, 18.364–21.494 s each. Native dialog captures were visually inspected in all
five languages and both themes. Ten unedited localized sphere/cylinder captures
are included in `doc/guides/images/dialogs/{cs,en,de,fr,ru}/tangent-*.png` and the
five Assembly guides. Existing user settings remain unchanged.

Website/offline guide validation passed: 932 HTML pages, 26,967 local references,
five-language coverage and the exact native capture/runtime/public inventory.

## Local delivery

`build/verification/postrelease-tangent-native-delivery-20261207/receipt.json`
records verified backups and installed GUI/CLI SHA-256 values. All 224 candidate
runtime DLLs matched the existing runtime. The installed GUI repeated all four
tangent cases successfully in 22.651 s; the installed CLI returned build info.
The root `zima-cad.bat`, user configuration and both templates retained their
original hashes. No user model or public release was overwritten.

- GUI: `bc5ff2861ba21feb95fd503b524176cc54a0baca709f454ba45f77d1bf9e9b59`
- CLI: `ef380c9a0391a70588f42f9dd6c4626f09c91095009dfa38f6ffc3ca8ed2e1cc`

## Explicit remaining coverage

The new tangent GUI matrix uses direct Part occurrences. It does not establish
exhaustive nested tangent picking, every combination with other mates, or actual
free dragging along the tangent manifold. Existing nested ownership tests in
the broader Assembly suite are not a substitute for those additional variants.
General curved-surface contact, finite-face containment, rolling, mechanism
playback and Linux verification are outside this completed tangent gate.
