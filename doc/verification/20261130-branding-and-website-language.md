# Upright branding and website language selection

The approved user-supplied PNG designs now have shared vector assets for the
monogram, standalone wordmark and horizontal lockup. The vector master reuses
the same A geometry twice and keeps the large C terminals square. Native icons
retain their aspect ratio; the previous Windows-only vertical stretch is removed.
The toolbar and empty workspace consume a transparent vector wordmark instead
of a crop from the retired startup image. No document/modeling contracts change.

The website header consumes the lockup and its home headline consumes the
wordmark. Light and dark variants share their geometry. The neutral website
entry honors a manually saved language first, then the browser's ordered language
preferences, then English. Explicit language URLs do not redirect. No additional
localized prose or translation keys were introduced; brand names remain invariant.

Windows verification:

- Native application and desktop-integration target rebuilt successfully.
- `zima_desktop_integration`: passed (3.10 s), including seven ICO sizes,
  white foreground/azure accent, updated proportions, content-addressed refresh
  and preservation of unrelated/default associations.
- Native Qt probe using the actual application resource object and icon code:
  Light -> Dark -> Light cache, accent, aspect ratio, transparent wordmark,
  tint and window-title resource passed.
- `zima_cpp_translations_contract`: passed (21.43 s).
- Website validator: 811 HTML pages, 17,261 local references, all five languages
  and the exact public/runtime inventory passed.
- Actual Edge browser: all five languages at 1440, 768, 375 and 320 px, with
  Light -> Dark -> Light, loaded logos, no header overlap, no horizontal overflow
  and no JavaScript errors. Desktop dark and mobile light captures inspected.
- Browser entry tests covered regional Czech/German/French/Russian/English,
  unsupported-language fallback, ordered preferences, manual selection/revisit,
  explicit German URL despite saved French, blocked storage and JavaScript off.

The narrow mobile check exposed existing long capability-link overflow; the
three-column grid now permits shrinking/wrapping. The public guide inventory
also lacked records for the preceding settings work in this chat: ten native
settings captures were recorded and five updated Groove capture hashes refreshed.
No screenshot pixels were changed by this update.

Evidence is retained locally under `build/branding-20261130/`. Linux desktop
execution remains unverified; both platforms use the same vector assets.

Publication on 2026-11-30 used the existing pinned SFTP host and an allowlisted
update of 834 changed public files. Original file bytes were backed up and
verified before activation; existing gallery media and unrelated server entries
were preserved. HTTPS SHA-256 verification passed for all 834 published files.
The complete browser matrix above passed again against `https://zima-cad.org`,
including saved language and JavaScript-disabled fallback. A recoverable local
backup remains under the private website-backup directory.

The local Windows executable SHA-256 is
`7777C2844F3580141A67F8E08CD3940E6698EA1EA12EFA1972CE3983E9B35A8F`.
The ordinary repository-root `zima-cad.bat` continues to launch this build.

## Returning-browser cache correction

The user's subsequent screenshot showed the new lockup constrained by the old
74 px icon style. Current public CSS already specified the intended 250 px desktop
width, but its unversioned URL could reuse the browser's previous stylesheet.
Generated CSS, JavaScript and shared-logo URLs now contain a digest of their
content, including the neutral entry script and favicon.

An actual browser test first cached the old stylesheet with a one-year immutable
lifetime and reproduced the 74 px logo. Without clearing that cache, all five
updated language pages fetched the versioned stylesheet and displayed 250 px
logos in Light -> Dark -> Light. Revisiting the fixture still used its original
74 px stylesheet with no second network request, confirming a real warm cache.
The website validator continued to pass all 811 pages and 17,261 references.

The cache correction was published as an allowlisted update of 811 HTML pages.
HTTPS content verification passed for every changed page. The live browser matrix
passed again in all five languages at 1440, 768, 375 and 320 px, including exact
header-logo widths, Light -> Dark -> Light, and content-versioned stylesheet URLs.
No user-visible text changed. Evidence is under `build/branding-cache-20261130/`.
