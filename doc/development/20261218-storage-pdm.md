# Project access and numbering in STORAGE

**Design proposal, 2026-12-18.** The [current service](../../storage/README.md)
supports publishing from a paired device, portal downloads and explicit
one-way web uploads for accounts with write grants.
Customer connections in File Manager, reservations, revisions and number
allocation are future work. This proposal changes no existing grants, server
configuration or CAD file format.

## Connecting a customer

Add a remote source under My sources. Authenticate the customer with their
own revocable account. Keep its credentials in the operating system's
credential store. A publisher pairing code grants write access throughout
one source and must never be given to a customer for downloading.

Use the same commands and icons for everyone. The server decides each request
using the authenticated account, project, operation and resolved resource.
Neither a local identity name nor the state of a button confers authority.
Start with all new permissions denied. Keep existing folder inheritance and
exact file exceptions for browsing and reading.

For incoming customer files, first download to a separate project inbox.
Show the sender and delivery time, then let the operator select files to
bring into the working directory. Offer to keep both copies when local and
remote edits conflict. Downloading alone must preserve local edits.

| Action | Server decision | Observable result |
| --- | --- | --- |
| Browse | Check visibility for each entry | Only permitted names and ancestors appear. |
| Download | Check read access for each file and dependency | Write a verified read-only working copy. Leave local edits alone. |
| Check out | Require read and checkout rights and acquire a single reservation for the current revision | The holder can edit a private working copy. |
| Check in | Require write rights, the caller's reservation and the expected base revision | Commit a new immutable revision and release the reservation together. |
| Cancel checkout | Verify the reservation owner or a specific recovery permission | Release the reservation and keep local edits recoverable. |
| Create a document | Require creation rights and an available assignment in this project | Return the allocated number for one new document. |
| Manage number ranges | Require explicit authority for this project | Only the authorized manager can view or change assignments. |

When a reader clicks Check out, report insufficient rights in ZIMA-CAD.
Leave both the file and reservation state unchanged. Report a busy document
or stale revision only to an authorized caller. Do not expose hidden paths,
the holder's identity or project settings through errors. Localize client
messages using stable response codes.

## Protecting revisions and assignments

- Check permissions again before committing staged bytes. Enforce the same
  rules on direct links, previews, archives, dependency downloads, resumed
  transfers and every upload path. Block ordinary publishing into managed
  paths before enabling checkout. A whole-source upload must not bypass a lock.
- Bind reservations to stable project and document IDs, the account, a
  unique reservation ID and the base revision. Make retries idempotent.
  Keep the previous revision readable on transfer failure. Define a recovery
  procedure for interrupted checkouts and revoked accounts before rollout.
- Store ranges and assignments in a private transactional server database
  outside the publication tree. Exclude them from `0000-index`, synchronized
  folders, archives, CAD documents, client caches, diagnostics and ordinary
  logs. Restrict administrative audit records and backup access separately.
- Validate inclusive range boundaries and reject overlaps within the project
  in the same transaction as the change. Allocate under a project-wide
  uniqueness constraint. Bind retries to the caller and creation request.
  Never reassign an issued number, even after cancellation or reassignment.
  Keep the document number across revisions. Stop on exhaustion or loss of
  service. Do not distribute ranges to support offline allocation.

Project administration and operating-system administration have different
trust boundaries. A privileged server operator can inspect ordinary server
data. If that operator must also be excluded, require a separately controlled
allocator with independent authentication, authorization, keys and backups
before enabling the feature. An administrator must reach it directly through
a trusted client. Do not let the STORAGE host impersonate a range manager.
An issued number is visible on the document and may reveal part of a pattern.
Revocation prevents future access but cannot recall copies already downloaded.

## Acceptance checks before enabling a managed project

1. Use two projects, two customers and a delegated manager. Attempt direct
   requests, including guessed IDs, with insufficient rights. Check the API,
   Tree, archives, cache, logs and errors for cross-project disclosure.
2. Race two writers against one revision. Verify one reservation and one
   committed successor. Interrupt transfer, retry after a lost reply, revoke
   access during staging and try an ordinary publisher upload.
3. Race allocations, replay a request and try overlapping ranges, exhaustion
   and reassignment. Verify uniqueness, stable numbers and manager-only access.
4. Restore the private database and revision store together in isolation.
   Verify issued numbers cannot be reused after recovery. Keep independent
   backups separate from customer publication.

Review against the OWASP guidance on [authorization](https://cheatsheetseries.owasp.org/cheatsheets/Authorization_Cheat_Sheet.html)
and [cryptographic storage](https://cheatsheetseries.owasp.org/cheatsheets/Cryptographic_Storage_Cheat_Sheet.html).
