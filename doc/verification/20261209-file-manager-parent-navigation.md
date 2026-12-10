# File Manager navigation above Home

Configured sources remain navigation shortcuts and independent write-policy
roots. Up can leave Home or a configured source and reach the filesystem root.
A transient volume tree supplies sibling navigation outside those shortcuts;
it is not written to application settings. Home retains the configured working
directory. Back/Forward, settings reload and a changed working directory retain
the appropriate navigation state. Up is disabled at the filesystem root.

The volume-root prefix comparison handles an existing trailing slash, including
Windows drive roots and the Linux root. Browsing outside configured writable
sources does not enable creation, metadata editing, moving or deletion there.
Existing configured sources and inherited folder protections still determine
write access. No native document or persisted settings format changed.

## Windows verification

The real Qt application widgets were exercised on private Windows desktops:

| Check | Result | Complete test duration |
| --- | --- | --- |
| Navigation and file controls | Passed | 3.503 s |
| General File Manager regression | Passed | 102.600 s |
| Component file picker | Passed | 5.619 s |
| Metadata protection | Passed | 3.527 s |
| Portable factory sources | Passed | 0.513 s |

Navigation assertions cover Up across the configured boundary, Back/Forward,
sibling folders without duplicate volume trees, settings reload, changed Home,
the actual filesystem root and returning to Home. They also verify disabled
folder creation outside writable sources. Existing protection controls are
checked through all five actual language catalogues.

These are complete regression durations, not navigation performance claims.
Logs and result records are retained under `build/verification/` with the
`file-manager-parent-` prefix and `1209` suffix. Localization coverage passed
for 5,507 production calls and 5,980 keys in each of `cs`, `en`, `de`, `fr` and
`ru`, with matching placeholders and nonempty translations. No user-visible
text was added. Linux execution, UNC shares and unavailable/removable volumes
were not exercised on this Windows host.
