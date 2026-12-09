# Large Assembly presentation follow-up

## Measured remaining cost

The saved POKUS / ZE0118 Part 60 test updates the Part in a separate tab and
returns to the Assembly after a real Hole operation. The measured complete
return is 9.231 s; returning after Undo is 10.251 s. All displayed occurrences
update, Undo restores the original vertices and triangles, and the Assembly
does not invoke material calculation. These are native-file fixture results,
not fresh STEP-import measurements.

The Undo trace (`build/verification/pokus-part60-refresh-save-1208/workspace.log`)
contains these diagnostic intervals. They are nested or overlapping and must
not be added to estimate the complete operation:

| Interval | Time |
| --- | ---: |
| Source geometry refresh | 219 ms |
| Appearance preparation | 1,636 ms |
| Assembly Tree and selection | 44 ms |
| Authored annotation preparation | 962 ms |
| Mesh publication, including reference preparation | 2,352 ms |
| Assembly annotation wire/index update | 3,676 ms |
| Annotation exact-reference preparation | 864 ms |
| Triangle upload | 800 ms |
| Edge upload | 96 ms |
| Adjacency upload/preparation | 295 ms |

The display packet contains about 1.56 million triangles. The dominant remaining
cost is broad presentation preparation and publication, not source Part refresh
or Tree rebuilding. Faster activation and unchanged Sketch return do not remove
this cost after an actual topology change.

## Next bounded experiments

1. Retain prepared presentation and selection data per source geometry
   generation. A changed Part must replace its own data and update each of its
   occurrences, while unrelated Parts retain valid prepared data.
2. Keep occurrence transforms, visibility and styles separate from shared
   geometry buffers. Measure whether replacing the current flattened packet
   reduces full-operation time and memory before extending the approach.
3. Give annotation preparation explicit input generations. Reuse an annotation
   only when its referenced geometry, authored parameters and occurrence frame
   are unchanged. Retain exact reference geometry and selected solution sides.
4. Verify changed/unchanged sources, repeated and nested occurrences, multiple
   tabs, hidden Bodies, occluded-face cycling, source removal, Undo/Redo and
   native reopening. Compare complete model and selection output as well as
   operation counts, uploads, peak memory and user-visible latency.

These are follow-up experiments, not capabilities claimed by release
2026120901. They must preserve explicit regeneration, full numerical precision,
the last valid frame and native-file ownership. Any required persistence or
protected shared-placement change needs its existing approval process.

## External architectural references

Creo documents a lighter graphical Assembly representation and the ability to
replace a component representation with its full model. This supports separating
display readiness from full modeling data; it does not establish a performance
ratio for ZIMA-CAD. [PTC: Light Graphics Representations](https://support.ptc.com/help/creo/creo_pma/r13/usascii/assembly/asm/About_LIght_Graphics_Representations.html).

OCCT documents instances that reuse a connected object's geometry while retaining
their own transform and visibility. This is architectural evidence for shared
presentation, not a proposal to replace ZIMA-CAD's viewer or reference contracts.
The online documentation identifies OCCT 8.0.2; ZIMA-CAD's dependency remains
pinned to 8.0.1 on Windows and Linux. [OCCT: Visualization, Instancing](https://occt3d.com/dev/doc/overview/html/occt_user_guides__visualization.html).

Sources consulted on 2026-12-09. No product behavior or user-visible text changes
in this follow-up record.
