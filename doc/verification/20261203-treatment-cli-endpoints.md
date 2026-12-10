# CLI-authored treatment endpoints in Properties

## Confirmed cause

The full Console GUI regression reached an actual authoring defect after its
older fixture assumptions were updated. An OCCT linear Fillet authored by CLI
with an explicit R1 and unbound NoCut terminal slots acquired Cut modes and two
terminal bindings when Properties was opened and confirmed without edits. The
diagnostic JSON diff showed changes to `first_mode`, `last_mode`, `first_vertex`
and `last_vertex`; R1 itself remained unchanged. The older failure message was
therefore broader than its literal reference to R1.

## Verified correction

Properties keeps unbound NoCut intent when learning node-display endpoints for
an unchanged persisted route. Automatic initialization of a new junction does
not overwrite that existing intent. Before confirmation, learned endpoints are
normalized to the authored slots when their physical choices remain unchanged,
including partially bound and reversed terminal ordering. A real user choice
of Cut or another terminal mode keeps its exact physical endpoint. New GUI
route defaults retain their existing handling.

This changes no native format, geometric equations, shared placement solving or
user-visible text. Localization review found no new labels or messages. Linux
and packaged-runtime verification remain outstanding.

The focused GUI matrix passed constant/linear Fillet and all three Chamfer
modes, each with unbound, partially bound and reversed fully bound endpoints
(15 fixtures): two repeated Cancel/unchanged-OK cycles, no body calculation or revision
change, a primary-size edit, unchanged exact routes, Undo/Redo and native
save/reopen. It also checks explicit Cut selection and restoration of unbound
NoCut by Undo. The separate existing edge-treatment GUI suite also passed.
Evidence: `build/treatment-endpoint-bindings-treatment_cli_routes.*.log`
(`tab-f0ace655`) and `build/treatment-endpoint-bindings-edge_treatment.*.log`
(`tab-2fe06d00`). These results do not cover every possible multi-route junction.

## Console fixture updates

The broad GUI Console fixture now explicitly selects OCCT for a variable Fillet
and picks its creation edge through the real View. Its Assembly cut portion
loads a privately authored native fixture; new material authoring in Assembly
remains rejected. File-removal confirmation counts each actual dialog once,
including when nested event processing reenters its polling callback, while
continuing to detect an unexpected additional Save prompt. These are test
fixture changes, not exceptions to production authoring or deletion rules.

The initial full Console run passed the treatment and existing Assembly-cut
cases, then stopped at its outdated template editing fixture. The corrected
native-owned-Sketch fixture also exposed and verified a real repeat-region
transaction fix, recorded in `20261203-native-template-drafts.md`. The subsequent
full Console GUI suite passed (`tab-989131f3`,
`build/prepared-copy-edit-final-console.*`).
