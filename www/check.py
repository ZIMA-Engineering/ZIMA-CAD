"""Validate generated public pages, localization, references and packaging."""
import hashlib
import json
import posixpath
import re
import tempfile
from html import escape
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit

from build import ROOT, WEB, build, ini, load_command_catalogs, load_navigation, support_payment


class Page(HTMLParser):
    def __init__(self):
        super().__init__()
        self.references = []
        self.ids = set()
        self.duplicates = []
        self.language = None
        self.alternates = set()
        self.guide_copies = []
        self.native_images = []
        self.command = None
        self.guide_groups = set()

    def handle_starttag(self, tag, attrs):
        data = dict(attrs)
        if tag == "html": self.language = data.get("lang")
        if tag == "link" and data.get("rel") == "alternate": self.alternates.add(data.get("hreflang"))
        if "guide-copy" in data.get("class", "").split():
            self.guide_copies.append(data.get("lang"))
            self.command = data.get("data-command")
        if tag == "img" and "data-native-ui-lang" in data:
            self.native_images.append((data["src"], data["data-native-ui-lang"]))
        if "data-guide-group" in data: self.guide_groups.add(data["data-guide-group"])
        if "id" in data:
            if data["id"] in self.ids: self.duplicates.append(data["id"])
            self.ids.add(data["id"])
        for key in ("src", "href"):
            if key in data: self.references.append(data[key])


def main():
    outputs = build(check=True)
    assert outputs["favicon.ico"] == (ROOT / "cpp/app/windows/app-icon.ico").read_bytes()
    for entry, icon in (("index.html", "favicon.ico"), ("0500-support/index.html", "../favicon.ico")):
        assert f'<link rel="icon" href="{icon}"'.encode() in outputs[entry]
    manifest = json.loads((WEB / "_source/outputs.json").read_text(encoding="utf-8"))
    assert manifest == {path: hashlib.sha256(data).hexdigest() for path, data in sorted(outputs.items())}
    for path in outputs:
        if path.startswith("0300-documentation/work-examples/") and path.endswith((".prtz", ".asmz")):
            folder, name = posixpath.split(path)
            stem = posixpath.splitext(name)[0]
            candidates = (f"{folder}/0000-index/thumbnails/{name}.png",
                          f"{folder}/0000-index/thumbnails/{stem}.png", f"{folder}/{stem}.png")
            assert any(outputs.get(key, b"").startswith(b"\x89PNG") for key in candidates), path
    parsed = {}
    languages = {"cs", "en", "de", "fr", "ru", "pl", "it", "es", "pt", "zh", "ja", "ar", "fa", "he", "tr", "hi"}
    docs = ini(WEB / "0300-documentation/0000-index/metadata.ini")
    commands = load_command_catalogs(docs, languages)
    sections, nodes, guide_owners, group_owners = load_navigation(docs, languages)
    sponsorship = json.loads((WEB / "_source/sponsorship.json").read_text(encoding="utf-8"))
    payload, payment_png, _ = support_payment(sponsorship)
    assert "AM" not in {item.split(":", 1)[0] for item in payload.split("*")[2:]}, "Individual support must not set an amount"
    assert outputs["0500-support/0000-index/support-payment.png"] == payment_png
    captures = json.loads((ROOT / 'doc/guides/images/capture-manifest.json').read_text(encoding='utf-8'))
    evidence = {entry['path']: entry for entry in captures['images']}
    public_images = {path.removeprefix('0300-documentation/images/'): data for path, data in outputs.items()
                     if path.startswith('0300-documentation/images/')}
    assert len(evidence) == len(captures['images']) and set(evidence) == set(public_images), 'Native capture inventory differs from public guides'
    for path, data in public_images.items():
        entry = evidence[path]
        assert hashlib.sha256(data).hexdigest() == entry['sha256'], f'Native capture changed: {path}'
        assert entry['language'] in languages and entry['language'] in Path(path).parts[:-1], path
        if entry['kind'] == 'native command':
            assert entry['text'].replace('&', '') == commands[entry['action']]['locales'][entry['language']]['title'], path
    for path, data in outputs.items():
        if path.endswith(".html"):
            page = Page(); page.feed(data.decode("utf-8")); parsed[path] = page
            assert not page.duplicates, (path, page.duplicates)
            if path not in ("index.html", "0500-support/index.html"):
                assert page.language in languages
                assert page.alternates == languages
            assert all(language == page.language for language in page.guide_copies), (path, "Mixed-language guide copy")
            for reference, language in page.native_images:
                assert language == page.language, (path, "Mixed-language native screenshot")
                target = posixpath.normpath(posixpath.join(posixpath.dirname(path), unquote(reference)))
                assert f"/commands/{language}/" in target or f"/dialogs/{language}/" in target, (path, target)
    translations = json.loads((WEB / "_source/translations.json").read_text(encoding="utf-8"))
    for language in languages:
        home = outputs[f"0000-index/index_{language}.html"].decode("utf-8")
        motto = f'<span class="professional motto">{escape(translations[language]["motto"])}</span>'
        assert home.count(motto) == 1 and motto + "</h1>" in home, language
        assert home.index('class="product-name"') < home.index(motto) < home.index('class="hero-actions"'), language
        videos = f"0250-videos/0000-index/index_{language}.html"
        assert home.count(f'href="../{videos}"') == 2 and videos in outputs["sitemap.xml"].decode()
        library = outputs[videos].decode()
        assert library.count('<video ') == sum(path.endswith(('.mp4', '.webm')) for path in map(str.lower, outputs))
        posters = sum(name.endswith(".poster.webp") for name in outputs)
        assert posters == library.count(' poster="') == library.count(' preload="none"')
        assert ' autoplay' not in library and ' loop' not in library and ' controls ' in library
        contract = f"0100-social-contract/0000-index/index_{language}.html"
        assert "../" + contract in parsed[f"0000-index/index_{language}.html"].references
        assert contract in outputs["sitemap.xml"].decode("utf-8")
        statement = outputs[contract].decode("utf-8").split('<article class="social-contract">')[1].split('</article>')[0]
        for field in ("Title", "Intro", "Pledge", "License", "Rights", "Future", "Closing", "Author"):
            assert escape(translations[language]["contract" + field]) in statement, (contract, field)
        assert "Vladimír Zima" in statement and "/blob/main/LICENSE" in statement and "GPL-3.0-or-later" in statement
        contact = outputs[f"0600-contact/0000-index/index_{language}.html"].decode("utf-8")
        developer = ini(WEB / "0000-index/metadata.ini")["Developer"]
        assert all(developer[key] in contact for key in ["Name", "BusinessId", "TaxId", "Address"])
        support = outputs[f"0500-support/0000-index/index_{language}.html"].decode("utf-8")
        assert sponsorship["individualPayment"]["account"] in support
        assert sponsorship["individualPayment"]["bic"] in support
        assert len(re.findall(r'<tr><th scope="row">', support)) == len(sponsorship["tiers"])
        assert 'id="individual-support"' in support and 'id="corporate-sponsorship"' in support
        index = parsed[f"0300-documentation/0000-index/index_{language}.html"]
        assert index.guide_groups == {"overview"} | {entry["group"] for entry in commands.values()}
        for section in sections:
            path = f'0300-documentation/{section["path"]}/0000-index/index_{language}.html'
            assert path in parsed
        for path, node in nodes.items():
            if node["id"] == "work-examples":
                continue
            page = parsed[f"0300-documentation/{path}/0000-index/index_{language}.html"]
            if not node["children"]:
                assert page.guide_groups == set(node["groups"]) | ({"overview"} if node["guides"] else set())
        for slug in docs["Guides"]:
            path = f"0300-documentation/{slug}/0000-index/index_{language}.html"
            assert parsed[path].guide_copies == [language], path
        for action, entry in commands.items():
            path = f"0300-documentation/{entry['slug']}/0000-index/index_{language}.html"
            page = parsed[path]
            assert page.guide_copies == [language] and page.command == action, path
            images = {posixpath.normpath(posixpath.join(posixpath.dirname(path), unquote(reference))) for reference, _ in page.native_images}
            expected = {f"0300-documentation/images/commands/{language}/{action}.png"}
            if "dialogCapture" in entry:
                expected.add(f"0300-documentation/images/dialogs/{language}/{entry['dialogCapture']}.png")
            assert images == expected, (path, images, expected)
            for target in expected:
                source = ROOT / "doc/guides/images" / target.removeprefix("0300-documentation/images/")
                assert outputs[target] == source.read_bytes(), f"Changed native screenshot: {target}"
    count = 0
    for path, page in parsed.items():
        for reference in page.references:
            url = urlsplit(reference)
            if url.scheme or url.netloc: continue
            target = posixpath.normpath(posixpath.join(posixpath.dirname(path), unquote(url.path))) if url.path else path
            assert target in outputs, (path, reference)
            if url.fragment and target in parsed:
                assert unquote(url.fragment) in parsed[target].ids, (path, reference)
            count += 1
    import importlib.util
    spec = importlib.util.spec_from_file_location("distribution_package", ROOT / "tools/distribution/package.py")
    package = importlib.util.module_from_spec(spec); spec.loader.exec_module(package)
    with tempfile.TemporaryDirectory(prefix="zima-public-site-") as folder:
        runtime = Path(folder)
        package.copy_public_site(ROOT, runtime)
        copied = {p.relative_to(runtime / "www").as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in (runtime / "www").rglob("*") if p.is_file()}
        # Only the video catalogue streams MP4 recordings. Pin both the
        # complete offline inventory and the exact localized page rewrites.
        portable = manifest.copy()
        recordings = {p for p in outputs if p.startswith("0250-videos/media/") and p.endswith(".mp4")}
        for path in recordings:
            del portable[path]
        for lang in languages:
            page = f"0250-videos/0000-index/index_{lang}.html"
            data = outputs[page]
            for path in recordings:
                src = f'src="../media/{posixpath.basename(path)}"'.encode()
                assert data.count(src) == 1, (page, path)
                data = data.replace(src, f'src="https://zima-cad.org/{path}"'.encode())
            portable[page] = hashlib.sha256(data).hexdigest()
        assert copied == portable, "Runtime guide copy differs from checked portable output"
    print(f"Passed: {len(parsed)} HTML pages, {count} local references, coverage of {len(languages)} languages and verified portable and public inventories.")


if __name__ == "__main__":
    main()
