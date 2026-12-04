# Retained Assembly presentation after Properties

## Scope and lifecycle

Existing root Assembly Feature and Pattern/Mirror Properties can retain the
ordinary full-history View for their return. The eligibility uses the existing
published Assembly reference-scene stamp; independent Sketch context, inspected
dimensions and other unqualified presentations keep the complete old path.

The command still prepares and publishes its actual rollback/input scene. The
retained final result is never used for command reference selection. On closing,
normal source refresh and Tree/selection restoration happen before the retained
packet is considered. Runtime identity and data generation must still match;
changed sources, authored changes and incompatible viewer states fall back to
ordinary publication. The existing bounded viewer slot owns both CPU geometry
and prepared GPU buffers. Unused retained packets are released with their
command; they are not required native persistence.

There is no change to the shared placement solver, native format, geometric
equations or user-visible text. Localization review found no added messages.
Windows execution is recorded below; Linux and packaged-runtime checks remain
outstanding.

## Verification

The real GUI regression passed eight repeated Point Feature/Pattern
Cancel/unchanged-OK cycles. It checks a real rollback publication, removal of
generated Pattern material from that input, restoration of the complete exact
viewer packet, unchanged document/camera, and zero geometry uploads on closing.
A changed Pattern spacing invalidates restoration; exact packets pass Undo/Redo
and native save/reopen, with zero body calculations in this lifecycle.

Evidence: `build/command-scene-retention-assembly_command_scene.*.log`, fixture
`tab-920d44b0`. Existing Assembly reference tools, source refresh and refresh-scope
GUI checks also passed (`tab-39f21d51`, `tab-00eef922`, `tab-ebbf71de`).

## Large Assembly measurement

The private ZE0064 fixture has 1,228,282 displayed triangles. Windows Release,
NVIDIA RTX PRO 5000 Blackwell laptop GPU, viewport 861 x 742, DPR 1.5. Four
open/close pairs were measured for each object, alternating Cancel and unchanged
OK. The complete native definitions, camera, triangle count and zero body
calculations were checked in all 16 pairs; the fixture was not saved.

| Existing Properties | Median opening (ms) | Median closing (ms) |
| --- | ---: | ---: |
| Point | 781.829 | 200.043 |
| Point Feature | 10,890.850 | 218.203 |
| Pattern | 15,261.050 | 214.025 |
| Component | 224.125 | 185.241 |

Point Feature closing previously took approximately 6.7 seconds and Pattern
closing approximately 9.3 seconds. Opening still prepares the real input;
the one-second opening target is not met for these two commands. First open
and frame took 73,636.1 ms. Total fixture setup and checks: 286.591 seconds;
peak process working set: 18,809,004,032 bytes; sampled peak private bytes:
20,807,155,712. Evidence: `build/upload-borrow-properties.*`.

The first retention implementation unnecessarily uploaded unchanged Point
Feature material on opening, increasing it to 15.6–16.2 seconds. It was not
deployed. The corrected implementation moves the retained upload into the
editing scene only when the existing exact upload-input comparison matches.
It returns ownership before any different preview replaces those buffers.
Small GUI checks compare a borrowed frame with a forced fresh upload and test
replacement by a different preview followed by Cancel. All four related GUI
gates passed: command scene (`tab-353b6213`), reference tools (`tab-af4590bc`),
Assembly refresh (`tab-dce11110`) and refresh scope (`tab-410e56c3`).

A follow-up preserves the existing one-previous-connectivity cache across a
prepared restore. Without it, repeated Pattern opening loses its prior rollback
adjacency. The ordinary full-input validation still governs reuse. Its rebuilt
GUI check passed, including repeated rollback adjacency reuse and changed input
invalidation (`tab-2950ef60`). Existing Pattern/Mirror reference preparation now
also accepts the validated published full-history packet through the established
callback, filtering it to the real preceding occurrences. Native tests compare
the complete reference packet and verify fallback after a source placement edit.

The final candidate repeated four Pattern pairs: opening 9,390.920, 9,524.930,
9,346.920 and 9,563.160 ms (median 9,457.925 ms), closing 218.262, 222.763,
215.096 and 210.743 ms. Opening is 38.0% lower than the preceding measured
15,261.050 ms median, but still misses the one-second target. Closing uploads
no geometry. Peak working set was 18,654,261,248 bytes. Evidence:
`build/prepared-copy-edit-final-properties.*`.

The same candidate passed the full Console GUI verification (`tab-989131f3`)
and the large source-tab/appearance lifecycle. Unchanged tab returns completed
in 412.594 and 393.109 ms; closing the unchanged source and returning took
450.607 ms. First retained frames appeared in 12.587, 11.547 and 54.863 ms.
These returns restored the prepared scene with zero GPU geometry uploads,
adjacency builds, surface-batch builds, reference-index builds or body
calculations. Evidence: `build/prepared-copy-edit-final-tabs.*`.
