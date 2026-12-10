# Stable single-Add reference ancestry

## Release blocker

The clean Windows release at `c379e17f9bae330e1c6c3a4f9efa9d7cb00c81b9`
passed the 17 mandatory Sheet gates, three FEM gates and Sketch toolbar gate.
Its native Spline gate then rejected a stepped shaft: live editing and cold
regeneration produced equal volume but different original-reference sets.
Packaging stopped before archive creation. The Spline GUI, all 29 additional
release checks and all three Gear gates passed on that same committed build.

The focused diagnostic found 66 live-only and 66 cold-only face/edge reference
keys. The discrepancy begins with the shoulder Add before the spline cut:
ordinary incremental calculation names split descendants through the existing
Boolean ancestry, while cold preparation treated that one operand as a direct
union block. The cut and subsequent Pattern then inherited different names.
The earlier complete input boundary requested by the cut does not eliminate
this difference. A diagnostic run with batching disabled confirmed the cause;
that environment override is not part of the production fix.

## Change

Use the established ordinary history step for a single non-sheet operand.
Remove the special case that treated the second Add as continuation of an
initial batch even when only one new operand remained. Multiple independent
operands still use the direct batch path. A single sheet operand retains the
existing branch-aware path and its reusable authored material.

This changes calculation scheduling for the single ordinary Add, without
changing its geometry definition, numerical tolerances, placement solver,
native format or localization. No coordinate-derived or enumeration-derived
identity is introduced. No global batch or parallel-execution switch changes.

## Verification

- The original focused runout assertion now passes with default production
  settings (`spline-runout-single-add-v3.log`, 14.482 s). Cases cover a uniform
  external shaft, stepped external shaft and internal hub, each with runout
  trimming disabled/enabled, exact support cylinders, expected shoulder
  occupancy, native save/reopen, cold regeneration and Undo/Redo. Axis display
  changes remain free of material calculations. The uniform trim comparison
  retains both exact solid differences and the existing area/tolerance bound.
- The regression additionally compares point and axis identities, and includes
  reference kind and occurrence path alongside owner and semantic key. The
  original equality assertion is retained; failure diagnostics expose the
  differing references.
- `single-add-dependents-v4.json`: all three native suites passed. The complete
  Spline suite, including the strengthened runout assertion, passed in 42.891 s.
  The direct-batch treatment suite passed in 4.301 s, retaining exact material
  and reference identities through four successive Fillets, a dependent Fillet,
  Add/Subtract tool dimension edits and cold calculation. The boundary-union
  suite passed in 0.657 s. Logs and executable hashes are recorded in the receipt.

Clean committed-build release acceptance is pending.
The diagnostic duration is not an end-to-end speedup claim. Native Linux
execution remains unverified. Localization review: no application-visible text
or translation keys changed.
