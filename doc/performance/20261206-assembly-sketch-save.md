# Assembly reference-feature save investigation

## Report and reproduced cause

On 2026-12-06 the user accepted the interactive workflow of a Sketch attached to
a component in the representative ZE0064 Assembly, but reported Save still busy
after more than six minutes. The running local build was delivered at 01:22
Europe/Prague. The native Assembly grew from 5,602 bytes to 12,342,155,772 bytes.
Its source Parts had not been edited by this Sketch operation.

The reference-only Feature retains immutable component input snapshots for
Properties rollback. `AssemblyDocument::serialized` recursively serialized those
snapshots as full bodies, including nested source outputs. The resulting input
packets were then included in both the root Assembly payload and the Feature's
inspection payload. In-memory sharing did not survive this serialization path.
This establishes duplication; it does not establish an infinite dependency cycle.

The user terminated the application and explicitly discarded the new Sketch.
The oversized file was replaced with the verified 5,602-byte original backup;
both original and restored SHA-256 are
`EF07458EB329EEA5E6C4F9FCBB8507C409878B92643CD0BF115AB8C589F24D72`.
The discarded file is no longer retained. Source documents were not replaced.

## Fix under verification

Unmodified component geometry remains owned by its existing native Part or
Assembly source. Input maps retain occurrence membership at each history
boundary, using the existing empty BodyResult representation rather than another
serialized source packet. Ordinary source hydration restores shared current
inputs before editing. Workspace source refresh already updates these inputs
when a source changes.

Assembly-owned material results retain their independent historical input
geometry. This distinction preserves existing authored material cuts and their
rollback; it does not remove Drawing sections. No document extension, format
version, required sidecar, authored Sketch, placement or geometry precision
changes are introduced. Part persistence is unchanged.

## Verification status

- Native regression additions cover Point, Axis, Plane and Sketch features with
  open/closed sources, small serialized inputs, exact hydrated material, retained
  source sharing and unchanged body-calculation counts.
- Four native suites pass: `zima_cpp_save_properties_tests`,
  `zima_cpp_body_properties_tests`, `zima_cpp_assembly_cut_history_tests`, and
  `zima_cpp_assembly_profile_command_tests` (133.60 seconds total). These include
  source refresh, physical Save, retained cut inputs and Undo/Redo. Additional
  checks cover current-analysis inspection without mesh composition, reused
  closed nested sources, changed descendant density and missing density.
- The representative GUI check now includes real Save, unchanged Save, bounded
  native file growth, close/reopen, unchanged authored references and material.
- The first actual GUI Save completes in 2.391 s, including presentation;
  unchanged Save takes 0.274 s. The file grows from 5,602 to 24,313 bytes and
  both actions perform zero history evaluations, material publications, GPU
  uploads or reference-index rebuilds. The private fixture uses an actual
  selected component face and a mouse-drawn four-segment Sketch.
- The final combined GUI run passes actual Save, unchanged Save, close/reopen,
  exact material/wire comparison, Sketch metadata/reference retention and
  ordinary hover/click/Tree/double-click/filter/hide checks before and after
  reopening. A real native reference dimension retains its identity and exact
  measured length. With that dimension the file is 25,321 bytes; first Save is
  2.661 s, unchanged Save 0.268 s, close 0.615 s and full reopen/presentation
  44.254 s. Source Parts are unchanged.
- Feature Sketch dimension inspection previously republished the complete
  Assembly (6.460 s in the failing extended check). Reusing the existing native
  dimension overlay takes 0.313 s before Save and 0.316 s after reopening, with
  no material publication, upload, reference rebuild or history evaluation.
  Hiding Sketch profiles now uses the same visibility predicate in picking
  as painting; hidden axes retain their independent category.
- The initial close test incorrectly waited for the closed last document's
  hidden GL View to present. It now waits for the empty application instead.
  This is a test correction, not a product performance exception. The final
  combined run exits successfully in `sketch-save-selection-gui-v5.log` under
  `build/verification/sketch-hover-20261205/`.
- Linux remains unverified. No user-visible strings changed.

## Native representative measurements

Both runs use independent disposable copies of ZE0064, with one four-segment
root Feature Sketch. No source Part is changed. Each save produces 19,062 bytes;
the complete Sketch query matches after close/reopen. The CLI intentionally
executes Save again even when unchanged; the GUI uses its existing no-op gate.

| Complete CLI operation | Input serialization fix only | Hydrated source reuse |
| --- | ---: | ---: |
| First Save after Sketch | 66.984 s | 1.953 s |
| Repeated forced Save | 83.216 s | 1.607 s |
| Save after reopening | 96.629 s | 1.780 s |

The first candidate still spent 64–92 seconds recursively rereading closed
subassemblies and all their Parts for physical analysis. The follow-up borrows
the existing validated hydrated definitions after current-source publication;
changed/missing sources and Family variants retain their ordinary loading path.
Physical flags use `scene_independent_data()` and do not compose display meshes.
In the first follow-up Save, physical preparation took 9.293 ms and native
serialization/write 36.914 ms. The background Save phase totaled 922.587 ms;
the complete CLI call includes snapshot preparation and result publication.

These are observed timings, not an isolated throughput benchmark: another
user-owned CAD import was active, and the final native regression overlapped
the follow-up opening. No competing build ran during these CLI measurements.
The separate GUI build was stopped when the user reported their ongoing STEP
import at 506 seconds, so it would not continue competing for resources.

Evidence is recorded under `build/verification/sketch-save-20261206/`.
The separate scene-annotation, Sketch-axis/profile visibility and all-language
translation contracts pass (3/3, 34.97 s). The earlier translation attempt timed
out loading a material-directory subtree during compilation; the serial retry
passes without changing that unrelated test.

## Local delivery

The verified GUI and CLI now replace the local development runtime used by
`zima-cad.bat`. Previous executables are backed up; all 134 adjacent runtime DLLs
match the tested candidate byte-for-byte, and the launcher and user settings
are preserved. The installed GUI passes its actual feature-modeling smoke test.
The restored user Assembly still has its original SHA-256 above.

- GUI SHA-256: `7D87564FEA1D3E766258D53470F3D41E74A63C59C3105E489EC9FCA995B8566A`.
- CLI SHA-256: `2620B849B798E66A1CD04AC81319E2587F5D25DE07E18044CC66A5B3E6E81ECD`.
- Receipt and installed smoke: `build/verification/sketch-save-20261206/local-delivery/`.

This is a modified-source local checkpoint, not a public release. No commit,
push or GitHub archive has been produced for these changes. Additional active
subassembly selection verification passes in `sketch-selection-subassembly-v5.log`:
actual hover, click, Tree, double-click, native reference dimension, visibility
and filter checks, with unchanged material and Undo state. Inspection takes
0.329 s without a material publication or history calculation. The broader accepted
performance, FORM and remaining stock-library backlog is still open.

## Current-format release candidate measurement, 2026-12-07

Modified-source local build `2026120701`, GUI SHA-256
`93c8fcc55069267e640e62a36a7e85e6984f8788ee38a718cc52c435a90422d7`,
passes the complete representative GUI workflow in 92.02 s, including actual
mouse drawing, reference entry, Undo/Redo, Save and native reopen. The private
prepared tree contains 309 native files; all source hashes remain unchanged.
All twenty Assembly payloads independently compare equal after unpacking,
except for the approved schema/default additions. Part cached geometry bytes
are unchanged during preparation. This is not a cold-disk or cross-version
speedup comparison.

| Complete visible action | Time |
| --- | ---: |
| Open Sketch feature Properties | 0.697 s |
| First mouse-hover probe | 0.159 s |
| Confirm placement reference | 0.138 s |
| Enter Sketcher with transition | 1.270 s |
| Finish Sketcher with transition | 1.172 s |
| Commit referenced Sketch | 0.641 s |
| Save changed Assembly | 2.303 s |
| Save again without changes | 0.182 s |
| Close saved Assembly | 0.418 s |
| Reopen and present saved Assembly | 28.898 s |

Both Save actions perform zero history evaluations, material publications, GPU
uploads, source refreshes and reference-index rebuilds. Native file size grows
from 5,503 to 24,168 bytes. Reopen verifies the authored Sketch/reference and
material result. The 2.3-second result applies to Save, not complete loading.
Evidence: `build/verification/assembly-save-2026120701-v2.log`, its JSON result and
ordered timing samples, and `assembly-performance-current-v2/ZE-CAD-01/assembly-preparation-contract.json`.
The v1 measurement was explicitly stopped because fixture preparation had not
finished; it is not accepted timing evidence.
