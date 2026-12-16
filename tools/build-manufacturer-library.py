"""Build the reviewed two-level manufacturer directory catalog and web links.

Directory metadata and localized website redirects are generated. Existing product
documents and deeper folders are never removed or rewritten. Source paths record provenance;
the generated library has no dependency on the original user directory.
"""
import argparse
import base64
import hashlib
import html
import json
from pathlib import Path
import re
import struct
from urllib.parse import urlsplit
import uuid

ROOT = Path(__file__).resolve().parents[1]
LIBRARY = ROOT / "config/lib/03-MANUFACTURERS"
# Preserve previously assigned directory IDs when the library is renumbered.
IDENTITY_ROOT = Path("config/lib/04-MANUFACTURERS")
LANGUAGES = ("cs", "en", "de", "fr", "ru")


def write_or_check(path, contents, check):
    if check:
        assert path.read_text(encoding="utf-8") == contents, path
    else:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(contents, encoding="utf-8", newline="\n")


def logo_file(entry, directory, check):
    logo = entry.get("logo")
    if not logo:
        return ""
    name = logo["file"]
    assert name in ("logo.png", "logo-text.png"), name
    data = (directory / "0000-index" / name).read_bytes()
    assert hashlib.sha256(data).hexdigest() == logo["sha256"], directory
    if not logo.get("background"):
        return name
    # Keep the imported PNG byte-identical. An SVG presentation frame makes
    # the two transparent wordmarks legible on either application palette.
    assert data[:8] == b"\x89PNG\r\n\x1a\n", directory
    width, height = struct.unpack(">II", data[16:24])
    color = logo["background"]
    assert re.fullmatch(r"#[0-9a-f]{6}", color), color
    encoded = base64.b64encode(data).decode("ascii")
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
           f'width="{width + 8}" height="{height + 8}" viewBox="0 0 {width + 8} {height + 8}">'
           f'<rect width="{width + 8}" height="{height + 8}" rx="2" fill="{color}"/>'
           f'<image x="4" y="4" width="{width}" height="{height}" '
           f'xlink:href="data:image/png;base64,{encoded}"/></svg>\n')
    write_or_check(directory / "0000-index/logo-frame.svg", svg, check)
    return "logo-frame.svg"


def website_redirect(entry, labels, language):
    url = entry.get("websites", {}).get(language, entry["website"])
    parsed = urlsplit(url)
    assert parsed.scheme in ("http", "https") and parsed.hostname and not parsed.username, url
    assert not any(ord(c) < 32 for c in url), url
    title = html.escape(labels[language])
    target = html.escape(url, quote=True)
    # Match the original 06-LIB behavior: selecting a directory opens its
    # website in the existing File Manager web view without an extra click.
    return (f'<!doctype html>\n<html lang="{language}"><head><meta charset="utf-8">'
            f'<meta http-equiv="refresh" content="0;url={target}">'
            f'<title>{title} · ZIMA-CAD</title></head><body></body></html>\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Verify generated metadata without writing")
    parser.add_argument("--local", action="store_true", help="Include the private local manifest alongside published entries")
    args = parser.parse_args()
    data = ROOT / "tools/data"
    manifest = json.loads((data / "manufacturer-library.json").read_text(encoding="utf-8"))
    if args.local:
        local = json.loads((data / "manufacturer-library.local.json").read_text(encoding="utf-8"))
        public = {entry["directory"] for entry in manifest}
        manifest.extend(entry for entry in local if entry["directory"] not in public)
    label_count = 0
    seen = set()
    for entry in manifest:
        relative = entry["directory"]
        if relative:
            assert re.fullmatch(r"[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)?", relative), relative
            assert relative.rpartition("/")[0].casefold() in seen, relative
        assert relative.casefold() not in seen, relative
        seen.add(relative.casefold())
        websites = entry.get("websites", {})
        languages = LANGUAGES + ("pl", "it") if entry.get("editable") or websites else LANGUAGES
        if websites:
            assert entry.get("website") and set(websites) <= set(languages), relative
        labels = entry.get("labels") or dict.fromkeys(languages, entry["name"])
        assert set(labels) == set(languages) and all(labels.values()), relative
        label_count += len(labels)
        directory = LIBRARY / relative
        identity = uuid.uuid5(uuid.NAMESPACE_URL, (IDENTITY_ROOT / relative).as_posix())
        lines = ["[Directory]", "Version=3", "Kind=directory", f"Id={identity}",
                 "PreventRemoval=" + ("false" if entry.get("editable") else "true"),
                 "PreventParameterEdit=false", "AutoIndex=true",
                 "SubdirectoriesAsParts=true", "SortOrder=ascending"]
        if not relative:
            lines += ["LogoMode=logo-text", "Logo=logo-text.svg"]
        logo = logo_file(entry, directory, args.check)
        if logo:
            mode = "logo" if entry["logo"]["file"] == "logo.png" else "logo-text"
            lines += [f"LogoMode={mode}", f"Logo={logo}"]
        lines += [f"Label\\{language}={labels[language]}" for language in languages]
        contents = "\n".join(lines) + "\n"
        path = directory / "0000-index/metadata.ini"
        write_or_check(path, contents, args.check)
        if entry.get("website"):
            for language in languages:
                write_or_check(directory / "0000-index" / f"index_{language}.html",
                               website_redirect(entry, labels, language), args.check)
    categories = sum(bool(path) and "/" not in path for path in seen)
    print(f"Manufacturer catalog: {categories} first-level entries, "
          f"{len(seen) - categories - 1} second-level entries, {label_count} localized labels")
    print(f"Original logos: {sum(bool(entry.get('logo')) for entry in manifest)}; "
          f"website entries: {sum(bool(entry.get('website')) for entry in manifest)}")


if __name__ == "__main__":
    main()
