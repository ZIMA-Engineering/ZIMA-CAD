# Unchanged Assembly tab restoration

## Requested behavior and observed cost

Returning from an unchanged Part tab, including closing that Part, must reuse
the Assembly's prepared display and selection data. Showing a retained image
while rebuilding the same scene does not satisfy this requirement.

The preceding ZE0064 command measurements took approximately ten seconds to
complete a return, although the destination image appeared in approximately
13 milliseconds. The separate first-open measurement took 98,721 milliseconds;
its first source-geometry refresh alone took 40,325.858 milliseconds. First open
and unchanged tab return are separate operations and require separate evidence.

## Candidate implementation

The shared View can retain one outgoing ordinary Assembly scene. Replacement
moves its owned CPU packets, exact picking indices, display classification,
object envelopes, silhouette data and uploaded geometry buffers into a bounded
slot. It does not duplicate the large scene. Callbacks, interactive commands,
global visibility, the OpenGL context and camera controls stay with the View.
Source images, active Sketches, displayed parameter dimensions and FEM result
fields currently use ordinary preparation instead of this retention path.

The application validates the Assembly runtime identity and data generation
after the ordinary current-source refresh. Changed source geometry, appearance,
placement or document replacement invalidates reuse. Tree, commands, reference
filters and numeric context still follow ordinary document switching. A valid
return restores the prepared scene without geometry publication, rebuilding
picking indices or uploading the same buffers. Restoration advances the View's
packet revision so command-local consumers cannot retain references to the
outgoing Part scene. Retired CPU storage is released outside the GUI thread;
OpenGL buffers and shader objects retain their context/thread ownership.

An ordinary Part promoted from an already hydrated native source records its
file stamp, generation and dimension allocation count. Closing it unchanged
transfers that exact session and immutable source packet back to the read-only
source cache. Changed files, authored/session changes and changed allocation
state reject this transfer. This preserves current-source ownership; it does
not pin an older Part revision or store any required external cache.

## Verification status

The focused Windows checks and representative large-Assembly measurement passed.
Release validation is still pending.

The extended native source test covers three unchanged close/reopen cycles with
identical nested source sharing/generation and zero geometry calculations. Its
existing negative controls cover edited open sources, disk replacements, source
identity, delayed reads, reservation failures and nested activation. This test
passed in 0.57 seconds (`zima_cpp_component_source_tests`).

The extended GUI test covers repeated real tab clicks and Part closes, exact
framebuffer identity, camera state, zero GPU uploads/reference-packet rebuilds,
and ordered picking equivalence against independent full preparation. Existing
source-change/Undo/Redo and Drawing tab checks passed as well:

- `prepared-scene-assembly_refresh.out.log`: repeated actual mouse tab switches,
  three unchanged Part closes, exact final framebuffer and ordered grid-picking
  equality against fresh preparation, no GPU upload/reference-index rebuild on
  reuse; Drawing presentation, dimension visibility and camera checks passed.
- `prepared-scene-refresh_scope.out.log`: selection/filter/appearance behavior,
  in-place source edits, occurrence visibility, Undo/Redo, explicit regeneration,
  and unsaved standalone Part resize followed by Assembly return passed.

Cached reference indices also validate their original-face/container selection
flags. A restored ordinary Assembly republishes its reference-scene validity
stamp so subsequent commands can keep borrowing the exact prepared references.

No persisted format or user-visible text changed. Localization review found no
new catalog entries. Linux and packaged-runtime verification remain pending.

## Measured Windows result

Candidate SHA-256:
`ee66cc24ce2e60c508c7ca79fe4730bb57311592e6def35e863783bf343e179f`.
The private ZE0064 fixture contains 1,228,282 displayed triangles, 198,737 display
edges and 207,094 original-reference edges. Viewport: 861 x 742, DPR 1.5;
NVIDIA RTX PRO 5000 Blackwell laptop GPU. Timings include presentation of the
completed usable frame, not just showing retained pixels.

| Operation | Measured milliseconds |
| --- | ---: |
| Unchanged return, first sample | 365.815 |
| Unchanged return, second sample | 393.177 |
| Close unchanged Part and return | 442.836 |
| Open the hydrated Part source, three samples | 733.388 / 705.219 / 689.407 |
| First open and completed frame | 95,646 |

The return samples reuse one complete prepared scene, with zero GPU uploads,
zero adjacency builds, zero reference-index builds and zero material calculations.
The publication counter advances once to invalidate consumers of the outgoing
Part packet; this is restoration, not mesh preparation. The prior representative
return samples were approximately 9.6–10 seconds, so completed return is roughly
25 times faster in these observations. This is not a universal hardware claim.
First opening remains slow and is tracked separately.

The initial retained-scene candidate took 1,055–1,119 ms per return. Paint
profiling found approximately 646 ms spent scanning every face for an empty
reference inspection. `inspected_face_candidates` now immediately returns an
empty result when no references are requested. Existing confirmed-fragment,
Boolean ancestry and occurrence-identity rules are unchanged and verified.

Evidence: `prepared-scene-empty-inspection-tabs.{out,err}.log` and `.memory.json`.
Peak process working set: 18,607,415,296 bytes (includes first loading); sampled
peak private bytes: 18,631,966,720. Appearance preview, Cancel, changed OK,
unchanged OK, Assembly display and Undo passed in the same run.

Six rebuilt native targets passed: Viewer, Assembly, Workspace, native documents,
component sources and Family Table (22.01 seconds combined). Seven scoped GUI
checks passed: Assembly refresh, refresh scope, component references, selection
filter, Assembly reference tools, Mirror/Pattern and external face references.
An initial runner incorrectly selected Console/full startup instead of two
scoped checks; those runs are not counted as passes. The corrected scoped
invocations and their separate logs are the evidence above.

## Follow-up with source hydration and promotion

The combined candidate passed the same real-Assembly tab and appearance cycle
again (`build/cached-assembly-source-tabs.*`). Completed unchanged returns took
430.056 and 420.589 ms; closing the unchanged Part and returning took 502.425 ms.
Each return restored one prepared scene with zero GPU uploads, adjacency builds,
surface-batch rebuilds and reference-index builds. Retained first presentations
were approximately 17–23 ms. Appearance update and Undo remained visible and
passed their existing assertions. Initial open and frame took 72,868.5 ms;
peak working set was 16,772,771,840 bytes.

This verified candidate was installed as the normal development executable on
2026-12-03; the repository BAT was unchanged. SHA-256:
`145444fc839d363f713ab8ec496be1e4d03643e7a84f4760e7feab205eb6f96b`.
This is a local testing build, not the final Windows release.

The later command-scene upload-borrow candidate also passed the full tab and
appearance lifecycle (`build/upload-borrow-tabs.*`): completed unchanged returns
413.176 and 389.341 ms, and close-unchanged-source return 482.969 ms. Retained
first frames took 11.972, 11.884 and 60.533 ms respectively. All three returned
with one prepared restoration, zero geometry uploads, zero adjacency builds,
zero surface-batch rebuilds and zero reference-index builds. Appearance change
and Undo remained correct. Initial loading and frame took 72,667.1 ms.
