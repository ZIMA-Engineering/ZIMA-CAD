# Protected Toyota opening investigation

Status: current-format recovery opens and regenerates on isolated copies, but
historical Skeleton geometry equivalence fails. Recovery is a separate follow-up;
no original document has been replaced or approved recovery published.

## Confirmed cause and scope

The user's screenshot identifies `ZE0176-0101-0000.asmz` and the error
`Unsupported ZIMA-CAD Assembly document format`. Its native INI version is 37,
and its Assembly payload version is 49. The current reader requires 40 / 52
and rejects the file before loading component geometry.

The Assembly has two immediate Part sources, both native format 50 (current 58):

- `ZE0176-0101-0000_SKELETON.prtz`
- `G92K1-100.prtz`

The original Assembly and both sources match SHA-256 hashes of the existing
backup `.local-backups/20261201-format-extension-ZE0176-691bdab9`. The inventory
and subsequent diagnostics are under `build/verification/toyota-recovery-20261206`.
Other project Parts and Drawings are not covered by this Assembly recovery yet.

## Verification method

Use the existing explicit offline preparation tool, never a permissive legacy
branch in the product reader. For the Skeleton, restore a missing explicit Loft
correspondence from the saved exact reference rails before calculating. Keep a
separate diagnostic copy of the old saved geometry for independent comparison;
it must never become a dependency or be presented as a freshly calculated model.

Calculate the recovered Part history, compare native geometry and reference
identities with that saved baseline, save and reopen the result. The explicit
`--final-properties` verification option analyzes final material while omitting
repeated scalar integration at every historical boundary; it does not skip
geometric operations or alter precision. Compare final volume/area and native
geometry independently, and inspect reference differences rather than accepting
a version-number edit or a matching new calculation as proof of preservation.

After both source Parts pass, prepare the Assembly beside them, check retained
occurrence identities, placements and reference definitions, native readback and
explicit regeneration. Verify actual GUI opening and visible geometry on that
isolated copy. Recheck original hashes. Replacing protected originals requires
the user's approval of the concrete verified result.

## Results so far

- Read-only source/backup hash check: passed for the Assembly and both Parts.
- Skeleton preparation: native authored readback passed; 34 saved boundaries
  were available as an oracle. One Loft correspondence was restored from saved
  rails. This is preparation, not verified geometry recovery.
- An initial regeneration diagnostic was stopped because its prepared copy no
  longer contained the saved baseline after the Loft definition was repaired.
  The offline tool now supports a separately named baseline output.
- An all-boundary physical-analysis diagnostic was stopped after profiling
  showed repeated historical spline-face integration. Final-property validation
  remains required; no product performance result is claimed from this change.
- Skeleton final-property recalculation: all 34 operations completed with no
  calculation errors. Authored definitions were unchanged by calculation, and
  native save/readback matched exactly. This does not establish equivalence to
  the old saved geometry.
- Comparison with the saved oracle failed: final reference curves and semantic
  reference sets differ. Four old face rows were unmatched and 32 new face rows
  were unmatched; table indices alone are not the reason. The stored final
  volume differs by approximately 5.8644 mm3 and area by 1.3407 mm2.
- Independent BRep validation accepts both old and recalculated final shapes
  (1176 faces each). Bidirectional Boolean differences are invalid, so they
  provide **no proof of equivalence or reliable difference volume**. Their
  approximate integral values must not be used to approve the conversion.
  A nearest-centroid face-measurement diagnostic localizes differences around
  the Loft and its Fillet, but is not an exact correspondence proof.
- `G92K1-100.prtz` recalculation and complete native readback passed (one import
  operation, zero calculation errors). Its authored history, Body ownership,
  reference curves and all 6341 face identities match. The semantic comparison
  permits only newly added exact-surface data and reports no other differences.
  Area is unchanged; final volume differs by approximately 0.000003344 mm3,
  within the existing comparison tolerance. The strict raw packet comparison
  correctly identifies the newly added exact-surface metadata.
- Skeleton recovery is therefore **not approved for promotion**. An isolated
  diagnostic reversed both Loft profile traversals while preserving each paired
  point. Its calculation/readback passed but comparison still failed with the
  same missing face counts and almost identical scalar differences. It is not
  a repair and is not used as the candidate.
- A separate exact-surface sampling diagnostic passed analytic identity and
  translated-box controls. It evaluated 27952 trimmed-surface points in each
  direction and measured native point-to-face distances, without display
  tessellation. Each direction has 12 faces with witnesses beyond 1e-6 mm;
  the largest sampled distance is approximately 0.002279452 mm. This exceeds
  the authored 0.001 mm tolerance. Eight faces per direction had no interior
  grid samples; this finite diagnostic is not an exhaustive equivalence proof.
  It does positively demonstrate a changed shape at the reported witnesses.
  Evidence: `skeleton-surface-distances.json`.
- Current-format Workspace verification on 2026-12-07 passes the actual CLI
  open/regenerate/save/close sequence for the Skeleton (116.43 s) and Assembly
  (103.79 s). The initial diagnostic tried preparing the Assembly before its
  source Skeleton had saved calculated geometry; correcting the test order
  required no product change. Evidence: `toyota-recovery-20261207/workspace-v2`.
- Independent decoded Assembly payload comparison retains all authored data,
  including placements and references; only schema version 51 becomes 52.
  Skeleton history after Save differs only in equivalent support-plane
  snapshots: 16 planes, maximum normal difference 9.48e-16 and offset difference
  6.83e-13 mm. All other fields match the prepared authored definition.
- Exact retained shape and compound bytes, vertices and triangles match the
  previously sampled candidate. Its demonstrated historical geometry difference
  therefore remains. Physical results after Workspace Save are not bitwise equal
  to the earlier offline calculation (volume differs by about 1.03e-6 mm3 and
  area by 1.86e-9 mm2); no bitwise physical-equivalence claim is made.
- The current original-to-candidate reference comparison also fails. It compares
  1314 original rows against 1094 current rows, with 252 unmatched original and
  32 unmatched current rows. These current compact-reference counts must not be
  substituted into the earlier unpruned comparison above. The native shape
  discrepancy already independently blocks recovery approval.
- Actual exposed-window opening passes with the current GUI
  `4ae4f69b5e99b387955e566defacd8078bae99c1dcd964ba08aa721a1212015b`.
  Opening to the first presented frame takes 44.82 s on this isolated Toyota
  copy; the 1400x950 viewport renders 66,409 triangles on the NVIDIA GPU.
  This automated rendered-frame gate is not a screenshot inspection or proof
  of historical equivalence. GUI exit succeeds, all three recovery inputs and
  all protected original hashes remain unchanged. Receipt:
  `workspace-v2/gui-opening/receipt.json`.

No application-visible strings were added by these offline tool options.
Verification is Windows-only so far.
