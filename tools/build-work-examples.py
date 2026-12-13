"""Build the six localized FileManager pages for the native work examples."""
import html
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONTENT = json.loads((ROOT / "doc/guides/work-examples.json").read_text(encoding="utf-8"))
COMMANDS = json.loads((ROOT / "doc/guides/command-examples.json").read_text(encoding="utf-8"))
SPRINGS = json.loads((ROOT / "doc/guides/spring-examples.json").read_text(encoding="utf-8"))
SPRING_FILES = ("SPRING-COMPRESSION-FLAT", "SPRING-EXTENSION-EYES", "SPRING-LEAF-RIGID-ENDS")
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
        outputs[(root / f"index_{lang}.html").as_posix()] = page(esc("root"), root_body)
        assert len(spring["items"]) == len(SPRING_FILES)
        spring_body = f'<p>{html.escape(spring["intro"])}</p>'
        for stem, (title, description) in zip(SPRING_FILES, spring["items"]):
            spring_body += f'<section><h2><a href="../{stem}.prtz">{html.escape(title)}</a></h2><p>{html.escape(description)}</p></section>'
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
    print("Built 20 localized example pages and four directory metadata definitions.")
