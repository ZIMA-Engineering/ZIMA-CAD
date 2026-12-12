# Source references across dependency batches

## Scope

This continues the [Skeleton investigation](20261212-skeleton-local-change-investigation.md).
The requested operation is direct confirmation of the owned Sketch dimension
25 -> 20 mm in Tažení 001, history index 8. The isolated clean input is
`build/verification/skeleton-hang-1211/skeleton-clean-candidate-1212.prtz`.
The user's project file is not edited by these tests.

The ordinary scheduler now attempts dependency batches for its existing supported
single material Body subset. It still rejects unsupported histories, nonidentity
Body transforms, sheet ownership and unresolved inputs. Unknown dependencies use
the ordinary evaluator. `ZIMA_CPP_DISABLE_DEPENDENCY_BATCH=1` retains an explicit
diagnostic baseline. No experiment-enabling environment variable is required.
This does not make arbitrary histories independent or remove required rollback
checkpoints. The native document format and shared placement solver are unchanged.

## Reference correction

Independent operands retain their exact authored supports. A batch additionally
retains old bounded references when their source-incidence correspondence is
unique. The correspondence uses authored owner/key/occurrence ancestry, adjacent
source faces, endpoint incidence and face boundary loops. It does not choose a
nearby edge or use display triangles to define a mathematical reference.

The Start/End branches of a generated face share an internal incidence anchor
only when both have the same proven oriented analytic plane or cylinder.
Inner/outer material roles and persisted branch identities remain distinct.
Disconnected or ambiguous fragments are not guessed; removed owners cannot be
revived. Existing current bindings remain authoritative. Recovered references
are aliases of the actual current bounded topology, never replacements by an
untrimmed historical face.

A newly selected batch edge, face or point must also survive an ordinary cold
rebuild. Requested aliases are recovered into the exact dependency packet and
the existing native binding archive. Ordinary selection keeps its canonical
display identities. Restored face aliases cannot be hidden by an older live
binding table when preparing several Up-to targets from one Body.

Variable Fillets resolve their persisted R1 endpoint directly to the current
native vertex. They no longer infer its identity from whichever alias happens
to be first in a reverse vertex index. Reverse direction still controls the
authored R1/R2 assignment. Native ZIMA route endpoints use the same recovered
source topology. OCCT Chamfer contour validation consumes that recovered input
alias table too; subsequent sequential patches use their own updated topology.

Repeated source-support checks skip repeated immutable face records shared by
display tags. Cut ancestry and canonical-alias lookup use exact native shape
indices instead of repeated linear scans. These optimizations do not alter
support equations, tolerances, material classification or reference identity.

## Verification

The native direct-batch suite exercises:

- Add and Cut dimension edits 10 -> 12 -> 10, exact material difference in both
  directions, and analytic bounded edge endpoints within 1e-7.
- Newly picked batch edge/face/point requests after forced ordinary rebuilding
  of every operand, including native locator uniqueness and exact face capture.
- Constant and variable OCCT Fillets, both R1/R2 directions, native ZIMA Fillets
  and OCCT/ZIMA Chamfers after a batch, compared with retained-input calculation.
- Oriented planes/cylinders, packed reference records, shifted and reversed
  supports, missing branches, inner/outer roles and ambiguous source branches.
- Exact Up-to tool reuse, changed target/profile invalidation, mixed live/stored
  face bindings and changed Loft profiles.

The workspace regression also covers required rollback checkpoints, successive
depth changes, dependent placement and Sketch refresh, native save/reopen and
Undo/Redo. It checks locked/unlocked projected Sketch sources and attempted
dragging of fully constrained dependent geometry. This change does not modify
the Sketch constraint solver or establish exhaustive coverage of every dimension
kind and mouse interaction.

All four native suites passed on Windows with OCCT 8.0.1: direct-batch edge
treatments, edited-placement inputs, history reference views and owned reference
refresh. Logs are under `build/verification/history-cursor-format-1212/`, named
`source-alias-default-<suite>.log`. The direct-batch suite caught the missing
Chamfer contour alias described above; it passed after the correction.

The final native lifecycle run changed 25 -> 20 -> 25 -> 20 mm. Individual
calculated edits took **14.7894 s, 14.1697 s and 13.3835 s**, with **15, 14 and 4**
ordinary history-operation calculations respectively. These counters do not
include each batch Boolean or every internal OCCT operation. All 34 boundaries
remained present without calculation errors. Definition equality after Undo/Redo
and native save/reopen passed. Evidence:
`build/verification/history-cursor-format-1212/source-alias-default-lifecycle.log`.

The input SHA-256 is
`72f47ff38432ff2b33dcad08920eeafd7b6217fa3394fbf807a52e3f6c19c575`.
The actual GUI direct-dimension path took **15,373.1 ms**, with 15 ordinary
history-operation calculations. Direct confirmation, Undo/Redo and native
save/reopen passed. The same fixture and interaction previously took 26,443.5 ms
with the installed ordinary evaluator, an observed reduction of about 42%.
These are individual instrumented Windows measurements, not universal timings.
The complete 78.263 s GUI harness also includes startup, input loading, physical
analysis on Save and reopening; it is not the dimension-edit latency.
Evidence: `build/verification/skeleton-source-alias-default-1212/workspace.log`
and `results.json`; baseline:
`build/verification/skeleton-normal-inline-final-1212/workspace.log`.
Neither dependency-batch environment switch was set in the final GUI run.

Verified GUI SHA-256:
`913c7eb0346c70b7b04fb9953527df1e82a089afee7f1ce3818259138a3faab3`.
CLI SHA-256:
`101d36b1b40590d0db1de0f48ecbe12710d7a159b25c81536f3a30c468bca5ea`.
The staged C++ source excludes unrelated uncommitted Assembly work. No
single-digit timing or Linux verification is claimed here.

Exact material comparison against the ordinary repeated-edit result passed:
the candidate BRep is valid, and subtraction in both directions found zero
missing and zero excess volume at 1e-7 tolerance. Volumes were
22,924,094.967257824 and 22,924,094.967257921 mm³. The only serialized definition
difference was `calculation_definition_fingerprint`; authored definitions match.
Evidence: `build/verification/history-cursor-format-1212/source-alias-default-material.log`.
This verifies the final material, not identical canonical enumeration of every
new result edge. Stable-reference checks are the separate source/consumer tests
described above.

## Remaining work

The complete source-reference correction does not itself solve every cost of
history evaluation. Required intermediate Cut checkpoints still calculate and
publish exact bodies. The old Skeleton does not carry a complete reusable native
continuation frame chain, so a cold explicit full regeneration remains more
expensive than an edited-boundary calculation. Single-digit full-model editing
remains the performance target; do not describe the current result as meeting it
without an end-to-end GUI measurement.

Localization review: no application-visible text is introduced. Catalog coverage
and placeholder validation passed for all five languages: 6,136 merged keys,
5,662 production translation calls and no missing keys. Evidence:
`build/verification/history-cursor-format-1212/source-alias-localization.json`.
New diagnostic profiling and verification assertions are English. Native aliases
use existing persistence fields; no factory model or template conversion is
required.
