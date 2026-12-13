# Portable references and command guides — 2026-12-13

## Drawing and Part checks

The 125 reference Drawings already had sibling paths in their view and
document sources. Their generated BOM designations and paths still pointed
to an old build directory. Each row matched its sibling Part ID. Only those
two path occurrences changed in each Drawing. The Drawing writer now stores
the sibling path for this generated row and the reader resolves its key for
live editing. The test also covers a custom designation.

A separate directory held 50 source Parts and 125 relocated Drawings.
The Windows harness checked document, source and BOM identities, regenerated
255 views, saved the results and loaded each again. The local user prefix
did not return. Native document and Drawing command tests passed.

Two FORM test Parts had a machine directory before each external profile ID.
The matching factory Sketch supplied the two import blocks after checking the
block, geometry, point and external edge IDs. The test files kept their own
numerical curves, all seven cached boundaries, envelope 59 and schema 82.
The native definition digest was checked against the original before computing
the repaired digest. Both files reopened with the retained caches.

Two additional FORM suites failed on the original 2026121301 inputs and on
the repaired inputs with the same local Windows test executables. The FORM
geometry test compared 40331.425626 with 40331.425604 mm³. The FORM definition
test also reported a discrepancy in the independent volume check. The repair
does not change kernel calculations, test tolerances or production FORM assets.
These extended suites are separate from the mandatory package tests.

## Guides

The new articles cover eight Assembly mechanism commands, two Part flexibility
preview commands and the FEM shaft moment. The Assembly mode contract now
checks the FEM group in its existing position. Native mode, flexibility and
shaft fixtures produced 55 localized command images across five languages.
The Assembly modes, flexibility preview, FEM shaft, documentation and
translation checks passed on Windows. The website generator produced 14
overviews and 175 command articles per language. Repeating generation changed
no files. The checker verified 1,067 HTML pages and 30,767 local references.

Linux execution remains pending.
