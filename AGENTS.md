# ZIMA-CAD development rules

## Main branch workflow (mandatory)

- Use `main` as the normal development and push branch. Commit completed,
  verified changes there so the default GitHub branch reflects current work.
- Preserve unrelated uncommitted changes and existing commit history. Do not
  force-push or rewrite published history as part of synchronization.
- Temporary isolated release checkouts may verify an immutable committed source;
  integrate their completed changes into `main`. Release tags and accepted
  packages remain bound to their exact source commit.
- The user explicitly requested this single-main-branch workflow on 2026-12-10.

## Excellent mathematics, geometry and speed (mandatory)

- The project's guiding principle is excellent mathematics, geometry and speed.
  Treat geometric correctness, stable reference identity and measured performance
  as joint requirements for every modeling algorithm.
- Resolve attachments, points, tangents, normals and offsets from the exact
  authored curve or surface within explicit numerical tolerances. Display
  tessellation must not become the mathematical definition of a CAD reference.
  Preserve the selected side and solution branch through edits, regeneration,
  save/reopen and Undo/Redo.
- Improve speed by eliminating unnecessary work and reusing calculations whose
  actual inputs remain valid. Never trade away accuracy, supported behavior or
  reference stability to obtain a faster result. Verify geometric equations and
  measure representative operations before claiming correctness or a speedup.
- Apply this principle to the whole application: startup, file loading/saving,
  dependency resolution, allocations and data copies, Tree and selection,
  dialogs, Sketcher, 3D presentation, Drawings and Undo/Redo. Measure complete
  user-visible operations and their bottlenecks, not just isolated mathematical
  kernels. Choose CPU scheduling, GPU work, OCCT calls, caching and I/O together;
  parallel execution is useful only when it improves measured end-to-end cost
  while preserving accuracy, determinism, reference identity and responsiveness.
- This principle was explicitly requested by the user on 2026-11-25.

## Shared Windows and Linux implementation (mandatory)

- Before starting a macOS build or port, read
  [the macOS build handoff](doc/MACOS_BUILD_HANDOFF.md). It identifies the
  Linux-only HID code, the shared SDK requirements and the checks to run on
  a Mac. Keep Windows and Linux controller support intact.
- Keep one shared C++ implementation for Windows and Linux. Restrict platform
  branches to necessary operating-system integration, toolchain and packaging
  differences; do not duplicate modeling algorithms to accommodate divergent SDKs.
- Keep dependency versions aligned across both platforms wherever possible.
  Both native build recipes pin OCCT 8.0.1. Update the Linux
  SDK and Windows dependency pin together when changing that version.
- Verify the affected geometry and persistence contracts after a kernel update.
  Report platform-specific verification gaps explicitly.
- This requirement was agreed with the user on 2026-10-06.

## Conservative changes to working code (mandatory)

- The project is at an advanced stage. Preserve working functionality and
  established contracts; change working code only when necessary for the
  requested task or a demonstrated defect.
- Before editing, trace the affected operation and its dependencies. Prefer
  the smallest coherent fix that addresses the cause and reuse existing
  implementations. Do not mix unrelated cleanup, renaming, refactoring or
  architectural changes into a feature or bug fix.
- When a broader change is necessary, explain its concrete reason and affected
  behavior. Existing requirements for explicit approval of protected shared
  contracts still apply.
- Verify the changed behavior and relevant existing behavior with checks
  proportionate to the risk, including dependent operations where affected.
  Do not claim preserved functionality without supporting verification; state
  any remaining uncertainty.
- This requirement was agreed with the user on 2026-09-24.

## Sketcher dimension and manipulation verification (mandatory)

- Whenever modifying or testing Sketcher behavior, build and run a regression
  matrix covering every applicable way of dimensioning the affected geometry,
  dragging its points, and changing dimension values. Do not accept an initial
  constraint solve alone as evidence that the geometry is editable.
- Include applicable dimension kinds, driving/reference and locked/unlocked
  states, underconstrained/fully constrained geometry, both selection orders,
  orientations and contact sides, native and external supports, and dependent
  operations such as trimming. Exercise multiple successive edits and drags.
- Check the geometric equations independently after each action. Verify actual
  movement when a degree of freedom permits it, stable reference identity and
  read-only external sources. Impossible or redundant edits must be rejected
  without changing the document; fully constrained geometry must not escape
  its constraints when dragged.
- Cover save/reopen and Undo/Redo, and verify the affected mouse interactions
  in the GUI as well as the native equations. Record the matrix, results and
  any unverified applicable variants explicitly; do not claim exhaustive
  coverage from one example or silently omit a failing variant.
- This requirement was agreed with the user on 2026-10-06.

## Point-based Sketcher junctions (mandatory)

- Native curves meeting at the same persisted point already share incidence.
  Adding tangency at that junction adds only T; do not add a duplicate point
  or a redundant C. Preserve the shared point when T is removed.
- A new contact between previously separate curves owns a real native point.
  Persist C for each support that does not already own that point, together
  with T. Removing T retains the point and its independent contacts.
- Verify dimensions and repeated dragging, rather than only the initial solve.
  This distinction was reaffirmed by the user on 2026-10-11.

## Part-based library document consistency (mandatory)

- Part-based title blocks, drawing frames and symbols must use the same Body
  hierarchy, activation, editing context and command availability as ordinary
  Parts. Sketches and modeling operations belong inside a Body, not beside
  Bodies at the document root. Creating them requires the same active editable
  Body context as in an ordinary Part.
- A library extension selects insertion behavior and explicitly required
  domain commands (such as BOM repeat regions in a title-block Sketch). It must
  not bypass ordinary Part ownership, visibility, suppression, history or
  Undo/Redo rules or expose modeling commands at the Body-list level.
- Editing a Sketch must retain preceding visible, unsuppressed geometry as
  context under the ordinary Part rules. Do not replace the complete scene
  with the active library Sketch alone.
- Verify Body activation/deactivation, command availability, Sketch context,
  Family variants and save/reopen when modifying this integration.
- This requirement was confirmed by the user on 2026-09-28.

## Performance without behavioral regression (mandatory)

- Optimize unnecessary work, repeated calculations, allocations and data loading
  while preserving functionality, geometric accuracy, model properties,
  reference identity, persistence and Undo/Redo behavior.
- Never obtain speed by silently reducing calculation precision, display
  correctness or supported behavior. Reuse cached calculations only when their
  actual inputs remain valid; changed source geometry must invalidate reuse.
- Measure reported slow operations on representative user data and verify
  equivalent results as well as improved timings. Confirming unchanged
  properties must not regenerate geometry or create an undo transaction.
- This requirement was agreed with the user on 2026-09-23.

## Performance by design for new features (mandatory)

- Before adding or extending a modeling command, read
  `doc/FEATURE_PERFORMANCE_GUIDE.md` and reuse the relevant established paths.
- Define the command lifecycle and who publishes each required scene. Do not
  publish an unused final-body scene immediately before the command publishes
  its rollback/input scene. Preserve required selection, Tree and inspection
  initialization; do not globally suppress refresh callbacks.
- Keep draft/preview interaction separate from explicit geometry calculation.
  Unchanged OK must not calculate geometry or create an Undo transaction.
- Verify operation counts and equivalent output as well as timing. Use the
  linked measured examples as evidence, not as universal speedup promises.
- This requirement was requested by the user on 2026-10-01 so that new features
  incorporate lessons from the measured optimizations from their first design.

## Interactive drawing performance (mandatory)

- Ordinary interactive drawing views must use the already calculated 3D viewer
  geometry and depth-tested rendering, with continuous gray hidden edges. Apply
  hidden-edge dashes only for printing and vector export. While placing a new
  ordinary or projected view, show its bounding frame and lightweight geometry
  from the already calculated viewer packet with the arrow cursor. Reuse that
  placement geometry in creation properties; do not wait until OK to show it.
  Moving the view must reuse its prepared projection instead of reloading the
  model or recalculating vector output. View selection changes only its bounds
  overlay, never the model stroke colors. Do not
  require precise vector hidden-line subdivision before displaying, placing,
  panning or zooming a view.
- A projected view inherits its parent's source, scale and display settings.
  Placement click confirms and creates it directly without opening Properties;
  Escape cancels before insertion. Properties remain available for later edits.
- Calculate precise output strokes when PDF export, printing or another vector
  export requires them. Keep output preparation separate from interactive
  rendering; a display image must never replace persisted reference geometry.
- Preserve sections, breaks, details, cropping, dimensions, snapping, picking,
  source/occurrence identities and save/reopen behavior. These operations must
  continue to use their real geometry and established coordinate conventions.
- This is the target architecture agreed with the user on 2026-09-23, not a
  claim that the existing drawing renderer already implements it.

## Documentation language (mandatory)

- All project documentation must be written and maintained in English only.
- This applies to new and existing documentation, READMEs, manuals, roadmaps,
  design notes, development handoffs, and documentation added with code changes.
- Translate non-English documentation when updating it; do not introduce or
  maintain parallel Czech documentation. Preserve technical meaning, status,
  examples, identifiers, file paths, and working links.
- Literal localized UI strings, Unicode test data, proper names, and third-party
  legal notices may retain their original spelling where exact text is required;
  explanatory prose around them must be English.
- This is a binding user requirement agreed on 2026-09-15. It does not change
  the language of conversations with the user or the application's localization.
- Exception confirmed on 2026-11-27: shared end-user guides in `doc/guides/`
  and their generated website/CAD pages must be maintained in all five supported
  languages (`cs`, `en`, `de`, `fr`, `ru`), including screenshot annotations
  and actual screenshots of the interface in the corresponding language.
  Display them in the selected website/application language. Development
  documentation and verification records remain English.

## Localization with every change (mandatory)

- Every change must include a localization review. New or changed user-visible
  text must be translated into every supported language: Czech, English, German,
  French and Russian (`cs`, `en`, `de`, `fr`, `ru`) in the same change.
- This includes menus, toolbars, Tree labels and context actions, dialogs,
  tooltips, status messages, validation messages and user-visible errors.
- Reuse shared translation keys; never hard-code localized UI text or leave
  source-language placeholders in another language's catalog.
- Preserve formatting placeholders, units, shortcuts, identifiers and file
  extensions. Do not translate user-authored names or persisted model content.
- Run localization coverage and catalog validation, and verify affected UI text
  after changing language. A UI change is incomplete until its localization is
  complete. Changes with no user-visible text still require checking that fact.
- This is a binding user requirement agreed on 2026-09-21.

## Local development launch (mandatory)

- The user's normal Windows development entry point is `zima-cad.bat` in the
  repository root. Keep this name and location stable across builds and releases.
- It launches the current local C++ build with the repository working directory.
  Maintain this launcher when build paths change; do not require the user to
  navigate build directories or change their normal launch path for each release.
- Versioned portable packages use their own installation-root launcher. Creating
  a release must not redirect the development BAT to an older packaged version.
- This workflow was confirmed by the user on 2026-09-15.

## Drawing and title-block coordinate convention

- Drawing frames and title blocks intentionally use horizontal coordinates
  measured from right to left. This is an engineering-sheet anchoring convention,
  not an accidental mirror transform to remove.
- Preserve the title block's right-hand anchor when changing the drawing frame
  or sheet format. Changing the frame must not shift the title block away from
  its intended position.
- Library symbols may use conventional local XY coordinates. Convert them at
  the insertion/rendering boundary while preserving the drawing convention,
  symbol handedness and readable text. Do not reverse the document coordinate
  system to accommodate a library asset.
- Verify frame changes and symbol/text orientation when modifying this area.
  This requirement was reaffirmed by the user on 2026-09-22.

## Ordinary selection and double-click inspection (mandatory)

- Selection of grouped modeling features proceeds from the whole to its
  details. Offer the complete group first (for example a Sheet Profile), then
  let repeated right clicks cycle to its individual Flats, Bends and other
  available details through the shared candidate cycle. A left click confirms
  the currently offered object; double-click inspects that object's dimensions.
  Highlight the complete currently offered or selected object: a whole Profile
  highlights all of its authored component previews together, including
  occluded strokes, while a child highlights only its own authored preview.
  Preserve the wire-only presentation and command-specific reference entry.
  This whole-to-detail order was explicitly confirmed on 2026-11-29.

- Whole solids and features must never be highlighted by filling or recoloring
  their faces. Ordinary hover and click show the complete original/authored
  feature preview wire, including hidden/occluded edges at ordinary width.
  This means the command's actual creation/Properties preview strokes, not
  edges extracted from the calculated original/reference geometry. Do not add
  calculated result edges to that preview. Reuse its established generator
  and cache the presentation; do not calculate a solid for selection.
  Use the same preview source as double-click inspection; do not assemble a
  second highlight from later Boolean result fragments. Double-click additionally
  exposes parameter dimensions through the established inspection path.
  Individual faces selected for container placement/reference entry also use
  only their exact current boundary wire, including holes and view silhouettes,
  visible through model occlusion at ordinary width. Never fill those faces as
  selection feedback or switch to an untrimmed original face. This wire-only
  presentation is permanent and applies to hover, confirmation and inspection.
  Wire-only feedback was confirmed on 2026-10-21; the shared original preview
  for ordinary feature hover/click was agreed on 2026-10-22.

- Use one consistent ordinary left-click contract in the model View and Tree,
  across Part and Assembly features. A single click selects the object and
  synchronizes its owning feature's Tree selection. Selecting a Fillet's rounded
  face selects the Fillet feature, not the preceding feature or Sketch.
- A single selection click must not automatically expose parameter dimensions
  or open Properties. A double-click on the feature in the View or Tree exposes
  its parameter dimensions through the established shared inspection path.
  Double-clicking a displayed dimension retains its established value editor.
- Selection and dimension inspection must not calculate geometry, modify the
  model or create an Undo transaction. Keep the selected feature synchronized
  between the View and Tree when dimensions appear.
- This rule applies to ordinary selection outside commands. Preserve reference
  entry, explicit inspection controls, active Properties/dimension editing and
  other command-specific interactions, including the shared middle-button
  confirmation contract. A selection click inside an active editing session
  must not hide the dimensions required by that session.
- Verify actual single-click selection, Tree synchronization, double-click
  dimension display and unchanged document revision. Do not introduce
  feature-specific single-click shortcuts that bypass this contract.
- This requirement was clarified and confirmed by the user on 2026-10-13.

## Property and parameter dialogs

The application must present one consistent visual and interaction style.
Equivalent actions must use the same controls, terminology, layout conventions
and interaction behavior across workspaces. New work must reuse established
shared components rather than introduce command-specific styles. Apply this
incrementally within the requested scope, preserving working behavior.

Resizable properties windows keep controls anchored from top to bottom with
stable vertical spacing. Additional height belongs below the content; horizontal
growth may expand text/reference fields while compact controls keep their size.
Lower editable tables and lists are an intentional exception: where additional
visible items are useful, they consume surplus height above the bottom actions.
Their row heights stay fixed; only the viewport grows. Upper fields remain
anchored. The shared properties-window implementation owns this layout policy.

### Shared reference-entry template (mandatory)

- New reference-entry fields must reuse the shared controls in
  `zima/ui/reference_cell.hpp`, following the appearance and interaction of
  container placement reference entry. Do not build independent lookalikes.
- Use the shared green-arrow/clear indicator, `ReferenceCellItem` and its
  delegate, and the independent inspection eye. Only the active input field has
  a green outline; inspection uses the existing azure state. Clicking the field
  arms selection or replacement. Clearing a reference removes its inspection
  and reactivates entry; a short middle click ends entry without deleting data.
- Keep indicator and eye columns compact and fixed-width; let the reference
  text column stretch. Anchor the form at the top and put additional window
  height below the fields, rather than distributing it between input rows.
- Keep a separate row-number column, as in container placement. Row numbers
  express display order, not persistent identity; retain semantic point/station
  labels in their data columns. Show placement status beside the degrees of
  freedom in the lower status row, with status on the right.
- In reorderable point/item tables, a checkbox before the remove/arrow column selects
  exactly one item for ordering. Reordering moves that item by
  one position and keeps the selection attached to its identity. Disable moves
  beyond the first/last position and moves when no valid item is selected.
  Clicking an editable object field opens its editor with one click; clicking
  a reference-input field arms input instead. The independent eye only inspects
  geometry. Do not use field clicks or inspection to implicitly change the
  ordering selection. Apply this interaction contract to other containers
  only where reordering is meaningful, preserving their existing capabilities.
  Use bottom Up/Down buttons with the shared green arrow icon before localized text.
- Consistent presentation must preserve each field's capabilities. Show clear
  only for removable references; required replaceable references offer
  replacement without clear. Derived read-only fields offer neither input nor
  removal. Keep alignment with an empty control slot where appropriate. Show
  inspection only where exact geometry can be inspected. Never add deletion,
  replacement or editing merely to make controls look uniform.
- Before changing a clear/remove control, identify whether it clears a field,
  deletes a list item and its row, or removes an explicit definition while
  retaining its structural row (for example a Sweep station inheriting a
  profile). Preserve that meaning and describe it accurately in the tooltip.
  Review existing commands individually; visual consistency does not authorize
  a global rewrite of their deletion semantics.
- Offer only controls meaningful to the command. A source-face-only command
  does not need an Origin button. Consume shared components without changing
  the protected container-placement contract.
- Verify selection, replacement/removal, independent inspection, Cancel and
  resizing as applicable; localize all labels and tooltips in all five languages.
- Apply this template to new work and explicitly requested updates. Do not
  rewrite working existing dialogs merely to enforce visual uniformity.
- This requirement was agreed with the user on 2026-09-24.

- Every newly created property, feature-parameter, or editing dialog must use
  the same in-application `Qt.WindowType.SubWindow` presentation and visual
  style as the existing Container Properties window.
- Such dialogs must be parented to the main application window, remain inside
  its bounds, use the shared internal properties title/style conventions, and
  be positioned with the existing properties-window helpers.
- Do not introduce free-floating native/system dialogs (`QInputDialog` or a
  top-level `QDialog`) for feature properties or editable model parameters.
- Reuse or extract the shared properties-dialog implementation instead of
  independently recreating its window flags, styling, movement, confirmation,
  and placement behavior.
- Creation and later editing of the same feature must use one dialog class and
  one interaction contract. Do not maintain separate "create" and "edit"
  property windows; inject only the operation callbacks and initial values.
- Property and feature dialogs expose only `OK` and `Cancel`; do not add or
  retain an `Apply` action or an intermediate Apply transaction. `OK`
  validates, calculates, commits, and closes. `Cancel` closes without
  committing the pending dialog changes.
- Measurement and Body measurement are inspection exceptions explicitly agreed
  with the user. Their separate **Save** action commits the record and closes;
  OK, middle-button double-click, Cancel and the close button only close without
  saving pending changes. Opening an inspector never inserts a history row.
- A middle-button double-click invokes OK even while the pointer is over the
  3D view. A short middle-button click does not commit a dialog. Middle-button
  drag is reserved for view navigation and must not confirm a dialog.
- This middle-button double-click contract applies to every in-application
  dialog that exposes an enabled `OK` action, not only feature/property
  dialogs. Dialog classes must use the shared confirmation mechanism. A class
  may opt out only when it implements the same behavior itself, including
  confirmation while the pointer is over the owning document view, and has a
  regression test for that equivalent behavior.

## History container editing

### Failed modeling confirmation (mandatory)

- The first failed OK keeps the pending definition private and reports the
  failure. An unchanged second OK closes Properties and saves the definition
  as unresolved in one ordinary Undo transaction. Cancel discards pending edits.
- Reuse the shared modeling-confirmation mechanism, including its source
  generation guard. Parameter or source changes invalidate the acknowledgement.
  The second unchanged OK must reuse the failed result without recalculation.
- Include failures during feature preparation, such as unavailable catalogue
  sizes or unresolved references, not only failures inside the solid kernel.
  Preserve the last valid frame and owned definitions for repair; never publish
  fabricated geometry or claim that unresolved material is valid. Structural
  document validation still applies.
- Verify creation and editing, changed inputs, Cancel, native save/reopen,
  regeneration and Undo/Redo, including actual dialog confirmation.
- This rule was requested by the user on 2026-11-27.

- Rollback is a general container-editing rule, not a Fillet-specific feature.
  Opening Properties for any history container evaluates and displays the model
  at the boundary immediately before that container. The edited container
  remains visible in the tree with its active azure background; downstream containers
  are suppressed only for the edit session.
- Pending edits and creation previews remain transient. Only OK updates or
  inserts the history container; Cancel restores the unchanged input/history.
- During rollback the 3D view shows the real input geometry before the edited
  container, never the cached final body. Picking resolves against this input.
  A transient preview may replace it while the dialog is open; OK or Cancel
  restores normal full-history display, selection mode, and highlights.

## Container placement protection

- Every placed history container must opt into the complete shared placement
  contract through the single common capability predicate used by both its
  Properties dialog and the View. Do not maintain separate feature lists for
  the dialog and viewer. The contract includes position and FRONT/TOP
  orientation references, whole-Origin entry, reference inspection and
  replacement, degrees-of-freedom state, numeric correction, persisted
  placement, and the shared cyan wire preview without an OCCT calculation.
- A new placed container is incomplete until GUI tests cover creation,
  reference and whole-Origin placement, OK persistence, reopening for edit,
  and Cancel restoration.
- Do not modify the shared container-placement code or its general placement,
  reference-solving, orientation, offset, preview, or persistence contracts
  without first asking the user and receiving explicit approval.
- Feature work must consume the existing container-placement contract. Do not
  alter that shared contract merely to repair or specialize one feature.
- If a requested change appears to require changing container placement, stop,
  explain the proposed change and its possible effects on other containers,
  and ask the user before editing it.

## Last valid frame after reference loss (mandatory)

- When a source reference is removed or becomes unresolved, every dependent
  model element keeps its last valid position and orientation. Keep its
  definition in history, mark the broken dependency and allow the user to
  replace it. A missing reference must not move, rotate or reset the element
  or its owned Sketch frames.
- This applies to all referenced elements, including Bends, Flats, other
  features, Bodies, construction geometry and Sketches. A retained frame is
  for display and repair. It does not make the broken reference valid or
  authorize a new material calculation from incomplete inputs.
- Preserve the frame through regeneration, native save/reopen and Undo/Redo.
  Recalculate the frame when the user supplies a valid replacement reference.
  Enforce this at the history/reference lifecycle boundary while preserving
  the protected shared placement solver and reference-entry contract.
- The user reaffirmed this requirement on 2026-11-06.

## Explicit dependency regeneration

- A source Part owns its current calculated geometry. A dependent document may
  retain its last published calculation while the user edits related sources.
- Switching between Part, Assembly and Drawing tabs displays their last
  calculated state. It must not refresh dependencies, invoke OCCT, recalculate
  mates or regenerate dependent operations merely because a tab is activated.
- Users may edit several related source documents before explicitly updating
  their dependents. Navigation must not propagate an intermediate source state
  that could temporarily invalidate those dependents. Explicit Regenerate uses
  the current authoritative source documents, rather than a historical revision.
- Mate solving and Assembly-owned body operations (such as cuts) run only on
  explicit Regenerate. Open source documents are authoritative; saving them
  first is not required.
- Direct editing commands still publish their own calculated result, including
  an actively edited Part in its Assembly context. This navigation policy does
  not suppress command previews or the result of an explicit operation.
- Manual dependency updating during tab navigation was explicitly requested on
  2026-12-11, including editing two related Parts before updating their Assembly.

## Assembly editing ownership

- New Extrusion and Revolution material features belong to Parts. Assemblies
  retain Point, Axis, Plane, Sketch, 3D Curve, Mirror and Pattern authoring for
  references, layouts and future mechanisms. GUI and CLI reject new material
  profiles and conversion of Assembly reference geometry into material cuts.
- Existing authored Assembly cuts retain their definitions, Properties and
  explicit regeneration. They subtract only from selected immediate Part
  occurrences; editing must never change them into additive material.
- This authoring scope was confirmed by the user on 2026-11-24.

- Every component is positioned only by its immediate owning Assembly. A
  parent Assembly treats an inserted subassembly as one component and must not
  directly own mates that position the subassembly's internal components.
- Activating a Part or Assembly changes the writable editing document to that
  component's source document. A Part exposes Modeling tools; a subassembly
  exposes Assembly tools and those tools operate only on its own immediate
  components.
- Activation never replaces the displayed top-level Assembly. The complete
  top-level scene remains visible as passive context while tree editability,
  hover, confirmed selection and commands follow the exact active occurrence,
  even when that Part or Assembly is nested several levels deep.
- Geometry outside the active document may be exposed only as an explicit,
  read-only external reference. Such a reference does not transfer ownership
  of the referenced object or permit a higher Assembly to drive internal
  subassembly placement.
- Dependency edges are one-way. Creating an insertion or external reference
  that would introduce a direct or indirect dependency cycle must be rejected.

## File-format compatibility

- Before changing a native document format or its required persisted contracts,
  inform the user and agree the scope, affected library assets, conversion and
  verification plan. Do not silently change the format: the factory library now
  contains many authored models. This requirement was agreed on 2026-10-19.

- All persistent information required by a Part, Assembly or Drawing must live
  exclusively in the native `.prtz`, `.asmz` and `.drwz` document files.
  Dependencies may refer to those native documents. Do not introduce required
  external geometry, revision, sidecar or cache files/directories (including
  `.zima-revisions`). In-memory sharing and disposable derived caches must never
  be the sole storage of information required to reopen the native documents.

- Keep the existing document extensions. Every format change must update the
  corresponding start Part and Assembly templates under `config`; keep all of
  `config`, including those templates, tracked in Git.
- A native Part or Assembly format change is incomplete until the corresponding
  start template has been regenerated with the changed code and an automated
  GUI check has created a new document from that template, confirmed its first
  editable Body/component context is active, and confirmed its normal commands
  are enabled. Do not rely only on direct `create_default()` or load/save tests.

- Starting with the ZIMA-CAD 9 release, newer versions must open native Part,
  Assembly and Drawing files produced by version 9 and later, retaining authored
  definitions, reference identities, selected sides and model meaning. Preserve
  the published release's format fixtures and verification evidence as the
  compatibility baseline. This user requirement was requested on 2026-12-08.
- Future persisted changes require explicit format versions and verified
  read-time conversion when needed. Test files from the version 9 baseline and
  subsequent published formats, including dependencies, save/reopen and Undo/Redo.
  Do not remove a reader or conversion required by this compatibility promise.
  Internal memory/performance changes should preserve the native format whenever
  possible. Older releases are not assumed able to read future new features.
- Every native format or persisted-contract change must include its corresponding
  internal version conversion in the same change. The application opens each
  supported older version through explicit, validated conversion steps to the
  current in-memory representation; users must not run a separate converter.
  An additive change may use an explicit default-initialization conversion, but
  must not omit the version transition or silently reinterpret existing data.
  Preserve authored definitions, exact geometry, stable IDs, reference sides,
  dependencies and last valid frames. Opening alone never overwrites the source;
  write the current format only on an explicit Save or Save As.
  Retain every conversion needed for files from version 9 onward and verify the
  complete conversion chain against immutable released fixtures, including
  dependencies, save/reopen and Undo/Redo. A missing or failing conversion blocks
  the format change and release. This does not expand support to pre-version-9
  legacy files. The user explicitly reaffirmed this rule on 2026-12-09.
- Compatibility with pre-version-9 legacy `.prt`, `.prtz`, `.asm`, `.asmz`
  and `.drwz` files remains outside this promise. Do not introduce unrequested
  migration or geometry fallback paths for those earlier formats.

## Windows runtime and release packaging

### Factory native library format updates (mandatory)

- Whenever the native `.prtz` format or its required persisted contracts change,
  regenerate and verify every repository-owned FORM definition and other native
  library asset affected by that change, including future library features.
  Updating only the start templates or executable is insufficient.
- Use the changed native implementation to calculate, save and reopen the assets.
  Verify their authored history, role Bodies, reference/side identities and
  applicable insertion and dependent operations. Do not merely replace a format
  version field. Any conversion for the version 9 compatibility baseline must
  satisfy the format-version and verification requirements above.
- Commit the updated factory assets with the format change and verify that the
  release contains those exact committed files and can load/use them with its
  packaged native runtime. An affected stale or unverified factory asset blocks
  release completion. Windows and Linux use the same committed library data;
  report any platform-specific verification gap.
- Preserve custom user libraries and independently stored definitions already
  inserted into documents. Factory conversion does not authorize overwriting
  user-authored files or silently changing existing model geometry.
- This requirement was requested by the user on 2026-10-11.

- Before changing or publishing a Windows runtime or portable build, read and
  follow `doc/WINDOWS_RUNTIME_AND_BUILD.md`.
- C++ is the only product implementation. Do not restore the removed Python
  application or package its Conda environment as the product runtime.
- Each release must carry its own native Qt/OCCT dependencies, plugins and
  resources. Resolve the actual dependency closure for the selected platform;
  do not require OpenBLAS merely because the former Python runtime used it.
- Use repository-owned packaging and validation scripts. Do not use PowerShell
  `Compress-Archive` or `Expand-Archive` for the runtime/build tree, and do not
  bypass archive path, collision or member-length checks.
- Build release ZIPs from committed Git data in a short staging directory.
  Never allow untracked working files into a release and never replace a
  known-good archive until dependency, path, CRC, SHA-256 and smoke checks pass.
- The versioned distribution requirements in `doc/DISTRIBUTION_CLEANUP_PLAN.md`
  are binding. Use build IDs `YYYYMMDDNN`, product-specific tags/archive names,
  independent native dependencies/resources per version, complete source and
  portable user data outside version directories. Follow its validation gates.
- Linux completion belongs on the Linux host. Read `doc/LINUX_RELEASE_HANDOFF.md`
  before continuing it. The obsolete runtime tree has been removed after
  Windows verification; establish and verify fresh native Linux dependencies.
- The root `VERSION` file is the single build identity. Shared user settings
  belong in installation-root `config/` (with Windows/Linux overrides); factory
  settings belong to each immutable version. Preserve configuration and projects
  during updates. Read `doc/NATIVE_DISTRIBUTION.md` for implementation details.
- Do not claim an updater, signed release pipeline or portable layout is
  implemented before it has been verified.

## Geometry side identity (mandatory, permanent modeling contract)

- The program distinguishes which side of geometry a reference or contact
  uses, including at zero offset. Never remove, merge or reinterpret these
  side identities in later refactoring, optimization or format changes.
- Internal representations may change only while preserving the same visible
  behavior, geometric result and persisted side choice. Preserve the choice
  through creation, editing, save/reopen, regeneration and Undo/Redo.
- Read `doc/GEOMETRY_SIDE_CONTRACT.md` before changing signed offsets,
  oriented normals, side flags or numerical cache normalization. Signed zero
  is meaningful in Bend endpoint dimensions; never normalize it globally.
- Tests must distinguish the two sides and cover zero offset whenever the
  affected operation supports it. Numeric equality alone is not proof of
  equivalent modeling intent. This is a binding user requirement reaffirmed
  on 2026-09-19, not an optional implementation preference.

## Ordinary profile commands and library assets

- Author ordinary Part extrusions and revolutions with the unified Feature
  command and its shared Properties editor. This applies to programmatic
  creation, imports, library generators, examples and new GUI fixtures.
  Use the dedicated Sheet Cut and revolved sheet paths for sheet operations.
  Keep compatibility code for historical data and its regression tests.
- Run `python tools/verify-standard-profiles.py` after changing factory
  models, example Parts or their generators to check for legacy profiles.
- The user requested this rule on 2026-12-21.

## Independent sheet-metal branches (mandatory, permanent modeling contract)

- Sheet-metal branches remain independent when separated, touching at a point,
  edge or face, or intersecting and overlapping in volume. Spatial contact is
  never an instruction to fuse branches, transfer their ownership, consume
  their material or replace their reference identities. This also applies to
  branches authored by Sheet from Body and compound Sheet Profiles.
- Preserve each branch's own current edges, faces, endpoints, midpoint and
  material sides, including after trimming. Flats, Bends and Profiles attach
  to the selected branch and remain editable when another branch touches or
  intersects it. Never substitute an untrimmed source edge, another branch's
  edge or a merged Body edge to conceal a lost reference.
- Authored parent-child attachments remain intact. A connection specified by
  history does not authorize additional connections to nearby branches. The
  ordinary coplanar Solid Add contract below does not authorize merging
  independent sheet-metal branches.
- Preserve parallel calculation. Prepare independent operands and evaluate
  independent branches concurrently while respecting dependencies within each
  branch. Do not implement independence by globally disabling parallel/batched
  calculation. Verify use of the parallel path, equivalent output and measured
  timings on representative user models as well as deterministic fixtures.
- Regression tests for this contract are release gates, not optional examples.
  Maintain the required matrix in `doc/SHEET_BRANCH_TEST_CONTRACT.md` and run
  the affected native and GUI gates before publishing a sheet-metal change.
  Test separated, touching and intersecting branches, both material sides,
  dependent Flat/Bend/Profile creation and repeated edits, trimmed boundaries,
  incremental and cold regeneration, Undo/Redo and native save/reopen.
- Assert branch/reference identity and independently expected material geometry,
  not merely a nonempty solid, a plausible picture or the absence of red Tree
  rows. A failing or unverified applicable gate blocks release; do not delete,
  skip or weaken it to obtain a passing result. Record platform coverage.
- This requirement and its mandatory regression gates were explicitly requested
  by the user on 2026-11-19.

## Oldest coplanar face identity (mandatory, permanent modeling contract)

- When later operations extend, merge, trim or split a face while retaining
  its supporting plane, preserve the persisted original face reference of the
  oldest contributing element. Determine age from document history, never
  from UUID ordering, OCCT enumeration or whichever parent is visited last.
- Coplanar merging must not replace that original reference with the identity
  of a later operation or a newly invented merged face. Disconnected fragments
  retain the same original planar reference for placement and other source
  references. Distinct operational fragment identities may identify exact
  pieces for body operations, but must preserve their explicit ancestry and
  must not replace the oldest original reference offered to source-reference
  consumers.
- Resolve and persist this relationship during explicit geometry calculation.
  Offer and highlight the actual currently visible face fragment, never its
  untrimmed original or an intermediate history face. Translate its persisted
  ancestry to the oldest original identity only for reference validation/storage.
  Confirmation and inspection after a click must retain the exact visible
  fragment offered on hover. Resolving its original identity must never switch
  the highlight to untrimmed original or intermediate geometry.
  Picking, placement and highlighting consume the persisted relationship;
  they must not reconstruct it with OCCT or guess it from screen coordinates.
- Preserve the geometry-side contract: coplanarity does not permit merging
  opposite material/contact sides or changing a persisted side choice.
- A connected coplanar Add result is displayed as one face without internal
  join lines. This includes a 2D Sweep starting and/or ending on the original
  face. Preserve real outer boundaries, holes and noncoplanar transitions in
  both the model View and Drawing views.
- Verify the original owner and reference through coplanar Add/Cut, splitting,
  dimension changes, regeneration, save/reopen and Undo/Redo, including actual
  GUI placement selection. Verify exact fragment selection for dependent body
  operations separately. Do not report compliance from geometric equality alone.
- This is the user's existing stability requirement, explicitly reaffirmed
  on 2026-10-07 after the FORM investigation.

## OCCT boundary

- Use OCCT only as the solid-modeling kernel for calculating body geometry.
- Topology ancestry is a mandatory persisted parent-child relation, not a
  display label and not reuse of one ID for two objects. For Extrusion and
  Revolution, a generated side face is the child of its source Sketch curve;
  a generated sweep/longitudinal edge is the child of its source Sketch point;
  start/end rim edges are children of their source Sketch curves; start/end
  vertices are children of their source Sketch points; and start/end cap faces
  are children of the selected profile region. The child identity contains the
  feature ID, semantic role and parent source ID, so its parent can always be
  recovered from persisted ZIMA data.
- Never create persistent topology identity from OCCT enumeration position,
  traversal order, `FirstShape`/`LastShape` naming assumptions, or synthetic
  keys such as `face:N`, `edge:N`, or `vertex:N`. OCCT history may locate the
  runtime shape for a ZIMA identity that was defined before calculation; it
  must never define that identity.
- Application UI, property dialogs, Sketcher entry and interaction, picking,
  highlighting, topology identity, feature references, external sketch
  references, and their projections must use ZIMA-CAD's persisted data model
  and viewer data, not live OCCT traversal or reconstruction.
- Resolve and persist all reference data needed by later editing when a body
  calculation is explicitly performed. Opening or editing an already
  calculated feature must consume that persisted data without invoking OCCT.
- Do not hide OCCT work behind refresh, selection, overlay, tree, toolbar,
  properties, or hover code paths. A user action may invoke OCCT only when it
  explicitly requests a body calculation such as Apply, OK, or model
  regeneration.
- The exact Feature Up To draft requested by the user on 2026-10-23 is a
  command-local exception: an explicit change of limits/correction may calculate
  that pending operation privately. Debounce rapid edits, discard stale results
  and preserve the document/Undo state. Opening unchanged Properties, inspection,
  hover and unchanged OK still consume existing data without a kernel call.
- Explicit Measurement and scalar analysis are an exception requested by the
  user on 2026-10-14. Ordinary modeling must not precompute expensive face areas
  solely for future inspection. Integrate requested missing scalar values from
  the exact persisted native geometry when that analysis is explicitly requested;
  do not regenerate bodies, reconstruct reference identity, change geometry,
  solve placement or create an Undo transaction. Ordinary selection, hover,
  reference entry and feature Properties remain outside this exception.

## Viewer selection contracts

- Feature dialogs using the shared Origin action must not automatically expose
  every Part/subassembly Origin in the displayed Assembly. Offer the top-level
  Assembly Origin by default; reveal other Origins only when explicitly
  requested through Origin selection. This display state belongs to the exact
  occurrence path, never all instances of a source document. Hidden Origins
  must be absent from the common picker as well as from painting. Closing the
  dialog retires this temporary visibility policy without changing references.

- Ordinary LMB selection follows one general rule in every workspace: clicking
  a valid offered candidate confirms exactly that candidate and synchronizes
  the Tree; clicking empty View space clears the confirmed View and Tree
  selection together and removes selection/inspection overlays. An active
  command may give an empty click another explicit command-local meaning, but
  must never leave an unrelated stale confirmed selection behind.
- Hover, left-click confirmation, and pre-confirmation right-click cycling must
  consume one common ordered candidate list produced by the viewer. An active
  command may filter that list through its selection contract, but must not run
  a parallel picker, use different hit tolerances, or recompute a different
  candidate on click. Before confirmation, RMB changes only the active index in
  the same list.
- Every active command owns an explicit viewer selection contract defining
  what is displayed, offered on hover, accepted on click, and persisted.
- With no active command, selection is leaf-first and consistent in every
  workspace. Assembly hover offers the lowest concrete Part occurrence under
  the pointer, not an undifferentiated nested Assembly; Part offers individual
  history containers. Hover uses the green wire and LMB confirms the exact
  candidate with the azure wire; ordinary result-body topology is not offered.
- RMB over an LMB-confirmed object opens its context menu instead of cycling.
  The context menu exposes **Select Parent** whenever the selected object has a
  selectable parent. Each invocation moves selection exactly one hierarchy
  level upward, may be repeated through arbitrarily nested Assemblies, and
  synchronizes the tree and view to the same selected instance path.
- RMB cycling remains active before LMB confirmation and throughout an active
  command such as Assembly mating. Active commands do not open the ordinary
  object context menu until they finish or cancel.
- Every occurrence in a nested hierarchy has its own stable instance path.
  Hover, confirmation, context actions, Select Parent, activation, visibility,
  persistence and highlighting must distinguish repeated occurrences of the
  same source Part or Assembly. Names and source entity IDs alone are not
  occurrence identity.
- Stable feature, container, Sketcher, and Assembly-mate references use the
  persisted faces, edges, vertices/points, axes, and planes of original
  objects/solids. Result Part/Assembly body topology and transient previews
  are not valid reference owners.
- Fillet and Chamfer are explicit exceptions: they select edges of the real
  input body at the operation boundary. This operational body selection is
  not a general persisted placement reference.
- Sketch External Geometry is a separate exception agreed on 2026-09-23:
  it projects the actual calculated body edge, including trimmed edges and
  edges created by Fillet/Chamfer. Preserve an inherited original identity
  where available; never substitute the untrimmed source geometry. Persist
  this source choice and follow the same body boundary on regeneration.
  Ordinary Sketch references select individual original edges/curves, points,
  axes and datum planes. A certified planar body face may supply its infinite
  straight support in the Sketch plane; it must not project the entire face
  boundary. Individual analytic silhouette/generator curves remain separate
  finite choices for Reference and Reference → contour. General whole-face
  intersections belong to the separate Face × Sketch-plane command. This
  restoration was explicitly requested by the user on 2026-10-23. Preserve existing
  stored face references and their geometry; restricting new entry does not
  authorize rewriting them. This exception does not change container placement.
- Highlight only the exact candidate geometry. Do not colour, tint, or add a
  coloured overlay for an entire body when offering a topology reference.
- Reference-entry controls expose two independent visual states through one
  shared implementation. Exactly one reference field in the active dialog may
  own input at a time; draw that field with a green outline and never express
  input ownership through `QTableWidget` selection. Zero or more already stored
  references may be inspected independently; draw only their exact fields with
  an azure background and highlight only their exact persisted geometry in the
  View. An eye control toggles inspection and clicking the reference text arms
  input/replacement. A short middle-button click ends reference entry, removes
  the green outline and clears temporary inspection highlights without deleting
  pending reference values. Adjacent cells must never inherit either state.

## Engineering Reasoning

When working on engineering, CAD, geometry, mechanism, manufacturing,
or design-related tasks in this repository, read and follow:

`doc/AI/ZIMA_ENGINEERING_REASONING.md`

This document defines the engineering reasoning methodology used by ZIMA-CAD.

It is not optional background documentation.
Treat it as the primary reasoning framework for engineering design tasks.

### Core Engineering Model

Always reduce an engineering problem to:

INPUTS → MEANS → OUTPUTS

Before proposing a detailed solution:

1. Identify the inputs.
2. Identify the required outputs.
3. Identify the available means.
4. Perform an independent measure / sanity check.

Means include manufacturing means.

Do not assume that dimensions, masses, forces, powers, speeds, costs,
or other values supplied by the user are automatically reasonable.

Use engineering knowledge to independently check their scale.

### Existing Knowledge

Use known mechanisms, existing designs, standards, materials,
manufacturing methods, and previous solutions as engineering knowledge.

However:

DO NOT EQUATE THE MOST COMMON SOLUTION WITH THE BEST SOLUTION.

Existing knowledge should:

- provide scale,
- provide references,
- provide proven principles,
- expose known limitations,
- help verify candidates.

It must not unnecessarily restrict invention to statistically common designs.

### Solution Search

Prefer a simple proven solution when it satisfies the requirements.

Do not create novelty merely for novelty's sake.

If no satisfactory known solution exists:

1. combine known principles,
2. evaluate the result,
3. modify the concept,
4. evaluate again.

All evaluation must return to:

INPUTS → MEANS → OUTPUTS

### Escaping a Bad Solution Region

If conventional modifications repeatedly fail, do not endlessly optimize
the same concept.

Allow the search to leave the current solution region.

Generate alternative candidates that may significantly differ from the
current design.

These candidates may originate from unusual combinations, deviations,
unexpected associations, or deliberately introduced exploratory errors.

A candidate is not accepted merely because it is novel.

### Error and Invention

During exploration, error can be useful.

An unexpected or initially incorrect state may reveal a solution region
that conventional reasoning would not reach.

Therefore:

ALLOW ERROR DURING DISCOVERY.

DO NOT ALLOW ERROR DURING VERIFICATION.

Or equivalently:

"During invention, allow mistakes. During verification, do not."

Once an unusual candidate has been generated, immediately return to
rigorous engineering evaluation.

### Local Exploration

When an unusual candidate appears promising, explore its neighborhood.

Test at least three useful independent directions where practical.

Determine whether movement in those directions:

- improves the concept,
- degrades it,
- has little effect,
- or causes the principle to fail.

Do not assume that a working solution is a single point.

Try to understand the multidimensional region in which the principle works.

This region is its engineering MEASURE.

Multiple disconnected valid regions may exist for the same problem.

### Verification

Creative generation and engineering verification are separate phases.

During verification, use appropriate deterministic methods whenever possible:

- calculations,
- geometry checks,
- CAD kernel results,
- collision detection,
- kinematics,
- tolerance analysis,
- strength calculations,
- simulations,
- manufacturing checks,
- assembly checks,
- testing.

Never present an invented assumption as a verified engineering fact.

If verification is incomplete, explicitly state what remains uncertain.

### ZIMA-CAD Architecture

Do not unnecessarily couple engineering reasoning to a particular geometric
representation.

A design may exist as:

- parametric ZIMA-CAD objects,
- direct geometry,
- imported geometry,
- B-Rep / solid geometry,
- or an AI-generated intermediate representation.

The engineering intent and the geometric representation are related,
but they are not the same thing.

Preserve this separation when designing new ZIMA-CAD functionality.

### AI and Human Interaction

The AI should act as an engineering collaborator, not merely as a command
generator.

When interaction data is available, consider:

- selected objects,
- hovered objects,
- cursor position,
- cursor trajectory,
- spoken instructions,
- model geometry,
- parameters,
- engineering metadata,
- manufacturing constraints.

Words such as:

- this,
- here,
- there,
- these,
- move this,
- make this larger,

must be resolved against the current CAD interaction context whenever possible.

Do not guess a geometric reference when the available context is ambiguous.

### Engineering Knowledge vs. Engineering Reasoning

Keep these concepts separate.

ENGINEERING KNOWLEDGE answers:

"What do we know?"

ENGINEERING REASONING answers:

"How should we search for a solution?"

ZIMA-CAD should eventually support both.

Engineering knowledge may grow through databases, documentation,
standards, previous projects, catalog data, calculations, and experience.

The reasoning method is defined primarily by:

`doc/AI/ZIMA_ENGINEERING_REASONING.md`

### Final Principle

Knowledge is used to understand and verify reality.

It must not become a prison that restricts engineering invention to the
average of previously known solutions.

When a conventional solution works, use it.

When it does not, search elsewhere.

When searching elsewhere, allow mistakes.

When verifying the result, do not.

## Next-session development reminder

Before the next Windows build, read the [2026-12-17 Windows handoff](SESSION_HANDOFF.md)
for the shared cache, assembly, sheet regeneration and FEM video fixes.

When the user next resumes ZIMA-CAD development, read the section
**Agreed next steps for Part (2026-09-06)** in `ROADMAP.md` and briefly
respect the 2026-09-19 scope correction: native Sketcher offsets are already
implemented and STEP-derived offsets are not required. Do not remind the user
to implement them again. Current Part bug fixes take priority. Preserve the
remaining listed order; the comprehensive Undo/Redo audit comes
only after the agreed modeling features are broadly implemented. This is a
reminder and planning preference, not authorization to implement the whole
roadmap automatically. New user instructions take precedence.

## Shared interaction feedback

- Reference-entry cells use light-green hover feedback on the exact enabled cell only. Leaving restores its stored inspection appearance; the active green input outline is independent. New point actions use green text on the ordinary background until hovered.
- Tree hover uses light green while confirmed selection retains its distinct appearance.
- Standard OK and Cancel buttons retain their localized labels and behavior, with the existing Sketch finish checkmark and a red cross respectively. Use the shared application icon installer rather than per-dialog copies.

- Use the interaction green #4DD811 for reference-entry outlines, entry arrows and command hover, matching Sketch/New point actions. Keep inspection cyan and confirmed-selection styling distinct. Command hover must follow the actual pointer and clear after leaving or opening a command; it must not become a persistent selected state.

- The interaction colour contract agreed on 2026-09-24 is defined in `doc/UI_VISUAL_CONVENTIONS.md`. Active GUI and Tree backgrounds are azure; hover is green. Confirmed selections, inspected references and pending feature wire are always azure, independent of add/subtract/surface operation. Sketch construction stays orange, model/Drawing axes brown, and Origin icons red. Do not reintroduce active green Tree text or orange hover.

## Native GUI color override (2026-09-26)

The current user agreement supersedes earlier green/azure presentation rules
above. Ordinary Qt Tree selection, tabs, menus and button feedback follow the
platform style. Explicit application states use azure for View hover/reference
entry and green for confirmed geometry, independent inspection, preview wire
and active/editing Tree rows. Preserve all existing state ownership and behavior.
Confirmation checkmarks remain green on hover; do not substitute black icons.
See `doc/UI_VISUAL_CONVENTIONS.md` for the current presentation contract.

Neutral UI icons and ordinary reference labels follow the current Qt text
palette in both light and dark themes, including existing icons after a theme
change. Tree Insert here markers use red. Semantic icon colors remain explicit.

## Light and dark graphics (mandatory)

- Design and maintain all icons and graphics for both Light and Dark application
  themes. This includes toolbars, menus, Tree items, dialog controls, overlays,
  illustrations and generated artwork; checking only one theme is incomplete.
- Use shared palette-aware icon/rendering paths for neutral artwork. Preserve
  established semantic colors and provide readable contrast in both themes and
  applicable normal, hovered, pressed, selected, checked and disabled states.
- Existing controls and graphics must follow a live theme change. Verify Light
  -> Dark -> Light where applicable, without reopening the document or invoking
  geometry calculations. Avoid fixed foreground/background colors that make
  artwork disappear in either mode.
- The Default Origin action displays the icon of the actual parent Origin it
  uses: red for a Body, green for a container, and palette-neutral for a document.
  The general Origin selection action uses the neutral theme foreground.
- This requirement was requested by the user on 2026-10-10.

## FORM authoring history (2026-10-11)

- New and explicitly remodeled FORM definitions keep `FORM_CUT` before `FORM`.
  Planar openings may use a cutting Sketch; a sloped corner uses the actual
  closed three-dimensional solid cutter. Two normal prisms cutting to the Bend
  radius are not an equivalent replacement for that shaped solid.
- A corner `FORM` may be an exact surface linked to the preceding cutter through
  the ordinary zero-thickness Shell command in a separate Body. Preserve the
  cutter, native parent/child identity and one-way dependencies. Do not permit
  forward or cyclic links to bypass ordinary history.
- Verify the complete Bend domain against solid Cut, outward surface thickness
  and Fuse; connectivity and valid BRep alone do not prove absence of notches.
  Candidate style promotion remains the user's decision after practical tests.

## Private browser data and releases (mandatory)

- Saved browser accounts and passwords, cookies, browsing history, cache and
  bookmarks are private user data. Never commit them, include them in source
  archives or portable releases, or copy them into immutable factory defaults.
- Keep the complete user browser tree (`config/www`, including any platform
  override) outside published artifacts. System credential-store contents and
  private signing keys must never be exported or logged.
- Keep the browser user-data ignore rule and packaging rejection checks active.
  Build releases from committed Git data and reject private browser trees even
  if accidentally tracked. Verify both source and runtime archive inventories
  before publication; publish only reviewed factory browser defaults.
- Preserve the user's local browser profile and saved credentials when building,
  updating or cleaning development/release artifacts.
- This requirement was explicitly requested by the user on 2026-10-12.

## Embedded native library artwork (mandatory)

- A native title block, frame or symbol owns its inserted images inside the
  native document, including SVG bytes. A stored image name identifies its
  import; it must not become a required external file dependency.
- Verify opening and rendering from an isolated directory without the original
  image files before removing redundant import assets. Keep every Family and
  language variant's embedded image intact.
- This requirement was reaffirmed by the user on 2026-10-12.

## English default names in authored library Parts (mandatory)

- When creating repository-owned library Parts, including engineering-table
  models, use English default names for Bodies, history features, owned Sketches
  and other authored objects displayed in the Part Tree. Use descriptive English
  names where appropriate and preserve standard designations and identifiers.
- Apply the same rule to library authoring scripts and their source templates so
  that regeneration does not restore localized default object names. This is an
  authoring convention for persisted library content, not a change to the user's
  selected UI language or ordinary document naming behavior.
- Audit existing factory library Parts and correct non-English authored Tree
  names. Preserve object IDs, reference identities, geometry, dimensions,
  Relations, history order and native filenames. Do not rename user-authored
  documents or independently inserted library copies.
- Keep application controls and library browsing pages localized in all five
  supported languages; authored English model names are not translation keys.
- This requirement was requested by the user on 2026-12-05.

## Fastener library filenames (mandatory)

- Name authored native fastener library files in English using
  `<type>-ISO<number>-<size>.prtz`, for example
  `HHB-ISO4014-M12x45.prtz`.
- Use `HHB` for Hexagon Head Bolt and `HHS` for Hexagon Head Screw.
  In the discussed ISO families, these identify the partial-thread and
  full-thread variants respectively; do not infer a universal bolt/screw
  distinction from thread length alone.
- For these metric bolts and screws, write the nominal thread designation
  followed by the nominal length in millimetres, using a lowercase ASCII `x`:
  `M12x45`. Preserve the native `.prtz` extension. The agreed counterpart
  example is `HHS-ISO4017-M12x45.prtz`.
- Keep the standard number in the filename. Product grades A/B/C and property
  classes such as 8.8 are separate attributes; do not conflate them.
- This convention was agreed with the user on 2026-10-16. It applies to new
  authored library files; it does not authorize renaming existing user files.

## Unique engineering library model filenames (mandatory)

- Every authored native model in the engineering tables library must have a
  unique filename across the entire engineering tables library, not merely
  inside its immediate directory. Check uniqueness case-insensitively so that
  directory placement or letter case cannot hide a collision on Windows.
- Include the identifying type, standard and default size where applicable,
  following the fastener convention above. The filename records the library
  model's initial dimensions, including its default length.
- The user copies library models into an Assembly, adjusts them and renames
  them through their established workflow. Do not introduce automatic filename
  changes or a replacement naming workflow. Derived descriptive parameters,
  such as `stock`, must follow the actual model dimensions through Relations.
- This rule concerns model filenames; directory infrastructure retains its
  established `metadata.ini` and localized HTML index filenames.
- This requirement was explicitly agreed with the user on 2026-10-16.

## Numeric sorting of engineering library filenames (mandatory)

- Within each product series, pad every size field with leading zeroes to a
  consistent width. When a dimension can be fractional, keep a fixed number
  of decimal places for the entire field, including whole sizes. Never round
  away a valid size. Sorting filenames alphabetically must order the dimensions
  numerically, including diameters, widths, heights and lengths.
- Use the same formatting for individual and generated Parts, their generators,
  thumbnails, metadata keys and catalogue references. For example, use
  `DP-ISO2338-D02.5x008.prtz`, `DP-ISO2338-D02.5-generated.prtz` and
  `PK-DIN6885-1-A-08x07x025.prtz`. Keep ordinary engineering notation in
  stock and BOM values and preserve all document and Family identifiers.
- Check ordering, collisions and link integrity before installation. Only
  migrate factory files within the requested scope. Leave user copies alone.
- The user requested this convention on 2026-12-22.

## Engineering library mass publication (mandatory)

- Before completing or publishing an authored or modified native model in the
  engineering tables library, explicitly Regenerate it, verify its material
  density and physical mass, and save the resulting relation parameters.
  The default `mass = model.mass` relation publishes its value on explicit
  Regenerate and through physical analysis on Save/Save As. Factory authoring
  still requires explicit Regenerate to verify the complete model, rather than
  only its existing solid. Never accept stale default `mass = 0` for a nonzero solid.
- For an Assembly deliverable, Regenerate and save the source Parts first, then
  Regenerate and save the Assembly. Check the total against the physical mass
  of all unsuppressed occurrences, counting repeated components separately.
  Refresh the Drawing/BOM afterward and verify both row masses and title-block
  total, including their units. Do not sum rounded display values as exact mass.
- Missing density or unavailable physical analysis must not be represented as
  verified zero mass. Identify intentional non-solid/reference-only library
  models separately. Preserve explicit regeneration and demand-driven analysis;
  this authoring check does not authorize automatic regeneration on tab changes,
  metadata inspection or Drawing display.
- This requirement was requested by the user on 2026-10-19 after the presentation
  demo retained initial zero mass parameters until the models were regenerated.

## Physical analysis on Save (mandatory)

- Save and Save As complete physical analysis of current native geometry and
  publish physical-dependent Relation parameters for Parts and Assemblies.
  Preserve full Relation-driven modeling on explicit Regenerate. Saving must
  never apply driving dimensions, replay history, solve mates or recalculate cuts.
- Reuse current analysis, preserve geometry/reference identities, units and full
  precision, and keep unavailable density/mass distinct from verified zero.
  Count hidden and repeated unsuppressed occurrences and convert nested units.
- Background calculation owns private snapshots. Publish derived analysis only
  when the saved revision, calculated generation and runtime identity still
  match. Preserve Undo/Redo, the camera and active editing/displayed document.
  An unchanged Save with current physical parameters remains a no-op.
- This Save behavior was approved by the user on 2026-10-19.

## Native Sketch symbol insertion point (mandatory)

- A Sketch symbol owns a real persisted native point. Dragging, dimensions and
  constraints use the ordinary Sketch solver; a cosmetic grip is insufficient.
  Preserve point identity through Properties, regeneration, save/reopen and
  Undo/Redo. Removing another incident curve must not remove the symbol point.
- Sketch symbol deletion may remove a private unused insertion point, but must
  retain a point independently constrained, shared or externally referenced.
- The View and Tree context action **Explode symbol** replaces the selected
  instance with editable native geometry and text in one Undo transaction.
  Preserve the displayed variant, incidence, position, scale and orientation;
  do not introduce hidden source-definition constraints or approximate exact
  native curves with display polylines.
- The user approved the required native point-to-symbol data extension and
  affected factory title-block/start-template verification on 2026-10-19.
  Preserve custom user libraries and embedded user definitions.

## Active production-test project protection (mandatory)

- The user's first live construction project is
  `C:/Users/vladi/Prace/ZIMA-Engineering/03-CAD/01-ACTIVE_PROJECTS/ZE0176-TOYOTA-G92K1X`.
  Treat its native documents, dependencies and authored definitions as protected
  user work. Use read-only inspection or isolated copies for investigations.
- Before changing a native file format or a required persisted contract, notify
  the user in advance and explicitly include this project in the existing
  format-change agreement: inventory affected documents/dependencies, preserve
  a verified recoverable backup, agree conversion scope, and verify native
  reopening and affected modeling/reference operations on copies before
  replacing any originals. Do not silently convert or overwrite the project.
- This is a development and format-change safeguard, not a claim that a
  background directory watcher or automatic backup service is running.
- This requirement was requested by the user on 2026-10-23.

## Permissive native modeling with durable results (mandatory)

- ZIMA-owned modeling algorithms must allow unusual but geometrically valid
  combinations. Do not reject an operation merely because it is uncommon,
  aesthetically questionable or difficult to classify in advance.
- Apply authored inputs in a documented deterministic order, then validate the
  actual result. Accept the operation when it produces a valid, closed,
  manifold and repeatably regenerable Body with preserved reference ancestry.
  Reject demonstrably invalid, degenerate, non-manifold or unstable results
  without modifying the document or creating an Undo transaction.
- Prefer result-based durability checks over increasingly restrictive input
  heuristics. Conservative prevalidation remains appropriate where executing
  the input could crash the kernel, violate a protected contract or make the
  operation nondeterministic.
- This principle was agreed with the user on 2026-11-02 while defining mixed
  additive and subtractive ZIMA Fillet and Chamfer behavior.
