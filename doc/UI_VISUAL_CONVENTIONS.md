# Modeling and Sheet Metal visual conventions

## View context menus and Tree branch guides (2026-10-11 follow-up)

A confirmed history container in the model View uses the same context-menu
implementation as its exact Tree row, including Delete, Properties, Edit,
suppression, visibility and applicable conversion actions. The matching row
includes the occurrence path. A View menu selects that one row explicitly;
unrelated Tree multi-selection must not join its deletion. Direct Tree menus
retain their existing multi-selection behavior.

Deletion uses the existing document ownership, active Body and dependency rules,
confirmation, persistence and Undo/Redo implementation. Intrinsic Origins and
derived parameter dimensions do not become independently deletable objects.
Before confirmation, View right-click continues to cycle offered candidates.

The Fusion History Tree paints continuous parent/child connectors in its visible
indentation lanes using the live text palette with reduced opacity. Qt retains
disclosure arrows and their existing mouse handling. Guide painting visits only
the ancestor chain of the painted row and performs no geometry calculation.
Both Light and Dark themes must retain contrast after live theme changes.
The vertical stroke descends from above and turns right toward the item. The
last sibling ends with a right-angle elbow. One logical pixel follows display
scaling; adjacent row strokes overlap at the boundary so fractional scaling
cannot leave dotted physical-pixel gaps. The focused test checks every physical
pixel across two successive rows at the actual Windows display scale.

Part application selection uses the existing exclusive Modeling and Sheet Metal
actions as two direct toolbar buttons, vertically ordered Modeling first. They
reuse the palette-aware Part and Bend icons and ordinary Qt checked feedback,
matching projection buttons. The Applications menu, per-document mode state,
command availability, contextual Insert menu and dialog/Sketch entry restrictions
remain owned by those same actions. No document transaction is created by a
mode change. Assembly and Drawing headings retain their previous behavior.

Localization review: menus reuse existing translations in Czech, English,
German, French and Russian. The Body Delete label now uses the same shared
Delete translation as other history objects; no new translation keys are added.
The application buttons reuse the five existing Modeling/Sheet Metal translations
and introduce no new user-visible text.

The focused GUI checks cover Tree/View menu parity for Feature, Fillet, Point,
Axis, Plane and Curve3D in all five languages, exact View deletion despite an
unrelated Tree selection, dependency preview, Cancel, OK, save/reopen and
Undo/Redo. The branch-guide fixture checks Light/Dark/Light pixels, disclosure
arrows and selection. These are finite fixtures, not exhaustive verification of
all feature types or nested Assembly contexts. Linux GUI verification remains
pending on the user's Linux host.

Windows verification passed after rebuilding the development executable:
the focused branch and deletion GUI contracts, full UI contract, five-language
catalog/UI validation, selection-filter GUI, Body Scale GUI and native history
deletion/suppression contract. The native fixture now resolves owned Origins
before capturing its baseline, matching Workspace insertion. Exact serialized
comparison, definition fingerprints and signed zeros remain checked; neither
the product solver nor fingerprint rules were changed. One intermediate full
UI run failed its real-cursor toolbar hover assertion; the initial and final
full runs passed. Branch screenshots were inspected at Windows display scaling.

An additional hidden-Body activation check reports "Activating hidden body
displayed no original geometry" with both the updated executable and immutable
published Windows build 2026101102. This existing activation gap remains open;
the corresponding full activation/deletion fixture is not claimed to pass.
Evidence is under `build/view-context-followup-*.log` (local, untracked).

## Sketch command accent (after Windows 2026092603)

The enabled Sketch command uses an azure background with dark text and icon
marks, including while idle, to make the entry point easier to find. Disabled
Sketch commands retain native disabled feedback. This presentation-only accent
does not check the action or change command activation. Other idle commands keep
their existing appearance. No user-visible text or translation keys changed.
The Windows GUI rebuilt successfully; the existing shared UI and five-language
translation contracts passed. This follow-up is not part of the published
2026092603 archive.

The same azure accent also applies to the shared Sketch entry buttons inside
feature properties: the shared feature parameter panel, primitive-owned sketches,
Sketch/Flat/Bend editors, 2D and 3D sweep profiles, helical sketches, sheet
transition profiles and Section. Their existing
callbacks, labels and enabled conditions are unchanged. Disabled buttons retain
native feedback; hover, keyboard focus and press remain distinguishable.
The Windows build and shared UI, feature-type UI and five-language translation
contracts passed. The extended Section contract reaches the later Drawing
sheet/view Rename check and fails there; the same failure was reproduced with
the unchanged published 2026092603 executable.

## Azure wire and checked controls (2026-09-26 follow-up)

The September 27 follow-up restores a red rectangle with a white cross for
removable reference fields, internal-window close buttons and document-tab
close buttons. The shared visual control preserves each caller's existing
clear/remove/close semantics. Disabled controls follow the disabled palette.
Toolbar and Tree command buttons show hover and pressed feedback from the
system palette; checked/active commands retain the explicit azure state.

This agreement supersedes the selected-wire and checked-button colours below.
Hover, confirmed geometry, inspected geometry and pending wires use azure
(`#00D1FF`). Confirmed/inspected wire uses a 2.5 logical-pixel stroke in the
existing overlay pass; ordinary hover remains thinner. Pending wire stays solid.
Only symbolic through-all terminal outlines use the existing dashed preview
role; longitudinal connectors and finite terminals remain solid. Existing
construction/centreline patterns retain their meaning.

Checked toolbar controls and active commands use an azure surface with dark
text and contrasting neutral icon marks. Idle controls, menus, tabs and ordinary
Tree selection retain their native Qt presentation. Confirmation checkmarks stay
green. The container Origin icon is green in every enabled state; Body Origin
red and document Origin palette contrast remain unchanged. Active/editing Tree
rows and reference-field inspection retain their existing background colours.

The application monogram uses a graphite Z with a light outline and an unoutlined
azure C. The C has straight arms, rounded rectangular transitions, a square lower
terminal and a longer upper arm bevelled inward toward its opening. SVG and multi-resolution
Windows ICO artwork agree and were inspected at 16, 24, 32 and 48 pixels on both
light and dark backgrounds. This artwork-only refinement changes no UI text.

The Windows GUI and portable `ZIMA-CAD.exe` launcher embed the same ICO resource.
Development shortcuts explicitly use `cpp/app/windows/app-icon.ico`, avoiding
the stale implicit EXE icon retained by an existing taskbar pin; portable
shortcuts can use executable icon index 0. Linux installs the same SVG as
`share/icons/hicolor/scalable/apps/zima-cad.svg`. The `zima-cad.desktop` entry
uses `Icon=zima-cad`, matching the application's `setDesktopFileName("zima-cad")`
identity for desktop/taskbar integration. Existing Linux installations need the
updated artwork installed with their Linux build; Windows verification does not
establish Linux panel behaviour or refresh an older installed Linux release.
Windows verification extracted the shell icon from both rebuilt EXEs and obtained
identical PNG hashes. The local desktop shortcut was refreshed with the
repository-owned shortcut script. Linux panel verification remains pending.
An existing development taskbar pin was subsequently updated from its implicit
`,0` icon to the explicit ICO path, preserving its target, arguments and working
directory. A targeted Windows `SHChangeNotify(SHCNE_UPDATEITEM)` notification was
sent for the icon and shortcuts; Explorer and running applications were not
restarted. The user subsequently confirmed the updated Windows taskbar icon.

The change adds no mesh traversal, geometry regeneration or rendering pass.
Paired measurements of the same 400-edge selected-wire scene at 800 x 600
(80 framebuffer samples after 10 warm-up frames, three alternating runs) gave
median frame times of 3.78/3.68/3.75 ms before and 3.63/3.66/3.67 ms after.
No slowdown was observed in this fixture; this is not a universal GPU guarantee.
The optional `ZIMA_BENCHMARK_SELECTION_WIRE` UI-test mode reproduces the check.

Localization review: no product UI strings were added or changed.
Verification passed for shared UI, Drawing UI, Sketch Offset, whole-Origin,
compact-window and five-language translation contracts. The interaction colour
fixture also passed with the Windows 11 style, including checked-button contrast,
unchanged green confirmation marks, green container Origin icons, selected-wire
thickness and through-all dash preservation. The native Windows GUI and embedded
ICO resource were rebuilt. Windows release acceptance for this follow-up is
recorded in [2026092603](releases/2026092603.md).

## Light and dark theme contrast (2026-09-26)

Neutral document-Origin, Sketch and Insert Symbol artwork uses the Qt text
palette instead of fixed white. Shared UI icons resolve the current palette at
paint time, retaining cached raster data until the palette changes; existing
Tree/action icons follow theme changes without model refresh or calculation.
Neutral selected icons use the highlighted-text color. Semantic icon accents,
Body Origin red and confirmation green retain their meanings.
Stored reference labels use the table text palette on ordinary backgrounds;
inspection and error backgrounds keep their explicit contrasting text.
The Part, Body and Assembly **Insert here** Tree markers use azure (`#00D1FF`).
The Assembly marker follows the same appearance as the Part markers in both
themes, as requested on 2026-10-18. This color change does not alter insertion
ownership, cursor position or command availability. No visible text changes.
No labels, reference ownership, insertion behavior or model data are changed.

Verification passed after rebuilding the Windows GUI and Drawing harness:
full UI and Drawing UI contracts, five-language catalog/UI validation, and
the Windows 11 interaction check. The theme fixture switches the same icons
light/dark/light, checks selected-Origin contrast and ordinary reference text,
and confirms that unavailable icon resources still report null.

## Native controls and interaction colors (2026-09-26)

This agreement supersedes the historical GUI color rules below. Ordinary Qt
Tree selection, tabs, menus, buttons, hover, pressed and checked feedback use
the platform style and palette. Do not force green or azure widget backgrounds.
The existing command-active property is painted as a native checked state.

Application-specific state remains explicit: View hover and reference entry use
azure (`#00D1FF`); confirmed geometry, inspected references, pending wire and
active/editing Tree rows use green (`#4DD811`). An active/editing row remains
distinct from ordinary Tree selection. Input ownership and independent eye
inspection retain their behavior. Inspected fields use dark text for contrast.
Icon accents and toolbar separators use azure. Confirmation checkmarks and the
add-operation sign remain green in every enabled state, including hover; they
never switch to black. Error red, construction orange, model axes brown and
persisted Drawing/symbol pen colors are unchanged.

Verification: rebuilt the Windows GUI/CLI and Drawing harness. The complete UI
contract and Drawing UI contract passed, including reference input/inspection,
placement, cancellation and dialog interactions. Five-language catalog/UI,
whole-Origin and selection-filter checks passed. The interaction fixture also
passed with the Windows 11 style, checking native button backgrounds, unchanged
green checkmarks and azure/green geometry. No user-visible strings were added or
changed; existing localized labels/tooltips remain in all five languages.
The console UI contract also passed. That broad workspace startup run stopped
at its Unicode Save As fixture under the user's `RemoveDiacritics=true` setting:
the fixture expected the original accented filename. The 2026-10-08 correction
isolates filename settings and exercises all eight naming-policy combinations,
including paired copying in both directions. See
[Unicode native file commands](UNICODE_NATIVE_FILE_COMMANDS.md) for the reproduced
failure and current verification. The remainder of the historical broad run
remains unverified; the user's configuration is unchanged.

The toolbar icons are native SVG assets under `resources/icons`, using a
24 × 24 view box. Keep silhouettes simple enough to read at the application's
16 px toolbar size. The revised line icons use 1.75-unit strokes with rounded
caps and joins.

The workspace applies the saved application font before constructing its actions
and widgets, both on cold startup and when recreating the window after a language
change. Language changes preserve the selected ISO/system font and its size.

`Application/UseISOFont=false` is the default: dialogs, the Tree, menus and
buttons use Qt's platform GeneralFont, including its platform size. Global
Settings exposes **Use ISO font for the GUI** as a checkbox; enabling it uses
the bundled ISO font for those controls. There is no configurable font-family
picker and no additional bundled GUI font.

Resolve the platform GeneralFont through QFontInfo before appending the bundled
`osifont-lgpl3fe.ttf` to the GUI family list. On Linux a generic Sans Serif
alias can lose to an explicit fallback. Keep the fallback local to this list
because a global script fallback can also override the platform alias.
Fallback addresses unavailable families or glyphs, not aesthetic defects in
a successfully loaded font. The checkbox provides an explicit user override.

View/Sketch annotations explicitly use the technical font, independently of
the application font. Drawing rendering uses the same shared font registration
in `cpp/common/technical_font.hpp`. Registration prefers the embedded resource;
standalone tools can load the same existing font file. Native Sketch text
outlines keep their existing ISO geometry/font contract. Changing the GUI font
does not change document text geometry or Drawing font choices.

The font GUI contract checks switching in both directions, missing-family
fallback, independent technical fonts and the translated checkbox/tooltip in
all five languages. Dialog layout and numeric-field checks cover the system
font default.

- Neutral geometry uses `currentColor`, resolved from the application's
  `WindowText` palette role for light and dark themes.
- Modeling operations use green `#80AA1A`.
- Reference geometry (Point, Axis and Plane) uses brown
  `#AD6E2E`, matching the View reference colour. Mirror uses the same brown axis.
  The displayed document's main Origin point stays black. Construction Point
  markers and all feature, Body and occurrence Origin points use the same brown
  as planes. Marker sizes and hover/confirmation colours are unchanged.
  Sweep path endpoint markers use brown when an explicit command presents
  them, with green hover and azure confirmation/reference colours. They are not
  permanent ordinary-View markers.
- Confirmed 3D Curve strokes and their owned point markers use the same theme
  foreground as ordinary Sketch geometry: light in Dark mode and dark in Light
  mode. Point-entry frames in 3D Curve Properties retain their brown datum
  colour. The shared 3D Curve / Surface Intersection icon uses `currentColor`.
  Selection, inspection, hover and transient preview colours retain their
  established roles; curve point identities and occurrence paths are unchanged.
- The Sketch icon, ordinary Sketch curves and profile point markers use the
  theme foreground. Construction lines, centerlines and points belonging only
  to auxiliary curves use brown. Shared profile/auxiliary points retain their
  profile role. Feature points also use brown.
- Sheet Metal geometry uses azure `#39C5E8`. Sheet Cut shares Sheet Blank's
  square outline and adds an internal green diagonal. Thread remains green.
- Unbend reuses the azure Sheet Profile silhouette with a green horizontal
  arrow pointing at its vertical wall. Bend Back uses an azure horizontal
  segment and a green curved arrow pointing upward and left.

Toolbar separators use native separator actions and the shared
`cpp/app/toolbar_style.hpp` stylesheet. The line is green, with a fixed
1 logical-pixel thickness and 4 logical-pixel margins; Qt handles orientation
and display scaling. Modeling has no separator between the application selector
and Selection, or immediately after Selection. Operation groups remain separated,
including the group beginning with Mirror. Do not introduce custom separator
widgets with independent colours or dimensions.

Command hover recovery uses one application event filter tracking the last
hovered toolbar button. If a toolbar refresh or Properties window interrupts
Leave/release delivery, pointer movement elsewhere clears stale hover/pressed
state and schedules repaint. No polling timer or per-button application event
filter is used. Mouse activation, keyboard activation and open popup menus keep
their normal button semantics. The Cylinder Axis GUI regression exercises a
real toolbar click followed by movement into View.

**View > Colors and appearance** opens the existing appearance editor directly;
there is no intermediate one-item Colors submenu. The action retains its
existing availability rules and toolbar entry.

Near-vertical outside dimension labels reserve clearance for their complete
font-dependent background mask, including tolerance text, beyond the endpoint
arrow. The leader stays parallel to the measured line and its elbow/support
is extended only as needed. The same presentation drives painting, picking and
grips; measured values and stored annotation placement are not rewritten.
Regression checks cover both label sides and leader directions at three font
sizes, and compare arrow pixels with/without text in the actual Sketch View.

Ordinary View Sketch and 3D Curve strokes use the theme foreground,
one logical pixel wide. Properties and Sketcher retain the existing editing
width; construction geometry and external references retain their own styles.
Hover uses interaction green and confirmation uses azure, including Sketch points when the
owning history container is selected. Finish Sketch uses the green check icon.

Property windows without an explicit initial size open at their layout's safe
minimum width, retaining the natural height and existing control sizes. They
are compacted after queued numeric-field sizing has settled, so their initial
width matches the actual mouse-resize minimum. They remain resizable. Section
Properties starts at 660 logical pixels wide.

The Tree header contains File Settings, Material, Parameters, Family Table and
Relations, in that order. Availability follows the existing document actions.
Parameters and Family Table are no longer duplicated in the View toolbar. The
document-type heading is omitted; source/Drawing navigation retains its icon
and destination label.
Single View/Tree selection selects visible geometry and its owning feature in
the Tree; it does not automatically expose parameter dimensions. An ordinary
double-click exposes the object's existing dimensions where supported, without
opening Properties or the source document. Scene publication for dimension
inspection preserves the selected Tree feature without re-confirming the View
and obstructing dimension hover/editing. Active command and reference-entry
interactions retain their established controls. Source documents open through
context menus. This ordinary click contract is binding in `AGENTS.md`.

A perpendicular external axis is stored as an `axis_point` reference and shown
as a point cross. Nonperpendicular or missing source axes hide that cross and
invalidate solving without deleting its stable identity or dependent constraints.
Reference refresh restores the same point when perpendicularity returns. Camera
orientation never changes this classification; only the source and Sketch frames do.

The common document Tree retains its native hierarchy guides and expand/collapse
indicators in Part, Assembly and Drawing. Feature names do not receive generated
`+` or `−` prefixes. Removing those prefixes does not change a feature's stored
add/subtract operation or its calculated geometry.

Place activation first in the context menu. Show the object's icon and
**Activate** for an inactive item. Show **Active** with the shared green
`active-check` icon without a checkbox frame for the active item. Component
menus place **Open** second and **Delete** last when available.
Activating an already active Section remains a no-op.
Body menus omit Return to Part and Insert before/after. Tree dragging controls
order and the existing Tree cursor controls insertion.

Tree objects with stored editable names expose a separate **Rename…** action:
Part features, Bodies, body operations, Sketches, construction objects and curve
points, saved measurements, Sections, Assembly cuts and groups, and Drawing
sheets and views. The shared internal name dialog offers OK and Cancel. Renaming
preserves calculated bodies, placements, references and projected drawing geometry;
it creates one undoable metadata transaction. Derived subcomponent labels and fixed
group headings have no independent name. Real Part and subassembly occurrences
invoke the shared source-document rename, updating the native path, document name,
open tabs and every matching occurrence name, including nested snapshots and
Undo/Redo states. This does not activate the source or change the displayed Assembly.
Pattern/Mirror groups retain their independent feature names. Saved document roots
reuse the same file rename action.

The shared Container Placement numeric panel has three aligned columns: position
X/Y/Z, absolute rotation RX/RY/RZ, and rotation correction RX/RY/RZ. Units remain
visible in the fields. Reference entry and orientation controls sit above this
grid. The layout is shared by Body, feature, Sketch, construction, Mirror, Pattern
and Section properties. It preserves numeric locks, constrained-axis states,
reference resolution and persisted placement values. This common-panel layout
change was explicitly approved on 2026-09-21.

Save As offers native document formats; output formats belong under Export.
Separate application instances are opened through the operating system rather
than a duplicate New Window menu action. See [Document copy](DOCUMENT_COPY.md),
[Drawings](DRAWINGS.md) and [Multiple instances](MULTIPLE_INSTANCES.md).

For the reference-table lifetime contract during profile handle dragging, see
[C++ performance measurements](CXX_PERFORMANCE.md#profile-handle-updates-2026-09-20).

Numeric dimension editing in Part, Assembly and Drawing uses the shared
`cpp/app/inline_dimension_edit.hpp` field. Keep its size, colours and Escape
handling identical; do not introduce a Drawing-only OK button. Drawing value
ownership and Tree groups are described in [Show/Erase](DRAWING_SHOW_ERASE.md).


## Interaction colour contract (2026-09-24)

- Hover offers use one green, `#4DD811`, in View, Drawing, the Tree, tabs,
  command buttons and reference controls. Hover never recolours confirmed
  geometry. It does temporarily replace an active GUI background and leaving
  restores that background.
- Active tabs, commands and Tree rows use an azure background (`#00D1FF`).
  Active Tree state belongs to the row background, not green feature text.
  The insertion cursor retains green text. Reference input retains its green
  outline; reference inspection remains azure and independent of input ownership.
- Confirmed feature wire, reference inspection and pending preview wire use
  azure (`#00D1FF`) for every operation, including subtraction and surfaces.
- In the active Sketcher, Centerline curves are green (`#4DD811`) and
  dash-dot; Construction curves are purple (`#8066C2`) and dashed. Profile
  curves retain the ordinary continuous stroke. These short role names and
  matching stroke icons are shared by single-item and batch context menus.
  This distinction was agreed on 2026-12-02 and supersedes the earlier orange
  Sketcher convention. Model/Drawing axes retain brown (`#AD6E2E`).
- Tree Origin icons distinguish document (white `#FFFFFF`), Body (red
  `#FF0000`) and feature/container (green `#4DD811`); hover and selection affect their row
  background, not the icon's identity colour.
- A through-all preview has a dashed symbolic terminal outline. Longitudinal
  connectors remain continuous; both terminals are dashed for two-sided
  through-all. This changes transient presentation only, never calculated
  geometry, end conditions, topology identity, or print/export line semantics.
  Stroke each sampled terminal as one continuous path so short curve chords
  do not restart the dash pattern. Framebuffer checks cover a densely sampled
  straight terminal and a circular terminal as well as an ordinary line.

Hover,
selection and colour changes must not invoke OCCT or change the common picking
contract, document data, regeneration, or Undo/Redo.
Verification: the Windows application, CLI and Drawing harness were rebuilt.
GUI interaction, Sketch stroke styles, five-language localization, selection
filters, cylinder-axis command lifecycle, owned profile references, surface
conversion, Drawing UI, viewer picking and sheet-cut preview contracts passed.
Pixel checks cover green hover, azure confirmation, preview dashes,
active-command hover/restore and Origin icon colour in Normal/Active/Selected
states. No user-visible strings were introduced.

The broader Section UI test reaches an existing unrelated failure:
`Drawing sheet/view has no Rename action`. The Drawing selection-menu branch is
unchanged from HEAD and does not provide the action expected by that test. This
colour revision does not alter menu functionality to address that separate issue.
The transient `preview_terminal_dashed` flag is not serialized and leaves all
preview semantic roles unchanged, including sheet-cut footprint inputs.
### Sketch interaction refinements (2026-09-24)

Sketch-entry buttons share a white background (`#FFFFFF`) and dark text (`#102027`).
Hover remains green and an
active/checked button uses azure. Primitive owned-Sketch entry consumes the
same helper as the other feature dialogs. Menus explicitly style their normal
background, separators, disabled labels and green offered row instead of mixing
native hover painting with a partially styled menu.

View-to-Tree Sketch selection is synchronized with Tree signals blocked, so
an intermediate empty Tree selection cannot erase the confirmed entity or
its application-side IDs. Native segment midpoint offers precede the segment
and sketch axes; external C/CC contacts retain priority. This ordering does not
change the common picker, hit tolerance or persisted constraints.

No visible text or document format changes are introduced by these refinements.

Component display snapshots now publish the same idle Sketch profile as the
Part view. Sketcher axes, midpoint handles, external-reference display aids and
constraint markers no longer leak into the passive Assembly view. Native curves
and ordinary points remain visible, while original-reference geometry is retained.
This is display-only filtering; no placement, constraint or solid calculation
is changed.

Verification includes actual Sketch clicks with a pixel check for azure selection,
midpoint offer and committed M, and the existing external C/CC rectangle cases.
A focused nested-Assembly return check (`ZIMA_VERIFY_SKETCH_RETURN_ONLY=1` with
`ZIMA_VERIFY_NESTED_BODY_ONLY=1`) checks unique curves and unchanged composed
Body/Part/Assembly coordinates after Properties OK and return. It also captures
the Sketch button and checks green menu highlighting. The full older
nested-Body scenario separately fails at its active/passive later-history assertion,
before the return operation; that broader failure is not hidden by the focused
return check and remains to be investigated.
Final Windows verification passed: UI contracts, five-language catalog validation,
workspace contracts, native midpoint/selection and external C/CC GUI cases, and
the focused nested return/menu scenario. The latter also checks that passive
component display contains no Sketcher axes or midpoint handles. The normal
`zima-cad.bat` launcher points to the rebuilt Windows executable.

### Confirmation checkmark contrast (2026-09-24)

The shared `active-check` icon retains its green normal state and provides a
black hover pixmap using the same SVG silhouette at every supported size.
This covers OK buttons, Finish Sketch and other consumers of the shared icon;
leaving the control restores its green icon. Sketch-entry buttons now use white
and dark text instead of the earlier orange treatment. No text, translations,
command behavior or stored data changes are involved.

### Uniform selection and preview (2026-09-24)

The user superseded operation-dependent wire colours: all confirmed selections,
reference inspections and pending feature previews use azure. Green remains the
hover colour. The viewer operation-colour map, feature classification helper,
public colour setters and per-refresh feature scan have been removed entirely.
Operation controls and model semantics are unchanged; explicit annotation colours
and the normal appearance of unselected geometry retain their existing meanings.
The checkmark hover handler explicitly selects the black pixmap on Enter and
restores green on Leave, since Qt button styles do not all use QIcon::Active.
Final verification passed for button Enter/Leave colour restoration, uniform azure selection/reference/preview rendering, through-all dashes, and all five localization catalogs. The Windows executable was rebuilt. Keyboard focus alone does not switch the confirmation checkmark to black.

### Menu action icons and Tree ordering (2026-09-24)

Tree context menus no longer expose Move Up/Move Down actions for Part features,
Sketches, construction objects or Assembly cuts. Manual Tree drag/drop ordering
and its validation remain unchanged. Only the redundant menu actions and their
menu dispatch branches were removed.

File Close, Rename, Delete and Working Directory actions have icons, including
the deletion submenus. Properties, Edit, Rename, Suppress/Restore and Hide/Show
reuse shared semantic SVG icons in context menus, including relevant Drawing
annotation menus. Existing action labels, translations, shortcuts, enabled state,
confirmation flows and model operations remain unchanged.

Localization review: labels were reused without adding or changing visible text;
all five catalogs pass validation. UI and selection-filter checks pass. The family
rename fixture now uses names already compatible with every naming configuration
(`FROM_TAB`, `FROM_TABLE`), so its synchronization assertions no longer conflict
with uppercase/space normalization. Production naming behavior is unchanged.
Select Parent uses a nested-box arrow, Ground/Release use grounded and lifted
component symbols, and Regenerate uses paired circular arrows. Modeling and Drawing
regeneration actions share the same icon. These additions change no action text
or behavior.
The Applications menu reuses the existing Part, Assembly, Bend, Surface, Sweep
and Drawing icons for its six mode actions. Piping remains hidden. Mode switching,
check states and all five localized labels are unchanged.

Parameters, Material, Family Table and the lower dimension catalog in Relations allocate
spare vertical space to their tables using the shared expanding-table presentation.
Initial and minimum window sizes are
unchanged; headings stay above the table and action buttons below it. This layout
change introduces no visible text or translation changes.

## Compact workspaces and the desktop theme (2026092602)

The hidden Drawing page no longer imposes its full sheet-control row width on
Part and Assembly windows. Sheet controls retain their normal sizes inside a
horizontal scroll area. Both canvases accept a 240 x 180 logical-pixel minimum;
this only changes layout constraints, not geometry, camera conventions or picking.
The focused GUI contract checks Part, Assembly and Drawing at 1024 x 680 and
800 x 600 logical pixels, including visibility of the right command panel.

The 3D view follows the Qt window palette. Dark mode retains the previous exact
blue-gray gradient. Light mode uses a soft gray gradient and dark neutral strokes;
the white annotation display pen also becomes dark. Stored CAD pen colours and
Drawing output are unchanged. Dimension text masks use the same gradient as the
OpenGL clear bands. The application SVG and Windows ICO give the white C a dark
outline so the monogram remains recognizable on either taskbar background.


## Explicit Fusion application theme

Qt widgets use the Fusion style on both Windows and Linux. Global Settings >
General > Application theme offers **Light** and **Dark**. The shared global
`config/config.ini` stores `Application/Theme=light` or `dark`; a missing or
unsupported value selects Light. The application does not follow operating-system
appearance automatically. OK saves and applies the palette; Cancel discards the
pending choice. The established portable settings layering remains unchanged.

The palette includes text, editors, buttons, selections, disabled controls and
tooltips. Existing semantic colors (reference input, inspection, errors and
geometry) retain their roles. Platform window decorations and the optional system
GUI font may still differ across operating systems. Fusion does not promise
pixel-identical native title bars or system fonts.

This changes Qt controls, not technical text geometry. View, Sketch and Drawing
keep the bundled ISO font. The existing GUI-font checkbox remains independent.
No document format or modeling/placement contract changes are required.

Windows verification covers Light/Dark/Light switching, explicit Qt color-scheme
selection, absent/invalid settings, OK persistence and Cancel in all five
languages. The settings captures were visually inspected for light and dark
contrast and Cyrillic labels. The Sweep and Drawing controls checks also passed.
Linux rendering and desktop integration require verification on the Linux host.

The layout follow-up raises 2D Sweep station rows to fit the existing Sketch
button minimum height, and increases the initial Pattern window height from 750
to 780 logical pixels (still bounded by its parent). This avoids compressed
spacing in the linear Pattern form. The 300 dialog/language/window-size layout
combinations pass. No shared container-placement implementation was changed.
The real-cursor button fixture uses an unobscured temporary test window and the
proper active tool-button subcontrol; the User Parameters fixture now includes
the existing ordering column rather than assuming the obsolete five columns.

## Live theme changes in existing toolbars

After changing the explicit Fusion Light/Dark palette, existing styled Qt
ToolBars reapply their current stylesheet. Qt otherwise retains the palette
resolved when the stylesheet was first polished. This covers the document,
View, tools and Drawing strips without a restart or a model refresh. The
appearance verification switches Light/Dark/Light in all five languages,
checks the existing toolbar palettes and rendered document-strip background,
and confirms technical ISO fonts remain unchanged. Missing working-directory
theme overrides inherit the global setting; the factory default is Light.
No user-visible text was added by this correction.

## Origin actions

The general Origin selection button uses the palette-neutral document Origin
icon. The Default Origin shortcut copies the icon of the actual parent Origin
resolved by the existing selection path: red for a Body, green for an owned
container, and palette-neutral for a document. Both buttons use 18-pixel icons.
New container Tree rows may appear later during dialog setup; the shortcut
refreshes its icon once after that setup. Reference selection, solving and
persistence retain their existing implementation.

The shortcut label is localized in every supported language: `Výchozí počátek`
(cs), `Default Origin` (en), `Standardursprung` (de), `Origine par défaut` (fr),
and `Начало по умолчанию` (ru). Its existing tooltip explains the whole-parent
Origin action. The general selection action retains its existing localized label.

The native whole-Origin GUI fixture verifies the actual Body, document and
owned-container targets, icon rendering after Light/Dark/Light changes, and
normal, active, selected and disabled icon states. Existing whole-Origin entry,
Cancel, persistence, Undo/Redo and nested-origin checks remain applicable.
All project artwork must follow the mandatory Light/Dark rule in `AGENTS.md`.

## Analysis and Render annotations

FEM condition markers and Render camera/light markers use dimension yellow
(`#F5CD50`) in their ordinary View presentation, including their adjacent text
labels. This applies in both Light and Dark themes. Hover, confirmed selection
and inspection retain the shared interaction colors; unresolved Render placement
retains its diagnostic stroke color. Names in the Tree keep the ordinary Tree
palette. This visual distinction was requested on 2026-11-23.

The boundary of an owned planar or projected FEM Sketch region uses the same
yellow presentation in ordinary display and pending Properties. Selecting its
boundary selects the owning condition and uses the shared selection color.
The original Sketch retains its normal editing colors and authored geometry;
the FEM color belongs only to the analysis presentation. Projected boundaries
reuse the existing lightweight viewer-packet projection preview.

## Tree visibility

Use a gray name for hidden geometry and inherited hidden descendants. Do not add
an eye badge or a hidden suffix. Keep suppression fonts and dependency state
separate; a hidden Assembly parent does not suppress its children. Reference
errors keep their diagnostic foreground color. Show/Hide is offered only when it
changes the represented display object. An Extrusion or Revolution result row
must not offer an action that merely hides its internal Sketch.

Sewing Properties has a fixed two-row reference viewport. Additional references
remain available by scrolling, and a new trailing input scrolls into view after
selection or removal. Upper controls retain their spacing during resize or move;
additional height remains below the form under the shared properties policy.
