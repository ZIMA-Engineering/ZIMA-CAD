# Native library update review

## Report and behavior

The reported in-program update from 2026120902 to 2026120904 was blocked by
`windows/2026120902/config/formats/ZE-TITLE-BLOCK.tblz` differing from its
publisher inventory. The old installer checked the previous runtime only after
CAD had exited. Legitimate edits to native factory documents therefore appeared
to the user as an update that closed without completing.

The Settings Updates page now lists native library changes and requires an
explicit Keep, Replace with backup, or Cancel choice. Approval binds the exact
old version, target version, paths and current content hashes. Modified and
added native files receive durable, hash-checked backups outside the runtime;
deletions are recorded explicitly. Both choices leave the old runtime unchanged.
Keep applies the approved differences to the new signed factory runtime.
Replace retains the new factory files. Executables, libraries, scripts and
non-native resources cannot use this exception.

The installer prepares, verifies and backs up before reporting readiness to
the GUI. The real UpdateService waits for a matching operation ID and rechecks
unsaved work before closing windows. Pre-readiness errors reopen Settings.
Previous-installation recovery and candidate startup acknowledgement retain
their existing contracts. A slow full-runtime verification has a 30-minute GUI
readiness deadline; activation still waits at most 30 seconds for all registered
CAD instances to close and never terminates another instance.

Interrupted native overlays can be retried after a new review, including a
changed choice or a reverted local edit. Displaced factory files are retained
separately and can only be restored after matching their original signed hash.
Local override receipts never replace publisher signatures. Cleanup retains
modified older runtimes, including their original dependency paths.

The user's follow-up explicitly requires preserving configured custom title
blocks. Shared/platform INI files and independently stored custom files are
never replaced. Cleanup conservatively retains an old runtime referenced by
the installation's common, Windows or Linux settings. It does not retarget
authored paths or scan/rewrite project documents. Project-local references to
otherwise pristine older runtimes remain outside that added cleanup guard.

## Verification

Windows Qt 6.11.0/MSVC tests use temporary installations and fresh Ed25519 test
keys. They do not use the publisher private key or modify user installations.
The native installer suite covers signed discovery/preparation, install,
rollback, recovery, tampering, process locks, source sharing, cleanup and native
library decisions (35 cases passed before the additional configuration case).
Additional cases cover changed review hashes, backup failure
before shutdown, interrupted copying, revised choices and reverted edits.

The real UpdatesPage test passed 25 cases across cs/en/de/fr/ru, including
Keep/Replace/Cancel, retry, unsaved work, closing Settings before queued restart
and ordinary one-action updates without library changes. Screenshots were
captured in all five languages. The real UpdateService passed five detached
helper handoff cases: readiness, early failure, renewed review, a stale operation
ID and unsaved work created before readiness. Only installation discovery and
the external helper result producer are test substitutes in that latter test.
The actual service polling and window close requests execute unchanged.

Local evidence is under `build/verification/update-library-*1210*` and
`build/verification/update-service-handoff-1210/`. Whole-application and packaged
acceptance are recorded with the release, rather than inferred from these
focused fixtures. Native Linux execution remains unverified. No native document
format or shared placement contract changed.

## Recovery artifact for the existing old updater

The original 2026120902 title block was extracted from that release's public
archive, with the Ed25519 manifest, signed member inventory, byte size, SHA-256
and CRC verified. Its 11,009,004 bytes have SHA-256
`7e5b23b8e86241e51b1ec9d2f4929fbf45e31c61bcd3d7352fed6ded559775a9`.
The ZIP delivered to the user contains only that original title block. The user
was instructed to back up the customized file outside the version directory,
restore the exact original, and retry. This is a workaround for the reported
old updater, not evidence that the remote user's update has completed.
