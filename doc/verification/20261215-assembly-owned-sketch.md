# Assembly Part Feature and owned Sketch return, 2026-12-15

## Scope and controls

Baseline 58cb2a36a. Windows Release, OCCT 8.0.1. The native GUI verification
ran on an isolated desktop with a copied private Assembly. No project documents
were saved. The displayed Assembly had 1,570,767 material triangles. The nested
target was an imported Part two subassemblies deep. For the direct Part test a
single immediate occurrence was moved clear of its neighbours in a separate
fixture copy to permit a real face pick. Both versions used the same placement
within each comparison.

Use the Assembly navigation verification with a full source set and
`ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE`, `ZIMA_VERIFY_ASSEMBLY_REFERENCE_ENTRY=1`,
`ZIMA_VERIFY_ASSEMBLY_FEATURE_SKETCH_REFERENCE=1`,
`ZIMA_VERIFY_ASSEMBLY_SKETCH_REFERENCE_COMMIT=1`,
`ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT=part` and
`ZIMA_VERIFY_ASSEMBLY_PART_SCOPE=nested` or `immediate`. Select a suitable
visible planar target with `ZIMA_VERIFY_REFERENCE_OCCURRENCE` as needed.
`ZIMA_CPP_PROFILE_COMMAND=1` provides operation counts and stage times.

The test picks a planar support, draws a four-segment profile, triggers Finish
and confirms the returned Properties dialog. Timers include deferred Qt events
and the presented frame. It checks the transformed wire, source identities,
unchanged material, Undo and Redo. These are command timings, not kernel timings.

## Reuse boundaries

- A new Part Feature in Assembly context can temporarily own the unaugmented
  local reference packet while its private Sketch is edited. Reuse requires
  the same pending container, active occurrence, source and root generations,
  view and material publication. External placement input and augmented packets
  use the existing reconstruction path. Sketch and placement equations are unchanged.
- The complete single-Body document prefix can prove the identity of a frozen
  import when a saved local key is older. Only a reference-only suffix can
  take this path. Keep the original material, any accepted invalid-import
  diagnostic and unavailable physical analysis. No live OCCT ancestry is
  inferred from this proof. Actual material changes still use normal evaluation.
- Large viewer packets prepare indexed faces concurrently with edge and
  marker data. The join precedes the camera-scaled planes and pick index.
  The serial path uses the same face builder.

## Measured command times

One complete run per configuration, milliseconds, without concurrent builds.
These are examples, not percentile estimates.

| Part and version | Open | Enter Sketch | Finish to Properties | OK | Undo | Redo |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Nested, baseline | 531 | 1421 | 563 | 17666 | 3301 | 4611 |
| Nested, revised | 445 | 1352 | 415 | 6007 | 2719 | 3364 |
| Immediate, baseline | 406 | 1236 | 410 | 4250* | — | — |
| Immediate, revised | 350 | 1259 | 330 | 2897 | 2103 | 2809 |

\* The baseline immediate case failed the post-OK material comparison.
Replaying the import changed the display triangles and face records. Its time
is diagnostic only. Both revised cases passed the full sequence. On Finish,
both retained the original local packet, with zero history evaluations,
reference rebuilds, base mesh publications or uploads. The active Tree,
selection and preview still initialize and one source refresh remains.

The nested import had a pre-existing invalid-geometry diagnostic. Its two
settling passes previously evaluated both operations each time, taking
6052 and 5581 ms in local history. The revised passes reused the STEP and
evaluated only the datum, taking 185 and 195 ms. The two reference resolution
passes are still needed. The immediate case reused the STEP in its only pass.
Full Assembly scene publication remains a significant part of OK.


## Separate material control

With `ZIMA_VERIFY_ASSEMBLY_PART_HOLE_REFRESH=1` and
`ZIMA_VERIFY_OWNED_SKETCH_RETURN=1`, the GUI exercised an actual subtractive
Extrusion in a Part, two Sketch round trips during creation and two on
reopening Properties. The probe checked the pending circle and dimensions,
unchanged document while editing, reference identities, supports, side
selection, Undo and Redo. Baseline and revised runs were isolated from other
verification jobs. Times are milliseconds through the ready frame.

| Part and version | Finish during creation | Subtractive OK | Finish during edit |
| --- | ---: | ---: | ---: |
| Nested, baseline | 291 / 340 | 4590 | 303 / 329 |
| Nested, revised | 300 / 267 | 4112 | 307 / 333 |
| Immediate, baseline | 258 / 279 | 2481 | 258 / 265 |
| Immediate, revised | 260 / 291 | 2439 | 259 / 242 |

These commands still evaluate material. Neither version rebuilt reference
geometry at Sketch return. Both published one rollback scene per edit return
and none on creation. There is no consistent improvement in edit return or
evidence of a general speedup for Boolean operations in these samples.

## Regression checks

The import contract simulated a prior local fingerprint for a valid frozen STEP
and for one with an accepted diagnostic. It checked the exact B-Rep, vertices,
triangles, face references, diagnostic, physical analysis availability, position
of the added point and one evaluated operation. Moving the source by 7 mm,
requesting missing face coverage or adding material forced normal evaluation.
The nested GUI check also passed with serial viewer preparation (407 ms to
return, 6108 ms for OK). This single sample does not isolate a parallel gain.

Of 55 selected Windows tests, 49 passed on the first run. All six failures
were repeated separately on the baseline and the revised executable.
Dimension entry passed on both isolated runs, including immediate value edits,
signed direction, arithmetic and middle-button confirmation. That brings the
revised result to 50 passing tests. The same five failures remained on both
versions. They are open issues.

| CTest name | Observed failure |
| --- | --- |
| `zima_cpp_retained_feature_ui_contract` | Save attempted with failed Fillet Properties still open |
| `zima_cpp_placement_origin_drag_ui_contract` | Work plane arrow or text did not arm reference entry |
| `zima_cpp_sketch_grips_ui_contract` | Body origin picked instead of container origin |
| `zima_cpp_nested_body_sketch_ui_contract` | Nested Body drag failed the source Part persistence or ownership check |
| `zima_cpp_sketch_offset_ui_contract` | Offset edit, Cancel and persistence transaction check failed |

The passing checks included 48 Sketch return and frame scenarios, profile
transfer, contour dragging, external constraints, dimension commands, both
face selection sides, placement, selection, command recovery, Assembly
activation and refresh, import history and translation coverage. No UI text
changed. The Sketch solver, shared placement logic and file format are
unchanged. This is a lifecycle test matrix. It does not cover every combination
of locked, driving or reference dimensions, constraint state, selection order,
orientation, contact side, rejected edits, dragging and save/reopen.
Linux was not run.
