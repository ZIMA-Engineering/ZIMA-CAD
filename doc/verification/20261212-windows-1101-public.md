# Windows 2026121101 public acceptance

Published release: [2026121101](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121101).
Publication time: `2026-12-12T01:20:31Z`.
Immutable source: `d8f228ae7cac47c7bc724fd8da1cd38b91003ef3`; tag `ZIMA-CAD-2026121101`.

This release adds continuous CNC herringbone gearing and its separate relief-groove
option, hypoid and curved-tooth bevel pairs, internal helical gears, racks and
optional real threads. It includes Assembly component Parameters, streamed console
replies, the measured Skeleton calculation improvement and earlier File Manager,
placement and V-pulley updates. See the [release notes](../releases/2026121101.md),
[development evidence](../development/20261211-stabilization-and-mechanics.md) and
[manufacturing record](../HERRINGBONE_MANUFACTURING_RESEARCH.md).

## Accepted distribution

The signed ZIP is 1,382,993,314 bytes, SHA-256
`df14e93a85e6e8320f3587586c6f9942f571b31c94629beeb11302b2937670bf`. Committed-source export, dependency closure, archive paths,
CRC, member hashes, extraction and full candidate/signed Windows smoke passed.
GUI, CLI and updater identities match the immutable release source. All 26
mandatory Sheet/FEM/toolbar/Spline/Gear gates passed. The ten additional packaged
GUI cases cover component Parameters, real threads, continuous/grooved herringbone,
internal helical, rack, curved-tooth bevel, hypoid and millimetre/inch templates.
Every original packaged inventory hash remained unchanged after those runs.
Accepted GUI SHA-256: `a8a65f99f71d8e7c1e60d8254fa81f6526b6fc6bc4e65978f38bb717e66fb44f`.

The first candidate was rejected by the common-parent Sheet branch gate. The
new edited-placement prefix scheduling incorrectly admitted Sheet material
histories. Excluding them preserves their established full-context calculation;
the shared placement solver is unchanged. The existing native and GUI regression
then passed, together with the full repeated release gates. Rejected logs are
retained. Test-generated source-stage fixtures were moved to a separate evidence
directory before standard source reuse, and the original source member restored
from Git archive with its exact export line endings. No source validator was
bypassed.

All 1,705 factory native documents loaded with
the packaged reader. The approved Part extension writes outer INI 61 / payload
84; the version-9 conversion chain remains read-only until explicit Save.
All 1,561 affected factory documents were converted and verified with the native
implementation, including start templates. The [factory hash manifest](20261211-native84-factory.json)
records authored-definition and geometry/reference checks. The 64 material
libraries retain their independent format. Five customized local factory files
were preserved; 1,556 ordinary working copies were updated after runtime delivery.

Anonymous asset downloads match the accepted files and GitHub digests.
Ed25519 publisher signature, safe public extraction and trusted/current updater
checks passed. NTFS LZX compression reduced disposable candidate storage, but
the standard finalizer still exhausted disk space during its second full
extraction. A further compression attempt overlapped finalizer cleanup and caused
a temporary-directory sharing error; the original failure log is retained.
The signed ZIP and manifests were preserved byte-for-byte. Verification resumed
with one retained extraction, using the committed source/candidate validator,
archive path/CRC/member validator and complete Windows smoke again. Publisher
signature, installed-build attestation and exact candidate equivalence were
independently checked before acceptance. The prepared bounded-copy helper was
not used; no acceptance gate was bypassed.

## Local delivery and limits

Both established local GUI/CLI/updater paths match the accepted release. Root
`zima-cad.bat`, settings, appearance palette and `qt.conf` were preserved; previous
executables and original factory files remain backed up. Local launcher resolution,
build identity and New Document checks passed. Unrelated source changes and user
models were retained. Completed source and this acceptance record are on `main`;
the release tag remains bound to its exact source commit.

The original 318-second Skeleton stall was not reproduced and is not claimed
definitively fixed. The representative equivalent native calculation improved
from 54.008 to 33.875 seconds; its GUI changed OK took 35.491 seconds. Gear tests
cover documented finite parameter sets and numerical tolerances, not arbitrary
pairing, tool-holder accessibility, CNC setups or load capacity. Native Linux
execution and a complete upgrade from the older installation remain unverified.

After the Sheet-history eligibility correction, the same 25 mm owned-Sketch GUI
case passed again with changed OK at 34.203 seconds. The acceptance documentation
update introduces no application UI strings. The source change includes the
five-language catalogue review and GUI coverage recorded in the development notes.

Automatic approval review rejected deletion of disposable
`C:/zcb/v9/r/s-research-1211` and `C:/zcb/v9/r/p-ciffo5ua` as `blocked by policy`;
both folders remain retained. No alternate deletion method was used. NTFS LZX
compression of the accepted installation's source tree reduced storage without
changing file contents; final inventory checks still verified every original hash.

Machine-readable evidence: [publication record](20261212-windows-1101-public.json).
