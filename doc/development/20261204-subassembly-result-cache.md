# Reusable geometric results per Assembly level

Status: architecture agreed in conversation on 2026-12-04; private experiments
in progress. No production cache, native-format extension or source-lazy-loading
contract is implemented by this note.

## User intent

Each subassembly owns a prepared geometric result in its local coordinates,
including the calculated BRep data. The immediate parent consumes this result
and applies only the subassembly occurrence's outer placement. Preserve separate
solids, stable source/occurrence identities and editable source histories. A
Boolean union, a display image, or implicit regeneration on activation is not
the requested result.

Each level reports a changed result upward. Changed inputs invalidate their
dependent results through the graph; unchanged branches remain reusable. A
structural parent relationship alone does not detect a file changed while the
application was closed. Validate actual external inputs as well as current open
source documents, including unsaved calculated changes. Distinguish geometric
results, placement results and appearance/display data so a color change does
not request a material calculation.

## Current implementation trace

- `AssemblyDocument::calculate_placement_references()` solves immediate
  components. `AssemblyDocument::load()` restores saved placements; it does not
  invoke that solver or regenerate source feature histories.
- `hydrate_sources()` reads each unique path/document-ID pair once per load,
  restores native Part results, and calls `component_source()` to add the owning
  document's current reference and presentation context. It then builds nested
  scenes through `create_assembly_occurrence()`.
- An in-memory subassembly occurrence has an immutable `calculated_source`,
  its complete local scene, shared `body_outputs`, and a separate occurrence
  hierarchy carrying child placements. Leaf Parts already carry native BRep
  archives and bindings. Ordinary subassembly snapshots do not contain a newly
  calculated aggregate BRep archive.
- Ordinary `.asmz` component rows do not persist a duplicate of source geometry.
  `operation_geometry` and `nested_snapshot` are saved for Assembly-owned results
  such as existing cuts/copies. Otherwise opening hydrates the source documents.
- `calculate_component_body()` constructs an aggregate only for an explicit body
  operation. Its `OcctKernel::compound_bodies()` path calls `make_result()` after
  composing native shapes. Do not call it while opening just to populate a cache:
  that would add geometry preparation to the operation being optimized.
- The existing `kernel_body_compound` representation already supports native
  operands and rigid placements, read by `read_calculated_body_shape()` when a
  geometric consumer needs them. Preserve the native reference bindings and
  occurrence mapping when evaluating any reuse of this representation.

## Private result-table experiment

`build/prepared-result-probe.cpp` uses the representative root's single immediate
subassembly. It emits each immutable result node once, its native shape archive,
topology bindings, properties, placements, child links and source fingerprint.
Only the root node retains the complete prepared View; nested duplicate display
meshes and authoring rollback history are excluded from this experimental
read-only result. The ordinary source documents remain untouched and own all
editing history. The occurrence hierarchy is stored independently and compared
exactly after loading.

The probe includes explicit display flags/labels omitted by the ordinary Body
serializer and retains original-reference geometry. It checks full result-table
and hierarchy digests, real OpenGL frames in three modes, and zero body
calculations. Annotation strokes and dimension/constraint overlays are explicitly
outside this first fixture; unsupported inputs reject the experiment. No source
freshness, reference entry, native-cache adoption or lazy editing is implemented.
Successful private results would not by themselves establish those contracts.

### First result-table measurements

The first standalone native source load took 26,143.744 ms and presented the
subassembly's full local model at 34,895.866 ms. Writing the experimental result
table took another 66,805.512 ms and produced 145,847,075 bytes. It retains 214
native archives with 53,744,849 bytes of archive text, exact topology bindings,
the result DAG and occurrence placements. No feature or Body calculation ran.

A separate cache-only process presented at 42,723.036 ms: read/parse 1,218.347 ms,
generic shared-cache expansion 19,923.952 ms, typed restoration 5,740.252 ms and
View installation/presentation 10,714.960 ms. Temporary storage retirement is
also included in the total. Full result-table SHA-256
`b435378285ad164776f1d875ebb2f1fdac9526976386fc1b4477e7c7ae623dfd`
and hierarchy SHA-256
`9dc7916ec34bbde3fee1825fa0e8544eec4e93275bcc673fb202b29935011ace`
match after loading. Shaded-with-edges, shaded and wire OpenGL images are all
byte identical, including the fixture's datum presentation. This correct but
slower encoding is not accepted for production.

These are private standalone-view observations, not the full application's
first-ready time or a controlled repeated A/B comparison. Preparing peaked at
19,335,663,616 sampled private bytes; reading the cache peaked at 14,154,272,768.
Evidence: `build/prepared-result-prepare0.*` and
`build/prepared-result-preview0.*`. A second private encoding experiment removes
redundant generic block sharing from the already deduplicated result-node table;
its whole-load result is pending. It preserves the exact same 1,340,587,107-byte
JSON value and compresses it losslessly with Zstd level 1 to 146,333,319 bytes.
Initial dump and compression/write cost 7,266.87 and 3,067.07 ms respectively,
excluding creation of the result table. No production serializer changed.

The flat Zstd-encoded JSON experiment also preserves the complete result graph,
hierarchy and all three framebuffer images. Its first model took 36,594.917 ms,
including 164.024 ms reading, 1,001.470 ms decompression, 15,522.776 ms JSON parsing,
5,725.118 ms typed restoration and 9,596.026 ms View installation/presentation.
It improves on the first private encoding but does not establish a useful
complete-operation improvement over native source loading. Neither encoding is
accepted. The 1.34 GB expanded JSON representation and its conversion into native
objects remain costly even though no history or mate calculation occurs.
Evidence: `build/prepared-result-flat0.*` and
`build/prepared-result-repack-flat.*`. Further cache work should address the
result representation and selective loading, rather than merely changing the
compression format or presenting a correct but slower cache as an optimization.

### Input-byte validation cost

The separate read-only `build/subassembly-source-manifest.cpp` probe discovers
the actual immediate-component hierarchy through ordinary native Assembly
loading with source hydration disabled. It includes all source occurrences,
deduplicates file/document identities, rejects cycles and does not load Part
geometry. This fixture has 20 Assembly files and 214 Part files, totaling
173,269,364 bytes. Discovering the hierarchy and hashing complete source bytes
took 1,735.5 ms. Three subsequent complete SHA-256 checks took 1,440.91,
1,451.01 and 1,290.68 ms, with zero Body calculations.

This establishes a measured cost for verifying the private fixture's inputs,
not an implemented cache-validity contract. The probe explicitly rejects multiple
Family identities in one file and Pattern-group variants; unsaved open documents,
concurrent source edits, non-component external dependencies and production
transaction publication still require the existing workspace-aware rules. Full
byte checks do not trust modification timestamps. Evidence:
`build/subassembly-source-manifest.log` and the private source manifest beside
the result-cache probe data. No production file or native format was changed.

## Production design gates

### Private result-table array reuse follow-up

The ordinary native shared-array reader recognizes Body fields under its native
cache schema. The experimental result table uses a different `nodes[].body`
envelope, so its original probe did not retain those arrays. A private reader
copy now explicitly recognizes that experimental envelope; production schemas
and the native reader remain unchanged.

`build/prepared-result-array-preview0.out.log` retains 637 arrays and preserves
the complete geometric-result graph, occurrence hierarchy, all 214 native
archives and all three OpenGL framebuffers exactly (zero changed channels).
One observation reports 1,077.030 ms reading, 15,738.977 ms unpacking,
4,368.119 ms typed construction and 9,384.150 ms display, with a first model at
34,610.131 ms. It performs zero Body calculations. This is a private follow-up,
not an alternating complete-application comparison or an accepted production
cache. Source freshness, native adoption and lazy editing remain unimplemented.
It still does not establish a useful advantage over ordinary source loading.

### Faster JSON reader follow-up

The same private result-table reader was also tested with the accelerated JSON
decoder from the separate native-loading investigation. The cached result file
was not rewritten. `build/fast-result-array-preview0.out.log` reports:

- 637 retained arrays and all 214 BRep archives;
- complete graph and hierarchy equality;
- byte-identical shaded-with-edges, shaded and wire OpenGL frames;
- zero Body calculations;
- reading 1,049.421 ms, unpacking 11,725.237 ms, typed construction 5,263.740 ms,
  display 8,522.764 ms, and first model 30,955.146 ms.

This remains a single diagnostic observation, not a paired full-application
comparison. It does not include implemented source-freshness checks or lazy
editing. Peak sampled private memory is 21,119,930,368 bytes during the complete
verification process, which also serializes and compares the full result graph;
this is not a measurement of a production cache's display-only residency.
The result-table format remains experimental and is not adopted into native
documents. Faster JSON parsing alone does not establish a sufficient benefit
for that broader format and lifecycle change.

### Required integration checks

1. Measure result creation, encoded size, complete load and actual first-frame
   cost against the ordinary source path. Include memory and retirement costs.
   Reuse geometry across repeated occurrences without discarding supported
   reference or display behavior.
2. Derive a validity record from the complete direct inputs at every level:
   source identity/current result generation, placement, suppression/visibility,
   Assembly-owned features, relevant precision and presentation state. Transitive
   changes must invalidate affected ancestors. A missing source remains an
   unresolved dependency; stale geometry must never be treated as valid input.
3. Keep open source documents authoritative. A tab or activation change does not
   solve mates or regenerate. Display current calculated Part geometry in all
   occurrences, while Assembly-owned operations still use explicit regeneration.
4. Prove cycle rejection and exact occurrence ownership, including repeated
   sources, nested activation, mirrored/patterned occurrences, external Skeleton
   references, source replacement, Family variants and failed/partial inputs.
5. Cache native source/reference data and authored selection previews needed by
   the established wire-only selection contract. A picture or triangulation is
   never the mathematical definition of a selectable reference. Loading source
   history for editing must not silently change the displayed valid result.
6. Agree the concrete persisted scope before production changes. Keep required
   information in native documents; no required external cache files. Include
   factory/start templates and the protected ZE0176-TOYOTA-G92K1X project in the
   agreement, verify the recoverable backup, and test conversion/reopening on
   copies before any original replacement. The current experiment changes none.
7. Verify native geometry/identity equations, source changes, Undo/Redo,
   save/reopen, activation, selection, Drawing associativity, cancellation and
   actual command lifecycle times. Report Windows/Linux and packaging evidence
   separately. Review localization even if the implementation adds no UI text.

See also [the earlier display-only experiment](../performance/20261203-progressive-assembly-loading.md).
