# Native PDF tabs and printing

## Scope and lifecycle

PDF files opened from File > Open or by double-click in File Manager use a
read-only utility tab. The existing preview tab registry owns reuse, selection
and closure; PDFs do not become CAD Workspace documents. A page tree, previous
and next buttons, page number, fit-page/fit-width presets and zoom controls use
QtPdf. No native document format or modeling solver changes are involved.

Printing defaults to actual physical size, with fit-to-paper as an explicit
choice. The system print dialog selects the printer and page range. Source PDF
pages are rendered at printer resolution in tiles of at most 1024 by 1024 pixels,
including annotations; printing does not upscale a screenshot of the viewer.
This is raster printing at printer resolution, not vector PDF pass-through.
The initial resolution is 600 DPI and the printer dialog can change it.
Actual-size pages larger than the printable area are clipped, not silently
scaled down. The source file, including hard-link aliases, cannot be the print
output. Viewing never modifies the PDF.

The shared C++ implementation links Qt 6.11.0 Pdf/PdfWidgets/PrintSupport.
The official Windows provisioner includes the matching QtPdf extension;
the pinned vcpkg WebEngine feature already brings its PDF feature transitively.
Dependency closure and SDK provenance remain owned by the existing packager.

## Verification

`zima_pdf_preview_tests` creates a three-page PDF containing portrait and
landscape pages and a precisely authored 100 mm colored bar. Real Qt mouse
and keyboard events exercise page navigation, tree selection, number entry,
zoom and fit-width. The normal application translator checks the five catalogs;
Light -> Dark -> Light verifies the shared palette-aware icons.

Printed PDF output is independently reopened and rendered at 254 DPI, where
100 mm occupies 1000 pixels. Tests check actual size, explicit 50% fit, reverse
page order, current page, cancellation, unavailable output and unchanged source
bytes. Color continuity crosses the print tile boundary. Raster boundary
acceptance is below three verification pixels (0.3 mm); this is an image
measurement tolerance, not a change to CAD geometry precision.

The first fixture incorrectly drew a black diagonal across the colored witness;
its continuity assertion correctly failed. The fixture now draws the solid
measurement bar last. The complete printing path, including 600 DPI output,
hard-link protection and collated/uncollated copies, passed in 6.214 seconds on
the private Windows desktop (`build/verification/pdf-viewer-unit-1209`).

The whole-workspace contract passed in 28.218 seconds
(`build/verification/pdf-workspace-render-1209`). Actual mouse events open PDF
from File Manager, reuse an existing tab, switch two PDF tabs and close them.
The test waits for the authored red witness to appear in the asynchronous
viewer, rather than accepting a blank page with a valid page count. Returning
to the native Part retains its exact camera, active document and document
count, with zero additional material calculations. The total includes fixture
authoring, native document opening and File Manager initialization; it is not
a PDF-open timing or speedup claim.

Localization coverage and placeholder validation passed in all five languages
(6000 keys for this feature; 6001 with the pending mate-limit tooltip). The
standalone controls were checked with the actual application translator and
both Light and Dark palettes. No new native persistence fields are required.

No physical printer or native Linux runtime has been tested. Password-protected
PDFs currently report an opening error; password entry is not implemented.
