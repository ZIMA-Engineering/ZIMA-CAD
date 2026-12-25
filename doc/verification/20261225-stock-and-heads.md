# Two-ended stock, heads and reference tables

Verified on Windows with the Release command host and Qt offscreen. The production library and reference pages use existing document formats. Linux was not exercised.

## Straight stock

- Staged a private snapshot with `tools/prepare-two-sided-stock.py --library <one-sided-snapshot> --cli <cli> --stage <new-directory>` in four batches. The input is the old 1000 mm library. The migration is one-way. Retained document and dimension identities. 450 named catalogue sections now use the L200 suffix. Eleven bar and tube generators and nine rails retained their names. Both sheet Parts were excluded. Existing copies outside the factory library were left alone. External consumers with stored library paths may need to reselect a renamed file.
- For each of 470 Parts, regenerated the old shape, evaluated 100/100, 135/100, 135/75 and 100/100 mm in order, then saved and reopened. Compared both end planes with the original Sketch frame, total L, stock text, material, density, volume and mass. Used the original area times the new total length with relative tolerance 1e-8. Rechecked the saved relation value and model after reopening. Kept the original section frame, including the X-directed stock. All 470 staged hashes matched the installed files and their original hashes matched the private backup.
- Generated fresh EA and SHS samples and ran `verify-equal-angle-library.py`, `verify-stock-section-library.py` and `verify-stock-hollow-surfaces.py`. Checked length changes, native edits, drag and lock behaviour, Undo/Redo, reopening and analytic hollow surfaces.
- Sampled one EA, UA, T, SHS, RHS, IPE, IPN, HEA, HEB, HEM, UPE and UPN with the GUI stock verifier in both themes and lock states. The verifier clears relations only on disposable copies. The initial independent-point assumption failed for both old and new EA sections. Their two equal legs and two equal wall dimensions are coupled. The test now checks all six vertices, including motion along the inner corner diagonal for an off-diagonal pointer. Both old and new EA passed, as did the independent-vertex IPE rerun. No Sketch solver change. The GUI pass samples these section families only.
- Scoped `verify-standard-profiles.py` history checks passed on all 493 added or changed Parts. The full command also reported 28 pre-existing legacy operations under `examples/fem`. Those examples were unchanged.

## Heads

- Collected [46 supplier rows](https://online.ferona.cz/vyhledavani/478) with individual evidence links in `tools/data/dished-heads.json`. Generated 20 [DIN 28013](https://online.ferona.cz/detail/31238/klenute-dno-elipsovite-din-28013-dn-32-rozmer-42-4x3) and three [DIN 28011](https://online.ferona.cz/detail/47067/klenute-dno-din-28011-rozmer-500x4) Parts. Kept 20 deep and three shallow PN entries as tabular values only. Overall height and thickness alone do not define a unique profile.
- The nominal constant-wall model uses tangent circular arcs, inner radii and an outward offset. Compare [head geometry](https://www.koenig-co.de/en/products/heads/semi-ellipsoidal-head-din-28013) and [P265GH data](https://nirotec.de/wp-content/uploads/2026/05/Nirotec_WDB_P265GH_1.0425_EN.pdf#page=3). These models do not establish pressure ratings or forming allowances.
- `tools/generate-dished-heads.py` checked 23 constrained profiles before and after native reopening and regeneration. Verified the annular face in XY at Z = 0, coaxial cylindrical skirt radii and axial limits going toward +Z, point coordinates, analytical integrated volume, physical mass, saved relations and material. All installed Parts matched the staged bytes. Checked file and thumbnail links and metadata values for all 493 changed Parts.

## Catalogues

Rendered 18 target pages in seven languages. All 126 outputs matched the renderer. Checked every local link, including the 23 native heads. In Edge, exercised the 3 × 1500 × 3000 mm S355MC dropdown, selected text, empty filter result, pipe search with decimal comma and head links in all seven languages. The two datasets have 269 distinct sheet records with 471 options and 389 pipe records with 397 options. Multiple supplier cards can describe one size. Choosing a grade in a table has no model side effects.

The full `generate-reference-tables.py --check --data tools/data/remaining-tables.json` stops on the existing `51-CALCULATIONS/0000-index/index_cs.html` landing page. Left those calculations in place. The targeted checks used the same renderer and metadata generator without writing unrelated pages.
