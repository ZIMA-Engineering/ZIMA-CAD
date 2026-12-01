"""Build the five localized FileManager pages for the native work examples."""
import html
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONTENT = json.loads((ROOT / "doc/guides/work-examples.json").read_text(encoding="utf-8"))
assert set(CONTENT) == {"cs", "en", "de", "fr", "ru"}
DEST = ROOT / "www/0300-documentation/work-examples"
CSS = """html{color-scheme:light dark}body{font:16px/1.65 system-ui,sans-serif;margin:0;background:var(--zima-base,#f4f6f8);color:var(--zima-text,#243240)}main{max-width:1000px;margin:auto;padding:32px}h1{font-size:2rem;line-height:1.2}nav{display:flex;gap:14px}a{color:inherit;text-underline-offset:4px}figure{margin:24px 0}img{width:100%;height:auto;border-radius:12px}li{margin:12px 0}.models{display:flex;gap:16px;flex-wrap:wrap}.models a{padding:14px 20px;border:1px solid #8a9cad;border-radius:8px}aside{border-left:3px solid #2685aa;padding-left:18px}footer{margin-top:32px;font-size:.9em}@media(prefers-color-scheme:dark){body{background:var(--zima-base,#1c2229);color:var(--zima-text,#e3eaf0)}}"""


def metadata(outputs, directory, key, identity):
    index = directory / "0000-index"
    lines = ["[Directory]", "Version=3", "Kind=directory", f"Id={identity}", "PreventRemoval=true"]
    lines += [f"Label\\{lang}={data[key]}" for lang, data in CONTENT.items()]
    lines += ["SortOrder=ascending", "AutoIndex=true"]
    outputs[(index / "metadata.ini").as_posix()] = "\n".join(lines) + "\n"
    return index


def build_pages():
    outputs = {}
    root = metadata(outputs, Path(), "root", "b303ec9f-76f7-4300-ad15-498a08fd9c51")
    fan = metadata(outputs, Path("01-FAN"), "title", "f607677e-eb0d-40bc-bd36-4da90e1b5b3e")
    for lang, data in CONTENT.items():
        assert len(data["steps"]) == 5 and all(data.values())
        esc = lambda key: html.escape(data[key])
        nav = " ".join(f'<a lang="{code}" href="index_{code}.html">{code.upper()}</a>' for code in CONTENT)
        alternates = "".join(f'<link rel="alternate" hreflang="{code}" href="index_{code}.html">' for code in CONTENT)
        def page(title, body):
            return f'<!doctype html>\n<html lang="{lang}"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">{alternates}<title>{title} · ZIMA-CAD</title><style>{CSS}</style></head><body><main><nav>{nav}</nav><h1>{title}</h1>{body}<footer>ZIMA-CAD · ZIMA-Engineering</footer></main></body></html>\n'
        root_body = f'<p>{esc("intro")}</p><h2><a href="../01-FAN/0000-index/index_{lang}.html">{esc("title")}</a></h2><a href="../01-FAN/0000-index/index_{lang}.html"><img src="../01-FAN/02-fan.png" alt="{esc("fan")}"></a><p>{esc("next")}</p>'
        outputs[(root / f"index_{lang}.html").as_posix()] = page(esc("root"), root_body)
        steps = "".join(f"<li>{html.escape(step)}</li>" for step in data["steps"])
        body = f'<p>{esc("overview")}</p><figure><img src="../02-fan.png" alt="{esc("fan")}"></figure><figure><img src="../02-fan-oblique.png" alt="{esc("fan")}"></figure><div class="models"><a href="../01-blade.prtz">{esc("blade")}</a><a href="../02-fan.prtz">{esc("fan")}</a></div><ol>{steps}</ol><p>{esc("geometry")}</p><aside>{esc("note")}</aside><h2>{esc("sources")}</h2><ul><li><a href="https://www.rolls-royce.com/products-and-services/civil-aerospace/widebody/trent-xwb.aspx">Rolls-Royce · Trent XWB</a></li><li><a href="https://www.amrc.co.uk/files/document/303/1558436550_AlanPartridge-Rolls-Royce-AMRCLight-weightingMay2019FINAL.pdf">Rolls-Royce / AMRC · Lightweight materials and fan blade development</a></li></ul>'
        outputs[(fan / f"index_{lang}.html").as_posix()] = page(esc("title"), body)
    return outputs


if __name__ == "__main__":
    for name, content in build_pages().items():
        target = DEST / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content, encoding="utf-8")
    print("Built 10 localized example pages and two directory metadata definitions.")
