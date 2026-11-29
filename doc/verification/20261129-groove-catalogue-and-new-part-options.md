# Groove catalogue choices and New Part workspaces

Date: 2026-11-29. Base commit: `0effeb1cb`. Windows development build,
Qt 6.11.0 and OCCT 8.0.1. The checks below passed on the Windows development build.

## Changes

- Groove standards are offered only for the selected profile and the exact
  cylindrical support's material side. Rectangular shaft grooves offer DIN 471;
  rectangular bore grooves offer DIN 472. Circular grooves use the same filter
  for their respective DIN 9925/9926 catalogues. Before selecting a support, the
  menu offers Custom only.
- An incompatible previously authored standard remains in the pending
  definition and appears as the combo's placeholder, outside its selectable
  options. Repair does not silently change the standard. The existing support
  lookup is shared with the failure path so replacement still updates the
  available choices when catalogue validation fails.
- Revealing catalogue fields grows the Groove properties window to its natural
  content height within the owning window. Small workspaces retain scrolling
  and accessible confirmation controls. This is local to Groove; shared
  placement, equations and reference-entry behavior are unchanged.
- New Part includes Modeling, Sheet Metal, Skeleton, Surfaces and Mechanics,
  using existing palette-aware icons and translation keys. Surfaces and
  Mechanics create ordinary Parts from the existing template with an active
  Body, then select the corresponding application mode. Skeleton naming and
  its template remain unchanged. Application-mode memory follows the existing
  per-document tab behavior; no new persisted mode field was introduced.

There is no native format, template, library-model or geometry-equation change.
No new user-visible strings or translation keys were introduced.

## Verification matrix

| Check | Scope | Result |
| --- | --- | --- |
| Native Groove contract | Both material sides and profiles; both reference orders; aligned/rotated sources; placed Bodies; independent analytic volume and material probes; repeated dimensions, catalogue width positions, source edits, unchanged confirmation, persistence, regeneration, reference loss, Undo/Redo | Passed |
| Groove GUI contract | Both sides/profiles and mouse reference orders; repeated inner/outer cylinder replacement; filtered catalogue repair; creation/editing, Cancel, unchanged OK, failed confirmation, whole Origin, inspection, Undo/Redo | Passed |
| Groove layout and localization | DIN fields in cs/en/de/fr/ru, Light -> Dark -> Light; sufficient-height and constrained-height workspaces; no extra kernel calculations during interaction | Passed |
| New Document GUI | All five Part choices and icons; cs/en/de/fr/ru; mm and inch templates; active Body and appropriate commands; save/reopen and returning to existing tabs; existing Skeleton, Assembly and Drawing behavior | Passed |
| Translation contract | Production source coverage, catalog validation and existing placeholder checks | Passed |

Local build, test logs, result JSON and Groove screenshots are under
`build/ui-options-20261129/`. New Part menu screenshots are
`build/new-part-modes-<language>-<theme>.png`.

Linux was not built or tested on this Windows host. The implementation remains
shared C++; no platform-specific modeling or dialog path was added.

## Committed package verification

The exact `e79ca6f0414c17de1e27b32b7fb80115c113bbb8` Windows package, build
`2026112901`, passed the unchanged Groove GUI verifier (76.527 s), New Document
millimetre matrix (53.187 s) and inch matrix (52.231 s). Each matrix covers all
five languages. Timings are observations, not speedup measurements.

The first isolated Groove attempt stopped at localization because the verifier
explicitly selects `config/localization` beneath its working directory. The
empty fixture did not contain those catalogs. The corrected setup copies the
exact packaged catalogs and templates, creates the verifier's `build` directory,
and explicitly selects the packaged start templates. No product assertion was
changed. All six additional package GUI cases then passed, and SHA-256 checks
confirmed that every original packaged source/runtime file remained unchanged.
