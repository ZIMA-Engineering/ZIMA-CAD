# Assembly Feature rollback and reference visibility

Status: focused Windows GUI verification and dependent native/translation checks
passed. The separate Point Feature performance
experiment is still being measured; release verification is not complete.

## Defect and scope

Editing an Assembly-owned Feature previously truncated only the cuts vector and
substituted the cut's saved component bodies. Later components (including a
Pattern), Sketches and constructions remained in the private input document.
This violates the whole-history rollback contract even when the edited feature
itself produces only a reference Point.

The application helper `assembly_input_before_feature()` now finds the feature's
actual entry in `complete_history_order()` and consumes the existing native
`history_view_document(cursor)` implementation. Presentation and all three
relevant preview/reference-source paths use that same boundary. Saved cut-input
snapshots retain their existing meaning. No placement solver, offsets, numerical
tolerances, persisted definitions or native formats change.

Root and nested active Assemblies use their own boundary. A nested Assembly's
outer scene remains passive context. Tree rows remain present: the edited
Assembly Feature is azure, later history rows are gray/italic. The shared pending
row update preserves that feedback instead of overriding it with green. Other
new-command row styles are unchanged.

The impossible/missing-history error has one translation key in all five
catalogues. The translation/catalog contract, native Assembly history cursor,
history command and cut history checks all passed (4/4, 25.35 seconds), recorded
in `build/point-history-native-checks.log`. This includes the actual native
cut-input boundary instead of testing only a plausible display. Linux
verification remains pending.

## Regression extension and diagnostics

The Assembly command GUI fixture contains a native Part occurrence, a Point
Feature and then a component Pattern. Its previous zero-upload assertion did
not establish whole-history rollback. The new assertion checks that the Point
input contains only the preceding occurrence's material and references, with
at most one input upload. It checks the owning Tree roles, real reference-field
clicking, candidate cycling and exact selected native Point, repeated reference
replacement, independent point/Origin equations, reference inspection and a
forced-fresh input/frame comparison. It also checks changed Point confirmation,
native reference persistence, Undo/Redo, source generation changes between
private edits, unchanged confirmation and Cancel. A nested Assembly case
checks both downstream removal and preserved outer passive material.

The first new assertion failed because it compared an occurrence ID directly
with the persisted length-prefixed `InstancePath` encoding. Diagnostics confirmed
one input component and 60 triangles, with the correct encoded occurrence path;
the test now uses `InstancePath::encoded()` for its independent expected paths.
The next Tree assertion matched child aliases as well as the owning feature row,
overwriting an already correct result. Diagnostics confirmed the owning Point
row was `#00c8f0` and the later Pattern row was `#7d7d7d`, italic. The test now
checks the actual `assembly-cut` and `assembly-occurrence` roles. Neither correction
changes an image tolerance or permits downstream input geometry.

Temporary tree/scene diagnostic prints have been removed. The next complete
GUI run is `build/point-history-generation-gui-run.log`: Assembly command scene
passed on `tab-6e1e7016`, refresh scope passed on `tab-2c6ea4a9`. This includes the
nested outer-context case and zero body calculations in the command lifecycle.
Candidate SHA-256:
`A01A4DC0123D3EFAA39F647378FD573694DF4900C97133388FBD4EE26FCD7DEF`.
The preceding complete run reached the source-invalidation case and correctly
rejected `component.set` while Properties was open. The revised test explicitly
checks that rejection preserves the private packet/document, then closes the
editor, changes visibility through the ordinary command, reopens Point
Properties and checks the new input and Cancel result. It does not bypass the
command guard or claim a supported concurrent source-mutation UI route.
Relevant earlier failure logs are `point-history-gui-run.log`,
`point-history-diagnostic-gui-run.log`, `point-history-corrected-gui-run.log`,
`point-history-tree-gui-run.log` and `point-tree-diagnostic-gui-run.log` under
`build`. Retain them as diagnostic history, not passing validation.
