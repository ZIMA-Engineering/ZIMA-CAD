# Aircraft fan gallery publication

The user's native ZIMA-CAD screenshot was copied unchanged to
`www/0200-gallery/images/aircraft-fan-native-history.png`. Its caption is translated
into cs, en, de, fr and ru for both the home slideshow and the gallery. The
existing opening image and gallery controls remain unchanged.

`www/build.py` and `www/check.py` passed with 821 HTML pages, 17,421 local
references, all five languages and an exact inventory of 1,998 public files.
The gallery now contains eight media items. The same build includes the new
Work examples pages, both native Parts and their native viewer previews.

Publication on 2026-12-01 updated only 35 changed, allowlisted public files over
the previously pinned SFTP connection. Existing bytes were backed up locally,
staged files were verified, and remote changes were checked again before
activation. The SFTP root was matched against the HTTPS website. Other server
files were preserved. All 35 public HTTPS responses matched the local SHA-256
values, including the complete fan Part. Transaction staging files were removed
after verification; the recoverable backup remains in the private website
backup directory. No credentials were added to the repository.

The public byte-verification receipt is `build/verification/fan-public-check.json`.
Gallery URL: `https://zima-cad.org/0200-gallery/0000-index/index_cs.html`.
Example URL:
`https://zima-cad.org/0300-documentation/work-examples/01-FAN/0000-index/index_cs.html`.

Native example files under `www` are exempt from Git text normalization, so the
verified, published and committed bytes are identical across platforms. No CAD
document format was changed. No desktop windows were opened for this publication;
this change did not repeat the existing gallery's browser interaction matrix.
