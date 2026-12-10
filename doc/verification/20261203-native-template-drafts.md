# Native title-block repeat-region editing

## Defect and change

The focused Console/GUI regression exposed a production defect: repeat-region
Properties committed directly to the native Part while its owned Sketch was
still a private draft. Returning from Sketcher could overwrite that change;
parent Cancel could not discard it. The initial focused check failed with
`Region child OK escaped the owned Sketch draft` (`tab-36bf4165`).

Native template lookup now reads the ordinary active Sketch, including its
owned draft. Repeat-region creation, editing and deletion use the same
`mutate_active_sketch` path as other owned Sketch content. Parent OK commits;
parent Cancel discards. The established direct document operation remains for
contexts without an owned draft. No placement solver, native format, geometric
constraint equation or user-visible text changed. Localization review found no
added or changed strings in any of the five catalogs.

## Verified matrix

Windows real GUI check `CONSOLE_TEMPLATES` passed (`tab-ed31da86`, logs
`build/template-draft-connectivity-console_templates.*`). It covers native frame
and title-block ownership, text child Cancel/OK, actual Tree context menus,
embedded image dimensions/aspect ratio/lock, and these repeat-region cases:

- Existing region child Cancel, child OK remaining private, reopened pending
  Properties, draft Undo/Redo, and parent Cancel.
- Changes to X, Y, width, height and repeat pitch, direction change, exact
  committed properties, one parent Undo transaction and exact Redo.
- All five numeric lock states presented as read-only in Properties.
- Two real View clicks creating a region, child OK remaining private, parent
  Cancel and OK, and one-step document Undo/Redo.
- Removal from the actual context menu, private pending removal, parent Cancel,
  parent OK, Undo, and saved region/image identities and metadata.
- Native Save, Copy and reopen; CLI mutations remain rejected while a drawing
  tool or owned Sketch draft is active.

The region rectangle is template metadata, not a dimensionable native curve.
Driving/reference geometric constraints, contact sides, support trimming and
curve-point dragging are therefore not applicable to this fix. Geometry solver
behavior is unchanged. Every direction, unit system, rotated Body and Family
variant was not re-exercised here. Linux and packaged-runtime checks remain
outstanding. The subsequent complete Console GUI suite also passed
(`tab-989131f3`, `build/prepared-copy-edit-final-console.*`). Native template
object and command tests passed alongside the rebuilt derived-copy command
test (three targets, 4.68 seconds total).

The old full Console fixture attempted direct CLI mutation during the owned
Sketch session. Its updated lifecycle now exits the draft before native CLI
mutation and explicitly confirms the parent after child GUI edits. This fixture
correction does not relax the production editing guard.
