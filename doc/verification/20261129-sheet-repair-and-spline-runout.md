# Sheet deletion, dimensioned corners and spline runout

## Scope and implementation

The received PLECH document exposed a mismatch between Family-local cached
boundaries and the document-level history array after deletion. A matching
local prefix does not establish that the old global row at the same index
belongs to the same operation. Global reuse now also requires its complete
history fingerprint to match. Otherwise the accepted local boundary is
published. Strict reference validation remains enabled.

Independent Bend corner clearance has been removed. Corner closure consumes
the authored end distances and closure coefficients without subtracting an
additional half-gap. In the received EWFEWF example, the former 0.05 mm gap
explains the approximately 0.035355 mm projected separation. Existing end
dimensions and the two independent corner coefficients retain their meaning.

Straight-sided spline creation treats the first cylindrical face as its axis.
Subsequent planar supports use the shared cylindrical-angle solver to distinguish
an angular plane from an axial distance, in either selection order. Nominal
catalogue choices follow the exact selected cylinder diameter: major diameter
for a shaft, minor diameter for a hub. A nonmatching diameter produces an empty
size list and a localized explanation; Custom remains available. Opening
Properties preserves an existing authored size until the support is changed.

The rotary tool branch optionally intersects the selected shaft cylinder.
The hub counterpart retains the material side outside its bore cylinder.
The default for new splines is enabled; an existing definition without this
optional bound retains its unbounded meaning. Disabling it allows the tool to enter larger
shaft steps. The straight branch is unchanged. Axis/Origin placement uses
the corresponding nominal diameter. Exact cylinder geometry, not display
tessellation, bounds the calculated solid. New intersection topology is named
from authored support/face ancestry through the existing Boolean machinery.
Preview stroke clipping is presentation only and is shared by creation and
ordinary spline inspection.

A later shoulder splits the support cylinder into two operational faces.
Exact boundary publication now follows their explicit Boolean parent ancestry
when a consumer requests the original cylinder. It publishes only the current
trimmed fragments under that source alias, preserving the operational fragment
identities and analytic support. This applies to both compact dependency packets
and complete history publication; no untrimmed historical fallback is introduced.

The ordinary two-sided Feature editor has a rotation-axis visibility switch.
New splines start with that axis hidden. Its exact reference and the rotation
definition remain present; only ordinary display is filtered, including the
generated tooth copies. A visibility-only commit reuses calculated boundaries
and creates one ordinary Undo step without invoking the solid kernel.

## Native documents and factory scope

User approval covers the native additions and deletion of obsolete build data.
The native extensions are unchanged. The obsolete Bend corner-gap member is
removed; optional spline support diameter/runout trimming and Feature axis
presentation are saved in the existing native definitions. No sidecar, required
external cache or legacy topology repair path is introduced.

The repository factory tree contains no `corner_closure` or `mech_spline`
definitions affected by these changes. Start templates are regenerated with
the current native writer and reopened; GUI template checks are required.
User Downloads fixtures are byte-preserved originals and are tested only as
private copies. The protected Toyota project is not rewritten; its earlier
inventory/backup and unsupported-version findings remain recorded in the
[spline verification](20261129-straight-sided-spline.md).

## Verification status

Before the runout extension, the focused Windows native suite passed all six
cases: history deletion, Family, Flat, Bend, Sheet exchange and spline tests
(135.85 s total). Actual GUI deletion of the conversion and then a dependent
Bend in the received Family document passed, including save/reopen, Undo/Redo
and reopening without calculation (11.04 s).

The corner GUI passed all five localized dialogs, independent coefficients,
absence of the gap control, changed OK, reopening, Cancel and Undo/Redo
(7.99 s). New Document checks passed for millimetres and inches using factory
templates (50.47 s and 65.54 s). These are intermediate checkpoint results;
the final local and packaged checks are recorded below.

The expanded spline matrix checks uniform and stepped shafts, enabled/disabled
rotary bounds, independent material probes, cold volume and topology identity,
native persistence, Undo/Redo and axis visibility without a calculation. A
catalogue test initially used a nonexistent nominal 40 mm hub bore; inspection
of all published catalogue rows corrected that fixture to the actual 36 mm
bore. No production catalogue data was changed to accommodate the test.

The expanded native spline suite subsequently passed, including ordinary
Feature axis visibility, all prior shaft/hub, root-radius, Up To, side-exchange,
source-loss/replacement and failed-confirmation cases. The runout fixture checks
the 30 mm shaft's surviving cylinder intervals at 0-60 and 80-120 mm after adding
a 36 mm shoulder. Material probes distinguish the bounded and unbounded tools
inside that shoulder. The bounded result retains 2,317.357703 mm3 more material.

On the uniform shaft, independent volume integrations differ by 0.000088449 mm3
after the additional exact Boolean. Both directed solid differences are empty.
The test therefore checks empty material differences and a dimensionally valid
volume bound from measured surface area times OCCT's 1e-7 mm geometric tolerance,
rather than treating an arbitrary fixed volume threshold as an exactness test.
Warm versus reopened regeneration still uses a 1e-6 mm3 volume threshold and
compares persisted face/edge identities. Fresh-kernel and complete-publication
checks are included in the final runout matrix.

The broader Boolean test's Part cases passed, but its Assembly creation fixture
requests a new material Feature in an Assembly. The current explicit authoring
contract rejects that operation. This unrelated fixture failure is retained in
the record; it is not reported as a passing full Boolean suite. The dedicated
Part-only gate is used for the affected Part regression coverage.

Final local Windows checks before committed-source packaging:

| Check | Result |
| --- | --- |
| Complete spline native suite | Passed, including the previous section and manipulation matrices |
| Fresh-kernel runout and full-publication matrix | Passed, 22.52 s |
| History reference views, deletion, Family, profile references, Sheet exchange, Flat and Bend | Seven passed; the additional broad Boolean Assembly fixture failed as described above |
| Dedicated Boolean Part fragment matrix | Passed, 8.52 s |
| Five-language translation/catalogue contract | Passed, 22.20 s |
| Actual spline GUI, catalogue filtering, both plane orders, axis visibility and Cancel | Passed, 23.42 s |
| Received Family deletion GUI, native reopening and Undo/Redo | Passed, 13.11 s |
| Corner properties, five languages, dimensions and Undo/Redo | Passed, 7.51 s |
| New Document from rewritten millimetre/inch templates | Passed, 56.26 s / 55.59 s; all six templates remain byte-identical |

These times are observations on this workstation, not performance promises.
The isolated GUI runner was repeated under PowerShell 7 because PowerShell 5
reported null exit codes despite completion markers; only the recorded explicit
zero exit codes above are accepted.

## Final packaged Windows verification

The immutable source commit is `8cd33e0ded724c89f3ccf13da74e6aa7c66162eb`,
build `2026112904`. All 15 mandatory sheet gates passed (1,514.71 s), as did
the three FEM shaft/body checks (106.73 s), Sketcher toolbar GUI (17.28 s),
and the complete native/GUI spline gates (69.70 s). Candidate and publisher-signed
archives passed safe extraction and Windows smoke, including all 1,250 native
factory asset loads and font/resource checks.

The signed archive also passed 13 additional actual GUI scenarios: splines,
cylindrical angular placement, construction symmetry, the general Fillet
runout fixture, corner-dimension dragging, Sheet Profile, grooves, millimetre
and inch New Document creation, feature selection, selection filters, received
Family deletion, and the received corner model. The first corner attempt used
a nonexistent result-screenshot fixture in the private runner. Editing, saving
and Undo/Redo had already passed; correcting that input to the existing closed
corner copy made the complete scenario pass in 8.786 s without changing the
product binary. The original failure logs are retained.

Compilation and the release gates initially completed, but ZIP creation ran
out of disk space. Cleanup retained the previous signed release and retired
only verified duplicate extractions and reproducible compiler intermediates.
The recovery verified the assembled inventory and binary identities, then ran
the original committed packaging script's archive, extraction and smoke stages
unchanged. No validation gate was bypassed. User projects, private browser data
and settings were preserved.

All original signed source/runtime member hashes remained unchanged after GUI
testing. Anonymous downloads, Ed25519 signature and safe archive/member checks
passed. The packaged updater reports trusted/current, and the unchanged
`2026112901` installation offers `2026112904` as installable. The immutable
archive and complete finite acceptance evidence are recorded in
[the publication record](20261129-release-2904.json).

Native Linux execution has not been performed in this Windows session. This
record covers finite fixtures, not all possible spline or sheet geometries.

## Next release: trimmed spline selection preview

After publication, the user reported that ordinary selection in `WEFFE.prtz`
still displays the full rotary runout wire, while the Properties preview shows
the shortened wire with rotary trimming enabled. The supplied screenshots show
this presentation mismatch; its code path and cache invalidation have not yet
been reproduced or diagnosed. The user explicitly assigned the correction to
the next release; it is not claimed as fixed in `2026112904`.

Ordinary hover, selection and double-click inspection must reuse the authored
command preview with the current rotary-tool trimming applied. Preserve the
wire-only feedback and dimensions, including occluded edges; do not substitute
later Boolean result fragments or calculate material during selection. Verify
trim on/off, both branch orders and directions, Properties OK/Cancel, reopen,
Undo/Redo and stale-cache invalidation on the received model and finite shaft/hub
fixtures. Confirm unchanged document revision and no geometry calculation on
hover, click and double-click.
