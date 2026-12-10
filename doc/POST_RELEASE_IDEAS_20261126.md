# Ideas after the current Windows release

Recorded from the user on 2026-11-26. These are candidates for later work, not
additions to the current release or an approved implementation order.

- **Mechanical features:** splines, gears, grooves/undercuts and centering features.
  The user approved the module name **MECH** in every locale; see the labels below.
- **Assembly mechanisms:** motion driven by Assembly constraints, preserving exact
  authored references, available degrees of freedom and immediate-owner rules.
- **Part surface meshing:** finish the existing work and verify a representative
  practical part. Confirm the precise remaining scope before implementation.
- **Libraries and engineering tables:** complete missing practical content and
  maintain the ordinary factory calculation, mass and native-document checks.
- **Standalone DXF-based 2D CAD:** investigate reuse of the Sketcher and interchange
  implementation as a separate future product scope.

Suggested order for discussion: finish the bounded surface-meshing work, develop
Mechanical Features in usable increments, then Assembly mechanisms. Libraries
can grow with the corresponding features. A standalone 2D product remains later.
The user has not selected this order.

## Custom Drawing start templates requested on 2026-11-30

The user approved implementation of personal Start Drawings on 2026-11-30,
including separate Part, Assembly and Drawing pages in Global Settings.

The implementation uses an ordinary native `.drwz` as the start template,
selected in global settings. It carries initial sheets, sheet formats, frames,
title blocks and drawing settings. New drawings receive independent native
identities and embedded copies of their definitions; later template changes do
not rewrite existing drawings. Frames and title blocks remain separate editable
library assets and can still be selected or replaced independently.

Each page offers the start-file path, Browse, Create new and Open for editing.
The Drawing page also owns initial view orientation, display style, tangent-edge
style and the choice to open Properties after placement. Projected views retain
their parent's settings. Factory `START_DRAWING_<locale>.drwz` files embed the
existing A4 frame and localized title block. Verification is recorded separately;
this entry is no longer queued future work.

## Approved MECH naming

The user approved this naming on 2026-11-26 for future implementation. Keep the
module label `MECH` unchanged in every supported language. Localize its descriptive
tooltip and every command, including keyways, undercuts and gearing.

| Locale | Module label | Descriptive tooltip |
| --- | --- | --- |
| `cs` | `MECH` | Strojní prvky |
| `en` | `MECH` | Mechanical Features |
| `de` | `MECH` | Maschinenelemente |
| `fr` | `MECH` | Éléments mécaniques |
| `ru` | `MECH` | Машиностроительные элементы |

This records an agreed name only. It does not add the module to the current
release or establish its implementation scope or priority.

## Explicitly deferred Sketcher idea

Take geometry would import a source Sketch into the current Sketch. Locked means
linked to the source; unlocking creates an independent editable copy. The user
explicitly deferred this command during the current release. The work-plane field
remains a plane selector. See the
[feasibility audit](verification/20261126-shared-sketch-input-audit.md).
