# Nested Assembly mate reference selection

## Cause and scope

The component-placement picker allowed descendant occurrence paths only for
round faces and tangent contact. Ordinary planar faces, datum planes, axes and
points were restricted to immediate children of the editing Assembly. This
prevented selecting a leaf Part's planar face while positioning its containing
subassembly. It was an interaction restriction, not a document-age issue.

The corrected command filter admits all already supported reference kinds at
any descendant depth. The first occurrence below the editing Assembly remains
the placement owner. Source reference entry accepts its complete subtree; target
entry excludes that subtree and accepts the owning Assembly's references and
other component subtrees. References outside an activated owning Assembly remain
excluded. The complete leaf occurrence path is persisted by the existing path.

The native solver, shared container placement, reference identities and native
document format are unchanged. Existing analytic supports resolve the references;
the fix introduces no geometry calculation, source flattening or new cache.

## Verification matrix

`ZIMA_VERIFY_CONSOLE_ONLY=1` with `ZIMA_VERIFY_SUBASSEMBLY_MATE_ONLY=1` runs the
regression in the real application. It creates private native fixtures and uses
the actual insertion menu, reference fields, View candidate cycle and mouse
confirmation. Cases cover native and STEP-derived Parts inside three-level
occurrence paths, repeated sources, both entry orders, and an owning Assembly
activated inside a displayed parent containing a second passive occurrence.

Each case checks:

- Planar face selection on both sides, stable owner-relative leaf paths and
  rejection of the wrong subtree or passive external occurrence.
- Exact signed plane distance and normal equations after preview, confirmation,
  native reopening and regeneration.
- Twelve successive signed-distance/Flip combinations, last valid placement
  after a missing reference, and repair.
- Nested point, axis and datum-plane Tree entry, plus Default Origin placement.
- Unchanged internal occurrence frames, grounded target and source files.
- One insertion Undo/Redo, reopening Properties and Cancel after a changed draft.
- No material calculations during insertion, mating or inspection.

Additional existing component-property, component-reference-flow, round-face,
Skeleton and source-selection regressions are run with the candidate.

## Results

Windows local validation passed on 2026-12-09:

| Check | Result | Complete run time |
| --- | --- | --- |
| Nested mate GUI matrix (all three fixtures) | Passed | 14.878 s |
| Component reference flow | Passed | 5.168 s |
| Cylinder mate GUI | Passed | 10.211 s |
| Sphere mate GUI | Passed | 2.948 s |
| Tangent mate GUI | Passed | 28.735 s |
| Component sources GUI | Passed | 5.169 s |
| Skeleton limits GUI | Passed | 12.768 s |
| Native component-property command contract | Passed | Not benchmarked |

GUI checks use the real Windows application on a private desktop. These times
describe the complete verification runs, not a claimed modeling speedup.
Logs and screenshots are retained under `build/verification/` with the `0903`
suffix; the final nested matrix is `subassembly-mate-local3-0903`. Two earlier
fixture assertions were corrected: a snapshot witness needed its document name,
and source loading legitimately updates display labels to source filenames.
Independent authored-frame checks remain before mating, followed by complete
snapshot equality checks through mating and persistence.

The immutable Windows release candidate must rerun the nested matrix and the
six GUI regressions above before publication. Packaged gates, signing and public
download verification are recorded separately in the release audit. Native Linux
execution is not performed on this Windows host. The finite matrix does not
claim every possible topology, mate combination or Assembly size.

Localization review: no user-visible strings changed. The five existing
catalogues retain their keys and placeholders. Coverage validation passed for
5,980 keys in each of `cs`, `en`, `de`, `fr`, and `ru`, including 5,507 production
translation calls, nonempty translations and matching formatting placeholders.
