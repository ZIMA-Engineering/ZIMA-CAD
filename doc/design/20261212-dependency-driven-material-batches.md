# Dependency-driven material evaluation

Status: measured prototype; not yet enabled in the application.

## Objective

Update a feature's mathematical definition and its actual consumers before
combining material. Reuse unchanged operands, transform an operand when only
its rigid frame changes, and combine independent prepared operands in batches.
The target is a complete editable result within single-digit seconds on the
Skeleton 25 to 20 mm example, including dependent Sketches, placement, selection
references and publication. A fast Boolean kernel alone does not meet it.

The user proposed and reaffirmed this scheduling change on 2026-12-12. This is
not a Skeleton-specific list of feature IDs or a change to the shared placement
solver. The existing history remains the authored operation order.

## Calculation graph

Maintain distinct nodes for:

1. Authored definitions, dimensions and native Sketch constraints.
2. Resolved frames and selected exact reference geometry.
3. Standalone feature operands, including their original topology ancestry.
4. Material combinations and treatments consuming combined boundaries.
5. Published viewer, selection and native calculation snapshots.

The existing history dependency collector supplies ownership and explicit
references. Each geometry consumer must additionally declare what it needs:
an original support, a bounded original edge, or the current combined material
boundary. A feature using a source plane need not depend on every intervening
Boolean. A Sketch projecting a current Body edge cannot silently receive an
untrimmed operand edge instead.

An edge in this graph records the selected identity, side and occurrence, not
just a parent document revision. A source change invalidates consumers of the
changed mathematical input. Unchanged resolved inputs stop propagation. No
display tessellation or coordinate proximity defines identity.

## Evaluation sequence

1. Capture the immutable previous calculation and the edited definition.
2. Resolve affected definition/frame nodes in dependency order using the
   existing placement and Sketch implementations.
3. Compare each operand's complete intrinsic inputs and its consumed reference
   geometry with its retained calculation. Reuse an identical operand. A proven
   rigid-only change transforms the native operand and its reference geometry.
   Recalculate an operand whose shape inputs changed.
4. Collect compatible material operations in authored order. Combine an Add run
   with one union and a Cut run with one subtraction of prepared tools. Do not
   reorder Add and Cut across each other: their order can change material.
5. End a batch where a consumer requires a combined boundary. Calculate that
   boundary, resolve the consumer and continue with the next batch. Fillet,
   Chamfer, Shell and current-boundary projections declare these requirements.
   A later improvement may prove that only a local interaction region is
   required; it must retain the same exact supports and selected branch.
6. Publish the completed result once through the existing transaction lifecycle.
   Keep intermediate reference packets distinct from real rollback bodies.

Independent ready nodes may run concurrently using private calculation inputs.
Results are assembled in deterministic authored order. Measure worker count and
end-to-end cost rather than assuming that additional threads improve latency.

## Reuse and intersection boundaries

Cache keys include intrinsic shape parameters, exact selected support geometry,
selected side/solution branch, relevant tolerances and the calculation algorithm.
Rigid placement is a separate component where the operation permits that split.
Do not include an unrelated complete-history prefix in a local operand key.

Bounding boxes may eliminate impossible interactions. Overlapping boxes do not
prove an interaction or permit a geometric shortcut. Establish the affected
region with exact native geometry when a current bounded edge/face is consumed.
Retain an earlier calculated intersection only while its actual operands and
boundary conditions remain valid.

Material equality is necessary but does not prove reference compatibility.
Current batch naming differs from ordinary sequential Boolean naming. Preserve
existing authored identities and recover applicable generated aliases from
exact parent-face/endpoint ancestry before enabling a new scheduling path.
Never accept matching volume alone as proof that an edge reference survived.

## Lifecycle and persistence

The native document keeps the complete authored history. Prepared operands and
their dependency evidence are disposable calculation state, not sidecar files.
Use the existing native snapshot contracts; this design does not authorize an
additional format change.

An ordinary undo transaction publishes the edited definition and its accepted
calculation together. Undo/Redo restores matching states. A history cursor
publishes a real material prefix; a reference-only packet must never masquerade
as its displayed body. Deferred prefixes are materialized only when required.
Save/reopen must preserve definitions, sides, identities and current material.

Scope follows each command's existing ownership. Independent sheet-metal
branches remain independent even when touching or overlapping. Multiple Bodies,
Body Boolean operations and Assembly cuts retain their authored ordering and
ownership. Unsupported consumers use the established evaluator until their
requirements are represented and verified; they do not receive guessed inputs.

## Measured experiments

Evidence is under `build/verification/history-cursor-format-1212/`.

- `known-operand-20.log`: 17 prepared Add operands combined in 1.818 s.
  Result valid; bidirectional material difference zero. Preparation still
  materialized unnecessary intermediate bodies and took 20.287 s.
- `known-source-inspect.log`: direct native source operands reduced preparation
  to 1.498 s; the same batch took 1.738 s. Bidirectional material difference zero.
- `known-full-20.log`: preparation plus material calculation through the final
  feature took 8.917 s, including the later OCCT Fillet and Add/Cut runs.
  Result valid; bidirectional material difference zero. This starts with already
  resolved 20 mm definitions and excludes definition/placement propagation.
- The first integrated 25 to 20 mm preparation trial is rejected: it omitted
  current Body-edge reference inputs of the Loft's owned Sketch. The resulting
  material differs. Its time is not an accepted speedup. This exposed a missing
  input contract in the prototype, not permission to suppress that dependency.
- `known-edit-source-edges.log`: the actual 25 to 20 mm definition preparation
  produced identical resolved kernel definitions and zero bidirectional material
  difference in 24.077 s. Copying complete source packets dominated preparation.
- `known-edit-selected-sources.log`: selecting source packets reduced the private
  preparation/material experiment to 10.982 s with zero material difference.
  Two target definitions still differed from the ordinary result; this is not
  an accepted application result or proof of a generally valid Body-edge query.
- `dependency-dimension-25-20-deferred.log`: the first generic application-path
  trial completed the parameter transaction in 44.948 s. It is not a speedup.
  Its batches consume real bounded input before the Loft, but publication
  replayed eight prepared operations and a final Sketch refresh repeated them
  again. The investigation identified missing retained Cut operands and
  incomplete projected-curve source packets. The path remains experimental.
- `dependency-single-sources-20.log`: retaining Cut operands removed publication
  replay. Replacing, rather than appending, the complete original-reference
  packet after a Fillet removed duplicate triangles that had broken projected
  contours. The actual parameter transaction completed in 20.9997 s with 15
  calculated operations and no subsequent settling replay. An independent
  profiled repetition took 19.8167 s. Authored native definitions were identical
  to the ordinary 20 mm result; valid material had zero difference in both
  subtraction directions. The loaded calculated-definition fingerprint differs
  between schedules; this is not an authored-definition difference.
- `shared-cut-prefix-20.log`: one shared intersection preparation and four
  native Cut-prefix calculations took 1.3105 s, excluding publication. Each
  prefix matched an independently calculated sequential prefix. Intersection
  preparation alone was only 0.0283 s, so it was not the main bottleneck.
- `dependency-parallel-cuts-20.log`: copies of an already prepared subtractive
  operand with no unresolved boundary demand are collected into one Cut. The
  required intermediate rollback bodies are calculated from tool-list prefixes
  in at most three isolated worker kernels. The complete Cut is calculated by
  the owning kernel, which retains all source operands for later copies.
  The actual parameter transaction took 16.8711 s, 15 calculated operations,
  and no settling replay. Authored definitions are identical; native material
  is valid with zero bidirectional material difference. Complete GUI latency,
  intermediate checkpoint identity, and general lifecycle acceptance remain
  to be verified before enabling the experimental path.
- `dependency-lifecycle.log` (before the parallel checkpoint change): repeated
  25 to 20 to 25 to 20 edits, Undo/Redo, and native save/reopen preserved authored
  definitions. Transactions took 22.2763, 21.3941, and 20.8607 s. A cold explicit
  Regenerate still took 105.1447 s with 30 calculated operations; its definitions
  remained unchanged. The regenerated result did not carry native continuation
  frames. This is an open performance issue, not an accepted lifecycle speedup.

The first Add batch had 2,504 sequential edge identities and 2,624 batch edge
identities, with 2,016 shared. Reference compatibility is still an open gate;
zero material difference does not close it. No user model was overwritten.

Standalone Feature tools now have an experimental, bounded exact-input cache.
Its key includes the normalized operation, property demand, transformed native
trimmed target faces and their reference identities. Through All is excluded
because its input is the complete Body. The focused native contract verified
reuse after an unrelated input fingerprint change, invalidation after changing
the real target plane and profile, and exact retained bindings. The complete
edited-placement suite passed, including repeated edits, rollback checkpoints,
Undo/Redo and save/reopen on the small dependency fixture.

`dependency-tool-cache-lifecycle.log` measured 19.8145, 19.0323 and 16.8424 s
for repeated 25 to 20 to 25 to 20 edits, with 15, 14 and 5 calculated operations.
These are complete native transactions, not GUI latency. The last pass reused
nine standalone Feature tools; unchanged tool calculations are no longer the
dominant cost. Batched material calculation/publication and the Loft remain.
Native continuation frames and the generated-edge identity gate remain open;
the experimental evaluator is still disabled by default.

The prepared Loft uses the same bounded cache, keyed by its complete resolved
definition and property demand. The focused contract checks exact reuse and
invalidation after moving a profile. No display approximation enters either key.
`dependency-loft-cache-lifecycle.log` measured 16.3126, 15.6146 and 14.9314 s
(15, 14 and 4 calculated operations). These are separate runs on the same laptop,
not evidence that the Loft cache alone accounts for the complete timing change.
The actual GUI inline 25-to-20 confirmation took 16.408 s, with 15 operations;
Undo/Redo and native save/reopen passed. The entire GUI fixture including open,
Save, Undo, Save, Redo and Save took 88.233 s. Do not report that full fixture as
the dimension-edit latency or the dimension latency as full lifecycle completion.

The same GUI action without the experimental switch took 26.4435 s and 26
operations; Undo/Redo and native save/reopen also passed. This is the ordinary
development-launch behavior. The 16.408 s result must not be presented as the
default application's edit latency. Both tests used the identical executable
with SHA-256 `2affe6692b6c5c268eb8f614db9a130ead2734869d04ab5a2d4f2edaf35abd8d`.
All 2,300 tracked C++ source/build files in the tested stage match committed
source `375124add20d97e513c2d17255fd2755a22b4894` after line-ending normalization.
Final native history-deletion, format-contract, model-calculation, modeled-thread,
V-pulley and Body-property regressions pass, in addition to the direct-batch and
edited-input suites. These checks do not close the generated-edge identity gate.
The verified GUI and CLI development binaries were installed in both local
runtime directories used by `zima-cad.bat`, with hash-verified preceding binaries
retained under `build/verification/skeleton-delivery-1212`. The experimental
switch remains disabled; this deployment is not a published release package.

Repeated edits must be compared with the same sequence in the ordinary evaluator.
The Skeleton's underconstrained Sketch `01a1719e094e77f5bee199d5ef4c4a4a`
changes its free solution slightly during successive 20/25/20 edits in both
evaluators. Comparing the final repeated result against a single 25-to-20 edit
therefore found a real material difference. Repeating the same series with the
ordinary evaluator instead produces identical authored definitions and zero
bidirectional material difference (`dependency-repeated-material.log`). This
does not establish edit-reversal invariance for that underconstrained Sketch.

An isolated thread-count experiment (four and eight OCCT workers) took 16.046
and 16.803 s for the first edit, versus 15.958 s in the preceding default run.
There is no demonstrated gain; the application's thread configuration is unchanged.

## Failed dependency and repair

The fast evaluator must participate in ordinary unresolved-history handling.
Preserve the authored definition and last valid frame if an exact input cannot
be resolved. Calculate the valid prefix, identify the failing owner and block
its actual dependents; do not fabricate replacement geometry or move a feature
to the origin. Independent branches may continue when their declared inputs
remain available. The existing Properties/acknowledged-failure mechanism owns
repair, Cancel and Undo. A future stepwise repair interface may navigate to the
first failed owner and resume after correction. This is a requested follow-up,
not an implemented new dialog or a reason to interrupt the performance work.

## Acceptance matrix

Verify actual dimension editing, not only pre-resolved operation arrays:

- Skeleton 25 to 20 and back, repeated edits, final-feature edits and explicit
  regeneration; compare the ordinary evaluator's material and resolved inputs.
- Changed source plane, rigid-only movement, changed profile, Up To limits,
  source disappearance, trimming and split/merged support boundaries.
- Dependent Loft Sketch Body edges, original support references, Fillet and
  Chamfer routes, endpoint identities and chosen sides.
- Add/Cut order, mirrors/patterns, unrelated branches, multiple Bodies and
  independent sheet branches.
- True history rollback/forward, Cancel, unchanged OK, Undo/Redo and native
  save/reopen, including a cold reopened document.
- Actual GUI edit-to-usable-scene timing, selection/inspection identities and
  operation counts. Record cold and warm cases separately.

Run the applicable Sketcher edit/drag matrix and native geometry equations.
Preserve all five UI languages; this scheduling change introduces no UI strings.
Windows measurements do not establish Linux verification.
