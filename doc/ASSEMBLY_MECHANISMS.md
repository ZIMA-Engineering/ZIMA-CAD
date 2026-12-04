# Assembly mechanisms preparation

The first stage adds presentation and application navigation only. An Assembly
Tree contains Sections, Mechanisms and Assembly groups in that order. Origins,
components and authored history remain under Assembly; the Mechanisms group is
empty. Existing native identities, immediate Assembly ownership, history order
and insertion cursors remain authoritative.

Assembly and Mechanisms use the ordinary exclusive application actions and
remember the selected mode independently for each open document. Double-clicking
a group or choosing its Activate context action reuses ordinary top-level or
nested component activation. A single click selects the group without pretending
that it is a component or an exact geometric reference. Activated Parts retain
their ordinary Part applications and the displayed top-level Assembly context.

Mechanisms currently exposes Selection and a disabled preparation message. It
does not create mechanisms, drives, joints or a simulation result. The current
construction geometry remains visible while this empty application is selected.
Switching between these applications only updates commands and Tree feedback;
it must not republish model geometry, solve mates, invoke OCCT, dirty a document
or create an Undo step. No native format extension or required sidecar is added.

The agreed later stage will own named mechanism definitions inside the native
Assembly. Activating one will display its motion state; activating Assembly will
restore the construction state. One state is displayed at a time. Rigid motion
must reuse calculated source geometry and update occurrence transforms according
to kinematic rules, without regenerating material on animation frames. That
future persistent contract and solver are not implemented by this preparation.

The user clarified on 2026-12-04 that future mechanisms should reuse suitable
component-placement constraints and their exact geometric references. A shared
axis can support a rotational or cylindrical joint, depending on the remaining
constraints. Mechanisms may add drives, travel limits, transmission relationships
and grounded components. Define explicitly which placement constraints remain
active during motion; two solvers must not independently overwrite the same
occurrence transform. Construction placement provides the initial configuration,
and animation must not rewrite that persisted configuration on every frame.

A closed kinematic chain, such as a four-bar linkage, is a simultaneous constraint
system. It is not the prohibited circular authoring dependency in which each
feature needs the other's calculated geometry before it can be created. Future
mechanism design must preserve this distinction, immediate Assembly ownership,
reference identity and the existing protection of shared container placement.
These are design requirements, not implemented mechanism behavior or approval
for a new persisted format or solver contract.

Component placement definitions are currently owned by each occurrence in its
immediate Assembly's native file. Feature and Sketch references remain with
their owning feature/document. A common derived dependency index may expose those
authoritative definitions to placement, repair, regeneration and mechanisms; it
must not introduce a second mutable definition or required external database.
Use the index to schedule independent branches and invalidate only affected
results, preserving exact source/occurrence identities. Ordinary opening already
reads saved occurrence transforms without solving all mates. Planning concurrent
source loading is separate from solving a changed constraint system, and any
parallel reader must improve measured complete-open cost rather than merely
increase worker count. This shared-index design is not implemented by this note.

The user further proposed hierarchical ownership: each Assembly's common
placement/mechanism model acts only on its immediate Parts and subassemblies.
Each subassembly owns its internal placement and mechanism definitions. Display
composes the parent's occurrence transform with the child's local motion state;
the parent does not directly solve or overwrite internal child placements.
Static placement is the default configuration, with mechanisms adding permitted
motion and drives. Ordinary insertion and placement must remain available without
requiring the user to create a named mechanism first. Reuse an unchanged child
result only while its actual source/configuration inputs remain valid. Coupling
motion across Assembly boundaries requires a future explicit interface, not
implicit access to a child's internal constraints.

The 2026-12-04 code audit confirms that the current
`AssemblyDocument::calculate_placement_references()` already indexes only its
immediate `components`. A nested target contributes a dependency on its first
occurrence-path element at that level. The solver rejects a cycle before
publishing any pending placement. Ordinary `AssemblyDocument::load()` restores
the native definition and hydrates sources without invoking this mate solver.
This does not mean nested source data or display geometry are free to load; it
distinguishes existing calculation ownership from the separate opening costs.

The Windows UI gate passed five languages, Light/Dark/Light, group order, mouse activation,
immediate history cursor/reordering availability, nested Assembly and Part
ownership, native saving and zero material-calculation counts in 10.08 seconds.
It also checks the inactive application's text palette after changing theme.
The existing history-cursor, Assembly-presentation and application-tools gates
passed. The new-document test now checks that the Skeleton follows the Origin
inside the Assembly group instead of assuming those rows are direct root children.

An additional `default_origin_nested` regression stops at its older selected-Point
pixel assertion before reaching its later cases. The same failure was reproduced
with the unchanged published 2026112803 executable, commit
`de735241c1553f636c561187c2648cfa4ce86803`; it is not claimed as passing. The new
mode gate independently covers nested Assembly/Part ownership and top-level
display retention. Native Linux execution remains unverified.
