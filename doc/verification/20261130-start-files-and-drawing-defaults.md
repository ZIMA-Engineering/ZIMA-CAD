# Start files and initial Drawing view defaults

Requested and approved on 2026-11-30. This work extends the mechanics/configuration
cleanup with Part, Assembly and Drawing tabs in Global Settings.

## Behavior and ownership

- Part and Assembly retain the established native start-template restrictions.
  Skeleton selection is on the Part page. Templates must not contain model
  objects with identities that would be shared by newly created documents.
- Each field supports a relative path below the configured Templates directory
  or a personal path outside it, Browse, Create new and Open for editing.
  Create/Open explicitly save settings and open the selected native document;
  their tooltip states this. Creation refuses replacement of an existing file.
  Ordinary OK saves preferences; Cancel discards pending preferences.
- Drawing templates are ordinary `.drwz` documents, with no format extension or
  schema change. They contain sheets, scales, line widths, local parameters and
  embedded frames/title blocks. Model sources, views and dependent annotations
  are rejected. Each new Drawing receives a fresh document identity. Existing
  drawings remain independent of later template edits.
- Five factory start drawings contain the existing A4 frame and the matching
  native title-block Family language, including embedded artwork. New Document
  defaults to the template's format; choosing another frame explicitly replaces
  the frame through the established Drawing operation and retains the title block.
- Initial ordinary view orientation, display style and tangent-edge style are
  taken from preferences before preparing the placement preview. Users can keep
  the existing Properties confirmation or commit by placement click. Escape
  cancels without insertion. Projected views keep their parent's settings.
- GUI and CLI consume the same selected native Drawing template. No numbered
  configuration or template copies are created by ordinary saves.
- A working-directory change reloads the settings layers. A local `config.ini`
  overrides individual global values; a directory without that file restores
  global defaults instead of inheriting the previous project's overrides.
  Changing an unrelated preference does not reset the current working directory
  to an inherited default path. Drawing placement receives the active window's
  loaded preferences directly, including local overrides.
- The factory browser home/bookmark URL is now `https://zima-cad.org`.
  Explicit custom home addresses in global/project settings remain authoritative.

## Verification

Factory generation and native read/create tests passed for all five languages,
personal sheet settings, embedded artwork, independent document identities,
native save/reopen, invalid source-bearing templates and frame replacement with
an unchanged title-block anchor. No numbered copies were produced.
The Windows Release GUI matrix passed for metric and inch start templates in
all five languages (56.17 s and 55.25 s). It exercises the actual settings
dialog, OK/Cancel persistence, Browse/Create/Open actions for Part, Assembly and
Drawing, missing-file rejection, and the first editable Part Body.

For every standard view orientation, the matrix places a view with actual mouse
events, checks the selected camera and display/tangent settings, and exercises
both direct insertion and Properties confirmation. Escape, Undo/Redo and native
save/reopen pass. The model Body calculation counter remains unchanged. A second
project with local overrides, a directory without a config and the original
project are selected through the working-directory dialog; subsequent view
insertion uses each directory's active preferences.

Portable settings tests passed (0.57 s), including repeated atomic saves without
numbered backups, local-over-global configuration and restoration of the global
fallback. Translation coverage and all catalogs passed (27.40 s).

The final executable also passed the metric GUI matrix with guide capture
enabled (60.02 s). Drawing preferences survived live Light -> Dark -> Light
changes. The five localized Drawing settings captures and both theme captures
were visually inspected; controls and labels remain readable. The five-language
shared Drawing guides use the actual application captures.
The website/CAD guide generator now packages explicitly referenced local PNG
images from `doc/guides/images` instead of treating them as repository hyperlinks.
The generated five-language pages resolve to byte-identical local captures.
Generation and `www/build.py --check` passed for all 1,967 public files.

Linux execution is not available in this Windows session. No protected shared
placement contract or native document schema is changed by this extension.

## System Setup follow-up

The separate System Setup Templates page now exposes the same `Templates/Drawing`
preference as Global Settings. It lists native `.drwz` templates and accepts an
explicit path. Submission validates the file through the existing start-Drawing
reader. Unit presets preserve a custom Drawing selection; a factory selection
follows the chosen interface language. The explanatory note describes the
template's sheets, frame and title block in all five languages.

The Windows System Setup GUI test passed (9.27 s), including actual metric/inch
new-Drawing creation from a custom template, native saved sheet/artwork checks,
Cancel, invalid-file rejection, and five-language Light/Dark/Light transitions.
The metric new-document/start-template matrix also passed (54.40 s). Its test
configuration now explicitly sets view defaults instead of assuming that the
user's global configuration still contains factory defaults. The Setup fixture
flushes deferred dialog deletion before locating a subsequent creation dialog.

Sheet Cut tolerance remains unchanged: it is still an active per-Part geometric
tolerance, with a global default for new Parts.

## Requested repository cleanup

Removed `marketing/facebook/prompts.txt`, `zima-cad-cover.png` and
`zima-cad-profile.png`, and their empty directories. A tracked-source search
found no references to these assets outside that directory. This removes them
from the working tree; it does not rewrite Git history or publish a commit.
