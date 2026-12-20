"""Build the localized FileManager pages for the native work examples."""
import html
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONTENT = json.loads((ROOT / "doc/guides/work-examples.json").read_text(encoding="utf-8"))
COMMANDS = json.loads((ROOT / "doc/guides/command-examples.json").read_text(encoding="utf-8"))
SPRINGS = json.loads((ROOT / "doc/guides/spring-examples.json").read_text(encoding="utf-8"))
GEARS = json.loads((ROOT / "doc/guides/gear-examples.json").read_text(encoding="utf-8"))
GEAR_DATA = ("20 / 40 · −1/2", "20 / 40 · −1/2", "30 / 60 · +1/2", "20 / 40 · −1/2", "5 / 96 · −5/96")
assert set(GEARS) == set(CONTENT)
SPHERICAL = json.loads((ROOT / "doc/guides/spherical-four-bar.json").read_text(encoding="utf-8"))
SPHERICAL_DIR = "05-SPHERICAL-4R"
SPHERICAL_FILES = ("Spherical-4R.asmz", "Base.prtz", "Crank.prtz", "Coupler.prtz", "Rocker.prtz",
                   "Pin-A.prtz", "Pin-B.prtz", "Pin-C.prtz", "Pin-D.prtz")
assert set(SPHERICAL) == set(CONTENT)
assert all(set(row) == {"title", "intro", "run", "download", "files", "name", "parts"} and all(row.values())
           and set(row["parts"]) == {Path(name).stem for name in SPHERICAL_FILES[1:]} and all(row["parts"].values())
           for row in SPHERICAL.values())
SPRING_FILES = ("SPRING-COMPRESSION-FLAT.prtz", "SPRING-EXTENSION-EYES.prtz", "SPRING-LEAF-RIGID-ENDS.prtz",
                "SPRING-FLAT-SPIRAL.prtz", "SPRING-LEAF-AXLE.asmz")
assert set(CONTENT) == {"cs", "en", "de", "fr", "ru", "pl", "it"}
assert set(SPRINGS) == set(CONTENT)
DEST = ROOT / "www/0300-documentation/work-examples"


def model_path(stem, extension):
    directory = COMMANDS.get("directories", {}).get(stem, "work-examples/02-COMMANDS")
    path = (DEST.parent / directory / f"{stem}.{extension}").resolve()
    assert path.is_relative_to(DEST.parent) and path.is_file(), f"Missing native example: {path}"
    return path


def model_card(stem, lang, page_directory):
    command = COMMANDS[lang]
    title, description = (html.escape(value) for value in command["items"][COMMANDS["files"].index(stem)])
    href = lambda extension: Path(os.path.relpath(model_path(stem, extension), page_directory)).as_posix()
    return f'<section><h2>{title}</h2><a href="{href("prtz")}"><img loading="lazy" src="{href("png")}" alt="{title}"></a><p>{description}</p><p><a href="{href("prtz")}">{html.escape(command["open"])}</a></p></section>'
CSS = """html{color-scheme:light dark}body{font:16px/1.65 system-ui,sans-serif;margin:0;background:var(--zima-base,#f4f6f8);color:var(--zima-text,#243240)}main{max-width:1000px;margin:auto;padding:32px}h1{font-size:2rem;line-height:1.2}nav{display:flex;gap:14px}a{color:inherit;text-underline-offset:4px}figure{margin:24px 0}img{width:100%;height:auto;border-radius:12px}li{margin:12px 0}.models{display:flex;gap:16px;flex-wrap:wrap}.models a{padding:14px 20px;border:1px solid #8a9cad;border-radius:8px}aside{border-left:3px solid #2685aa;padding-left:18px}footer{margin-top:32px;font-size:.9em}@media(prefers-color-scheme:dark){body{background:var(--zima-base,#1c2229);color:var(--zima-text,#e3eaf0)}}"""


def metadata(outputs, directory, key, identity, content=CONTENT):
    index = directory / "0000-index"
    lines = ["[Directory]", "Version=3", "Kind=directory", f"Id={identity}", "PreventRemoval=true"]
    lines += [f"Label\\{lang}={data[key]}" for lang, data in content.items()]
    lines += ["SortOrder=ascending", "AutoIndex=true"]
    outputs[(index / "metadata.ini").as_posix()] = "\n".join(lines) + "\n"
    return index


def build_pages():
    outputs = {}
    root = metadata(outputs, Path(), "root", "b303ec9f-76f7-4300-ad15-498a08fd9c51")
    fan = metadata(outputs, Path("01-FAN"), "title", "f607677e-eb0d-40bc-bd36-4da90e1b5b3e")
    commands = metadata(outputs, Path("02-COMMANDS"), "title", "6b56c02c-b929-4aeb-bb01-88e1084cf316",
                        {lang: COMMANDS[lang] for lang in CONTENT})
    springs = metadata(outputs, Path("03-SPRING"), "title", "efed55f2-4c54-4b9c-9c2c-c4465de442ac", SPRINGS)
    gears = metadata(outputs, Path("04-GEARS"), "title", "29018956-8e15-4612-9e20-4b9dd7855b18", GEARS)
    spherical = metadata(outputs, Path(SPHERICAL_DIR), "title", "3fa79413-ae79-47e1-a983-11c904df9d3c", SPHERICAL)
    # Keep physical names stable. File Manager can show localized names alongside the filenames.
    labels = ["Parameters=linkage_name", "", "[Parameters]"]
    labels.extend(f"linkage_name\\Label\\{lang}={data['name']}" for lang, data in SPHERICAL.items())
    labels.extend(["", "[Parts]"])
    for lang, data in SPHERICAL.items():
        names = {Path(SPHERICAL_FILES[0]).stem: data["title"], **data["parts"]}
        labels.extend(f"{stem}\\linkage_name\\{lang}={name}" for stem, name in names.items())
    outputs[(spherical / "metadata.ini").as_posix()] += "\n".join(labels) + "\n"
    for lang, data in CONTENT.items():
        assert len(data["steps"]) == 5 and all(data.values())
        esc = lambda key: html.escape(data[key])
        nav = " ".join(f'<a lang="{code}" href="index_{code}.html">{code.upper()}</a>' for code in CONTENT)
        alternates = "".join(f'<link rel="alternate" hreflang="{code}" href="index_{code}.html">' for code in CONTENT)
        def page(title, body):
            return f'<!doctype html>\n<html lang="{lang}"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">{alternates}<title>{title} · ZIMA-CAD</title><style>{CSS}</style></head><body><main><nav>{nav}</nav><h1>{title}</h1>{body}<footer>ZIMA-CAD · ZIMA-Engineering</footer></main></body></html>\n'
        root_body = f'<p>{esc("intro")}</p><h2><a href="../01-FAN/0000-index/index_{lang}.html">{esc("title")}</a></h2><a href="../01-FAN/0000-index/index_{lang}.html"><img src="../01-FAN/02-fan.png" alt="{esc("fan")}"></a><p>{esc("next")}</p>'
        command = COMMANDS[lang]
        command_title = html.escape(command["title"])
        root_body += f'<h2><a href="../02-COMMANDS/0000-index/index_{lang}.html">{command_title}</a></h2><a href="../02-COMMANDS/0000-index/index_{lang}.html"><img src="../02-COMMANDS/07-curved-sweep.png" alt="{command_title}"></a><p>{html.escape(command["intro"])}</p>'
        spring = SPRINGS[lang]
        root_body += f'<h2><a href="../03-SPRING/0000-index/index_{lang}.html">{html.escape(spring["title"])}</a></h2><p>{html.escape(spring["intro"])}</p>'
        gear = GEARS[lang]
        title, intro = html.escape(gear["title"]), html.escape(gear["intro"])
        link = f"../04-GEARS/0000-index/index_{lang}.html"
        root_body += f'<h2><a href="{link}">{title}</a></h2><a href="{link}"><img loading="lazy" src="../04-GEARS/0000-index/thumbnails/GEX-1-mechanism.png" alt="{title}"></a><p>{intro}</p>'
        gear_body = f'<p>{intro}</p><aside>{html.escape(gear["run"])}</aside>'
        assert len(gear["items"]) == len(GEAR_DATA)
        for i, caption in enumerate(gear["items"], 1):
            stem = f"GEX-{i}"
            assembly = f"{stem}-mechanism.asmz"
            links = "".join(f'<a href="../{file}">{file}</a>' for file in
                            (assembly, f"{stem}-driver.prtz", f"{stem}-driven.prtz"))
            gear_body += (f'<section><h2>{html.escape(caption)}</h2><p>{GEAR_DATA[i-1]}</p>'
                          f'<a href="../{assembly}"><img loading="lazy" src="thumbnails/{stem}-mechanism.png" alt="{html.escape(caption)}"></a>'
                          f'<div class="models">{links}</div></section>')
        gear_body += f'<p>{html.escape(gear["edit"])}</p>'
        outputs[(gears / f"index_{lang}.html").as_posix()] = page(title, gear_body)
        linkage = {k: html.escape(v) for k, v in SPHERICAL[lang].items() if k != "parts"}
        title, intro = linkage["title"], linkage["intro"]
        link = f"../{SPHERICAL_DIR}/0000-index/index_{lang}.html"
        assembly = SPHERICAL_FILES[0]
        preview = f'thumbnails/{assembly}.png'
        root_body += (f'<h2><a href="{link}">{title}</a></h2><a href="{link}">'
                      f'<img loading="lazy" src="../{SPHERICAL_DIR}/0000-index/{preview}" alt="{title}"></a><p>{intro}</p>')
        files = f'<a href="../{assembly}">{title} · {assembly}</a>'
        for name in SPHERICAL_FILES[1:]:
            label = html.escape(SPHERICAL[lang]["parts"][Path(name).stem])
            files += f'<a href="../{name}">{label} · {name}</a>'
        body = (f'<p>{intro}</p><aside>{linkage["run"]}</aside>'
                f'<a href="../{assembly}"><img src="{preview}" alt="{title}"></a>'
                f'<div class="models"><a href="Spherical-4R.zip" download>{linkage["download"]}</a></div>'
                f'<p>{linkage["files"]}</p><div class="models">{files}</div>')
        outputs[(spherical / f"index_{lang}.html").as_posix()] = page(title, body)
        outputs[(root / f"index_{lang}.html").as_posix()] = page(esc("root"), root_body)
        assert len(spring["items"]) == len(SPRING_FILES)
        spring_body = f'<p>{html.escape(spring["intro"])}</p>'
        for filename, (title, description) in zip(SPRING_FILES, spring["items"]):
            spring_body += f'<section><h2><a href="../{filename}">{html.escape(title)}</a></h2><p>{html.escape(description)}</p>'
            spring_body += f'<a href="../{filename}"><img loading="lazy" style="width:auto;max-width:100%" src="thumbnails/{filename}.png" alt="{html.escape(title)}"></a>'
            if filename.endswith(".asmz"):
                spring_body += '<div class="models">' + ''.join(f'<a href="../{name}">{name}</a>' for name in
                    (filename, "SPRING-AXLE.prtz", "SPRING-LEAF-RIGID-ENDS.prtz")) + '</div>'
            spring_body += '</section>'
        spring_body += ''.join(f'<p>{html.escape(paragraph)}</p>' for paragraph in spring["instructions"])
        outputs[(springs / f"index_{lang}.html").as_posix()] = page(html.escape(spring["title"]), spring_body)
        steps = "".join(f"<li>{html.escape(step)}</li>" for step in data["steps"])
        body = f'<p>{esc("overview")}</p><figure><img src="../02-fan.png" alt="{esc("fan")}"></figure><figure><img src="../02-fan-oblique.png" alt="{esc("fan")}"></figure><div class="models"><a href="../01-blade.prtz">{esc("blade")}</a><a href="../02-fan.prtz">{esc("fan")}</a></div><ol>{steps}</ol><p>{esc("geometry")}</p><aside>{esc("note")}</aside><h2>{esc("sources")}</h2><ul><li><a href="https://www.rolls-royce.com/products-and-services/civil-aerospace/widebody/trent-xwb.aspx">Rolls-Royce · Trent XWB</a></li><li><a href="https://www.amrc.co.uk/files/document/303/1558436550_AlanPartridge-Rolls-Royce-AMRCLight-weightingMay2019FINAL.pdf">Rolls-Royce / AMRC · Lightweight materials and fan blade development</a></li></ul>'
        outputs[(fan / f"index_{lang}.html").as_posix()] = page(esc("title"), body)
        assert len(command["items"]) == len(COMMANDS["files"]) == 10
        cards = []
        for stem, (title, description) in zip(COMMANDS["files"], command["items"]):
            cards.append(model_card(stem, lang, DEST / commands))
        body = f'<p>{html.escape(command["intro"])}</p><aside>{html.escape(command["try"])}</aside>' + ''.join(cards)
        outputs[(commands / f"index_{lang}.html").as_posix()] = page(command_title, body)
    return outputs


if __name__ == "__main__":
    for name, content in build_pages().items():
        target = DEST / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content, encoding="utf-8")
    print("Built localized example pages and directory metadata.")
