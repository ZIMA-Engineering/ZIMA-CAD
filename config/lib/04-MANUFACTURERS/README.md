# Manufacturer libraries

This catalog preserves the first two directory levels of the user's `06-LIB`
as reviewed on 2026-12-05. Physical directory names are English; directory
metadata supplies Czech, English, German, French and Russian browsing labels.
Manufacturer names retain their proper spelling. The two existing SELOS
entries remain separate pending catalog review.

The initial catalog includes 17 original directory/manufacturer logos and 33
website destinations imported from the corresponding `06-LIB/0000-index`
directories. Selecting a website entry opens its original destination directly
in the File Manager web view, without an intermediate page or confirmation
button. The five localized index files use immediate redirects, matching the
original library. Exact catalog paths, query strings and configuration fragments
are retained. Missing logos and destinations are not inferred from manufacturer
names.

Imported PNG files are byte-identical to their sources. ALUPA and INEREZ also
use small SVG presentation frames that embed the original PNG bytes on a fixed
contrasting background; their transparent wordmarks remain readable in both
application themes. Native directory browsing preserves the original logo-only
presentation for wordmarks and logo-with-label presentation for category icons.
Localized directory labels remain available in file rows and accessible text.

Product models, catalogs and deeper classifications can be added incrementally.
The original library is not modified and is not required to browse this catalog.

The reviewed mapping is in `tools/data/manufacturer-library.json`. Rebuild its
metadata and website redirects with `python tools/build-manufacturer-library.py`;
use `--check` for a read-only consistency and imported-image hash check.
Rebuilding does not remove existing content. Imported logo hashes and relative
source paths in the manifest record provenance; this is not a live synchronization
of the user's library. Website availability has not been checked online.
