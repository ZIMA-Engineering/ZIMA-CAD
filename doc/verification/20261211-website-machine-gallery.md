# Large machine Assembly website publication

Published commit `ff23b8375` on 2026-12-11 at 05:54 UTC.
The user supplied the original application screenshot and authorized publication.
Its bytes remain unchanged: SHA-256
`be3ea0d7f769b7cf39a8f24012e273e4815d4e62bc7046e01c6457d1ae50aa72`.

The screenshot is included in the rotating home-page backgrounds and the gallery,
with captions in Czech, English, German, French and Russian. The existing first
slide remains unchanged. `www/build.py` and `www/check.py` passed before upload.

Deployment used the previously pinned SFTP host identity. All twelve changed
public inventory entries were checked against their previous or expected hashes,
backed up, uploaded into a temporary directory, read back and verified before
activation. The SFTP root was matched to the public website using its stylesheet.
After activation, anonymous HTTPS downloads matched the local SHA-256 hashes for
all ten localized pages, the public metadata and the screenshot. Only temporary
paths created by that deployment were removed. The recoverable local backup and
the receipt remain outside public website content.

Public locations:

- [Czech home page](https://zima-cad.org/0000-index/index_cs.html)
- [Czech gallery](https://zima-cad.org/0200-gallery/0000-index/index_cs.html)
- [Original screenshot](https://zima-cad.org/0200-gallery/images/large-machine-assembly.png)

The local detailed receipt is
`build/verification/website-machine-public-check-1211.json`. No credentials are
included in the repository, deployed website or verification record.
