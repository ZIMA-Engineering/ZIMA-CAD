# Bend-note leaders and shelves (2026-11-30)

Generated bending-tool notes offered by Drawing Show/Erase now start with a
leader and a shelf beneath the text. Double-click or Properties opens the
existing symbol presentation controls: leader visibility, Arrow/Triangle/Dot,
full underline or short shelf, and short-shelf length. Source text and contact
remain owned by the Bend. Dragging uses the existing paper text handle.

The change reuses embedded `model_symbol` fields in `.drwz`; it adds no native
format fields, external dependencies or container-placement changes. Source
refresh updates manufacturing data and contact while retaining these four
presentation options and paper handles. Dialog previews are private; unchanged
OK does not create an Undo transaction.

## Windows verification

- `zima_cpp_bending_tools_tests`: passed, 1.86 s. Bend and Line Bend cover
  both leader states, both shelf modes and all three endings, source refresh,
  unchanged input, invalid length rejection without modification, native
  persistence, Show/Erase and zero additional body calculations.
- `zima_cpp_show_erase_ui_contract`: passed, 10.40 s. The added real Qt interaction
  fixture covers Show/Erase, double-click Properties, unchanged OK, Cancel,
  leader off/on, full/short shelf, text dragging with an unchanged model contact,
  Drawing Undo/Redo, source refresh and save/reopen. Middle-button double-click
  over the View confirms Properties. Source Part revision and body calculation
  count remain unchanged.
- The same GUI fixture checks existing translated controls in cs/en/de/fr/ru
  and live Light -> Dark -> Light changes. Czech Light and English Dark dialog
  captures and the rendered leader/underline were visually inspected.
- Existing `zima_cpp_symbol_ui_contract`: passed, 17.78 s.
- `zima_cpp_translations_contract`: passed, 17.97 s. No new translation keys or
  user-visible strings were introduced; shared symbol terminology is retained.

Logs are local under `build/bend-note-20261130/`; GUI captures are
`build/bend-note-<language>-<theme>.png` and `build/bend-note-leader.png`.
Release-stage results are recorded separately. Native Linux execution is not
verified by these Windows runs.

## Existing failure retained for stabilization

The broader `zima_cpp_sketch_symbol_controls_ui_contract` fails at
`Text OK/Cancel changed the wrong Sketch state` (2.48 s). The unmodified staged
2026113004 executable reproduces the same failure (2.25 s), before these note
changes. It is not counted as a passing regression check. Its cause and the
remaining drag/dimension matrix require the agreed stabilization investigation;
this change does not modify Sketch text authoring or its test.
