# Nested occurrence activation through the context menu

## Changes

The context-menu branch for a component whose immediate owning Assembly was
closed offered Open but omitted Activate. It now uses the existing activation
and deactivation actions for exact editable occurrences. Derived-copy contexts
retain their existing source restrictions. Activation is disabled during an
active Sketch edit, as in the other branch.

The GUI regression exposed a second defect: displaying an active nested
Assembly required every intermediate owner to be an open editing document.
`build_scene_with_assembly_override` now uses an authoritative open owner, or
its valid hydrated native definition, with the established native reader as
fallback. It preserves the exact occurrence path and does not open intermediate
tabs. No placement solver, native format or ownership contract changed.

## Verification

- Native `zima_cpp_assembly_sketch_properties_tests` passed. A three-level
  hierarchy with repeated occurrences verifies the exact transformed preview
  point, no preview leakage into siblings, unchanged material, no opened passive
  owners, unchanged root definition and zero Body calculations. Both valid-cache
  and changed-file-stamp fallback paths are exercised.
- GUI `NESTED_ACTIVATION_MENU` passed on the isolated current candidate. It uses
  Tree and View context menus for Parts and Assemblies, two repeated occurrence
  paths, and activation/deactivation: sixteen menu actions. Intermediate owners
  begin closed. The selected source becomes active while the top-level Assembly
  stays displayed. Only the root and selected document are open.
- Material equivalence compares sorted face-reference identities and the exact
  coordinates of each triangle. Part activation may reorder packets and leave
  unused vertex storage, so raw vertex-array equality is not the geometric
  contract. Every native fixture file remains unchanged, and no Body is calculated.
- Logs: `build/nested-owner-preview-tests.log`,
  `build/nested-menu-material-final-nested_activation_menu.out.log` and
  `.err.log`. Private GUI fixture: `build/verification/tab-8683d3f7`.
- Existing localized action/error keys are reused. The five-language translation
  contract passed (`build/activation-history-localization-tests.log`). The new
  menu interaction was executed in the default Czech UI; separate interactive
  runs in the other four languages were not performed.

Windows verification only. Linux and the complete release gate remain pending.
The normal development executable has not been replaced by this private candidate.
