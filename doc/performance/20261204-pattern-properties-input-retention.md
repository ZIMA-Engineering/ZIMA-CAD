# Repeated Pattern Properties input retention

Status: accepted on Windows; the bounded input-scene reuse is retained.

## Trace and scope

The existing root Assembly Pattern editor prepares its references through
`prepare_derived_copy_edit`, publishes the real rollback input once and reuses
that scene only within the active dialog. Cancel and unchanged OK restore the
normal full-history packet but discard the displaced input. A later opening
therefore repeats scene preparation and GPU upload even with unchanged inputs.

This candidate extends the accepted Point input's bounded single scene slot to
ordinary linear/circular Pattern Properties. A typed entry prevents one command
from consuming another's input. Source runtime identity, generation, exact
container, owning View, normal publication, root editing context, Origin
visibility and inspection state must still match. Source refresh and the complete
existing Pattern reference preparation run on every opening. Only the prepared
viewer scene is reused; Pattern reference packets are not cached by this change.

The current full-history scene remains retained for Cancel/unchanged OK. Changed
OK, changed sources, another publication, tab/context changes, path mode and
unsupported states use the established path. The current transient preview and
its exact placement resolution are still regenerated from the pending values.
No shared placement solver, native format, geometric precision or user-visible
text changes. The Point lifecycle keeps its already verified behavior and shares
the same single optional window entry; this is not a second accumulated cache.

## Acceptance plan

- Actual Point/Pattern repeated opens and closes, at least one successful retained
  opening of each, zero material uploads on reused opening, unchanged state and
  camera, exact fresh-versus-retained rollback frames/packets.
- Linear/circular previews and their independent translation/rotation equations,
  actual Origin-axis selection, force-fresh invalidation and path-mode exclusion.
- Source geometry edit between sessions for both Point and Pattern, Cancel,
  unchanged/changed OK, native save/reopen, Undo/Redo, nested activation and the
  existing shared command/native GUI checks.
- Alternating representative large-Assembly measurements against the frozen
  accepted Point executable, reporting first and subsequent openings separately,
  work counts and memory; then navigation/selection identity checks.
- Localization review: no catalog additions are required. Linux and packaged
  Windows verification remain separate release requirements.

The baseline is `zima-cad-cpp-point-input-accepted.exe`, SHA-256
`846E7F1E3FB496503FEE7CAC5E92C159BC04E1E4E2FF7832C5BF971183630BDF`.
The ordinary development executable and the user's original models remain intact.

## Functional verification

The candidate builds. Actual command checks pass:
`ASSEMBLY_COMMAND_SCENE` (`tab-98029f15`), `DERIVED_COPY` (`tab-b3fecb28`),
`ASSEMBLY_HISTORY_CURSOR` (`tab-4030003c`) and `REFRESH_SCOPE` (`tab-47c5e4ed`).
This includes actual retained openings for both command kinds, no material upload
on reused opening, exact force-fresh framebuffer/packet comparisons, linear and
circular preview equations, current source geometry after explicit Part edits,
Cancel, unchanged/changed OK, native reopening, Undo/Redo and nested activation.

The first standalone runner entries labelled `PLANAR_PATTERN` and
`PATTERN_EXCLUSIONS` incorrectly set the general `DERIVED_COPY_ONLY` route and
repeated that suite. Those two entries do **not** count as path/exclusion coverage.
The private runner now uses `COPY_SAVE_ONLY` plus `PATTERN_EXCLUSIONS_ONLY`,
and the separately corrected suites must pass before measurement/acceptance.
No production dispatch was changed for this test-runner correction.

The correctly routed dedicated suites now pass: `PLANAR_PATTERN`
(`tab-b5afd1bf`) and `PATTERN_EXCLUSIONS` (`tab-e33fc902`), recorded in
`build/pattern-input-retention-specific-checks.log`. Coverage includes all five
languages, owned/existing paths, whole-Origin placement, plane/offset, private
Sketch return, preview, themes, native persistence, Undo/Redo, Cancel, unchanged
OK and failed confirmation. Actual exclusion-grip mouse checks cover whole
Bodies, nested Parts, root/nested Assemblies and Fillet sources with exact
occurrence identities and passive context. Alternating complete-operation
measurements and final navigation checks subsequently passed as recorded below.

## Measured complete operations

`build/pattern-input-retention-comparison.json` records four fresh serial
processes in A0/B0/A1/B1 order. Each performs four real Pattern Properties
openings, two Cancel actions and two unchanged OK actions. First openings are
reported separately from the three subsequent openings in each process.

| Action | Baseline median | Candidate median |
| --- | ---: | ---: |
| Repeated opening | 9,597.035 ms | 811.930 ms |
| First opening | 9,848.810 ms | 7,645.735 ms |
| Cancel | 298.828 ms | 208.237 ms |
| Unchanged OK | 344.722 ms | 201.878 ms |

Repeated opening improves **91.54%**. The two pairs of within-process repeated
medians are 9,131.130 to 904.061 ms and 9,849.410 to 729.558 ms. All openings
publish exactly one scene. Baseline openings upload material every time;
candidate openings upload only on the first opening. Every close publishes once
without an upload. Document state, camera, material and reference invariants pass,
with no material calculation and no save of the source fixture.

First openings are 8,897.120 to 8,244.660 ms and 10,800.500 to 7,046.810 ms.
This cache has no reusable entry on that first opening: these noisy first-opening
and close-time differences are observations, not an isolated claimed benefit of
the retained-input mechanism. First opening remains a separate optimization task.

Sampled peak working sets A0/B0/A1/B1 are 18,134,650,880 / 18,072,535,040 /
18,090,491,904 / 18,068,676,608 bytes. Sampled private bytes are 18,875,518,976 /
18,776,080,384 / 18,840,436,736 / 18,917,158,912. Memory remains comparable;
one-second process sampling does not establish a precise allocation peak.

## Final navigation and accepted snapshot

`build/pattern-input-retention-final-navigation.out.log` passes 24 hover samples
with the same 64 ordered candidate identities (SHA-256
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`).
Seven established framebuffer checks pass: five are exact and two differ in
one/six channels by at most one, within the existing tolerance. Twelve orbit
frames in each of three display modes, three pans, three zooms and actual mouse
orbit preserve the document, reference identities and base scene with no material
uploads, reference rebuilds or kernel material calculation. First presentation is
57,133 ms in that run; this is not evidence that initial loading was optimized.

The accepted private executable is `zima-cad-cpp-pattern-input-accepted.exe`,
SHA-256 `DEB009EE5E6334E90E440C810B34102F1CC777D20F6B16152EFCD8517B504354`.
The normal development launcher/executable and user models were not replaced.
No user-visible text changed. Linux and packaged-release verification remain
outstanding; this record does not claim that all command lifecycle targets pass.
