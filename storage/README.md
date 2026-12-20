# ZIMA STORAGE

The standalone Go module serves a private customer file portal and an explicit
folder publisher. Neither private state nor published data belongs inside a
public web root, a CAD installation, a Git checkout or a synchronized folder.

## Build and verification

Use Go 1.27 or newer. From this directory run `go test ./...`, `go vet ./...`
and `go build -trimpath -o zima-storage .`. On Windows use
`zima-storage.exe`. Put the helper next to the development CAD executable.
The Linux publisher uses the session Secret Service. Windows uses Credential
Manager. The server requires no graphical desktop. Use Linux with a
case-sensitive filesystem for production. Run only one writer per data root.

Set `STORAGE_HOME` to an absolute private directory on one filesystem. Pipe a
new administrator password (12–256 bytes) through standard input to
`zima-storage init` once as the service user. The initial account is `admin`.
Never put the password in arguments, logs, project metadata or the Nix store.
Run `zima-storage` behind a dedicated HTTPS virtual host with the original
Host and a proxy-supplied X-Real-IP. The default listener is 127.0.0.1:8782.
Disable proxy buffering, set an upload limit above 8 MiB and avoid logging
requests with paths or credentials. For disposable loopback tests only,
`STORAGE_LOCAL_HTTP=1` selects a non-secure local cookie. The production client
targets https://storage.zima-engineering.cz. The environment override
`ZIMA_STORAGE_URL` accepts HTTPS origins and loopback HTTP for testing.

The header displays one public logo on the sign-in page and throughout the
portal. Under **Access management → Company logo**, an administrator can
preview a PNG or JPEG up to 2048 × 1024 pixels, or restore the built-in
`web/logo.svg`. Select **OK** to publish or **Cancel** to discard the draft.
The upload and its re-encoded PNG must each fit within 1 MiB. Only the
re-encoded image is stored with the server settings. Reload other open
pages to see the change. Folder logos remain independent.

The appearance menu next to the language selector follows the system by
default. A signed-in user's choice is saved with their account. The sign-in
page remembers its own choice in local browser storage when available.
Neither setting requires a service restart.

## Sign-in history

Administrators can open **Access management → Sign-in history**. The table
lists completed password checks, newest first, in pages of 50. Filter by
account name or inclusive local dates. The two totals count distinct accounts
by internal ID with at least one successful sign-in today or in the last
seven calendar days including today. Filters affect only the table. Date
boundaries and displayed times use the browser's time zone.

Recording begins when this version starts. Session refreshes, rate-limited
requests and publisher traffic are excluded. Entries contain the time,
result and, for a known account, its ID and registered name at sign-in.
Unknown accounts are anonymous. No submitted credentials, IP addresses or
session tokens are stored in the history. The service keeps daily files
in `STORAGE_HOME/private/logins` for the current UTC date and the preceding
89 UTC dates, pruning older files at startup and each UTC midnight.

## Flow and boundaries

1. In portal administration, open **Pair with ZIMA-CAD**. Create a source and issue a single-use pairing
   code for a named publisher. The code expires after ten minutes. Pairing
   grants write access throughout that source. Review the destination and
   publisher before every transfer. Revoke a device separately from changing
   a web user's password. Revocation prevents further publishing.
   Select the existing source to issue another code. New source names must be
   unique ignoring case and surrounding whitespace. An administrator can remove
   an empty source after confirmation. Devices, access rules and any directory
   entries (including hidden ones) block removal. Unused codes for that source
   expire immediately on removal.
2. Select an identity and enable STORAGE on a local File Manager source.
   Right-click a source in the tree to publish all its eligible files and
   subfolders, or right-click one subfolder to limit the scope. Choose
   **Upload to STORAGE**. Publishing a whole source maps its contents directly
   to the paired destination, including supported root-level `0000-index`
   assets. The helper requires `WholeSource: true` and matching absolute
   `Root` and `Folder` paths for this scope.
   No transfer occurs on startup, while browsing or while editing settings.
   The helper reads one JSON request from stdin in `client` mode (see the
   request type in client.go). The preview returns a fingerprint. Supply it
   to confirm that exact plan. Changed local or remote content requires a new
   preview. Accepted files become visible individually after SHA-256 verification.
   The client retries temporary connection failures up to five times with
   increasing delays. After an interrupted upload it checks the remote hash
   and partial length before resuming. A different remote revision requires
   another review. If the connection stays down, repeat the check and confirm
   the remaining upload. Identical files are skipped.
3. In the portal, open **Users** in access management.
   Filter by username and select a row to inspect the full list of folder rules.
   Search existing logins in the **User** column. **New user** below the
   list opens a separate form. Copy a generated password before
   selecting another account, switching tabs or closing the dialog.
   New accounts start without access. Use the arrows in the access tree
   to browse sources and folders. Select a folder name or an individual
   file, check the path and current access, then choose the desired access.
   **OK** saves all pending permission changes and login renames together.
   **Cancel**, Escape and the close button discard those edits. Renaming
   keeps the password and grants and ends the renamed account's sessions.
   Account creation, password changes, disabling, deletion and device
   management take effect immediately. The table
   lists explicit rules. Select a path to edit it. Removing a rule restores
   inherited access and can make a previously denied item readable again.
   Folder rules apply to descendants. The closest folder rule wins unless
   the file itself has an explicit rule. **See** lists folders.
   **Read** also permits downloads and previews. A single shared file exposes
   the ancestor path needed to reach it. A file rule follows the exact path
   across replacements, never another version name. Deleting an account or
   rule keeps the files. **Read, download and write** also allows uploads and
   replacements. An exact write grant permits replacing only that file.
   Prefer a dedicated handoff folder for a customer. Existing accounts keep
   their rights. Use an explicitly authorized customer account for browser
   uploads, as the administrator role itself does not grant upload access.
4. After publication, choose **Copy STORAGE link** on a source, subfolder
   or file. The publisher checks the current server item without uploading
   anything. The URL opens that folder or highlights the file in its parent.
   The link identifies the current item at that path, not a version. Recipients
   still sign in and need their own permissions. The private file `link.key`
   is created on first use. Preserve it across restarts and restores to keep
   links working. The URL fragment contains an encrypted location, never
   a publisher credential or a grant.
5. In the portal, open a PDF in a new browser tab by selecting its name or
   preview. **Download** saves the original. Other file types still download
   directly. The browser may download the PDF if its viewer is disabled.
   The portal checks the signed-in user's access for each request, including
   byte ranges. Revoking access cannot recall data already sent to a browser.
   Requests for individual files support ranges. Checked folders and files
   stream as one deduplicated ZIP. Restart an interrupted ZIP. No temporary
   archive or public download URL is created. **Files** opens by default.
   **Overview** displays a static page from `0000-index` in a sandboxed frame.
   It looks for `index` and `01` pages with the `.html` or `.htm` extension,
   trying the selected language, English, the unqualified name and Czech.
   It preserves tables, inline styles and local images, fills the empty
   `nadpis` heading from the directory label and resolves numbered images
   such as `data-name="01"`. Scripts, forms and external requests are disabled.
   The publisher includes the private index tree. Existing projects need a
   new upload for newly supported files. SVG logos are image data only.
   The original SVG never becomes a portal document.
   A page can embed up to 128 images and 8 MiB of image data. Thumbnails
   must belong to visible files. Restricted subtrees suppress parent pages.
   Without a permitted page, Overview shows tiles for visible folders and
   files. Changing folders keeps the selected view.
   A direct file link opens **Files** and highlights the file.

## Uploading from the web

Open the destination folder and choose **Upload from computer…**. Select individual
files or a local folder. Check the proposed top-level folder and the preview
of relative paths. Comparisons use file contents. Only new files start
selected. Choose all changes or check individual files, then confirm any
replacements. The server verifies the expected previous content and the
current grants again at publication. A conflict requires another comparison.
Completed files stay published on interruption. Repeat the comparison to
skip them. Files found only on the server are preserved. Empty directories
are not part of a browser file selection. The web upload cannot publish
internal index data. Downloads remain explicit file or ZIP downloads.

## Refreshing a local folder

Choose **Download from STORAGE** on a writable paired directory. The preview
compares contents and modification times, including subdirectories and
private index data. Confirm with OK to create missing entries and update
older local files. Identical content, newer or equally dated local changes,
excluded nested sources and protected entries stay untouched. There is no
propagation of deletions. The client rechecks the preview and each destination,
checks the SHA-256 of each temporary file and installs individual files.
Retry after interruption to compare again. New desktop uploads preserve
source modification times. Legacy files and web uploads use server write time.
Check the preview and keep a local backup when the original dates are unknown.

Publishing alone grants no read access. An operator may separately authorize
a trusted device to read its entire paired source, including private index
files. The helper accepts the ordinary whole-source request with DeviceOnly
set to true to return the authenticated device ID without identifying any
other device. Verify the device and source before creating a regular empty
file named `download-<device ID>` under `STORAGE_HOME/private` with owner-only
permissions. Remove the file to disable reads or revoke the device to end
both directions. A new pairing has a new ID. This is separate from all
portal accounts and their access rules.

## Publication and storage

Publication keeps the relative folder hierarchy and original file bytes.
It overwrites confirmed changes without version history and never propagates
local deletions. Hidden files, links, nested sources, temporary files,
recognized credentials and executable index payloads are skipped. The
desktop publisher transfers the 0000-index tree, including unreferenced
images, filters and dated backup subfolders. The portal does not list these
private paths or include them in ZIP downloads.

The Files tab reads the same optional `0000-index/metadata.ini` and
`filters.ini` as File Manager. The first provides localized names, parameter
columns and values, relative includes, previews and automatic overview
settings. The second filters names and external format groups and supplies
directory sort keys. Numbered Creo models use the latest revision and share
a parameter and preview key with the corresponding drawing. The portal uses
uploaded values only and never opens a CAD document to calculate parameters.
Existing server-side `files.ini` publication limits remain independent.
Shared folders may inherit data only within the same source and only with
full permission to read the referenced index. Routes to readable shared
directories may show the localized `Directory/Label` and the pixels of a
standard small PNG logo. File-only and listing-only shares do not expose
this information. The parent overview,
parameters and private paths still require their own permissions.

Use **Show skipped items** to filter source-relative paths and reasons in
the preview. Each excluded folder counts once, including its entire subtree.
The list stays local. Inspect the selected folder for confidential content
before sharing it. This publication workflow does not provide an independent
backup. Linux uploads reserve 10 GiB of free space for other services.

The private directory contains salted Argon2id password hashes, hashed device
tokens, a delivery audit and partial uploads. Sessions and pairing codes are
memory-only. Access to the private directory is administrative. There is no
automatic two-way synchronization or PDM checkout. Test web access with synthetic data before
granting a customer access to a real project.
