# Italian localization and Tree navigation contrast

Windows development checks, 2026-12-13. The Tree fix is in `19a367688` and the
Italian resources and multilingual guides are in `6fff85cbe`. The checks used
the local development build in a working tree with other ongoing changes.
The published Windows 2026121302 package predates both commits.

## Drawing shortcut

The Tree header kept a pale document navigation label when the application
changed from the dark palette to the light one. The navigation button now
resolves its enabled text color at creation and again during the existing
application palette refresh. The light palette uses black. The dark palette
uses the application button text color. The shared command hover and press
rules still apply.

- Captured a fresh light start with a Czech Part and Assembly. Both headers
  showed the black drawing shortcut.
- The Assembly modes GUI test checked the visible label against the expected
  palette after light, dark and light changes in cs, en, de, fr, ru, pl and it.
- In the Czech light Assembly captures, the text area (x 323–385 and
  y 166–188, inclusive) changed from zero pure black pixels to 50. The dark
  capture retained the same peak average RGB intensity. These pixel counts
  describe the test display and are not portable assertions.

## Language and guide coverage

- The Italian catalogs match the English key set. The translation contract
  and a separate comparison of placeholders, escapes, URLs and native file
  extensions passed. Machine-assisted drafts received manual terminology
  edits. A native Italian technical review is still recommended.
- Verified global settings, live language changes, Vladimír guidance,
  document creation, the drawing template, the seven title-block family
  variants, bending tool settings, the Sketch check dialog, and drawing
  source and view operations on Windows.
- Italian guide images were captured from native widgets. The inventory
  includes 177 commands, 49 dialogs and 15 overview images. The shared
  guide set has 14 overview articles and 177 command articles per language,
  including Sketch check in all seven languages.
- The in-application guide test opened the native documentation tab from
  a context menu in each language and checked that the document was unchanged.
- The website rebuild was repeatable. Validation covered 1,507 HTML pages,
  46,566 local references and the exact 3,472-file runtime copy. The staged
  public file contents matched their manifest hashes.

## Publication

A verified archive preserved the 1,501 public files being replaced.
Publication added 469 files. All 1,970 transferred files matched their
manifest hashes when retrieved over HTTPS. Separate requests without a
cache-busting query verified the Italian homepage, documentation index
and Sketch check page, the Czech homepage and the Polish guide index.

## Boundaries

The general Part dialog suite and the independent point marker test both
stopped at the same Render marker color assertion. The focused dialog layout
check passed, as did the separate Render and Assembly Render workflows.
The standalone FEM GUI matrix still explicitly loops over five languages.
The Italian run and the seven-language Assembly FEM test are additional
coverage. Other existing engineering table data outside the translated
transmission and bending sets may still use the original language set.
Linux and a new signed Windows package were not tested in this pass.
