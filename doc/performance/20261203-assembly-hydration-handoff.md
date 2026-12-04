# Assembly native hydration handoff

## Observed duplicate work

The ZE0064 first-open measurement is approximately 96–120 seconds. Native
Assembly loading hydrates its source Parts. The first Workspace display refresh
then parses those same closed Parts again to populate its source cache. The
measured source-refresh phase alone took approximately 38–40 seconds.

## Candidate change

The existing Assembly hydration implementation optionally transfers the closed
Parts it has already read to its caller. The transfer includes the authored
document, calculated history, native geometry archive and exact immutable
component packet. The current open-document resolver retains precedence. Source
resolution, Family selection, reference ancestry and geometry calculation are
unchanged; no new native representation is introduced.

Prepared native reads own this data until insertion. The Workspace adopts only
sources whose file stamp still matches and whose document/Family owner is not
open. Changed files and sources opened during background loading reject cache
adoption. Ordinary current-source refresh then resolves them using its established
rules. Cached source promotion into an editable Part uses the existing path.

The first measured change targeted duplicate Part loading. A follow-up also
hands already hydrated nested Assembly definitions to the same existing cache.
Their prepared source packets carry the normal file-generation fingerprint;
ordinary refresh still traverses and validates every actual child input before
reusing them. Building an Assembly source accepts that fingerprint before
publishing its immutable packet, avoiding a later full mesh copy solely to set
metadata. This does not change calculation, placement or native formats.

## Verification plan and status

Native verification covers exact packet sharing at first refresh, source promotion
without calculation, identical native content, an unsaved source opened during
preparation, and a file changed between preparation and insertion. Existing source,
Family and Assembly contracts must pass. Actual GUI opening, tab restoration,
source edits, native persistence and representative first-frame timing remain
required. The four rebuilt native suites passed (Assembly contracts, native
documents, component sources and Family tables; 16.83 seconds total). The focused
native handoff assertions passed. Actual GUI Assembly-refresh and refresh-scope
checks also passed, including repeated retained-tab restore and unsaved source
edits (`tab-5ef4be9f`, `tab-5e4697bb`).

## Representative Windows measurement

The serial `assembly-hydration-handoff-tabs` run passed on the private ZE0064
fixture. First open through a presented frame took **72,372.1 ms**, compared
with **95,646 ms** in the preceding unchanged-tabs run on the same host and
fixture (24.3% shorter). These are individual process-open observations, not
hardware-independent thresholds or a cold-OS-disk claim. The first source refresh
took 12,859.677 ms; nested-source preparation remains work to investigate.

Geometry counts remained 1,289,386 vertices, 1,228,282 triangles, 198,737 display
edges, 207,094 reference edges, 131,111 points and 2,774 axes. The viewport was
861 by 742 at DPR 1.5 on NVIDIA RTX PRO 5000 Blackwell Laptop, driver 596.58.
Unchanged returns took 392.031 and 403.849 ms; closing the unchanged source and
returning took 455.767 ms. Each restored one prepared scene with zero geometry
uploads, reference rebuilds or adjacency builds. Source appearance preview,
Cancel, changed OK, unchanged OK, Assembly display and Undo passed.

Peak process working set was 16,782,188,544 bytes (preceding run:
18,607,415,296); sampled private peak was 17,290,731,520 bytes. The entire run
took 94.891 seconds. Logs and memory samples are in `build/` under the run prefix.

There is no user-visible text or persisted-format change. Localization review
therefore requires no catalog entries. Linux and packaged-runtime verification
remain pending.

## Nested Assembly follow-up status

The new native regression uses three Assembly levels and repeated sources with
different placements and rotation. It checks cache promotion before the first
refresh, exact viewer/reference packets, native definitions, unchanged close,
unsaved descendant placement edits, Undo/Redo, a source opened during background
preparation, a nested file changed before insertion, and independent native
reopen. Body-calculation count must remain unchanged. Five rebuilt native suites
passed in 24.44 seconds: Assembly contracts, native documents, component sources,
Family tables and derived-copy commands. The Family gate includes a generic and
an evaluated member hydrated from the same file, plus an unsaved open member
taking precedence. The source fingerprint follows geometry generation; an
appearance-only refresh after promotion must not discard the file checkpoint.
The strict unchanged-close cache admission still uses the complete data generation.
The subsequent Windows `REFRESH_SCOPE` and `ASSEMBLY_REFRESH` GUI gates passed
(`standalone-final`, private fixtures `tab-f60db03a` and `tab-dedbc2a9`). The large
standalone-Part interaction gate also passed with this handoff enabled; it is
recorded separately in `20261203-standalone-part-command-scope.md`. No additional
loading speedup is attributed to the nested handoff from that interaction run.
