# Shared guide organization, developer identity and sponsorship

## Scope

The agreed six entry sections are Program, File Manager, Part, Assembly,
Drawings and Work Examples. The shared `doc/guides/navigation.json` generates
website/CAD category pages, labels and breadcrumbs in cs/en/de/fr/ru. Part has
nine task groups. Existing overview, command and native model URLs are retained;
the ordinary File Manager filter policy hides the old flat directory listing.
The first delivery organizes existing content; it does not claim that every
Program/File Manager topic already has a detailed illustrated tutorial.

Following a local directory-index link now uses File Manager navigation, keeping
its Files tab with the guide being read. Native-model links invoke the same
document-open callback as the Files tab. External links and same-document anchors
retain the existing browser handling. There are no new native document fields or
shared placement changes in this work.

The website adds Contact in the menu/footer, developer/business details in every
main page footer, and a Sponsorship page. ARES confirmed Ing. Vladimír Zima,
IČO 73840203, DIČ CZ8012093309, Přelovice 99, 533 41, on 2026-12-01:
<https://ares.gov.cz/ekonomicke-subjekty-v-be/rest/ekonomicke-subjekty/73840203>.
The user supplied the payment account, IBAN and BIC in bank screenshots and
explicitly requested an unrestricted contribution amount.

Individual support uses CZK and the supplied account 1265969073/0800, IBAN
CZ5808000000001265969073, BIC GIBACZPX. QR Platba omits the optional AM field,
instead of supplying zero or a suggested amount. It includes the payment message
PODPORA ZIMA-CAD. The image is generated locally. Corporate annual prices are
shown separately, excluding VAT: Bronze 10,000, Silver 25,000, Gold 50,000,
Platinum 100,000 CZK, and Main Partner by agreement. Sponsor records are empty
until actual companies supply their details; no example companies are presented
as sponsors. The listing groups actual logos by descending tier.

## Verification

- `www/check.py`: generated assets, five-language coverage, all local references,
  native screenshot provenance, exact public/runtime file inventory, category
  membership, developer details, both support sections and all price rows.
- `build/verification/support-qr-validation.json`: IBAN mod-97, equality with the
  domestic account, absent AM field, and independent ZXing decoding of the actual
  PNG at 328, 216 and 432 pixels. Exact decoded text equals the authored SPAYD.
  No banking transaction was initiated; no bank application's payment UI was
  opened. Reference: <https://qr-platba.cz/pro-vyvojare/specifikace-formatu/>.
- `build/verification/support-web-check.log`: actual headless Edge, five languages,
  dark/light, widths 320/768/1100/1440, correct payment details and tiers, loaded
  QR image, no invented sponsors, JavaScript errors or horizontal overflow.
- `build/verification/guides-web-check.log`: actual headless Edge with the same
  language/theme/width matrix, category-first navigation, global command search,
  empty-search state, category breadcrumbs, canonical Fillet/native links and
  Contact layout. The initial test incorrectly expected the substring
  `filletAction` to return only one command and a model to have only one link;
  the corrected checks accept the actual command matches and the intentional
  thumbnail-plus-action links. No product search behavior was changed for this.
- `zima_work_examples_file_manager_ui`: passed in 20.53 s. Five-language actual
  Qt GUI: exactly six root categories, nine Part groups, links through Modeling
  to Fillet, direct CUBES-FILLETS opening, synchronized native Files, and all
  twelve examples in the existing three example directories.

All GUI/browser checks ran offscreen or headless. No visible application windows
were opened. There is no Linux GUI verification in this record.

The generator hit intermittent Windows EINVAL errors when overwriting existing
HTML files directly. Each changed output now uses a temporary sibling and atomic
replacement, like the existing output manifest, preventing partially rewritten
pages. A complete rebuild and the deterministic-output check passed afterward.
The bowl example preview was updated to the previously verified hidden native
capture; its authored native model was not changed in this website work.

The website was subsequently published on 2026-12-02. All 1,047 changed public
files passed an HTTPS byte/SHA-256 comparison with the prepared manifest, including
the five-language Support and Contact pages and regrouped guides. Evidence:
`build/verification/support-public-check.json`. A verified recoverable copy of
the previous remote files remains outside the repository in the user's private
backup directory. Staging and activation checked remote hashes for concurrent
changes; the only differences from Git HEAD were five reviewed Sheet Metal guide
pages lacking the older bending-table section. Their other content was identical.
Commit/push and the Windows release remain part of the larger active delivery.

## CAD browser home

The factory home is `https://zima-cad.org/0500-support/`. New browser tabs and
the Home action resolve this default to the selected CAD language. An explicitly
configured different address or blank page retains its meaning; opening the
browser automatically on application startup remains a separate preference.
The normal official-site bookmark still points to the main website.

`zima_cpp_portable_settings` passed in 0.63 s, including the five-language home
mapping, explicit custom/blank addresses and existing project/global settings.
Headless Edge verified both neutral website entry routes in all five browser
languages (`build/verification/support-home-redirect.log`). No new UI strings
were introduced. The rebuilt application browser contract subsequently passed
in 6.08 s. The five-language Settings check also verified independent directory/
metadata prototype paths and Cancel restoration. This does not claim a live
payment or an automatically opened remote browser page.

## Gear command guides

Five command guides were added to the existing Gearing group: cylindrical,
internal and straight bevel gears, the cylindrical worm and worm wheel. Each
has procedures and genuine native command/Properties screenshots in all five
languages. The native capture fixture opens and cancels each real dialog,
asserting unchanged document state and zero body calculations. All five language
runs passed; the capture manifest records the 50 new images. A missing minus
glyph in four localized width labels was replaced with the ordinary `-Z` axis
notation and the dialogs were captured again.

The rebuilt site check passed 932 HTML pages, 26,957 local references, language
coverage and the exact public image inventory. A second generation changed zero
files. `zima_cpp_translations_contract` passed in 23.38 s. These checks cover
documentation, translations and private dialog drafts; worm-wheel geometry and
persistence acceptance remains separately recorded in the gear verification.
