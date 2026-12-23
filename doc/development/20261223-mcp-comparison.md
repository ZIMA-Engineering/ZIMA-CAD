# MCP engineering workflows compared, 23 December 2026

This review compares behavior exposed to an external agent. It separates
desktop integration from the isolated command host. It does not rank kernel
quality or compare execution speeds. Evidence consists of pinned repository
sources, their documentation and [the local verification record](20261223-mcp.md).
The two peer applications were not executed.

The ZIMA-CAD baseline is [Windows 2026122301](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026122301)
at `7b5cb2467`, plus [main at e140ea784](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/doc/MCP.md).
Only the latter includes the standalone static collision query discussed below.
Changes after this snapshot are outside the comparison.

## What an agent can do

| Task | ZIMA-CAD | Solidcraft | MitCad |
| --- | --- | --- | --- |
| Work with or without the operator | [Standalone process or authenticated opt-in live bridge](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/doc/MCP.md#L171-L185). Live exposes context, help and the command registry. Standalone adds automation tools. | [Automatic discovery, explicit connection or forced headless](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L17-L31). | [Headless document handles](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/docs/mcp.md#L223-L253) and [desktop instance selection](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/docs/mcp.md#L300-L332). |
| Build and verify several steps | [Atomic single-document batches, trial runs, named results, bounded JSON programs and checkpoints](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/doc/MCP.md#L99-L130). | [Typed scripting, expectations and step deltas](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L447-L467), [batch rollback and trial options](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L802-L806). | [Command arrays](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/docs/mcp.md#L705-L719) group Undo. Refusal rolls back earlier entries. An applied feature that fails can remain for diagnosis. |
| Inspect the intended geometry | [Exact fragments and original references](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/doc/MCP.md#L131-L141), PNG snapshots, desktop pointing. Image pixels do not identify a source. | [Ray queries](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L145-L153) and [visual checks](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L1225-L1234). | [UI picking, bounds and camera](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/docs/mcp.md#L471-L505), [standalone and live renders](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/docs/mcp.md#L2232-L2257). |
| Check variants and assemblies | [Private Part trials and Family Table rows, per-occurrence static interference on main](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/doc/MCP.md#L142-L165). Check completeness and explicitly regenerate when needed. | [Parameter trials and clearance](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L1220-L1225), [assembly motion checks](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L1044-L1049). | [Interference, contact and assembly path analyses](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/docs/mcp.md#L637-L655) with bounded work and explicit partial results. |
| Recover from a slow request | [Live transport](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/cpp/ai/liveconnection.hpp) reports unknown outcome on a lost reply. The script time budget is checked between steps. | [Pending result, progress and cancellation limits](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/docs/mcp.md#L1096-L1131). A lost connection can still lose the result. | [Client cancellation for supported running computations](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/docs/mcp.md#L656-L675). Check the individual operation before relying on interruption. |

Implementation cross-checks include Solidcraft's [notification handling](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/crates/mcp/src/server.rs#L1144)
and [change reports](https://github.com/tangency-labs/solidcraft/blob/bce254529d8210d0415ab8e32fc9e29b6aade6bb/crates/mcp/src/batch_report.rs), MitCad's
[command references](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/core/mcp/src/lib.rs#L55) and [render tests](https://github.com/mitcad/Mitcad/blob/9a7ebead04f4b5bb7450cc3db4dd55df49fada7c/tools/cli/mcp-test.py#L72-L110),
and ZIMA-CAD's [tool routing](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/cpp/cli/mcp_server.cpp#L182-L218)
and [private trial implementation](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/e140ea784fabead54ab9b014585390f755451866/cpp/cli/mcp_automation.cpp).

## Development order and acceptance cases

1. **Keep the operator working.** Make live changes an explicit choice.
   Start isolated work in a separate process with its own destination.
   Never silently use the live document if the worker fails. Test Stop,
   failed writes, a changed active tab, read-only sources, a second job
   and opening the result alongside the original.
2. **Make an uncertain result recoverable.** Return a job ID, revision,
   phase, completed steps and commit state. Retain the outcome for inspection
   by the same authorized client. A queued cancel should remove the job.
   A running cancel should stop at the next safe point. A committed step
   must report that fact. Simulate a dropped reply after a successful fillet
   and prove that the client can recover the result without repeating it.
3. **Bring verified operations to the desktop.** Advertise actual session
   capabilities. Begin with read-only topology, validation and snapshots.
   Add a private preview of a bounded batch, one approval of its exact
   revision and a single Undo step. Reject stale or ambiguous inputs.
4. **Test a real assembly across variants.** Try a shaft, bearing, KM nut
   and MB washer. For each row, explicitly regenerate an isolated Assembly,
   measure minimum clearance, distinguish intended contact from penetration,
   and verify associated Drawing dimension references. Report unavailable
   sources and unresolved results. Then sample the insertion path with
   explicit resolution and limits. Sampling alone cannot prove a clear path.
5. **Connect pictures to evidence.** Return numbered views and per-view
   selections with occurrence path, revision, current fragment and original
   reference. Resolve using native geometry. Require a new pick after a
   revision change or an ambiguous split. Test through Save, reopen and Undo.

## How to measure the next comparison

Reuse the [8- and 24-hole flange](20261223-mcp.md#transport-benchmark),
then add a stepped shaft, bearing seat, sheet bracket, patterned plate,
failed fillet, split-face edit, nested assembly, contact versus overlap
and linked drawing. Use the same dimensions, requested changes, final checks
and access rights. Record version and input per application. Measure process
startup, time to usable output, first visible step, UI input latency, peak
memory, round trips, payload size and repeated runs separately. Validate
volume, dimensions, references, Undo and saved results before counting a run
as successful. The previous ZIMA-CAD flange measurements showed fewer calls
and bytes. The 24-hole median did not improve, so they cannot predict
the cost of rendering or the benefit of a second process.
