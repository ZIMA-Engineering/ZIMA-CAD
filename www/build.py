"""Build the public website and the identical local CAD guide pages."""
from __future__ import annotations

import argparse
import configparser
import hashlib
import html
import io
import json
import re
import runpy
import shutil
import struct
import sys
import time
import uuid
import zipfile
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "www"
sys.path.insert(0, str(ROOT / "build/www-tools"))
try:
    import markdown
    import qrcode
    from qrcode.image.pure import PyPNGImage
except ImportError:
    raise SystemExit("Install build dependencies: python -m pip install -r www/requirements.txt")


def ini(path):
    result = configparser.ConfigParser(interpolation=None)
    result.optionxform = str
    result.read(path, encoding="utf-8-sig")
    return result


def escape(value):
    return html.escape(str(value), quote=True)


def support_payment(sponsorship):
    """Validate the authored account and encode an intentionally amount-free SPAYD."""
    payment = sponsorship["individualPayment"]
    assert set(payment) == {"recipient", "account", "iban", "bic", "message"}
    iban = payment["iban"]
    assert re.fullmatch(r"CZ\d{22}", iban), "Expected a Czech IBAN"
    numeric = ''.join(str(ord(c) - 55) if c.isalpha() else c for c in iban[4:] + iban[:4])
    assert int(numeric) % 97 == 1, "Invalid IBAN checksum"
    account = re.fullmatch(r"(?:(\d{1,6})-)?(\d{1,10})/(\d{4})", payment["account"])
    assert account and iban[4:] == account[3] + (account[1] or "").zfill(6) + account[2].zfill(10), "Domestic account and IBAN differ"
    assert re.fullmatch(r"[A-Z]{6}[A-Z0-9]{2}(?:[A-Z0-9]{3})?", payment["bic"])
    assert sponsorship["currency"] == "CZK"
    assert 0 < len(payment["message"]) <= 60 and '*' not in payment["message"]
    payload = f'SPD*1.0*ACC:{iban}+{payment["bic"]}*CC:CZK*MSG:{payment["message"]}'
    payload.encode("iso-8859-1")
    code = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M, box_size=8, border=4)
    code.add_data(payload)
    code.make(fit=True)
    image = code.make_image(image_factory=PyPNGImage)
    buffer = io.BytesIO()
    image.save(buffer)
    return payload, buffer.getvalue(), len(code.get_matrix()) * 8


COMMAND_GROUPS = (
    "shared", "part-root", "modeling", "surface", "mech", "sheet-metal",
    "sketch", "assembly", "drawing", "fem", "render", "cam",
)
COMMAND_ALIASES = {
    "sketchAction": "featureShortcut3Action",
    "extrusionAction": "featureShortcut4Action",
    "revolutionAction": "featureShortcut5Action",
}
COMMAND_CATALOGS = {
    "modeling": "doc/guides/commands-modeling.json",
    "sketch-fem": "doc/guides/commands-sketch-fem.json",
    "workspaces": "doc/guides/commands-workspaces.json",
}


def load_command_catalogs(docs, languages):
    """Validate authored command content without generating pages or reading images."""
    assert set(languages) == {"cs", "en", "de", "fr", "ru", "pl", "it", "es", "pt", "zh", "ja", "ar", "fa", "he", "tr", "hi"}, "Expected all CAD languages"
    assert dict(docs["CommandCatalogs"]) == COMMAND_CATALOGS, "Unknown command catalog registry"
    commands, slugs = {}, set()
    fields = {"title", "intro", "prerequisites", "steps", "result", "note"}
    for filename in COMMAND_CATALOGS.values():
        source = ROOT / filename
        assert source.is_file(), f"Missing command catalog: {filename}"
        catalog = json.loads(source.read_text(encoding="utf-8"))
        assert isinstance(catalog, dict) and catalog, f"Empty command catalog: {filename}"
        for action, entry in catalog.items():
            assert re.fullmatch(r"[A-Za-z][A-Za-z0-9]*Action", action), f"Invalid command ID: {action}"
            assert action not in commands, f"Duplicate command: {action}"
            assert isinstance(entry, dict), action
            required = {"slug", "group", "sources", "locales"}
            assert required <= set(entry) <= required | {"dialogCapture"}, f"Invalid command fields: {action}"
            slug = entry["slug"]
            assert isinstance(slug, str) and re.fullmatch(r"command-[a-z0-9]+(?:-[a-z0-9]+)*", slug), action
            assert slug not in slugs and slug not in docs["Guides"], f"Duplicate guide slug: {slug}"
            assert entry["group"] in COMMAND_GROUPS, f"Unknown command group: {action}"
            assert isinstance(entry["sources"], list) and entry["sources"], f"Missing evidence paths: {action}"
            for filename in entry["sources"]:
                assert isinstance(filename, str) and filename.strip(), action
                evidence = (ROOT / filename).resolve()
                assert evidence.is_relative_to(ROOT) and evidence.is_file(), f"Missing evidence: {action}: {filename}"
            if "dialogCapture" in entry:
                capture = entry["dialogCapture"]
                assert isinstance(capture, str) and re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", capture), f"Invalid dialog capture: {action}"
            assert isinstance(entry["locales"], dict) and set(entry["locales"]) == set(languages), f"Incomplete command languages: {action}"
            for language, text in entry["locales"].items():
                assert isinstance(text, dict) and set(text) == fields, f"Incomplete command fields: {action}/{language}"
                assert all(isinstance(text[key], str) and text[key].strip() for key in fields - {"steps"}), f"Empty command text: {action}/{language}"
                assert isinstance(text["steps"], list) and 3 <= len(text["steps"]) <= 5, f"Expected 3–5 steps: {action}/{language}"
                assert all(isinstance(step, str) and step.strip() for step in text["steps"]), f"Empty procedure: {action}/{language}"
            commands[action] = entry
            slugs.add(slug)
    mapped = dict(docs["Commands"])
    assert set(mapped) == set(commands) | set(COMMAND_ALIASES), "Command mappings must cover every catalog action and only known aliases"
    for action, slug in mapped.items():
        target = COMMAND_ALIASES.get(action, action)
        assert slug == commands[target]["slug"], f"Incorrect command mapping: {action}"
    return commands


def load_navigation(docs, languages):
    source = (ROOT / docs["Navigation"]["Catalog"]).resolve()
    assert source.is_relative_to(ROOT / "doc/guides") and source.is_file()
    sections = json.loads(source.read_text(encoding="utf-8"))["sections"]
    assert [s["id"] for s in sections] == ["program", "file-manager", "part", "assembly", "drawings", "work-examples"]
    nodes, guide_owners, group_owners = {}, {}, {}

    def visit(node, parent=""):
        assert re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", node["directory"])
        path = parent + "/" + node["directory"] if parent else node["directory"]
        assert path not in nodes
        nodes[path] = node
        node["path"], node["parent"] = path, parent
        if "locales" in node:
            assert set(node["locales"]) == set(languages)
            for locale in node["locales"].values():
                assert set(locale) == {"title", "intro"} and all(v.strip() for v in locale.values())
        else:
            assert node["id"] in COMMAND_GROUPS
        for guide in node["guides"]:
            assert guide in docs["Guides"] and guide not in guide_owners
            guide_owners[guide] = path
        for group in node["groups"]:
            assert group in COMMAND_GROUPS and group not in group_owners
            group_owners[group] = path
        for child in node["children"]:
            visit(child, path)
    for section in sections:
        visit(section)
    assert set(guide_owners) == set(docs["Guides"]), "Every overview needs one guide category"
    assert set(group_owners) == set(COMMAND_GROUPS), "Every command group needs one guide category"
    return sections, nodes, guide_owners, group_owners


def build(check=False):
    started = time.perf_counter()
    config = ini(WEB / "0000-index/metadata.ini")
    docs = ini(WEB / "0300-documentation/0000-index/metadata.ini")
    localization = ini(ROOT / "config/localization/metadata.ini")
    languages = dict(localization["Languages"])
    default = localization["Localization"]["DefaultLanguage"]
    translations = json.loads((WEB / "_source/translations.json").read_text(encoding="utf-8"))
    assert set(translations) == set(languages), "Website languages must match CAD"
    keys = set(translations["en"])
    for language, catalog in translations.items():
        assert set(catalog) == keys, f"Incomplete catalog: {language}"
        assert all(isinstance(value, str) and value.strip() for value in catalog.values())
    guides = dict(docs["Guides"])
    examples = runpy.run_path(str(ROOT / "tools/build-work-examples.py"))
    commands = load_command_catalogs(docs, languages)
    guide_sections, guide_nodes, guide_owners, group_owners = load_navigation(docs, languages)
    links = dict(config["Links"])
    canonical = config["Website"]["Canonical"].rstrip("/")
    contact_email = config["Website"]["ContactEmail"]
    developer = dict(config["Developer"])
    assert set(developer) == {"Name", "Brand", "Website", "Address", "Country", "BusinessId", "TaxId", "Registry"}
    assert all(value.strip() for value in developer.values()) and developer["Country"] == "CZ"
    for url in [canonical, *links.values(), developer["Website"], developer["Registry"]]:
        assert urlsplit(url).scheme == "https", "Public links must use HTTPS"
    sponsorship = json.loads((WEB / "_source/sponsorship.json").read_text(encoding="utf-8"))
    payment_payload, payment_png, payment_size = support_payment(sponsorship)
    assert sponsorship["currency"] == "CZK"
    tiers = {tier["id"]: tier for tier in sponsorship["tiers"]}
    assert list(tiers) == ["main", "platinum", "gold", "silver", "bronze"]
    assert len(tiers) == len(sponsorship["tiers"])
    for tier in tiers.values():
        if tier["id"] == "main":
            assert tier["annualAmount"] is None
        else:
            assert type(tier["annualAmount"]) is int and tier["annualAmount"] > 0
    sponsor_names = set()
    for sponsor in sponsorship["sponsors"]:
        assert set(sponsor) == {"name", "tier", "website", "logo"}
        assert sponsor["name"].strip() and sponsor["name"].casefold() not in sponsor_names
        sponsor_names.add(sponsor["name"].casefold())
        assert sponsor["tier"] in tiers and urlsplit(sponsor["website"]).scheme == "https"
        logo = (WEB / sponsor["logo"]).resolve()
        assert logo.is_relative_to((WEB / "0500-support/logos").resolve()) and logo.is_file()
        assert logo.suffix.lower() in {".svg", ".png", ".jpg", ".webp"}
    annotations_path = ROOT / "doc/guides/annotations.json"
    annotations = json.loads(annotations_path.read_text(encoding="utf-8")) if annotations_path.exists() else {}
    assert set(annotations) == set(guides), "Each guide needs screenshot annotations"
    guide_sources, annotation_text = {}, {"en": annotations}
    for language in languages:
        if language != "en":
            annotation_text[language] = json.loads((annotations_path.parent / language / "annotations.json").read_text(encoding="utf-8"))
        assert set(annotation_text[language]) == set(guides), f"Incomplete guide annotations: {language}"
        guide_sources[language] = {}
        for slug, filename in guides.items():
            english = ROOT / filename
            source = english if language == "en" else english.parent / language / english.name
            assert source.is_file() and source.read_text(encoding="utf-8").strip(), f"Missing guide translation: {language}/{slug}"
            guide_sources[language][slug] = source
            text = annotation_text[language][slug]
            assert isinstance(text["alt"], str) and text["alt"].strip(), f"Missing image description: {language}/{slug}"
            assert len(text["markers"]) == len(annotations[slug]["markers"]), f"Incomplete markers: {language}/{slug}"
            for marker in text["markers"]:
                assert all(isinstance(marker[key], str) and marker[key].strip() for key in ("title", "body")), f"Empty marker: {language}/{slug}"
    images = sorted((WEB / config["Website"]["Gallery"]).glob("*"), key=lambda p: p.name.casefold())
    images = [path for path in images if path.suffix.lower() in {".png", ".jpg", ".jpeg", ".webp", ".mp4", ".webm"} and path.is_file() and ".poster." not in path.name]
    assert len({p.name.casefold() for p in images}) == len(images), "Gallery filename collision"
    first_image = config.get("Website", "GalleryFirst", fallback="")
    if first_image:
        assert any(path.name == first_image for path in images), "Missing first gallery image"
        images.sort(key=lambda path: path.name != first_image)
    videos = [path for path in images if path.suffix.lower() in {".mp4", ".webm"}]
    for name, key in config.items("Videos") if config.has_section("Videos") else ():
        file = WEB / "0250-videos/media" / name
        assert name == Path(name).name and file.suffix.lower() in {".mp4", ".webm"} and file.is_file()
        assert not file.is_symlink() and file.resolve().is_relative_to(WEB)
        assert all(translations[lang][key].strip() for lang in languages)
        videos.append(file)
    outputs = {}

    def put(path, content):
        data = content.encode("utf-8") if isinstance(content, str) else content
        if Path(path).suffix in {".html", ".css", ".js", ".svg", ".ini", ".txt", ".xml"}:
            data = data.replace(b"\r\n", b"\n")
        outputs[str(path).replace("\\", "/")] = data

    def local(path, page):
        import posixpath
        return quote(posixpath.relpath(str(path), str(Path(page).parent).replace("\\", "/")), safe="/-_.")

    routes = {"home": "0000-index", "contract": "0100-social-contract/0000-index", "gallery": "0200-gallery/0000-index", "videos": "0250-videos/0000-index", "guides": "0300-documentation/0000-index", "support": "0500-support/0000-index", "contact": "0600-contact/0000-index", "download": "0400-download/0000-index"}

    def route(section, lang):
        return f"{routes[section]}/index_{lang}.html"

    def guide_route(slug, lang):
        return f"0300-documentation/{slug}/0000-index/index_{lang}.html"

    put("favicon.ico", (ROOT / "cpp/app/windows/app-icon.ico").read_bytes())
    for name in ("site.css", "site.js", "language.js"):
        put("0000-index/assets/" + name, (WEB / "_source" / name).read_bytes())
    for name in ("lockup-dark.svg", "lockup-light.svg", "wordmark-dark.svg", "wordmark-light.svg", "app-icon.svg"):
        put("0000-index/assets/" + name, (ROOT / "resources/branding" / name).read_bytes())
    posters = {}
    for video in videos:
        poster = WEB / "0250-videos/media" / (video.stem + ".poster.webp")
        if poster.is_file():
            assert not poster.is_symlink() and poster.resolve().is_relative_to(WEB)
            posters[video] = poster.relative_to(WEB).as_posix()
            put(posters[video], poster.read_bytes())
    for path in dict.fromkeys(images + videos):
        put(path.relative_to(WEB).as_posix(), path.read_bytes())
    for language in languages:
        for entry in annotations.values():
            relative = language + "/" + entry["image"]
            source = (ROOT / "doc/guides/images" / relative).resolve()
            assert source.is_relative_to(ROOT / "doc/guides/images") and source.is_file(), f"Missing localized screenshot: {relative}"
            put("0300-documentation/images/" + relative, source.read_bytes())

    # Every command uses an authentic native button capture in the page's own
    # language. Optional Properties captures are shared by their actual case ID.
    command_image_sizes = {}
    for language in languages:
        relatives = {f"commands/{language}/{action}.png" for action in commands}
        relatives.update(f"dialogs/{language}/{entry['dialogCapture']}.png"
                         for entry in commands.values() if "dialogCapture" in entry)
        for relative in sorted(relatives):
            source = ROOT / "doc/guides/images" / relative
            assert source.is_file(), f"Missing native command screenshot: {relative}"
            data = source.read_bytes()
            assert len(data) >= 24 and data[:16] == b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR", f"Invalid PNG screenshot: {relative}"
            width, height = struct.unpack(">II", data[16:24])
            assert width and height, f"Empty PNG screenshot: {relative}"
            command_image_sizes[relative] = (width, height)
            put("0300-documentation/images/" + relative, data)

    def metadata(labels, identity):
        return "[Directory]\nVersion=3\nKind=directory\nId=" + str(uuid.uuid5(uuid.NAMESPACE_URL, canonical + "/" + identity)) + "\n" + "".join(f"Label\\{lang}={label}\n" for lang, label in labels.items())

    for section in ("contract", "gallery", "videos", "download", "support", "contact"):
        put(routes[section] + "/metadata.ini", metadata({lang: translations[lang][section] for lang in languages}, section))

    for sponsor in sponsorship["sponsors"]:
        put(sponsor["logo"], (WEB / sponsor["logo"]).read_bytes())
    payment_image_path = "0500-support/0000-index/support-payment.png"
    put(payment_image_path, payment_png)

    def asset(name, page):
        path = "0000-index/assets/" + name
        version = hashlib.sha256(outputs[path]).hexdigest()[:16]
        return local(path, page) + "?v=" + version

    def shell(page, language, title, content, active="", article=False):
        t = translations[language]
        navigation = "".join(f'<a href="{local(route(key, language), page)}"' + (' aria-current="page"' if key == active else '') + f'>{escape(t[key])}</a>' for key in routes)
        language_links = "".join(f'<a lang="{lang}" hreflang="{lang}" href="{escape(Path(page).name.replace("index_" + language, "index_" + lang))}"' + (' aria-current="true"' if lang == language else '') + f'>{escape(name)}</a>' for lang, name in languages.items())
        alternates = "".join(f'<link rel="alternate" hreflang="{lang}" href="{canonical}/{page.replace("index_" + language, "index_" + lang)}">' for lang in languages)
        return f'''<!doctype html>
<html lang="{language}"{' dir="rtl"' if language in ('ar', 'fa', 'he') else ''} data-theme="dark"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>{escape(title)} · ZIMA-CAD</title><meta name="description" content="{escape(t['contractPledge'] if active == 'contract' else t['intro'])}"><meta name="color-scheme" content="dark light">
<link rel="canonical" href="{canonical}/{page}">{alternates}<link rel="icon" href="{asset('app-icon.svg', page)}" type="image/svg+xml">
<link rel="stylesheet" href="{asset('site.css', page)}"><script defer src="{asset('site.js', page)}"></script></head>
<body><a class="skip" href="#content">{escape(t['skip'])}</a>
<header class="site-header"><div class="header-inner"><a class="brand" href="{local(route('home', language), page)}" aria-label="ZIMA-CAD"><img class="logo-dark" src="{asset('lockup-dark.svg', page)}" alt="" width="3606" height="524"><img class="logo-light" src="{asset('lockup-light.svg', page)}" alt="" width="3606" height="524"></a>
<button class="menu-toggle" aria-expanded="false" aria-controls="main-nav" aria-label="{escape(t['menu'])}">☰</button><nav id="main-nav" aria-label="{escape(t['menu'])}">{navigation}</nav>
<div class="header-tools"><button class="theme-toggle" aria-label="{escape(t['theme'])}" title="{escape(t['theme'])}">◐</button><details class="languages"><summary aria-label="{escape(t['language'])}"><span aria-hidden="true">◎</span> {language.upper()}<span class="chevron"></span></summary><div>{language_links}</div></details></div></div></header>
<main id="content"{' class="guide-page"' if article else ''}>{content}</main>
<footer><div><a class="footer-brand" href="{local(route('home', language), page)}">ZIMA-CAD</a><span>{escape(t['footer'])}</span></div><div class="socials"><a href="{links['Facebook']}" rel="noopener">Facebook</a><a href="{links['Repository']}" rel="noopener">GitHub</a></div>
<section class="footer-developer" aria-label="{escape(t['developer'])}"><p><span>{escape(t['developedBy'])}</span> <strong>{escape(developer['Name'])}</strong> · <a href="{escape(developer['Website'])}">{escape(developer['Brand'])}</a></p><dl><div><dt>{escape(t['registeredOffice'])}</dt><dd>{escape(developer['Address'])}, {escape(t['czechRepublic'])}</dd></div><div><dt>{escape(t['businessId'])}</dt><dd><a href="{escape(developer['Registry'])}">{escape(developer['BusinessId'])}</a></dd></div><div><dt>{escape(t['taxId'])}</dt><dd>{escape(developer['TaxId'])}</dd></div></dl></section>
<p class="footer-contact"><a href="{local(route('contact', language), page)}">{escape(t['contact'])}</a><a href="mailto:{escape(contact_email)}">{escape(contact_email)}</a></p><small>© 2026 {escape(developer['Brand'])} · GPL-3.0-or-later</small>{'<small class="translation-notice">' + escape(t["translationNotice"]) + '</small>' if language in ("es","pt","zh","ja","ar","fa","he","tr","hi") else ''}</footer>
<dialog class="lightbox" aria-label="{escape(t['fullscreen'])}" data-actual-size="false"><div class="lightbox-toolbar"><button type="button" class="lightbox-zoom" aria-controls="lightbox-image-viewport" data-actual="{escape(t['actualSize'])}" data-fit="{escape(t['fitImage'])}">{escape(t['actualSize'])}</button><button type="button" class="lightbox-close" aria-label="{escape(t['close'])}" autofocus>×</button></div><div class="lightbox-viewport" id="lightbox-image-viewport" role="region" tabindex="0" aria-label="{escape(t['imageViewport'])}"><img alt=""></div><p></p></dialog></body></html>'''

    def caption(path, t):
        return t.get(config.get("GalleryCaptions", path.name, fallback=""), path.stem.replace("-", " ").replace("_", " "))

    def support_content(page, lang):
        t = translations[lang]
        contact = "mailto:" + contact_email
        payment = sponsorship["individualPayment"]
        iban = ' '.join(payment["iban"][i:i+4] for i in range(0, len(payment["iban"]), 4))
        payment_details = ''.join(f'<div><dt>{escape(label)}</dt><dd>{escape(value)}</dd></div>' for label, value in [
            (t["paymentRecipient"], payment["recipient"]), (t["paymentAccount"], payment["account"]),
            ("IBAN", iban), ("BIC / SWIFT", payment["bic"]), (t["paymentCurrency"], sponsorship["currency"])])
        rows = []
        for tier in reversed(list(tiers.values())):
            amount = tier["annualAmount"]
            price = t["individualAgreement"] if amount is None else format(amount, ",").replace(",", "\u00a0") + (" Kč" if lang == "cs" else " CZK")
            rows.append(f'<tr><th scope="row">{escape(t["sponsorTier_" + tier["id"]])}</th><td>{escape(price)}</td></tr>')
        sponsor_groups = []
        for tier in tiers:
            sponsors = [s for s in sponsorship["sponsors"] if s["tier"] == tier]
            if not sponsors:
                continue
            cards = ''.join(f'<a class="sponsor-logo" href="{escape(s["website"])}"><img src="{local(s["logo"], page)}" alt="{escape(s["name"])}" loading="lazy"><span>{escape(s["name"])}</span></a>' for s in sponsors)
            sponsor_groups.append(f'<section class="sponsor-level sponsor-level-{tier}" aria-labelledby="sponsors-{tier}"><h3 id="sponsors-{tier}">{escape(t["sponsorTier_" + tier])}</h3><div class="sponsor-logos">{cards}</div></section>')
        sponsor_list = ''.join(sponsor_groups) or f'<p class="sponsors-invitation">{escape(t["sponsorsInvitation"])} <a href="{escape(contact)}">{escape(t["contactUs"])}</a></p>'
        return f'''<section class="page-intro"><p class="eyebrow">ZIMA-CAD</p><h1>{escape(t["supportTitle"])}</h1><p>{escape(t["supportIntro"])}</p></section>
<div class="support-page"><div class="support-options">
<section class="support-card" aria-labelledby="individual-support"><h2 id="individual-support">{escape(t["individualSupport"])}</h2><p>{escape(t["individualSupportText"])}</p><figure class="payment-qr"><img src="{local(payment_image_path, page)}" alt="{escape(t["paymentQrAlt"])}" width="{payment_size}" height="{payment_size}"><figcaption>{escape(t["individualSupportAmount"])}</figcaption></figure><p>{escape(t["paymentScan"])}</p><dl class="payment-details">{payment_details}</dl><a class="payment-download" href="{local(payment_image_path, page)}" download="ZIMA-CAD-QR.png">{escape(t["paymentDownload"])}</a></section>
<section class="support-card" aria-labelledby="corporate-sponsorship"><h2 id="corporate-sponsorship">{escape(t["corporateSponsorship"])}</h2><svg class="support-symbol" width="56" height="56" viewBox="0 0 48 48" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M8 40h32M12 40V10a2 2 0 0 1 2-2h13a2 2 0 0 1 2 2v30M29 17h6a2 2 0 0 1 2 2v21M18 15h5m-5 7h5m-5 7h5m-4 11v-5h4v5"/></svg><p>{escape(t["corporateSponsorshipText"])}</p><a class="button secondary" href="{escape(contact)}">{escape(t["contactUs"])}</a></section></div>
<section class="sponsorship-levels" aria-labelledby="sponsorship-levels"><h2 id="sponsorship-levels">{escape(t["sponsorshipLevels"])}</h2><table><thead><tr><th scope="col">{escape(t["sponsorshipLevel"])}</th><th scope="col">{escape(t["sponsorshipAnnualPrice"])}</th></tr></thead><tbody>{''.join(rows)}</tbody></table><p>{escape(t["sponsorshipVisibility"])}</p></section>
<section class="our-sponsors" aria-labelledby="our-sponsors"><h2 id="our-sponsors">{escape(t["ourSponsors"])}</h2>{sponsor_list}</section></div>'''

    def video_card(path, page, t):
        title = escape(t[config['Videos'][path.name]] if path.parent.name == 'media' else caption(path, t))
        src = local(path.relative_to(WEB).as_posix(), page)
        preview = (f'poster="{local(posters[path], page)}" preload="none"'
                   if path in posters else 'preload="metadata"')
        return (f'<figure class="gallery-item"><video class="media-video" src="{src}" playsinline controls '
                f'{preview} aria-label="{title}"></video><figcaption>{title}</figcaption></figure>')

    def picture(path, page, t, eager=False):
        if path.suffix.lower() in {".mp4", ".webm"}:
            return f'<video class="media-video" src="{local(path.relative_to(WEB).as_posix(), page)}" muted playsinline loop controls preload="metadata" aria-label="{escape(caption(path,t))}"></video>'
        return f'<img src="{local(path.relative_to(WEB).as_posix(), page)}" alt="{escape(caption(path, t))}" loading="{"eager" if eager else "lazy"}" decoding="async">'

    def native_image(relative, page, lang, alt, eager=False):
        width, height = command_image_sizes[relative]
        return (f'<img src="{local("0300-documentation/images/" + relative, page)}"'
                f' alt="{escape(alt)}" width="{width}" height="{height}" data-native-ui-lang="{lang}"'
                f' loading="{"eager" if eager else "lazy"}" decoding="async">')

    def group_name(group, t):
        return t["commandGroup_" + group.replace("-", "_")]

    def category_text(node, lang):
        if "locales" in node:
            return node["locales"][lang]
        return {"title": group_name(node["id"], translations[lang]), "intro": ""}

    def category_cards(nodes, page, lang):
        cards = []
        for node in nodes:
            text = category_text(node, lang)
            intro = f'<p>{escape(text["intro"])}</p>' if text["intro"] else ""
            cards.append(f'<a class="guide-category" href="{local(guide_route(node["path"], lang), page)}"><h2>{escape(text["title"])}</h2>{intro}<span>{escape(translations[lang]["read"])}</span></a>')
        return '<div class="guide-category-grid">' + ''.join(cards) + '</div>'

    def guide_breadcrumbs(path, page, lang):
        parents = []
        while path:
            node = guide_nodes[path]
            parents.append(f'<a href="{local(guide_route(path, lang), page)}">{escape(category_text(node, lang)["title"])}</a>')
            path = node["parent"]
        root_link = f'<a href="{local(route("guides", lang), page)}">{escape(translations[lang]["guides"])}</a>'
        return '<nav class="guide-breadcrumbs" aria-label="' + escape(translations[lang]["guides"]) + '">' + '<span aria-hidden="true"> / </span>'.join([root_link, *reversed(parents)]) + '</nav>'

    def node_contents(node):
        slugs, groups = list(node["guides"]), list(node["groups"])
        for child in node["children"]:
            child_slugs, child_groups = node_contents(child)
            slugs.extend(child_slugs)
            groups.extend(child_groups)
        return slugs, groups

    def tiles(page, lang, slugs, include_examples):
        t = translations[lang]
        items = []
        name = examples["CONTENT"][lang]["root"]
        example_page = f"0300-documentation/work-examples/0000-index/index_{lang}.html"
        if include_examples:
            items.append(f'<a class="guide-tile" data-search="{escape(name)}" href="{local(example_page, page)}"><img src="{local("0300-documentation/work-examples/01-FAN/02-fan.png", page)}" alt="" loading="lazy"><span><strong>{escape(name)}</strong><small>{escape(t["read"])}</small></span></a>')
        for slug in slugs:
            name = t[slug.replace("-", "_")]
            thumb = ""
            if slug in annotations:
                thumb = f'<img src="{local("0300-documentation/images/" + lang + "/" + annotations[slug]["image"], page)}" alt="" loading="lazy">'
            items.append(f'<a class="guide-tile" data-search="{escape(name + " " + slug)}" href="{local(guide_route(slug, lang), page)}">{thumb}<span><strong>{escape(name)}</strong><small>{escape(t["read"])}</small></span></a>')
        return '<div class="guide-grid">' + "".join(items) + '</div>'

    def guide_index(page, lang, slugs=None, groups=None, include_examples=True):
        t = translations[lang]
        slugs = list(guides) if slugs is None else slugs
        groups = list(COMMAND_GROUPS) if groups is None else groups
        filters = [("all", t["allGuides"])]
        if slugs or include_examples:
            filters.append(("overview", t["overviewGuides"]))
        filters.extend((group, group_name(group, t)) for group in groups)
        controls = '<div class="guide-filters" role="group" aria-label="' + escape(t["filterGuides"]) + '">'
        controls += ''.join(f'<button type="button" data-guide-filter="{group}" aria-pressed="{"true" if group == "all" else "false"}">{escape(label)}</button>' for group, label in filters)
        controls += '</div>'
        total = len(slugs) + sum(entry["group"] in groups for entry in commands.values()) + int(include_examples)
        controls += f'<p class="guide-result-count" id="guide-result-count" role="status" aria-live="polite" data-template="{escape(t["guideCount"])}">{escape(t["guideCount"].replace("{count}", str(total)))}</p>'
        sections = [f'<section class="guide-group" data-guide-group="overview"><h2>{escape(t["overviewGuides"])}</h2>{tiles(page, lang, slugs, include_examples)}</section>'] if slugs or include_examples else []
        for group in groups:
            items = []
            entries = [(action, entry) for action, entry in commands.items() if entry["group"] == group]
            for action, entry in sorted(entries, key=lambda item: item[1]["locales"][lang]["title"].casefold()):
                text = entry["locales"][lang]
                search = ' '.join([text["title"], group_name(group, t), text["intro"], text["prerequisites"], *text["steps"], text["result"], text["note"], action])
                image = native_image(f"commands/{lang}/{action}.png", page, lang, "")
                items.append(f'<a class="guide-tile command-tile" data-search="{escape(search)}" href="{local(guide_route(entry["slug"], lang), page)}"><div class="command-tile-image">{image}</div><span><strong>{escape(text["title"])}</strong><span>{escape(text["intro"])}</span><small>{escape(t["read"])}</small></span></a>')
            sections.append(f'<section class="guide-group" data-guide-group="{group}"><h2>{escape(group_name(group, t))}</h2><div class="command-grid">{"".join(items)}</div></section>')
        return controls + ''.join(sections)

    def command_content(action, entry, page, lang):
        t, text = translations[lang], entry["locales"][lang]
        image = native_image(f"commands/{lang}/{action}.png", page, lang, t["nativeCommand"] + ': ' + text["title"], True)
        dialog = ""
        if "dialogCapture" in entry:
            shot = native_image(f"dialogs/{lang}/{entry['dialogCapture']}.png", page, lang, t["commandDialog"] + ': ' + text["title"])
            dialog = f'<section class="command-dialog" aria-labelledby="command-dialog"><h2 id="command-dialog">{escape(t["commandDialog"])}</h2><figure><button class="image-open" aria-label="{escape(t["fullscreen"])}">{shot}</button></figure></section>'
        steps = ''.join(f'<li>{escape(step)}</li>' for step in text["steps"])
        models = ''.join(examples["model_card"](stem, lang, (WEB / page).parent)
                         for stem in examples["COMMANDS"].get("commands", {}).get(action, []))
        return f'''<div class="guide-heading">{guide_breadcrumbs(group_owners[entry["group"]], page, lang)}<p class="command-group-label">{escape(group_name(entry["group"], t))}</p><h1>{escape(text["title"])}</h1></div>
<article class="guide-copy command-guide" lang="{lang}" data-command="{action}">
<p class="command-intro">{escape(text["intro"])}</p>
<div class="command-layout"><aside class="command-context" aria-labelledby="command-button">
<h2 id="command-button">{escape(t["nativeCommand"])}</h2><figure class="native-command"><button class="image-open" aria-label="{escape(t["fullscreen"])}">{image}</button></figure>
<section aria-labelledby="command-prerequisites"><h2 id="command-prerequisites">{escape(t["prerequisites"])}</h2><p>{escape(text["prerequisites"])}</p></section></aside>
<div class="command-procedure"><section aria-labelledby="command-steps"><h2 id="command-steps">{escape(t["steps"])}</h2><ol class="procedure-steps">{steps}</ol></section>
<section class="command-result" aria-labelledby="command-result"><h2 id="command-result">{escape(t["result"])}</h2><p>{escape(text["result"])}</p></section>
<section class="command-note" aria-labelledby="command-note"><h2 id="command-note">{escape(t["note"])}</h2><p>{escape(text["note"])}</p></section></div></div>{dialog}{models}</article>'''

    # Only explicitly selected documentation is published. Relative source links
    # remain links to the repository rather than copying internal project data.
    def render_markdown(source, page):
        text = source.read_text(encoding="utf-8")
        def rewrite(match):
            label, target = match.group(1), match.group(2)
            parsed = urlsplit(target)
            if parsed.scheme or target.startswith("#"):
                return match.group(0)
            resolved = (source.parent / unquote(parsed.path)).resolve()
            if not resolved.is_relative_to(ROOT):
                raise ValueError("Documentation link outside repository")
            if match.start() > 0 and text[match.start() - 1] == "!":
                image_root = ROOT / "doc/guides/images"
                assert resolved.is_relative_to(image_root) and resolved.is_file(), f"Missing guide image: {target}"
                assert resolved.suffix.lower() == ".png", f"Unsupported guide image: {target}"
                data = resolved.read_bytes()
                assert data.startswith(b"\x89PNG\r\n\x1a\n"), f"Invalid guide PNG: {target}"
                output = "0300-documentation/images/" + resolved.relative_to(image_root).as_posix()
                put(output, data)
                return f'[{label}]({local(output, page)})'
            for slug, guide_source in guide_sources[lang].items():
                if resolved == guide_source.resolve():
                    url = local(guide_route(slug, lang), page)
                    break
            else:
                url = links['Repository'] + "/blob/" + quote(config['Website']['SourceRef'], safe="/") + "/" + quote(resolved.relative_to(ROOT).as_posix(), safe="/")
            if parsed.fragment:
                url += "#" + parsed.fragment
            return f'[{label}]({url})'
        text = re.sub(r"\[([^\]]+)\]\(([^\s)]+)\)", rewrite, text)
        return markdown.markdown(text, extensions=["tables", "fenced_code", "toc"])

    for lang in languages:
        t = translations[lang]
        page = route("home", lang)
        def media(path, eager=False):
            content = picture(path, page, t, eager)
            if path.suffix.lower() in {".mp4", ".webm"}:
                return content
            return f'<button class="image-open" aria-label="{escape(t["fullscreen"])}">{content}</button>'
        slides = "".join(f'<figure class="slide"{" hidden" if i else ""}>{media(path, i == 0)}<figcaption>{escape(caption(path, t))}</figcaption></figure>' for i, path in enumerate(images))
        if not images:
            slides = f'<div class="gallery-empty">{escape(t["empty"])}</div>'
        dots = "".join(f'<button class="slide-dot" aria-label="{escape(caption(path, t))}" aria-pressed="{"true" if not i else "false"}"></button>' for i, path in enumerate(images))
        controls = f'<div class="slideshow-controls"><button class="slide-prev" aria-label="{escape(t["previous"])}">‹</button><div class="slide-dots">{dots}</div><button class="slide-next" aria-label="{escape(t["next"])}">›</button><button class="slide-pause" data-play="{escape(t["play"])}" data-pause="{escape(t["pause"])}" aria-label="{escape(t["pause"])}">Ⅱ</button></div>' if len(images) > 1 else ""
        capability = "".join(f'<a href="{local(guide_route(slug, lang), page)}"><span class="cap-icon" aria-hidden="true">{symbol}</span>{escape(t[key])}</a>' for key, slug, symbol in [("modeling","feature","◇"),("sheet","sheet-metal","⌁"),("drawing","drawings","▤"),("fem","fem","▦"),("cam","cam","⌖"),("render","render","◉")])
        headline = (
            '<span class="product-name" aria-label="ZIMA-CAD">'
            f'<img class="logo-dark" src="{asset("wordmark-dark.svg", page)}" alt="" width="1632" height="224">'
            f'<img class="logo-light" src="{asset("wordmark-light.svg", page)}" alt="" width="1632" height="224"></span>'
            f'<span class="professional motto">{escape(t["motto"])}</span>')
        content = f'''<section class="hero"><div class="hero-copy"><h1>{headline}</h1><p class="lead">{escape(t['intro'])}</p><ul class="benefits">{"".join("<li>" + escape(t["benefit" + str(i)]) + "</li>" for i in range(1,6))}</ul><div class="hero-actions"><a class="button primary" href="{local(route('download',lang),page)}">{escape(t['get'])}</a><a class="button secondary" href="{local(route('videos',lang),page)}"><span aria-hidden="true">▷</span>{escape(t['videos'])}</a></div><p class="hero-note">Open Source · C++ · Qt · OpenCASCADE</p></div><div class="showcase" data-interval="{int(config['Website']['SlideInterval'])}"><div class="slides">{slides}</div>{controls}</div></section><nav class="capabilities" aria-label="{escape(t['guides'])}">{capability}</nav><section class="home-links"><a href="{local(route('gallery',lang),page)}"><h2>{escape(t['gallery'])}</h2><p>{escape(t['galleryText'])}</p><span>{escape(t['explore'])}</span></a><a href="{local(route('guides',lang),page)}"><h2>{escape(t['guides'])}</h2><p>{escape(t['guidesText'])}</p><span>{escape(t['allGuides'])}</span></a></section>'''
        put(page, shell(page, lang, "ZIMA-CAD", content, "home"))
        page = route("contract", lang)
        content = f'''<article class="social-contract">
<h1>{escape(t["contractTitle"])}</h1>
<p>{escape(t["contractIntro"])}</p>
<p class="pledge"><strong>{escape(t["contractPledge"])}</strong> {escape(t["contractLicense"])}</p>
<p>{escape(t["contractRights"])}</p>
<p>{escape(t["contractFuture"])}</p>
<p class="signature"><em>{escape(t["contractClosing"])}</em><strong>Vladimír Zima</strong>{escape(t["contractAuthor"])}</p>
<div class="contract-links"><a href="{escape(links['Repository'])}">{escape(t["source"])}</a><a href="{escape(links['Repository'])}/blob/main/LICENSE">GNU GPL-3.0-or-later</a></div>
</article>'''
        put(page, shell(page, lang, t["contract"], content, "contract"))
        page = route("videos", lang)
        cards = "".join(video_card(path, page, t) for path in videos)
        intro = f'<section class="page-intro"><p class="eyebrow">ZIMA-CAD</p><h1>{escape(t["videos"])}</h1><p>{escape(t["videosIntro"])}</p></section>'
        put(page, shell(page, lang, t["videos"], intro + f'<section class="gallery-grid">{cards or escape(t["empty"])}</section>', "videos"))
        page = route("gallery", lang)
        figures = "".join(f'<figure class="gallery-item">{media(path)}<figcaption>{escape(caption(path,t))}</figcaption></figure>' for path in images)
        put(page, shell(page, lang, t['gallery'], f'<section class="page-intro"><p class="eyebrow">ZIMA-CAD</p><h1>{escape(t["galleryTitle"])}</h1><p>{escape(t["galleryText"])}</p></section><section class="gallery-grid">{figures or escape(t["empty"])}</section>', "gallery"))
        page = route("guides", lang)
        put(page, shell(page, lang, t['guides'], f'<section class="page-intro"><p class="eyebrow">ZIMA-CAD / {escape(t["guides"])}</p><h1>{escape(t["guidesTitle"])}</h1><p>{escape(t["guidesText"])}</p><label class="search"><span aria-hidden="true">⌕</span><input type="search" id="guide-search" placeholder="{escape(t["search"])}" aria-label="{escape(t["search"])}"></label></section>{category_cards(guide_sections,page,lang)}<div class="guide-search-results" data-search-only hidden>{guide_index(page,lang)}<p id="no-results" hidden>{escape(t["noResults"])}</p></div>', "guides"))
        for path, node in guide_nodes.items():
            if node["id"] == "work-examples":
                continue  # The examples generator owns this existing canonical directory.
            page = guide_route(path, lang)
            text = category_text(node, lang)
            slugs, groups = node_contents(node)
            search = f'<label class="search"><span aria-hidden="true">⌕</span><input type="search" id="guide-search" placeholder="{escape(t["search"])}" aria-label="{escape(t["search"])}"></label>' if slugs or groups else ""
            index = guide_index(page, lang, slugs, groups, False) + f'<p id="no-results" hidden>{escape(t["noResults"])}</p>' if slugs or groups else ""
            if node["children"]:
                index = category_cards(node["children"], page, lang) + '<div class="guide-search-results" data-search-only hidden>' + index + '</div>'
            intro = f'<section class="page-intro">{guide_breadcrumbs(node["parent"],page,lang)}<h1>{escape(text["title"])}</h1><p>{escape(text["intro"])}</p>{search}</section>'
            put(page, shell(page, lang, text["title"], intro + index, "guides"))
            put(f'0300-documentation/{path}/0000-index/metadata.ini', metadata({l:category_text(node,l)["title"] for l in languages}, path))
            put(f'0300-documentation/{path}/0000-index/filters.ini', '[Filters]\nInheritGlobal=true\nHide=0000-index\n')
        for slug, filename in guides.items():
            page = guide_route(slug, lang)
            name = t[slug.replace("-", "_")]
            visual = ""
            if slug in annotations:
                info = annotations[slug]
                translated = annotation_text[lang][slug]
                markers, descriptions = [], []
                for index, (position, marker) in enumerate(zip(info['markers'], translated['markers'], strict=True), 1):
                    x, y = float(marker.get('x', position['x'])), float(marker.get('y', position['y']))
                    assert 0 <= x <= 100 and 0 <= y <= 100
                    markers.append(f'<button class="hotspot" style="left:{x}%;top:{y}%" data-marker="{index}" aria-controls="marker-{index}" aria-label="{escape(marker["title"])}" aria-pressed="false"><span>{index}</span></button>')
                    descriptions.append(f'<li id="marker-{index}"><button data-marker="{index}" aria-pressed="false"><span class="step-number">{index}</span><span><strong>{escape(marker["title"])}</strong><span>{escape(marker["body"])}</span></span></button></li>')
                image_url = local("0300-documentation/images/" + lang + "/" + info['image'], page)
                visual = f'<section class="visual-guide" lang="{lang}"><h2>{escape(t["visual"])}</h2><div class="annotated-image"><button class="image-open" aria-label="{escape(t["fullscreen"])}"><img src="{image_url}" alt="{escape(translated["alt"])}"></button>{"".join(markers)}</div><ol class="marker-list">{"".join(descriptions)}</ol></section>'
            article = render_markdown(guide_sources[lang][slug], page)
            content = f'<div class="guide-heading">{guide_breadcrumbs(guide_owners[slug],page,lang)}<h1>{escape(name)}</h1><p class="language-note">{escape(t["screenshotNote"])}</p></div>{visual}<article class="guide-copy" lang="{lang}">{article}</article>'
            put(page, shell(page, lang, name, content, "guides", True))
            put(f'0300-documentation/{slug}/0000-index/metadata.ini', metadata({key: translations[key][slug.replace("-", "_")] for key in languages}, slug))
        for action, entry in commands.items():
            page = guide_route(entry["slug"], lang)
            put(page, shell(page, lang, entry["locales"][lang]["title"], command_content(action, entry, page, lang), "guides", True))
            put(f'0300-documentation/{entry["slug"]}/0000-index/metadata.ini', metadata({key: entry["locales"][key]["title"] for key in languages}, entry["slug"]))
        page = route("support", lang)
        put(page, shell(page, lang, t['support'], support_content(page, lang), "support"))
        page = route("contact", lang)
        content = f'''<section class="page-intro"><p class="eyebrow">ZIMA-CAD / {escape(developer["Brand"])}</p><h1>{escape(t["contact"])}</h1><p>{escape(t["contactIntro"])}</p></section>
<div class="contact-page"><section class="contact-card" aria-labelledby="contact-developer"><h2 id="contact-developer">{escape(developer["Name"])}</h2><p>{escape(t["developedBy"])} {escape(developer["Name"])} · <a href="{escape(developer["Website"])}">{escape(developer["Brand"])}</a>.</p><dl><div><dt>{escape(t["registeredOffice"])}</dt><dd>{escape(developer["Address"])}, {escape(t["czechRepublic"])}</dd></div><div><dt>{escape(t["businessId"])}</dt><dd><a href="{escape(developer["Registry"])}">{escape(developer["BusinessId"])}</a></dd></div><div><dt>{escape(t["taxId"])}</dt><dd>{escape(developer["TaxId"])}</dd></div></dl></section>
<section class="contact-card" aria-labelledby="contact-details"><h2 id="contact-details">{escape(t["contactWrite"])}</h2><p>{escape(t["contactText"])}</p><a class="contact-email" href="mailto:{escape(contact_email)}">{escape(contact_email)}</a><p class="contact-support"><a href="{local(route("support", lang), page)}">{escape(t["supportTitle"])}</a></p></section></div>'''
        put(page, shell(page, lang, t['contact'], content, "contact"))
        page = route("download", lang)
        content = f'<section class="download-page"><p class="eyebrow">ZIMA-CAD</p><h1>{escape(t["downloadTitle"])}</h1><p class="lead">{escape(t["downloadText"])}</p><div class="hero-actions"><a class="button primary" href="{links["Releases"]}">{escape(t["releases"])}</a><a class="button secondary" href="{links["Repository"]}">{escape(t["source"])}</a></div><div class="download-details"><span>GPL-3.0-or-later</span><span>Windows / Linux</span></div></section>'
        put(page, shell(page, lang, t['download'], content, "download"))

    # Only neutral entry routes choose a language. Explicit localized URLs
    # remain stable for shared links, search engines and offline CAD guides.
    for entry in ("index.html", "0500-support/index.html"):
        language_links = " · ".join(f'<a href="0000-index/index_{lang}.html" lang="{lang}" hreflang="{lang}">{escape(name)}</a>' for lang, name in languages.items())
        put(entry, f'<!doctype html><html lang="{default}"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><link rel="icon" href="{local("favicon.ico", entry)}" type="image/x-icon"><script defer src="{asset("language.js", entry)}"></script><noscript><meta http-equiv="refresh" content="0;url=0000-index/index_{default}.html"></noscript><title>ZIMA-CAD</title></head><body>{language_links}</body></html>')
    for path, content in examples["build_pages"]().items():
        put("0300-documentation/work-examples/" + path, content)
    for name in ("01-blade.prtz", "02-fan.prtz", "01-blade.png", "02-fan.png", "02-fan-oblique.png"):
        path = "0300-documentation/work-examples/01-FAN/" + name
        put(path, (WEB / path).read_bytes())
    for stem in examples["COMMANDS"]["files"]:
        for extension in ("prtz", "png"):
            path = examples["model_path"](stem, extension).relative_to(WEB).as_posix()
            put(path, (WEB / path).read_bytes())
    for name in (*examples["SPRING_FILES"], "SPRING-AXLE.prtz"):
        path = "0300-documentation/work-examples/03-SPRING/" + name
        put(path, (WEB / path).read_bytes())
        thumbnail = f"0300-documentation/work-examples/03-SPRING/0000-index/thumbnails/{name}.png"
        put(thumbnail, (WEB / thumbnail).read_bytes())
    for i, _ in enumerate(examples["GEAR_DATA"], 1):
        for name in (f"GEX-{i}-mechanism.asmz", f"GEX-{i}-driver.prtz", f"GEX-{i}-driven.prtz",
                     f"0000-index/thumbnails/GEX-{i}-mechanism.png",
                     f"0000-index/thumbnails/GEX-{i}-driver.prtz.png",
                     f"0000-index/thumbnails/GEX-{i}-driven.prtz.png"):
            path = "0300-documentation/work-examples/04-GEARS/" + name
            put(path, (WEB / path).read_bytes())
    # Share the tested native source between the offline File Manager and the public download.
    for directory, _, _, files in examples["NATIVE_EXAMPLES"]:
        folder = "0300-documentation/work-examples/" + directory
        source = ROOT / "examples/mechanisms/spherical-four-bar" if directory == examples["SPHERICAL_DIR"] else WEB / folder
        archive = io.BytesIO()
        with zipfile.ZipFile(archive, "w") as bundle:
            for name in files:
                data = (source / name).read_bytes()
                put(f"{folder}/{name}", data)
                thumbnail = f"{folder}/0000-index/thumbnails/{name}.png"
                put(thumbnail, (WEB / thumbnail).read_bytes())
                # Deterministic metadata for cross-platform builds.
                entry = zipfile.ZipInfo(name)
                entry.create_system = 3
                entry.external_attr = 0o100644 << 16
                bundle.writestr(entry, data)
        if len(files) > 1:
            put(f"{folder}/0000-index/{Path(files[0]).stem}.zip", archive.getvalue())
    put("robots.txt", f'User-agent: *\nAllow: /\nSitemap: {canonical}/sitemap.xml\n')
    put("sitemap.xml", '<?xml version="1.0" encoding="UTF-8"?><urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">' + ''.join(f'<url><loc>{canonical}/{escape(path)}</loc></url>' for path in outputs if path.endswith('.html') and path not in ('index.html', '0500-support/index.html')) + '</urlset>')
    for source in ("0000-index/metadata.ini", "0300-documentation/0000-index/metadata.ini",
                   "0300-documentation/0000-index/logo-text.svg"):
        put(source, (WEB / source).read_bytes())
    # Keep canonical guide/native asset URLs while presenting only the six
    # categories in the File Manager Tree and Files tab, using its existing policy.
    put('0300-documentation/0000-index/filters.ini', '[Filters]\nInheritGlobal=true\nHide=' + ', '.join(['0000-index', 'images', 'command-*', *guides]) + '\n')
    changed = []
    for path, data in outputs.items():
        target = WEB / path
        if not target.exists() or target.read_bytes() != data:
            changed.append(path)
            if not check:
                target.parent.mkdir(parents=True, exist_ok=True)
                # Publish a complete file in one replacement. Readers (including
                # the CAD overview) must never observe a partially rewritten page.
                temporary = target.with_name(f".output-{uuid.uuid4().hex}.tmp")
                try:
                    temporary.write_bytes(data)
                    temporary.replace(target)
                finally:
                    temporary.unlink(missing_ok=True)
    if check and changed:
        raise SystemExit("Stale generated website files: " + ", ".join(changed[:20]))
    # A public-only deployment manifest; never enumerate unrelated repository files.
    manifest = {path: hashlib.sha256(data).hexdigest() for path, data in sorted(outputs.items())}
    if not check:
        target = WEB / "_source/outputs.json"
        data = (json.dumps(manifest, indent=2) + "\n").encode("utf-8")
        if not target.exists() or target.read_bytes() != data:
            temporary = target.with_name(f".outputs-{uuid.uuid4().hex}.tmp")
            try:
                temporary.write_bytes(data)
                temporary.replace(target)
            finally:
                temporary.unlink(missing_ok=True)
    print(f"Website: {len(languages)} languages, {len(guides)} overview guides, {len(commands)} command guides, {len(images)} gallery media, {len(outputs)} files; {len(changed)} changed; {time.perf_counter()-started:.3f}s")
    return outputs


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--stage", type=Path, help="Write only public outputs to an empty staging directory")
    args = parser.parse_args()
    outputs = build(args.check)
    if args.stage:
        stage = args.stage.resolve()
        if stage.exists() and any(stage.iterdir()):
            raise SystemExit("Staging directory must be empty")
        for path, data in outputs.items():
            target = stage / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
