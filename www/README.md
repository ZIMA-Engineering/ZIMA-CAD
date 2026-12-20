# ZIMA-CAD website and shared visual guides

The repository-root `www/` contains the website for `https://zima-cad.org` and
the same generated guide pages opened by the native CAD application. This is
separate from the private browser profile under `config/www/`.

## Portable video catalogue

The signed portable ZIP includes the video pages and posters. Its player loads
the recordings in `0250-videos/media/` from `https://zima-cad.org` on demand.
The guides, native examples and thumbnails work offline. To rebuild the full
public site use a Git checkout of the tagged commit. Git archives exclude only
the catalogue MP4 files from this directory. The output inventory records their
SHA-256 digests and the full checkout keeps the original bytes.

## Structure

| Location | Purpose |
| --- | --- |
| `0000-index/metadata.ini` | Website identity, public social links and gallery settings |
| `0000-index/index_<language>.html` | Generated home pages |
| `0100-social-contract/0000-index/` | The author's social contract, translated in `_source/translations.json` |
| `0200-gallery/images/` | Authored screenshots and short MP4/WebM recordings |
| `0200-gallery/0000-index/` | Generated gallery pages |
| `0250-videos/0000-index/` | Standalone video library with native playback |
| `0300-documentation/0000-index/metadata.ini` | Shared guide registry and stable command IDs |
| `0300-documentation/<guide>/0000-index/` | Generated individual guides |
| `0400-download/0000-index/` | Release download entry pages |
| `0500-support/0000-index/` | Individual support, corporate sponsorship and sponsor listing |
| `0600-contact/0000-index/` | Developer identity, verified business details and direct email |
| `_source/` | Shared stylesheet, browser behavior, translations and output inventory |
| `../doc/guides/` | The only authored guide text, images and annotation coordinates |
| `../doc/guides/commands-*.json` | Localized procedures and source evidence for individual native commands |

The seven website languages come from `config/localization/metadata.ini`.
The neutral `/` entry chooses the first supported browser language (`cs`, `en`,
`de`, `fr`, `ru`, `it`, `pl`), with English as the fallback. A language selected in the
language menu is remembered and takes precedence on later visits to `/`.
Explicit localized URLs remain unchanged, including shared guide links and
offline CAD documentation. Unavailable local storage does not prevent browser
language selection; without JavaScript the entry falls back to English.
No IP geolocation service is used.

The header uses the shared ZC + ZIMA-CAD vector lockup, while the home-page
headline uses the standalone wordmark. Both have light/dark variants sourced
from `resources/branding/`; regenerate the website after updating those assets.
The neutral entry pages link to `/favicon.ico`, built from the same
multi-resolution ZC icon as the Windows app. Localized pages retain their SVG.
Stylesheets, scripts and shared logos use content-versioned URLs. Returning
visitors therefore receive the matching layout after a deployment even when
their browser retains an older asset response. Unchanged content keeps its URL.

Navigation, labels and marketing copy are translated in `_source/translations.json`.
The `[Developer]` section in `0000-index/metadata.ini` is the single source for
the developer's name, business identity, registered office, IČO and DIČ in every
page footer. These details were checked against the official ARES record for
73840203 on 2026-12-01. Footer labels are localized in all five languages; proper
names and identifiers retain their original spelling. The website contact email
remains the separate `[Website]/ContactEmail` setting.
The user guides, screenshot explanations and command procedures are maintained
in Czech, English, German, French and Russian under the user's explicit guide
localization requirement. Each page uses native screenshots captured in its own
language. The build rejects missing translations or screenshots instead of
substituting another language.

## Self-hosted videos

The Videos page reuses the gallery recordings at their existing URLs. Each
player starts on request and offers browser playback controls. For longer
recordings that should stay out of the home slideshow, place the MP4 or WebM
file in `0250-videos/media/`. Register the filename and caption key as
`filename.mp4=captionKey` in the `[Videos]` section of
`0000-index/metadata.ini` and supply the caption in every language in
`_source/translations.json`. For each recording, including gallery videos, put a
matching `filename.poster.webp` preview in `0250-videos/media/`. A preview
keeps the player from requesting video metadata before playback. Other
unlisted files in this folder stay unpublished. Export silent video only,
check that the file has no audio stream and review the recording for
private information before publishing.

## Sponsorship and individual payments

`_source/sponsorship.json` owns the payment details, annual corporate sponsorship
prices in CZK excluding VAT, and actual sponsor records. The recipient, domestic
account, IBAN and BIC were supplied by the user on 2026-12-01. The generator
checks the IBAN checksum and its equality with the domestic account before
creating the QR Platba image. Its SPAYD payload intentionally omits `AM`: the
supporter enters any chosen amount in their banking application. This is separate
from the corporate annual price table. The image is generated locally using
the pinned QR encoder; no payment details are sent to a QR generation service.
See the [QR Platba specification](https://qr-platba.cz/pro-vyvojare/specifikace-formatu/).

The agreed tiers are Bronze (10,000), Silver (25,000), Gold (50,000), Platinum
(100,000), and Main Partner (individual agreement). Actual sponsors have `name`,
`tier`, HTTPS `website`, and a repository-owned `logo` below `0500-support/logos/`.
The public listing runs from Main Partner down to Bronze, with larger logo space
for higher tiers. No demonstration sponsors or company logos are published.

## Build and preview

Python is a build tool, not a product runtime dependency.

```powershell
python -m pip install --target build/www-tools -r www/requirements.txt
python www/build.py
python www/check.py
python www/preview.py
```

The preview listens only on `127.0.0.1:8765`. It watches authored sources and
refreshes open pages after a successful rebuild. It serves only the public output
inventory, not arbitrary repository files. Stop it with Ctrl+C.

Add PNG, JPEG, WebP, MP4 or WebM files to `0200-gallery/images/`. No handwritten
image list is needed. The preview rebuilds automatically; a public static host
needs a new build and upload. Filenames supply fallback captions, so use
descriptive names. Map authored media to translation keys in `[GalleryCaptions]`
to show a localized title below every preview in both the home slideshow and
the gallery. The current nine media files have captions in all five languages.
`GalleryFirst` in `[Website]` selects the opening image; the remaining media
follow filename order. The gear drive assembly is the opening image.
`sheet-metal-from-solid.mp4` is the complete user-supplied recording, delivered
at 1920 × 1044 with silent H.264 video and MP4 fast-start metadata.
Videos use native controls, muted inline playback in the home slideshow and
manual playback in the gallery. Hidden slides stop video playback. Reduced-motion
preferences disable automatic slideshow playback. Every visit starts with the
configured opening image.

Use short, web-compatible recordings. H.264 MP4 and WebM are appropriate delivery
formats; avoid uploading large raw recordings. Original screenshots are retained
unchanged. Annotated guides render numbered arrows over the original image using
percentage coordinates, so the complete image must keep its aspect ratio.

## Add a guide

`doc/guides/navigation.json` is the shared navigation definition for Program,
File Manager, Part, Assembly, Drawings and Work Examples. It places each overview
and command group in exactly one category. Part has nine task groups. Category
pages, localized directory labels and breadcrumbs are generated from that same
definition. The root and Part landing pages show categories first; typing in the
search field searches their underlying guide content. Clearing search restores
the category cards. Individual guides and native models keep their existing
canonical paths and URLs.

The generated root `0000-index/filters.ini` uses the ordinary File Manager filter
contract to present the six categories instead of the flat canonical directories.
Local HTML links into a directory index navigate that File Manager directory, so
the Files tab follows the guide; links to native models use the ordinary document
opening callback. No virtual duplicate models, symlinks or private browser data
are needed. File Manager includes a localized guide to the tree header, catalogues and
opening a document from the file list.

Add new overviews/groups to this navigation definition as well as the content
registries below. The build rejects unassigned or duplicate primary categories.

1. Write the English overview in `doc/guides/` and its four translations in the
   corresponding `cs/`, `de/`, `fr/` and `ru/` directories. Add its stable slug
   and English source path to `[Guides]` in the shared documentation metadata.
2. Add the displayed title to all five translation catalogs.
3. Put authentic screenshots in `doc/guides/images/<language>/`. Add their common
   filename, English alt text and marker positions to `doc/guides/annotations.json`,
   and translated alt text and markers to each locale's `annotations.json`.
   A localized marker may override its coordinates for that capture.
4. Keep overview guides separate from the action-specific command registry below.
5. Rebuild, check links and inspect every marker at desktop and mobile widths.

The screenshots explain the state actually captured. A partially filled dialog
is not evidence of a completed operation. Guide steps and documented limits must
continue to agree with the current native implementation.

## Command guides

`[CommandCatalogs]` names the three authored catalogs: modeling, sketch/FEM and
workspaces. Together they currently describe 164 right-toolbar actions.
Each exact action ID has a unique `command-*` slug, a workspace `group`, verified
repository `sources`, and `locales` containing exactly `cs`, `en`, `de`, `fr`,
and `ru`. Every locale provides nonempty `title`, `intro`, `prerequisites`,
`result`, `note`, and three to five `steps`. Titles use the current localized
native action label. Source evidence is validated locally and is not published
as extra repository files.

Every command requires an actual native button capture at
`doc/guides/images/commands/<language>/<action>.png`. An optional `dialogCapture`
names an existing native capture case, requiring
`doc/guides/images/dialogs/<language>/<case>.png` in all five languages. The build
copies those PNG bytes unchanged into the public documentation image tree.
It generates five pages and localized directory metadata per command, alongside
the fourteen overview guides. The index groups commands by workspace;
localized search matches titles, procedures and stable action IDs. Navigation
and grouped links also work without JavaScript.

`[Commands]` must map every catalog action to its exact slug. The older generic
`sketchAction`, `extrusionAction` and `revolutionAction` aliases map to the
corresponding current Feature shortcuts. Unknown actions, duplicate slugs,
incomplete text and missing images stop generation before output is written.
The generated public-file manifest automatically includes every command page,
localized metadata file and required image for both hosting and native packages.

`check.py` verifies localized `.guide-copy` elements, exact command-to-page
identity, matching-language native image paths and unchanged image bytes, in
addition to links, alternate-language routes and runtime packaging.

## Native application

The factory File Manager source `documentation` points to
`../www/0300-documentation` relative to the factory `config/` directory. Change
its location through the existing **Global settings > File Manager** source
table. Both the File Manager and contextual help use that same location.

The File Manager's Overview tab displays the localized HTML index. Right-clicking
a command button offers **Show guide** when its stable ID has an available guide.
The Help menu opens the guide index. Both use an ordinary new browser tab and
preserve the existing active-editor guard. Missing mappings are disabled rather
than opening a misleading guide. The command registry covers the current right
toolbar; menus and context actions outside that inventory may have separate
documentation or share an existing procedure.

Offline guide tabs can read assets only within the configured website directory.
External links open an ordinary web tab; ordinary browsing retains its existing
local-file restrictions. The guide reader does not require a local HTTP server.

Windows and Linux packaging consume the checked public output inventory, including
offline guides, styles, artwork and media. They do not copy the user's browser
profile. Native Windows integration and Linux execution are separate verification
boundaries.

## Static deployment

### Publish from File Manager

Add the repository's `www` folder as a writable source. Right-click the source
or a public subdirectory and choose **Run script → Publish zima-cad.org**.
Check the full script path and selected folder before confirming. The source
and local script directories are both `0000-index/scripts`. ZIMA-CAD passes
`ZCP_DATASOURCE_ROOT`, `ZCP_DIRECTORY` and `ZCP_WORKDIR` to the process.
The selected directory is the process working directory. Scripts are
non-interactive. The result window provides the most recent output.

Use Python 3.11 or newer with `www/requirements.txt` and Paramiko 3.5.1.
Set `ZIMA_WEB_PYTHON` to an absolute interpreter path if needed. On each
computer, run the launcher once from a terminal with `--configure`.
Both prompts are masked. The account stays under
`~/.config/zima-cad/zima-cad.org`. Windows protects it with current-user DPAPI.
Linux stores a private file with mode 0600. Never copy account files into
this repository. Run these commands from the repository root for an offline
check of the existing generated site.

```powershell
& "www/0000-index/scripts/Publish zima-cad.org.bat" --dry-run
```

```sh
sh "www/0000-index/scripts/Publish zima-cad.org.sh" --dry-run
```

A normal run rebuilds and checks the public manifest, verifies the pinned
SFTP host key and checks the site's entry page. A subfolder limits uploads
to its own public files. Select the root to publish changes that also affect
navigation, translations or shared assets. A standalone launch targets the
whole site. The initial comparison reads existing remote files. Subsequent
runs reuse verified hashes when the local digest, server size and modification
time still match. Remove the local `published.json` cache to force comparison.
Changed remote files are backed up in the same private profile directory.
Each replacement is verified before activation. A failed run can leave earlier
verified files updated. Remote-only files remain untouched. Run
`python www/test_publish.py` to exercise the local server fixture.

### Manual staging

```powershell
python www/build.py --check
python www/check.py
python www/build.py --stage dist/website-ready
```

The staging directory must be empty. Upload only its contents, not the repository,
authored sources or local build tooling. The public manifest is an explicit
allowlist and verifies generated-file hashes before runtime packaging. Server
credentials are not part of the website, its metadata or deployment artifacts.

Back up and verify the existing remote website before replacing it. Verify the
published home page, guide pages and media before retiring the old files.
